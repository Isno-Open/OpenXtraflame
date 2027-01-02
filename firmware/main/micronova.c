/**
 * openextraflame - Micronova master polling loop
 *
 * ARCHITECTURE (=confirmée par exécution du firmware Extraflame original sur
 * M5Stack Atom Lite le 2026-07-07):
 * Le module ESP32 est MASTER Micronova. Il interroge le poêle en cyclique.
 * Le poêle répond aux requêtes.
 *
 * PROTOCOLE MICRONOVA (=frame layout observé) :
 *   Read  : Master → [0x00, addr]              (2 octets)
 *           Slave  ← [addr, value, ~checksum]  (3 octets)
 *             checksum = value ; verify: rx[0]==addr && rx[2]==(uint8_t)~rx[1]
 *
 *   Write : Master → [0x80|addr, value, ~value] (3 octets)
 *           Slave  ← [value, ~value]            (2 octets confirm)
 *
 * Shadow RAM: le master task remplit le shadow à chaque READ reply.
 * Commandes MQTT enqueue des writes qui sont émis entre deux polls.
 */

#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <stdlib.h>
#include <time.h>
#include "micronova.h"
#include "stove_command.h"
#include "bus_scan.h"
#include "read_only.h"
#include "duct.h"
#include "config_nvs.h"
#include "hardware_config.h"
#include "alarm_history.h"
#include "pellet_forecast.h"
#include "params_diff.h"
#include "driver/uart.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "esp_timer.h"
#include "cJSON.h"
#include "esp_timer.h"

static const char *TAG = "MICRONOVA";

#define MN_RX_BUFFER_SIZE   512
#define MN_TX_BUFFER_SIZE   256
#define MN_TIMEOUT_MS       1000

/* Inversion de ligne propre à la carte (boards/<carte>.json, uart.invert ;
 * absente = RXD_INV|TXD_INV, le montage d'origine). */
#define MN_UART_INV_MASK    (STOVE_UART_INVERT ? (UART_SIGNAL_RXD_INV | UART_SIGNAL_TXD_INV) : 0)

/* Broche de blocage de la réception (uart.rx_enable_pin), comme enable_rx_pin
 * du composant micronova d'ESPHome : HAUTE pendant l'émission, BASSE sinon.
 * Sans broche déclarée, rien n'est piloté. */
static void mn_rx_block(bool block)
{
    if ((int)STOVE_RX_ENABLE_PIN >= 0) {
        gpio_set_level((gpio_num_t)STOVE_RX_ENABLE_PIN, block ? 1 : 0);
    }
}

/* Émet sur le bus : broche de blocage HAUTE, write, attente de la fin
 * d'émission, broche BASSE. Avec une broche de blocage, on ne la relâche
 * qu'une fois l'émission vraiment finie (sinon l'écho passerait). */
static bool mn_uart_send(const uint8_t *buf, size_t len, TickType_t wait)
{
    /* Lecture seule : seules les trames de lecture connues partent, quelle que
     * soit la route qui les demande (commandes, débogage). */
    if (mn_read_only() && !read_only_frame_allowed(buf, len)) {
        ESP_LOGW(TAG, "read only: frame of %u bytes (0x%02X) not sent", (unsigned)len, len ? buf[0] : 0);
        return false;
    }
    mn_rx_block(true);
    uart_write_bytes(STOVE_UART_NUM, (const char *)buf, len);
    if (uart_wait_tx_done(STOVE_UART_NUM, wait) == ESP_ERR_TIMEOUT
        && (int)STOVE_RX_ENABLE_PIN >= 0) {
        uart_wait_tx_done(STOVE_UART_NUM, pdMS_TO_TICKS(2000));
    }
    mn_rx_block(false);
    return true;
}

extern EventGroupHandle_t app_event_group;
extern const int STOVE_ONLINE_BIT;

static SemaphoreHandle_t mn_mutex;
static mn_stove_state_snapshot_t mn_snapshot;

/* Sniffer mode - when true the master task stops polling so /debug/uart-sniffer
 * has an exclusive read on the UART for the requested duration. */
static volatile bool mn_sniffer_pause = false;

/* Shadow RAM : miroir des registres Micronova.
 * Ecrit par MQTT commands, lu par le poêle.
 */
static uint8_t mn_ram_shadow[MN_RAM_MAX];
/* Le registre d'alarme (RAM 0x33) a été lu au moins une fois depuis le boot. */
static volatile bool mn_alarm_seen = false;

/* Reference to app config for pellet kg calc (=set once at boot) */
static const app_config_t *mn_cfg_ref = NULL;
void mn_set_config_ref(const void *cfg) { mn_cfg_ref = (const app_config_t *)cfg; }

/* Lecture seule en vigueur (read_only.h). Sans réglage connu : active. Sur
 * Black Label le type vient de secret1, il n'y a pas de choix à attendre. */
bool mn_read_only(void)
{
    if (mn_cfg_ref == NULL) return true;
#ifdef TARGET_BLACKLABEL
    const bool selectable = false;
#else
    const bool selectable = true;
#endif
    return read_only_effective(mn_cfg_ref->read_only_mode, selectable,
                               stove_map_type_valid((int)mn_cfg_ref->stove_type));
}

/* Détection modèle stove - Phase 3.
 * Lit stove_model + matricola depuis partition secret1 (=préservée fabrication
 * Extraflame), applique heuristique préfixe → stove_type. Cached au premier appel.
 * Fallback : I_VENT (=Teodora Evo, la plus courante). */
static char cached_stove_model[16] = "";
static char cached_matricola[16]   = "";
static char cached_secure_code[16] = "";

#ifdef TARGET_BLACKLABEL
static stove_type_t cached_stove_type = STOVE_TYPE_UNKNOWN;

static stove_type_t detect_type_from_model(const char *stove_model, const char *matricola)
{
    (void)matricola;  /* pas utilisé pour l'instant, réservé pour affinage sub-type */
    if (!stove_model || !stove_model[0]) return STOVE_TYPE_I_VENT;
    /* Heuristique large en attendant retours communauté :
     *  V*, TE*  → I_VENT   (Teodora, Vento, Ilaria "V...", etc.)
     *  I*, H*   → I_IDRO   (Idro, Hydro)
     *  CA*      → I_CALD   (Caldaia)
     *  C*, D*   → I_CANAL  (Canale, Diadema)
     *  autre    → I_VENT (défaut safe) */
    char c0 = stove_model[0];
    char c1 = stove_model[1] ? stove_model[1] : ' ';
    if (c0 == 'V' || (c0 == 'T' && c1 == 'E')) return STOVE_TYPE_I_VENT;
    if (c0 == 'I' || c0 == 'H')                 return STOVE_TYPE_I_IDRO;
    if (c0 == 'C' && c1 == 'A')                 return STOVE_TYPE_I_CALD;
    if (c0 == 'C' || c0 == 'D')                 return STOVE_TYPE_I_CANAL;
    return STOVE_TYPE_I_VENT;
}
#endif

stove_type_t mn_detected_stove_type(void)
{
#ifndef TARGET_BLACKLABEL
    /* TARGET_EXTERNAL : pas de partition secret1, rien à détecter. Le type est
     * celui que l'utilisateur a CHOISI (config stove_type, page Poêle) ; sans
     * choix, I_VENT comme avant. Relu à chaque appel : un changement de modèle
     * s'applique sans redémarrer (mn_slave_task reconstruit les listes). */
    int t = mn_cfg_ref ? (int)mn_cfg_ref->stove_type : 0;
    return stove_map_type_valid(t) ? (stove_type_t)t : STOVE_TYPE_I_VENT;
#else
    if (cached_stove_type != STOVE_TYPE_UNKNOWN) return cached_stove_type;

    if (config_nvs_read_stove_secrets(cached_secure_code, sizeof(cached_secure_code),
                                       cached_stove_model, sizeof(cached_stove_model),
                                       cached_matricola,   sizeof(cached_matricola)) == ESP_OK) {
        stove_type_t guess = detect_type_from_model(cached_stove_model, cached_matricola);
        /* La table du type choisit les adresses d'ÉCRITURE (puissance,
         * consigne, programmes). Le préfixe n'est qu'une heuristique et le
         * Black Label n'offre pas de choix manuel pour la corriger : une table
         * non vérifiée n'est pas retenue, le module garde I_VENT, comme avant
         * les tables par type (relecture de la PR #13). */
        cached_stove_type = stove_map_get(guess)->verified ? guess : STOVE_TYPE_I_VENT;
        ESP_LOGI(TAG, "Stove detection: model='%s' matricola='%s' -> guess=%s, stove_type=%s",
                 cached_stove_model, cached_matricola,
                 mn_stove_type_name(guess), mn_stove_type_name(cached_stove_type));
    } else {
        cached_stove_type = STOVE_TYPE_I_VENT;
        ESP_LOGW(TAG, "Stove detection: secret1 unavailable -> fallback I_VENT");
    }
    return cached_stove_type;
#endif
}

const stove_map_t *mn_stove_map(void)
{
    return stove_map_get(mn_detected_stove_type());
}

const char *mn_get_stove_model(void)     { return cached_stove_model; }
const char *mn_get_stove_matricola(void) { return cached_matricola; }
const char *mn_get_stove_secure_code(void) { return cached_secure_code; }

const char *mn_stove_type_name(stove_type_t t)
{
    /* Le nom déclaré dans stoves/<id>.json, pas une liste recopiée. */
    return stove_map_type_valid((int)t) ? stove_map_get(t)->name : "UNKNOWN";
}

esp_err_t mn_set_ram(mn_ram_addr_t addr, uint8_t value)
{
    if (addr >= MN_RAM_MAX) return ESP_ERR_INVALID_ARG;
    if (xSemaphoreTake(mn_mutex, pdMS_TO_TICKS(200)) != pdTRUE)
        return ESP_ERR_TIMEOUT;
    mn_ram_shadow[addr] = value;
    xSemaphoreGive(mn_mutex);
    ESP_LOGD(TAG, "shadow[0x%02x] = 0x%02x", addr, value);
    return ESP_OK;
}

/* Forward decl - defined below in the master-task block. */
static bool mn_enqueue_write(uint16_t addr, uint8_t value);

/* Adresses dont la mémoire vaut une vraie lecture du poêle (réponse à la
 * bonne somme), et pas le zéro du démarrage ni une valeur seulement écrite
 * (pas encore relue). Un octet par adresse, pas un bit : la tâche du bus et
 * celles qui mettent une écriture en file y touchent sans verrou, et une
 * écriture d'octet ne peut pas effacer le drapeau d'une adresse voisine. */
static volatile uint8_t mn_ram_known_flag[MN_RAM_MAX];
/* Adresses dont la mémoire tient une vraie valeur : lue au moins une fois,
 * ou écrite (la valeur voulue). Au démarrage, aucune : le zéro de la mémoire
 * n'est pas une valeur du poêle, et la page n'en fait pas un réglage de
 * départ (revue Codex de la PR #68). Un bit par adresse, jamais remis à zéro,
 * changé seulement sous write_q_lock (la lecture, dans sa section critique). */
static uint8_t mn_ram_valued[MN_RAM_MAX / 8];
static portMUX_TYPE write_q_lock;   /* défini plus bas, avec la file d'écriture */
static inline void mn_ram_mark_valued(uint16_t a) { if (a < MN_RAM_MAX) mn_ram_valued[a >> 3] |= (uint8_t)(1u << (a & 7)); }
static inline bool mn_ram_has_value(uint16_t a) { return a < MN_RAM_MAX && ((mn_ram_valued[a >> 3] >> (a & 7)) & 1u); }

/* Écritures encore en file, par adresse (compté sous write_q_lock : +1 à
 * l'entrée, -1 quand la tâche du bus la prend). Tant qu'il en reste une, une
 * lecture de cette adresse déjà partie sur le bus rapporte l'ANCIENNE valeur :
 * elle ne doit ni remplacer la valeur voulue dans la mémoire, ni la déclarer
 * lue. Sinon un second enregistrement qui remet l'ancienne valeur serait sauté
 * comme « inchangé » et l'écriture en file l'emporterait (relecture PR #22). */
static uint8_t mn_write_pending[MN_RAM_MAX];

esp_err_t mn_write_register(mn_ram_addr_t addr, uint8_t value)
{
    if (addr >= MN_RAM_MAX) return ESP_ERR_INVALID_ARG;
    /* Lecture seule : refusée avant la file, la mémoire des registres garde la valeur lue. */
    if (mn_read_only()) return ESP_ERR_NOT_ALLOWED;
    if (!mn_enqueue_write((uint16_t)addr, value)) {
        ESP_LOGW(TAG, "write queue full, dropped [0x%02x] = 0x%02x", addr, value);
        return ESP_ERR_NO_MEM;   /* jamais un succès pour une écriture perdue */
    }
    const bool stored = mn_set_ram(addr, value) == ESP_OK;
    /* La mémoire tient maintenant la valeur VOULUE, pas une lecture : si
     * l'écriture échoue sur le bus (pas de réponse), un nouvel envoi de la
     * même valeur doit repartir au lieu d'être sauté comme « inchangé »
     * (relecture de la PR #22). La prochaine lecture réussie la confirme. */
    mn_ram_known_flag[addr] = 0;
    /* Une vraie valeur, si elle est bien en mémoire (mn_set_ram peut échouer,
     * mutex pris). Sous le verrou de la file, comme la lecture qui marque
     * aussi : un bit par adresse, un octet partagé entre tâches. */
    if (stored) {
        taskENTER_CRITICAL(&write_q_lock);
        mn_ram_mark_valued(addr);
        taskEXIT_CRITICAL(&write_q_lock);
    }
    ESP_LOGI(TAG, "queued write [0x%02x] = 0x%02x", addr, value);
    return ESP_OK;
}

/* Allumage, extinction et acquittement : la décision vit dans stove_command.c
 * (logique du module d'origine, éprouvée par firmware/test/). Ici on lit l'état
 * courant et on exécute le plan. Avant le 2026-12-13, l'allumage écrivait 1 dans
 * 0x21 en toute circonstance : sur une Terry Plus en alarme, cela a mis les
 * ventilateurs au maximum (docs/STOVE-TYPES.md). */
/* Commande envoyée que l'état relu ne montre pas encore (voir stove_pending_t).
 * Elle tombe dès que l'état change, ou après MN_PENDING_MAX_MS si le poêle n'a
 * pas réagi (commande perdue ou ignorée). */
#define MN_PENDING_MAX_MS 60000
static stove_pending_t mn_pending = STOVE_PENDING_NONE;
/* Le registre d'état a-t-il été LU depuis que le bus répond ? Le bus peut
 * répondre avant la première lecture de 0x21, qui vaut alors le zéro du
 * démarrage : « éteindre » le prendrait pour l'arrêt (revue Codex). Remis à
 * faux quand le poêle ne répond plus. */
static volatile bool   mn_state_read = false;
static uint8_t         mn_pending_state;
static int64_t         mn_pending_since_us;

/* HTTP, MQTT et cloud appellent mn_run_request depuis des tâches différentes :
 * la décision et le suivi de l'attente se font sous ce verrou, sinon un
 * « allumer » et un « éteindre » simultanés voient tous deux « rien en attente ». */
static SemaphoreHandle_t mn_cmd_mutex = NULL;

static esp_err_t mn_run_request_locked(stove_request_t request);

static esp_err_t mn_run_request(stove_request_t request)
{
    if (mn_read_only()) {
        ESP_LOGW(TAG, "read only: command refused");
        return ESP_ERR_NOT_ALLOWED;
    }
    if (mn_cmd_mutex == NULL || xSemaphoreTake(mn_cmd_mutex, pdMS_TO_TICKS(1000)) != pdTRUE) {
        ESP_LOGW(TAG, "command lock unavailable, refused");
        return ESP_ERR_INVALID_STATE;
    }
    const esp_err_t r = mn_run_request_locked(request);
    xSemaphoreGive(mn_cmd_mutex);
    return r;
}

/* Ce que la décision voit, sous mn_cmd_mutex : l'état lu dans la mémoire du
 * bus (pas l'instantané rafraîchi chaque seconde), s'il vient d'une vraie
 * lecture, et la commande en attente si elle vaut encore (même état, pas
 * périmée). Une seule lecture pour l'exécution et pour la page. */
typedef struct { uint8_t state; bool known; stove_pending_t pending; } mn_cmd_view_t;

static mn_cmd_view_t mn_cmd_view(void)
{
    mn_stove_state_snapshot_t snap = { 0 };
    mn_get_snapshot(&snap);
    const uint8_t state = mn_get_ram(MN_RAM_STOVE_STATE);
    const bool known = snap.online && mn_state_read;
    mn_cmd_view_t v = { .state = state, .known = known, .pending = mn_pending };
    if (v.pending != STOVE_PENDING_NONE
        && (state != mn_pending_state || esp_timer_get_time() - mn_pending_since_us > MN_PENDING_MAX_MS * 1000LL)) {
        v.pending = STOVE_PENDING_NONE;
    }
    return v;
}

bool mn_command_would_write(stove_request_t request)
{
    if (mn_read_only()) return false;   /* la page n'offre aucune commande */
    if (mn_cmd_mutex == NULL || xSemaphoreTake(mn_cmd_mutex, pdMS_TO_TICKS(50)) != pdTRUE) return false;
    const mn_cmd_view_t v = mn_cmd_view();
    const bool writes = stove_plan(request, &mn_stove_map()->switching, v.known, v.state, v.pending).kind == STOVE_PLAN_WRITE;
    xSemaphoreGive(mn_cmd_mutex);
    return writes;
}

static esp_err_t mn_run_request_locked(stove_request_t request)
{
    const mn_cmd_view_t view = mn_cmd_view();
    const uint8_t state = view.state;
    const bool known = view.known;
    mn_pending = view.pending;
    /* La façon d'allumer du type EN SERVICE (stoves/<id>.json, `switching`). */
    const stove_plan_t plan = stove_plan(request, &mn_stove_map()->switching, known, state, mn_pending);
    if (plan.kind == STOVE_PLAN_REFUSED) {
        ESP_LOGW(TAG, "command refused (state %d): %s", (int)state, plan.reason);
        return ESP_ERR_INVALID_STATE;
    }
    if (plan.kind == STOVE_PLAN_NOTHING) {
        ESP_LOGI(TAG, "nothing to write (state %d): %s", (int)state, plan.reason);
        return ESP_OK;
    }
    ESP_LOGI(TAG, "state %d: %s", (int)state, plan.reason);
    for (uint8_t i = 0; i < plan.count; i++) {
        /* Écrire 0x21 met la mémoire à la valeur VOULUE avant que le poêle l'ait
         * reçue : l'état redevient inconnu jusqu'à la prochaine lecture, sinon un
         * allumage juste après l'acquittement contournerait la garde d'alarme. */
        esp_err_t r = mn_write_register((mn_ram_addr_t)plan.writes[i].reg, plan.writes[i].value);
        /* APRÈS l'écriture : une lecture en vol qui finirait entre les deux
         * remettrait sinon l'état « connu » sur la valeur voulue (0). */
        if (plan.writes[i].reg == STOVE_REG_STATE) mn_state_read = false;
        if (r != ESP_OK) { mn_pending = STOVE_PENDING_NONE; return r; }
    }
    mn_pending = request == STOVE_REQUEST_ON ? STOVE_PENDING_ON
               : request == STOVE_REQUEST_OFF ? STOVE_PENDING_OFF : STOVE_PENDING_NONE;
    mn_pending_state = state;
    mn_pending_since_us = esp_timer_get_time();
    return ESP_OK;
}

esp_err_t mn_turn_on(void)     { return mn_run_request(STOVE_REQUEST_ON); }
esp_err_t mn_turn_off(void)    { return mn_run_request(STOVE_REQUEST_OFF); }
esp_err_t mn_clear_alarm(void) { return mn_run_request(STOVE_REQUEST_CLEAR_ALARM); }

static esp_err_t mn_write_bounded(mn_ram_addr_t addr, int value, int min, int max)
{
    if (value < min || value > max) {
        ESP_LOGW(TAG, "refused write [0x%02x] = %d, outside %d..%d", addr, value, min, max);
        return ESP_ERR_INVALID_ARG;
    }
    return mn_write_register(addr, (uint8_t)value);
}

/* Adresse et bornes viennent de la carte du type en service (stove_map). */
esp_err_t mn_set_power(int level)
{
    return mn_write_bounded((mn_ram_addr_t)mn_stove_map()->set_power, level, MN_POWER_MIN, MN_POWER_MAX);
}

bool mn_setpoint_settable(void)
{
    const stove_map_t *m = mn_stove_map();
    return m->set_amb != SM_NA && m->amb_max != 0;
}

bool mn_chrono_supported(void)
{
    return mn_stove_map()->chrono_en[0] != SM_NA;
}

esp_err_t mn_set_setpoint(int celsius)
{
    const stove_map_t *m = mn_stove_map();
    if (!mn_setpoint_settable()) return ESP_ERR_NOT_SUPPORTED;
    return mn_write_bounded((mn_ram_addr_t)m->set_amb, celsius, m->amb_min, m->amb_max);
}

/* Les valeurs écrites dans TANG_VEL / CAN1_VEL / CAN2_VEL sont celles de duct.h. */
_Static_assert((int)SM_FAN_MODE_OFF == (int)DUCT_MODE_OFF, "SM_FAN_MODE_OFF");
_Static_assert((int)SM_FAN_MODE_COMFORT == (int)DUCT_MODE_COMFORT, "SM_FAN_MODE_COMFORT");
_Static_assert((int)SM_FAN_MODE_AUTO == (int)DUCT_MODE_AUTO, "SM_FAN_MODE_AUTO");

/* Un réglage EEPROM des ventilations et canalisations : seulement s'il change
 * (duct_write_needed), la lecture seule refusée comme pour toute écriture. */
static esp_err_t mn_write_setting(mn_ram_addr_t addr, uint8_t value)
{
    if (mn_read_only()) return ESP_ERR_NOT_ALLOWED;
    if (!duct_write_needed(mn_ram_known(addr), mn_get_ram(addr), value)) return ESP_OK;
    return mn_write_register(addr, value);
}

esp_err_t mn_set_fan_mode(duct_fan_t fan, int mode)
{
    const stove_map_t *m = mn_stove_map();
    if (!m->fan_modes) return ESP_ERR_NOT_SUPPORTED;
    uint16_t addr = fan == DUCT_FAN_AMB  ? m->tang_vel
                  : fan == DUCT_FAN_CAN1 ? m->can1_vel
                  : fan == DUCT_FAN_CAN2 ? m->can2_vel : SM_NA;
    if (addr == SM_NA) return ESP_ERR_NOT_SUPPORTED;
    if (!duct_fan_mode_allowed(fan, mode)) return ESP_ERR_INVALID_ARG;
    return mn_write_setting((mn_ram_addr_t)addr, (uint8_t)mode);
}

/* Vrai si la sonde de la canalisation (1 ou 2) a été lue et répond dans
 * l'échelle : sans sonde la télécommande n'offre pas non plus la consigne. */
bool mn_duct_probe_present(int duct)
{
    if (duct < 1 || duct > 2) return false;
    uint16_t addr = mn_stove_map()->t_duct[duct - 1];
    if (addr == SM_NA || !mn_ram_known((mn_ram_addr_t)addr)) return false;
    return duct_probe_present(mn_get_ram((mn_ram_addr_t)addr));
}

esp_err_t mn_set_duct_setpoint(int duct, int celsius)
{
    const stove_map_t *m = mn_stove_map();
    if (duct < 1 || duct > 2) return ESP_ERR_INVALID_ARG;
    uint16_t addr = duct == 1 ? m->can1_temp : m->can2_temp;
    if (m->duct_temp_max == 0 || addr == SM_NA) return ESP_ERR_NOT_SUPPORTED;
    if (!mn_duct_probe_present(duct)) return ESP_ERR_INVALID_STATE;
    if (celsius < m->duct_temp_min || celsius > m->duct_temp_max) {
        ESP_LOGW(TAG, "refused duct setpoint %d, outside %d..%d", celsius, m->duct_temp_min, m->duct_temp_max);
        return ESP_ERR_INVALID_ARG;
    }
    return mn_write_setting((mn_ram_addr_t)addr, (uint8_t)celsius);
}

esp_err_t mn_set_chrono_setpoint(mn_ram_addr_t addr, int celsius)
{
    const stove_map_t *m = mn_stove_map();
    /* Bornes propres aux programmes (eau sur chaudière et hydros). */
    if (!mn_chrono_supported() || m->chrono_max == 0) return ESP_ERR_NOT_SUPPORTED;
    return mn_write_bounded(addr, celsius, m->chrono_min, m->chrono_max);
}

bool mn_ram_known(mn_ram_addr_t addr)
{
    if (addr >= MN_RAM_MAX) return false;
    return mn_ram_known_flag[addr] != 0;
}

uint8_t mn_get_ram(mn_ram_addr_t addr)
{
    if (addr >= MN_RAM_MAX) return 0;
    uint8_t v = 0;
    if (xSemaphoreTake(mn_mutex, pdMS_TO_TICKS(200)) == pdTRUE) {
        v = mn_ram_shadow[addr];
        xSemaphoreGive(mn_mutex);
    }
    return v;
}

void mn_get_snapshot(mn_stove_state_snapshot_t *out)
{
    if (xSemaphoreTake(mn_mutex, pdMS_TO_TICKS(200)) == pdTRUE) {
        memcpy(out, &mn_snapshot, sizeof(mn_snapshot));
        xSemaphoreGive(mn_mutex);
    }
}

/* Défini avec la tâche du bus : relecture de l'historique d'alarmes du poêle. */
static volatile bool mn_hist_pending;

/* Mise à jour snapshot depuis shadow RAM après chaque frame reçue */
static void update_snapshot_from_shadow(void)
{
    /* Carte du type en service : AVANT le mutex (mn_stove_map ne le prend pas). */
    const stove_map_t *m = mn_stove_map();
    /* Valeur du shadow, 0 si le type n'a pas ce registre. */
    #define SH(a) ((a) != SM_NA ? mn_ram_shadow[(a)] : 0)
    if (xSemaphoreTake(mn_mutex, pdMS_TO_TICKS(200)) != pdTRUE) return;
    /* Micronova standard encoding: température × 2 pour ambient. */
    mn_snapshot.state           = (mn_stove_state_t)mn_ram_shadow[MN_RAM_STOVE_STATE];
    /* P.set = source EEPROM SET_POWER du type uniquement (=persistant, stable, plus
     * de fallback RAM 0x4F qui fait sauter la valeur sur le buffer d'affichage). */
    mn_snapshot.power_level     = SH(m->set_power);
    /* POT_REALE (0x34) n'est pas un niveau : le module d'origine en tire le niveau 1..5 par
     * (octet / 4) + 1, et seulement en marche. Vérifié sur Teodora Evo le 2026-11-26 :
     * 12, 11 puis 9 lus pendant que l'afficheur descend de 4 à 3. Hors marche : 0. */
    mn_snapshot.power_real      = (mn_snapshot.state == MN_STATE_WORK)
        ? (uint8_t)((mn_ram_shadow[MN_RAM_POWER_REAL] >> MN_POWER_REAL_SHIFT) + 1)
        : 0;
    mn_snapshot.stove_type      = mn_detected_stove_type();
    {
        mn_snapshot.alarm_code = mn_ram_shadow[MN_RAM_ALLARM];
        /* Une alarme qui commence ou finit : le poêle a pu ajouter une ligne
         * à son historique, il est relu (20 lectures, une seule fois). */
        {
            static bool hist_code_seen = false;
            static uint8_t hist_code = 0;
            if (mn_alarm_seen) {
                /* Première lecture : une alarme déjà en cours a pu décaler
                 * l'historique pendant le tour du démarrage, lancé avant elle
                 * (0x33 n'est pas en tête de la liste chaude) : un tour de plus.
                 * Ensuite : à chaque changement du code. */
                if (hist_code_seen ? mn_snapshot.alarm_code != hist_code : mn_snapshot.alarm_code != 0)
                    mn_hist_pending = true;
                hist_code = mn_snapshot.alarm_code;
                hist_code_seen = true;
            }
        }
        /* Historique : seulement une fois le registre d'alarme vraiment lu
         * (au boot l'ombre vaut 0 et fermerait à tort une alarme en cours).
         * alarm_history_on_code_change() est appelée à chaque lecture, même
         * avant l'heure valide (SNTP) : la durée d'un code se mesure dès sa
         * première lecture (horloge monotone), et ses heures sont déduites
         * quand l'heure arrive (alarm_log.c). Un code n'entre dans
         * l'historique qu'après 30 s, un code plus bref n'y entre pas. Elle
         * n'écrit en NVS que quand l'historique change (ligne ouverte, ligne
         * fermée). mn_snapshot.alarm_code, lui, reste immédiat (page, MQTT). */
        if (mn_alarm_seen) {
            time_t now_epoch = 0;
            time(&now_epoch);
            const uint32_t valid_epoch = now_epoch > 1700000000 ? (uint32_t)now_epoch : 0;
            alarm_history_on_code_change(mn_snapshot.alarm_code, valid_epoch);
        }
    }
    /* Décomposition bits d'alarme (=ordre firmware original, cf docs/CLOUD) */
    {
        uint8_t a = mn_snapshot.alarm_code;
        mn_snapshot.modulation          = SH(m->mod);
        mn_snapshot.alarm_sonda_fumi    = !!(a & 0x01);
        mn_snapshot.alarm_hot_fumi      = !!(a & 0x02);
        mn_snapshot.alarm_fumi_corto    = !!(a & 0x04);
        mn_snapshot.alarm_aspiratore    = !!(a & 0x08);
        mn_snapshot.alarm_no_accensione = !!(a & 0x10);
        mn_snapshot.alarm_no_fiamma     = !!(a & 0x20);
        mn_snapshot.alarm_depression    = !!(a & 0x40);
        mn_snapshot.alarm_coclea_cmd    = !!(a & 0x80);
    }
    mn_snapshot.t_ambient       = (float)SH(m->tamb) / 2.0f;
    mn_snapshot.t_water         = (float)SH(m->th20) / 2.0f;
    mn_snapshot.t_smoke         = mn_ram_shadow[m->t_fumes != SM_NA ? m->t_fumes : MN_RAM_FUMES_TEMP];
    mn_snapshot.t_chamber       = mn_ram_shadow[MN_RAM_FLAME_POWER];
    /* Consigne = EEPROM 0x7D uniquement (=même raison que power_level, plus de
     * fallback qui pollue avec des valeurs transitoires du buffer d'affichage). */
    mn_snapshot.set_temperature = SH(m->set_amb);
    /* Compteurs maintenance : 16-bit reconstruits depuis LSB+MSB EEPROM, aux
     * adresses du type (banque 1 pour I_CANAL_2 & co). */
    #define U16(lsb,msb) ((uint16_t)SH(lsb) | ((uint16_t)SH(msb) << 8))
    mn_snapshot.hours_total  = U16(m->tot_lsb,    m->tot_msb);
    mn_snapshot.starts_total = U16(m->starts_lsb, m->starts_msb);
    mn_snapshot.hours_p1     = U16(m->h_lsb[0],   m->h_msb[0]);
    mn_snapshot.hours_p2     = U16(m->h_lsb[1],   m->h_msb[1]);
    mn_snapshot.hours_p3     = U16(m->h_lsb[2],   m->h_msb[2]);
    mn_snapshot.hours_p4     = U16(m->h_lsb[3],   m->h_msb[3]);
    mn_snapshot.hours_p5     = U16(m->h_lsb[4],   m->h_msb[4]);
    #undef U16

    /* Calcul kg pellets consommés = Σ heures_pn × conso_n */
    if (mn_cfg_ref) {
        const app_config_t *c = mn_cfg_ref;
        float total = mn_snapshot.hours_p1 * c->pellet_consumption_p1
                    + mn_snapshot.hours_p2 * c->pellet_consumption_p2
                    + mn_snapshot.hours_p3 * c->pellet_consumption_p3
                    + mn_snapshot.hours_p4 * c->pellet_consumption_p4
                    + mn_snapshot.hours_p5 * c->pellet_consumption_p5;
        float since_refill =
              (mn_snapshot.hours_p1 - c->pellet_refill_h_p1) * c->pellet_consumption_p1
            + (mn_snapshot.hours_p2 - c->pellet_refill_h_p2) * c->pellet_consumption_p2
            + (mn_snapshot.hours_p3 - c->pellet_refill_h_p3) * c->pellet_consumption_p3
            + (mn_snapshot.hours_p4 - c->pellet_refill_h_p4) * c->pellet_consumption_p4
            + (mn_snapshot.hours_p5 - c->pellet_refill_h_p5) * c->pellet_consumption_p5;
        if (since_refill < 0) since_refill = 0;
        mn_snapshot.pellets_total_kg        = total;
        mn_snapshot.pellets_since_refill_kg = since_refill;
        mn_snapshot.pellets_remaining_kg    = c->pellet_tank_capacity_kg - since_refill;
        if (mn_snapshot.pellets_remaining_kg < 0) mn_snapshot.pellets_remaining_kg = 0;
        float price_per_kg = (c->pellet_sack_size_kg > 0.01f)
            ? (c->pellet_price_per_sack_eur / c->pellet_sack_size_kg) : 0.0f;
        mn_snapshot.pellets_cost_lifetime_eur = total * price_per_kg;
        /* Prédiction date recharge trémie via ring buffer 7j interne. Le
         * relevé du jour est gardé 24 h : il ne part qu'une fois tous les
         * compteurs d'heures par puissance LUS sur le poêle. Sinon, avec
         * l'heure SNTP valide avant le premier tour de lecture, la mémoire
         * encore à zéro deviendrait la base du jour (revue Codex, PR #13). */
        bool counters_read = true;
        for (int i = 0; i < 5; i++) {
            if ((m->h_lsb[i] != SM_NA && !mn_ram_known((mn_ram_addr_t)m->h_lsb[i]))
             || (m->h_msb[i] != SM_NA && !mn_ram_known((mn_ram_addr_t)m->h_msb[i])))
                counters_read = false;
        }
        if (counters_read) pellet_forecast_tick(since_refill);
        mn_snapshot.pellets_days_left =
            pellet_forecast_days_left(mn_snapshot.pellets_remaining_kg);
        mn_snapshot.pellets_empty_ts =
            pellet_forecast_empty_ts(mn_snapshot.pellets_remaining_kg);
        mn_snapshot.pellets_kg_per_day = pellet_forecast_kg_per_day();

        /* Watcher passif désactivé après brick 2026-07-09 (=suspect saturation UART) */

        /* Maintenance : compteurs "avant service/nettoyage" */
        int32_t h_since = (int32_t)mn_snapshot.hours_total - (int32_t)c->maint_service_h_at_reset;
        if (h_since < 0) h_since = 0;
        mn_snapshot.hours_since_service = (uint16_t)h_since;
        mn_snapshot.hours_before_service = (int16_t)((int32_t)c->maint_service_h_threshold - h_since);

        int32_t s_since = (int32_t)mn_snapshot.starts_total - (int32_t)c->maint_cleaning_starts_at_reset;
        if (s_since < 0) s_since = 0;
        mn_snapshot.starts_since_cleaning = (uint16_t)s_since;
        mn_snapshot.starts_before_cleaning = (int16_t)((int32_t)c->maint_cleaning_starts_threshold - s_since);
    }

    mn_snapshot.last_updated_ms = (uint32_t)(esp_timer_get_time() / 1000);
    xSemaphoreGive(mn_mutex);
    #undef SH
}

/* Master role : poll the stove periodically.
 *
 * Protocol (=philibertc/micronova_controller + ridiculouslab):
 *   Read  : Master sends [0x00, addr]           Slave replies [checksum, value]
 *                                              checksum = (addr + value) & 0xFF
 *   Write : Master sends [0x80|addr, value]     Slave replies [checksum, value]
 *                                              (Reply confirms the write.)
 *
 * We keep a small ring of pending write commands populated by mn_set_ram()
 * from the MQTT layer, and interleave them with cyclic polls of the
 * registers HA cares about.
 */
/* Poll list is mutable at runtime via /debug/poll-list.
 * Contains up to 32 register addresses (=uint16 to allow bank 1). */
#define POLL_LIST_MAX 256
/* Poll list = adresses validées empiriquement 2026-07-07 sur Teodora Evo I_VENT.
 * Mix Micronova standard (Ambient/State) + adresses Extraflame-specific
 * découvertes en live pour la puissance et les fumées.
 */
static uint16_t poll_list[POLL_LIST_MAX];
static int poll_list_count = 0;

/* Liste prioritaire : ce que la page d'accueil et Home Assistant affichent en
 * premier. Relevé le 2026-11-27 : avec 133 registres dans la liste froide, la
 * consigne et l'alarme n'étaient relues que toutes les 40 à 77 s, et l'accueil
 * restait plus d'une minute sur une valeur périmée. */
/* Construite depuis la carte du type en service (build_poll_lists). */
#define HOT_MAX 8
static uint16_t hot_addrs[HOT_MAX];
static int hot_n = 0;
/* Type pour lequel les listes sont construites : mn_slave_task les reconstruit
 * quand le type choisi change. */
static stove_type_t poll_lists_type = STOVE_TYPE_UNKNOWN;

/* Historique d'alarmes du poêle (5 codes + minute, heure, jour) : 20 adresses
 * qui ne changent qu'avec une alarme. Pas dans la liste froide : elles sont
 * lues une fois au démarrage, puis à chaque changement du code d'alarme, à la
 * place de tours de la liste froide (une transaction par tick, comme toujours). */
#define HIST_N 20
static uint16_t hist_addrs[HIST_N];
static int hist_n = 0;
/* mn_hist_pending = un tour est demandé ; hist_active = un tour est en cours.
 * La demande est effacée quand le tour commence : une alarme qui change
 * pendant un tour en redemande un autre, lancé dès la fin de celui-ci. */
static volatile bool mn_hist_pending = true;
static bool hist_active = false;
static int hist_idx = 0;
static int hist_ok = 0;   /* lectures réussies pendant le tour en cours */
/* Un tour où une lecture n'a pas abouti (poêle qui ne répond pas encore juste
 * après le démarrage, somme fausse) : nouveau tour 30 s plus tard, sinon
 * l'historique resterait absent jusqu'à la prochaine alarme. Compté sur les
 * lectures de CE tour : un registre connu d'un tour précédent ne compte pas.
 * 0 = rien prévu. */
#define HIST_RETRY_MS 30000
static TickType_t hist_retry_at = 0;
/* Les 20 octets du dernier tour complet, pris à la fin du tour (seule la
 * tâche du bus écrit ces registres) : le tour suivant leur est comparé. Une
 * alarme qui décale l'historique pendant un tour donne un mélange d'octets
 * d'avant et d'après, quel que soit le moment où le poêle écrit son EEPROM ou
 * où le code d'alarme est relu ; deux tours de suite identiques ne peuvent pas
 * en être un. Un tour qui diffère du précédent en redemande un aussitôt, au
 * plus HIST_MISMATCH_MAX fois de suite, puis après HIST_RETRY_MS. */
static uint8_t hist_last[HIST_N];
static bool hist_last_ok = false;
static int hist_mismatch = 0;
#define HIST_MISMATCH_MAX 4
/* Ce que rend /status.json : une copie de hist_last, prise seulement quand un
 * tour complet est identique au précédent et qu'aucune nouvelle demande n'est
 * arrivée entre-temps. Pendant la relecture, la page garde l'historique
 * précédent. Protégée par mn_mutex.
 * Même ordre que hist_addrs : 5 codes, 5 minutes, 5 heures, 5 jours. */
static uint8_t hist_pub[HIST_N];
static bool hist_pub_ok = false;
/* Un tour stable dont la copie n'a pas encore pu être prise (mn_mutex occupé
 * plus de 50 ms) : retentée aux ticks suivants, sans relire le poêle. */
static bool hist_pub_due = false;

/* Programmes horaires des canaux de ventilation (chrono_duct de la carte) :
 * 2 canaux × (4 programmes × 9 octets + 4 activations) = 80 adresses qui ne
 * changent que depuis la télécommande. Pas dans la liste froide (elle
 * doublerait) : un tour les lit à la place de tours de la liste froide, comme
 * l'historique, au démarrage puis quand la page les demande et que le dernier
 * tour a plus de DUCT_STALE_MS. « Recharger depuis poêle » relit tout de suite
 * le seul canal affiché (40 adresses, une vingtaine de secondes). Lecture
 * seule : rien n'est écrit. L'octet 10 de chaque programme (sens inconnu)
 * n'est pas lu. */
#define DUCT_PROGS 4
#define DUCT_PROG_BYTES 9
#define DUCT_N (2 * DUCT_PROGS * (DUCT_PROG_BYTES + 1))
#define DUCT_STALE_MS 600000
#define DUCT_RETRY_MS 5000
static uint16_t duct_addrs[DUCT_N];
static int duct_n = 0;
/* Canal c (0 ou 1) : duct_addrs[duct_seg[c]] à duct_addrs[duct_seg[c + 1] - 1]. */
static int duct_seg[3];
/* Demandes, bit c = canal c + 1, mises par la tâche HTTP et prises par celle
 * du bus sous duct_lock (une demande ne se perd pas) :
 *   mn_duct_req : relire le canal en entier (démarrage, relecture de routine,
 *                 « Recharger ») ;
 *   mn_duct_ask : la page a demandé le canal ; relu s'il a plus de
 *                 DUCT_STALE_MS. */
static volatile uint8_t mn_duct_req = 0;
static volatile uint8_t mn_duct_ask = 0;
static portMUX_TYPE duct_lock = portMUX_INITIALIZER_UNLOCKED;
/* Relecture en cours, par canal : duct_got[i] = l'adresse i a répondu PENDANT
 * cette relecture (remis à 0 quand elle commence). Pas mn_ram_known_flag : une
 * adresse lue à une relecture précédente y reste connue même si elle ne répond
 * pas cette fois, et l'ancienne valeur passerait pour relue (revue PR #62). Le
 * bus perd environ une lecture sur 40 (pas de réponse, somme fausse, relevé du
 * 2026-12-29 sur Terry Plus) : les adresses manquantes sont relues seules,
 * DUCT_RETRY_MS plus tard (duct_fill), jusqu'à ce que toutes aient répondu. */
static uint8_t duct_got[DUCT_N];
static uint8_t duct_fill = 0;          /* canaux à qui il manque des adresses */
static TickType_t duct_retry_at = 0;
static bool duct_active = false;       /* un tour est en cours */
static uint8_t duct_mask = 0;          /* les canaux du tour en cours */
static bool duct_tour_fill = false;    /* le tour en cours est un complément */
static int duct_idx = 0, duct_hi = 0;
/* Par canal : une relecture complète a abouti (la page peut afficher), et
 * quand. Chaque canal a les siens : relire l'un ne rajeunit pas l'autre. */
static volatile bool duct_loaded[2];
static volatile TickType_t duct_read_at[2];

/* Un registre est lu en continu s'il est dans la liste chaude ou dans la froide. */
static bool mn_is_polled(uint16_t addr)
{
    for (int i = 0; i < hot_n; i++) if (hot_addrs[i] == addr) return true;
    for (int i = 0; i < poll_list_count; i++) if (poll_list[i] == addr) return true;
    return false;
}

static void hot_add(uint16_t addr)
{
    if (addr == SM_NA || hot_n >= HOT_MAX) return;
    for (int i = 0; i < hot_n; i++) if (hot_addrs[i] == addr) return;
    hot_addrs[hot_n++] = addr;
}

/* Ajoute une adresse à la liste froide, sauf si elle y est déjà ou si la liste
 * prioritaire la lit : une adresse lue deux fois allonge le tour pour rien.
 * SM_NA (registre absent pour ce type) est ignoré. */
static void poll_list_add(uint16_t addr)
{
    if (addr == SM_NA || poll_list_count >= POLL_LIST_MAX) return;
    for (int i = 0; i < hot_n; i++) if (hot_addrs[i] == addr) return;
    for (int i = 0; i < poll_list_count; i++) if (poll_list[i] == addr) return;
    poll_list[poll_list_count++] = addr;
}

/* Listes chaude et froide du type t. Uniquement en RAM : AUCUNE écriture NVS
 * ici (le brick du 2026-07-09 venait d'un save NVS à chaque cycle de lecture).
 * Appelé sous mn_mutex. Le budget du bus ne change pas : une transaction par
 * tick, et la liste froide garde la taille d'avant (zone 0x40-0x7F + compteurs
 * + chrono, ~85 registres). */
static void build_poll_lists(stove_type_t t)
{
    const stove_map_t *m = stove_map_get(t);

    hot_n = 0;
    hot_add(MN_RAM_STOVE_STATE);
    hot_add(m->tamb != SM_NA ? m->tamb : m->th20);
    hot_add(m->set_power);
    hot_add(MN_RAM_POWER_REAL);
    hot_add(m->t_fumes != SM_NA ? m->t_fumes : MN_RAM_FUMES_TEMP);
    hot_add(m->set_amb);
    hot_add(MN_RAM_ALLARM);
    /* Position du brasero : un cycle de nettoyage dure une dizaine de
     * secondes, la liste froide (~50 s) le manquerait. SM_NA ailleurs. */
    hot_add(m->brazier_pos);

    poll_list_count = 0;
    /* RAM communes, puis celles du type. */
    poll_list_add(m->th20);
    poll_list_add(m->mod);
    poll_list_add(m->causa_st7);
    poll_list_add(m->serbatoio_vuoto);
    poll_list_add(m->t_camera);
    poll_list_add(m->t_chamber_k);
    poll_list_add(m->t_board);
    poll_list_add(m->t_duct[0]);
    poll_list_add(m->t_duct[1]);
    poll_list_add(m->fumes_fan);
    poll_list_add(m->t_puffer_sup);
    poll_list_add(m->t_puffer_inf);
    poll_list_add(m->t_boiler);
    poll_list_add(m->t_h2o_rit);
    if (m->pr_table) {
        /* Registres empiriques de la Teodora Evo (I_VENT), comme avant. */
        poll_list_add(MN_RAM_POWER_SET);
        poll_list_add(MN_RAM_TEMP_SET);
        poll_list_add(MN_RAM_FLAME_POWER);
    }
    /* Réglages EEPROM du type. */
    poll_list_add(m->set_temp);
    poll_list_add(m->tang_enable);
    poll_list_add(m->tang_vel);
    poll_list_add(m->can1_vel);
    poll_list_add(m->can2_vel);
    poll_list_add(m->can1_temp);
    poll_list_add(m->can2_temp);
    poll_list_add(m->checkpellet);
    /* Compteurs. */
    poll_list_add(m->tot_lsb);    poll_list_add(m->tot_msb);
    poll_list_add(m->starts_lsb); poll_list_add(m->starts_msb);
    for (int i = 0; i < 5; i++) { poll_list_add(m->h_lsb[i]); poll_list_add(m->h_msb[i]); }
    /* Horloge du poêle (6 octets BCD, là où elle est vérifiée) : 6 adresses
     * de plus dans la liste froide, le rythme du bus ne change pas. */
    if (m->clock != SM_NA) for (int i = 0; i < 6; i++) poll_list_add(m->clock + i);
    /* Chrono : interrupteurs, puissances, puis les 4 programmes (communs à tous
     * les types : start, stop, 7 jours, consigne, de 0x4D à 0x74). */
    poll_list_add(m->chrono_enable);
    for (int i = 0; i < 4; i++) poll_list_add(m->chrono_en[i]);
    for (int i = 0; i < 4; i++) poll_list_add(m->chrono_power[i]);
    static const uint16_t chrono_prog_base[4] = {
        MN_EEP_CHRONO1_START, MN_EEP_CHRONO2_START,
        MN_EEP_CHRONO3_START, MN_EEP_CHRONO4_START
    };
    for (int p = 0; p < 4; p++) {
        for (int off = 0; off < 10; off++) poll_list_add(chrono_prog_base[p] + off);
    }
    /* Zone EEPROM 0x40-0x7F, lue telle quelle (/api/params/tech, snapshot
     * EEPROM) : recouvre le chrono et les consignes, les doublons sont écartés.
     * Le watcher passif (=save NVS à chaque cycle) reste désactivé : c'était le
     * vrai coupable du brick 2026-07-09 (=NVS write flood + saturation). */
    for (int i = 0; i < 0x40; i++) poll_list_add(0x140 + i);

    hist_n = 0;
    if (m->al_hist != SM_NA) {
        for (int i = 0; i < 5; i++)  hist_addrs[hist_n++] = (uint16_t)(MN_EEP_ALARM_LOG_CODES + i);
        for (int i = 0; i < 15; i++) hist_addrs[hist_n++] = (uint16_t)(m->al_hist + i);
    }
    hist_idx = 0;
    hist_ok = 0;
    hist_active = false;
    hist_pub_ok = false;      /* l'historique publié était celui de l'autre type */
    hist_pub_due = false;
    hist_last_ok = false;     /* le tour d'avant était celui de l'autre type */
    hist_mismatch = 0;
    hist_retry_at = 0;
    mn_hist_pending = true;   /* nouveau type : relire son historique */

    duct_n = 0;
    for (int c = 0; c < 2; c++) {
        duct_seg[c] = duct_n;
        if (m->chrono_duct[c] == SM_NA) continue;
        for (int p = 0; p < DUCT_PROGS; p++)
            for (int off = 0; off < DUCT_PROG_BYTES; off++)
                duct_addrs[duct_n++] = (uint16_t)(m->chrono_duct[c] + 10 * p + off);
        if (m->chrono_duct_en[c] != SM_NA)
            for (int p = 0; p < DUCT_PROGS; p++)
                duct_addrs[duct_n++] = (uint16_t)(m->chrono_duct_en[c] + p);
    }
    duct_seg[2] = duct_n;
    duct_active = false;
    duct_fill = 0;
    duct_retry_at = 0;
    for (int c = 0; c < 2; c++) {
        duct_loaded[c] = false;   /* les programmes lus étaient ceux de l'autre type */
        duct_read_at[c] = 0;
    }
    taskENTER_CRITICAL(&duct_lock);
    mn_duct_ask = 0;
    mn_duct_req = (uint8_t)((duct_seg[1] > duct_seg[0] ? 1 : 0) | (duct_seg[2] > duct_seg[1] ? 2 : 0));
    taskEXIT_CRITICAL(&duct_lock);

    poll_lists_type = t;
    ESP_LOGI(TAG, "poll lists for %s: %d hot, %d cold", m->name, hot_n, poll_list_count);
}
static int poll_interval_ms = 150;   /* delay between two polls */

/* Pending write queue - mn_set_ram() enqueues, master task drains. */
typedef struct { uint16_t addr; uint8_t value; } mn_write_cmd_t;
/* 64 : un enregistrement du chrono depuis la page peut demander jusqu'à
 * 48 écritures (4 programmes × activation, début, fin, consigne, puissance,
 * 7 jours). Avec 8 places, la suite était jetée et le chrono n'arrivait
 * qu'en partie au poêle. Les écritures ne partent que sur action de
 * l'utilisateur. */
#define WRITE_Q_SIZE 64
static mn_write_cmd_t write_q[WRITE_Q_SIZE];
static int write_q_head = 0;
static int write_q_tail = 0;

/* La file est remplie par les tâches HTTP, MQTT et cloud, et vidée par la tâche
 * du bus : section critique, sinon deux écritures simultanées prennent la même
 * case et l'une se perd sans bruit. */
static portMUX_TYPE write_q_lock = portMUX_INITIALIZER_UNLOCKED;

/* Rend false si la file est pleine : l'écriture n'est PAS partie. */
static bool mn_enqueue_write(uint16_t addr, uint8_t value)
{
    bool queued = false;
    taskENTER_CRITICAL(&write_q_lock);
    int next = (write_q_head + 1) % WRITE_Q_SIZE;
    if (next != write_q_tail) {
        write_q[write_q_head].addr  = addr;
        write_q[write_q_head].value = value;
        write_q_head = next;
        if (addr < MN_RAM_MAX) mn_write_pending[addr]++;   /* < WRITE_Q_SIZE */
        queued = true;
    }
    taskEXIT_CRITICAL(&write_q_lock);
    return queued;
}

static bool mn_dequeue_write(mn_write_cmd_t *out)
{
    bool got = false;
    taskENTER_CRITICAL(&write_q_lock);
    if (write_q_head != write_q_tail) {
        *out = write_q[write_q_tail];
        write_q_tail = (write_q_tail + 1) % WRITE_Q_SIZE;
        /* Seule la tâche du bus vide la file et c'est elle qui envoie cette
         * écriture tout de suite : aucune lecture ne peut plus la croiser. */
        if (out->addr < MN_RAM_MAX && mn_write_pending[out->addr]) mn_write_pending[out->addr]--;
        got = true;
    }
    taskEXIT_CRITICAL(&write_q_lock);
    return got;
}

/* Send one Micronova RWMS transaction and update the RAM shadow.
 *
 * PROTOCOLE reversé du firmware navel (rwms_master_read @ 0x400e4df4) :
 *
 *   Requête : [loc, addr]   (2 octets)
 *     loc = (source << 5) | (bank & 0x1F)
 *       source: 0 = RAM, 1 = EEPROM
 *       bank  : 0 = page normale, 1 = page étendue (bits 0..4)
 *     addr = octet bas de l'adresse
 *
 *   Réponse : [checksum, value]   (2 octets)
 *     checksum = (loc + addr + value) & 0xFF   (=ADDITIF, PAS complément)
 *
 *   Écho : le poêle peut d'abord ré-émettre [loc, addr] avant la vraie
 *          réponse. On skip l'écho.
 *
 * Pour un write, la structure est symétrique (=bit 7 du loc levé, valeur
 * ajoutée à la requête). Nous implémentons le read maintenant, le write
 * suit le même pattern.
 */
/* Réponses de lecture rejetées pour checksum faux (voir mn_do_transaction). */
static uint32_t mn_bad_cksum_count = 0;

/* Émet une trame et lit la réponse [checksum, valeur] dans rx, écho éventuel
 * sauté. Aucun effet de bord : ni mémoire des registres, ni compteurs, ni état
 * en ligne. Rend false si rien n'est revenu. tx[0] = loc, tx[1] = adresse. */
static bool mn_bus_exchange(const uint8_t *tx, size_t tx_len, uint16_t reg_addr, uint8_t rx[2])
{
    const uint8_t loc  = tx[0];
    const uint8_t addr = tx[1];
    uart_flush(STOVE_UART_NUM);
    if (!mn_uart_send(tx, tx_len, pdMS_TO_TICKS(50))) return false;

    /* Lecture d'abord des 2 octets. Si les 2 premiers ressemblent à un écho
     * [loc, addr], on lit 2 octets de plus pour obtenir la vraie réponse. */
    int got = uart_read_bytes(STOVE_UART_NUM, rx, 2, pdMS_TO_TICKS(MN_TIMEOUT_MS));
    if (got != 2) {
        ESP_LOGW(TAG, "no reply reg=0x%03X (got %d/2)", reg_addr, got);
        return false;
    }

    if (rx[0] == loc && rx[1] == addr) {
        /* Ressemble à un écho. Mais sans écho (montage qui bloque la réception
         * pendant l'émission, uart.rx_enable_pin), une vraie réponse [cks, val]
         * peut avoir cette forme : cks == loc et val == addr, soit addr 0x00 ou
         * 0x80 avec val == addr. Si rien ne suit et que les 2 octets forment une
         * réponse valide, ce sont eux la réponse. Seulement avec la broche de
         * blocage : une carte qui reçoit l'écho prendrait sinon l'écho d'une
         * lecture restée sans réponse pour la réponse. */
        uint8_t first[2] = { rx[0], rx[1] };
        ESP_LOGI(TAG, "RX echo detected [0x%02X 0x%02X], reading real reply",
                 rx[0], rx[1]);
        int got2 = uart_read_bytes(STOVE_UART_NUM, rx, 2, pdMS_TO_TICKS(MN_TIMEOUT_MS));
        if (got2 != 2) {
            if ((int)STOVE_RX_ENABLE_PIN >= 0 && got2 <= 0
                && first[0] == bus_reply_checksum(loc, addr, first[1])) {
                ESP_LOGI(TAG, "nothing after 'echo' reg=0x%03X: it was the reply", reg_addr);
                rx[0] = first[0];
                rx[1] = first[1];
            } else {
                ESP_LOGW(TAG, "no reply after echo reg=0x%03X (got %d/2)", reg_addr, got2);
                return false;
            }
        }
    }
    return true;
}

static bool mn_do_transaction(uint8_t cmd, uint16_t reg_addr, uint8_t value_to_write)
{
    bool is_write = (cmd & 0x80) != 0;
    /* Toute écriture vers le poêle passe ici : en lecture seule, elle ne part
     * pas (discussion #64). Les routes la refusent déjà plus tôt, avec un
     * message ; ceci est le dernier rempart. */
    if (is_write && mn_read_only()) {
        ESP_LOGW(TAG, "read only: write reg=0x%03X not sent", reg_addr);
        return false;
    }
    uint8_t bank  = (reg_addr >> 8) & 0x1F;
    uint8_t addr  = reg_addr & 0xFF;
    /* Micronova opcodes (loc = (source << 5) | banque, bus_scan.h) :
     *   0x0xx RAM               : read=0x00, write=0x80
     *   0x1xx EEPROM banque 0   : read=0x20, write=0xA0
     *   0x2xx EEPROM banque 1   : read=0x21, write=0xA1 (compteurs 0x1EA... de
     *         plusieurs types, docs/REGISTRES.md ; lu sur Terry Plus 2026-12-12) */
    uint8_t loc = MN_LOC_RAM_READ;
    if (bank == 1) loc = MN_LOC_EEPROM_READ;
    else if (bank == 2) loc = MN_LOC_EEPROM_BANK1_READ;
    else if (bank >= 3) loc = (uint8_t)(bank << 4);  /* non utilisé */
    if (is_write) loc |= MN_LOC_WRITE_BIT;

    /* WRITE = 4 octets [loc addr value checksum_additif]
     * READ  = 2 octets [loc addr] */
    uint8_t tx[4];
    int tx_len;
    if (is_write) {
        tx[0] = loc;
        tx[1] = addr;
        tx[2] = value_to_write;
        tx[3] = bus_reply_checksum(loc, addr, value_to_write);
        tx_len = 4;
    } else {
        tx[0] = loc;
        tx[1] = addr;
        tx_len = 2;
    }

    if (xSemaphoreTake(mn_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        mn_snapshot.tx_frames_count++;
        xSemaphoreGive(mn_mutex);
    }
    mn_debug_push(is_write ? MN_DIR_RX_WRITE : MN_DIR_RX_READ,
                  addr, is_write ? value_to_write : 0);
    if (is_write) {
        ESP_LOGI(TAG, "TX write [0x%02X 0x%02X 0x%02X 0x%02X] -> reg=0x%03X val=0x%02X cks=0x%02X",
                 tx[0], tx[1], tx[2], tx[3], reg_addr, value_to_write, tx[3]);
    } else {
        ESP_LOGI(TAG, "TX read  [0x%02X 0x%02X] -> reg=0x%03X (bank=%u)",
                 tx[0], tx[1], reg_addr, bank);
    }

    uint8_t rx[2] = {0};
    if (!mn_bus_exchange(tx, (size_t)tx_len, reg_addr, rx)) return false;

    uint8_t cksum = rx[0];
    uint8_t value = rx[1];
    uint8_t expected_cksum = bus_reply_checksum(loc, addr, value);
    ESP_LOGI(TAG, "RX reply [cks=0x%02X val=0x%02X] reg=0x%03X (expected cks=0x%02X)",
             cksum, value, reg_addr, expected_cksum);

    if (cksum != expected_cksum) {
        ESP_LOGW(TAG, "bad additive cksum reg=0x%03X: got 0x%02X expected 0x%02X (val=0x%02X)",
                 reg_addr, cksum, expected_cksum, value);
        /* Lecture : réponse corrompue (parasite sur le bus), on ne la garde
         * PAS. Avant, la valeur entrait dans l'ombre : une consigne 22 lue
         * 221 (0xDD) le temps d'un cycle, et pire, un faux code d'alarme
         * (0x33) qui ouvrait une entrée d'historique écrite en NVS. L'ombre
         * garde la dernière valeur valide ; le registre est relu au tour
         * suivant de la liste (aucune relance, pas de trafic en plus).
         * Écriture : inchangé (l'ombre prend la valeur voulue plus bas). */
        if (!is_write) {
            /* Les écritures n'y comptent pas : leur « réponse » est la fin de
             * l'écho, dont la somme ne correspond presque jamais. */
            mn_bad_cksum_count++;
            mn_debug_push(MN_DIR_TX_REPLY, addr, value);
            return false;
        }
    }

    /* Après un WRITE, ce qu'on lit c'est le tail de l'écho ([cks][val] du frame TX)
     * PAS une vraie reply avec la valeur stove. Écrire dans le shadow avec ces
     * bytes met la CHECKSUM (=0x24=36 pour A0/7F/05) au lieu de la valeur écrite.
     * Solution : après write, mettre le shadow à la valeur qu'on VOULAIT écrire. */
    /* Le registre d'état décide des commandes (stove_command.c) : une lecture à
     * la somme fausse n'y entre pas, ni dans la mémoire ni comme état connu.
     * Une seule réponse bruitée donnant 0 au lieu de 8 aurait levé la garde
     * d'alarme (relecture du 2026-12-13). Les autres registres gardent la valeur. */
    /* Lecture partie avant qu'une écriture de la même adresse entre en file :
     * sa valeur est périmée, la mémoire garde la valeur voulue, non confirmée
     * (ni comme registre lu, ni comme état lu pour 0x21). */
    bool superseded = false;
    if (!is_write && reg_addr < MN_RAM_MAX) {
        taskENTER_CRITICAL(&write_q_lock);
        superseded = mn_write_pending[reg_addr] != 0;
        taskEXIT_CRITICAL(&write_q_lock);
    }
    bool state_reg = !is_write && !superseded && reg_addr == MN_RAM_STOVE_STATE;
    const bool cksum_ok = cksum == expected_cksum;
    /* La valeur lue est-elle vraiment en mémoire ? mn_set_ram peut échouer
     * (mn_mutex pris plus de 200 ms) : la mémoire garde alors l'ancienne
     * valeur, qui ne doit pas passer pour lue (revue PR #33). */
    bool stored = true;
    if (superseded) {
        ESP_LOGI(TAG, "read reg=0x%03X superseded by a queued write, ignored", reg_addr);
    } else if (reg_addr < MN_RAM_MAX && !(state_reg && !cksum_ok)) {
        stored = mn_set_ram((mn_ram_addr_t)reg_addr, is_write ? value_to_write : value) == ESP_OK;
        if (!stored) ESP_LOGW(TAG, "reg=0x%03X not stored (mutex timeout), not marked read", reg_addr);
    }
    if (!stored) state_reg = false;
    if (!is_write && reg_addr == MN_RAM_ALLARM) mn_alarm_seen = true;
    /* La confirmation se décide sous le verrou de la file, APRÈS la mise en
     * mémoire : une écriture mise en file entre le premier contrôle et ici
     * laisserait sinon l'ancienne valeur marquée lue, et un enregistrement
     * qui la remet serait sauté (relecture PR #27). Seule cette tâche vide la
     * file : une écriture entrée pendant la lecture y est encore. La mémoire
     * peut alors tenir l'ancienne valeur, non confirmée ; l'écriture en file
     * la remplace en partant, et sa relecture la confirme. */
    if (reg_addr < MN_RAM_MAX) {
        taskENTER_CRITICAL(&write_q_lock);
        if (!is_write && mn_write_pending[reg_addr] != 0) { superseded = true; state_reg = false; }
        if (state_reg && cksum_ok) mn_state_read = true;
        mn_ram_known_flag[reg_addr] = (!is_write && cksum_ok && !superseded && stored) ? 1 : 0; if (mn_ram_known_flag[reg_addr]) mn_ram_mark_valued(reg_addr);
        taskEXIT_CRITICAL(&write_q_lock);
    }
    mn_debug_push(MN_DIR_TX_REPLY, addr, is_write ? value_to_write : value);

    if (xSemaphoreTake(mn_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        mn_snapshot.rx_frames_count++;
        /* Le poêle répond de nouveau après une coupure (le watchdog l'avait
         * mis hors ligne) : une alarme a pu entrer dans son historique et en
         * sortir pendant ce temps, sans que le code relu ait changé. Son
         * historique est relu (revue PR #33). */
        if (!mn_snapshot.online) mn_hist_pending = true;
        mn_snapshot.online = true;
        xSemaphoreGive(mn_mutex);
    }
    xEventGroupSetBits(app_event_group, STOVE_ONLINE_BIT);
    return true;
}

/* ============ Balayage en lecture seule (bus_scan.h) ============
 * Le balayage est exécuté PAR la tâche maître, une adresse entre deux
 * interrogations normales : le bus n'a toujours qu'un seul maître, une trame à
 * la fois, et la liste normale continue de tourner (deux fois moins vite). */
static bus_scan_t mn_scan;
static volatile bool mn_scan_active = false;
static SemaphoreHandle_t mn_scan_done = NULL;

/* La SEULE primitive du balayage : une trame de lecture de deux octets
 * [code de lecture, adresse]. Ni mémoire des registres, ni compteurs, ni état
 * en ligne : le balayage ne change rien de ce que voient l'interface et les
 * commandes. firmware/test/run.sh vérifie ce corps ligne à ligne. */
static bus_scan_cell_t mn_scan_read(bus_scan_space_t space, uint8_t addr)
{
    const uint8_t loc = bus_scan_read_loc(space);
    const uint8_t tx[2] = { loc, addr };
    uint8_t rx[2] = {0};
    const bool got = mn_bus_exchange(tx, sizeof tx, addr, rx);
    return bus_scan_decode(loc, addr, rx, got);
}

/* Balayage d'un espace par la tâche maître, attendu jusqu'au bout. NULL si un
 * balayage tourne déjà. Le résultat reste dans mn_scan jusqu'au suivant :
 * l'appelant tient bus_scan_claim. */
const bus_scan_t *mn_bus_scan_run(bus_scan_space_t space)
{
    if (mn_scan_done == NULL || mn_scan_active) return NULL;
    bus_scan_reset(&mn_scan, space);
    const time_t now = time(NULL);
    mn_scan.started_unix = now > 1700000000 ? (int64_t)now : 0;   /* heure réglée ou rien */
    const int64_t t0 = esp_timer_get_time();
    mn_scan.started_uptime_ms = t0 / 1000;
    xSemaphoreTake(mn_scan_done, 0);   /* aucun reste d'un balayage précédent */
    mn_scan_active = true;
    /* Chaque pas est borné par les délais de l'UART, et le balayage s'arrête
     * après BUS_SCAN_ABORT_STREAK silences : l'attente finit toujours. */
    xSemaphoreTake(mn_scan_done, portMAX_DELAY);
    mn_scan.duration_ms = (esp_timer_get_time() - t0) / 1000;
    ESP_LOGI(TAG, "scan %s: %u addresses in %lld ms%s", bus_scan_space_name(space),
             (unsigned)mn_scan.next, (long long)mn_scan.duration_ms,
             mn_scan.aborted ? " (aborted: stove silent)" : "");
    return &mn_scan;
}

/* Adresses déjà lues par le balayage en cours (avancement de la collecte). */
int mn_bus_scan_progress(void)
{
    return mn_scan_active ? (int)mn_scan.next : 0;
}

char *mn_bus_scan(bus_scan_space_t space)
{
    const bus_scan_t *s = mn_bus_scan_run(space);
    return s ? bus_scan_json(s) : NULL;
}

static void mn_slave_task(void *arg)
{
    ESP_LOGI(TAG, "Master polling loop started on UART%d", STOVE_UART_NUM);
    size_t poll_idx = 0;

    for (;;) {
        /* If a sniffer session is active, yield the UART entirely. */
        if (mn_sniffer_pause) {
            vTaskDelay(pdMS_TO_TICKS(200));
            continue;
        }

        /* Drain any queued writes first (=user commands) */
        mn_write_cmd_t w;
        while (mn_dequeue_write(&w)) {
            mn_do_transaction(0x80 | w.addr, w.addr, w.value);
            vTaskDelay(pdMS_TO_TICKS(50));
            /* Relecture de l'EEPROM écrite : la seule confirmation que le poêle
             * a pris la valeur (la « réponse » d'une écriture est l'écho de nos
             * octets). Sans elle, la valeur restait non confirmée jusqu'au
             * passage de la liste froide (~30 s) et un nouvel enregistrement
             * dans l'intervalle la renvoyait. Une lecture par écriture, et les
             * écritures ne partent que sur action de l'utilisateur. Pas pour la
             * RAM : 0x21 et 0xE8 sont des commandes (stove_command.c). */
            if (w.addr >= 0x100) {
                mn_do_transaction(0x00, w.addr, 0);
                vTaskDelay(pdMS_TO_TICKS(50));
            }
        }

        /* Modèle changé dans la config : listes reconstruites pour son type,
         * en RAM seulement, entre deux transactions (=même tâche, pas de
         * course avec le tick ci-dessous). */
        stove_type_t want = mn_detected_stove_type();
        if (want != poll_lists_type &&
            xSemaphoreTake(mn_mutex, pdMS_TO_TICKS(100)) == pdTRUE) {
            build_poll_lists(want);
            xSemaphoreGive(mn_mutex);
            poll_idx = 0;
        }

        /* Balayage demandé : une adresse, puis le tour normal. */
        if (mn_scan_active) {
            if (bus_scan_step(&mn_scan, mn_scan_read)) {
                mn_scan_active = false;
                xSemaphoreGive(mn_scan_done);
            }
            vTaskDelay(pdMS_TO_TICKS(poll_interval_ms));
        }

        /* Alternance hot/cold : chaque tick fait UNE transaction seulement.
         * Les registres de hot_addrs (carte du type) sont relus à chaque
         * tour de la liste prioritaire ; la liste froide porte le reste. */
        static int hot_idx = 0;
        static bool hot_turn = true;
        if (!mn_hist_pending && !hist_active && hist_retry_at != 0
            && (int32_t)(xTaskGetTickCount() - hist_retry_at) >= 0) {
            hist_retry_at = 0;
            mn_hist_pending = true;
        }
        /* Copie d'un tour stable pour /status.json, retentée tant que mn_mutex
         * ne se prend pas ; abandonnée si un nouveau tour est demandé (il
         * publiera lui-même). */
        if (hist_pub_due && !hist_active && !mn_hist_pending) {
            if (xSemaphoreTake(mn_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
                memcpy(hist_pub, hist_last, HIST_N);
                hist_pub_ok = true;
                hist_pub_due = false;
                xSemaphoreGive(mn_mutex);
            }
        } else if (mn_hist_pending) {
            hist_pub_due = false;
        }
        /* Chrono des canaux : un canal demandé par la page dont la dernière
         * relecture a plus de DUCT_STALE_MS est relu, sauf complément en attente. Un complément est dû
         * DUCT_RETRY_MS après le tour où des adresses ont manqué. */
        bool duct_due = false;
        if (duct_n > 0 && !duct_active) {
            const TickType_t now = xTaskGetTickCount();
            uint8_t ask, stale = 0;
            taskENTER_CRITICAL(&duct_lock);
            ask = mn_duct_ask;
            mn_duct_ask = 0;
            taskEXIT_CRITICAL(&duct_lock);
            /* Un canal dont le complément est en attente n'est pas relu en
             * entier pour autant : la relecture remettrait duct_got à 0 et
             * annulerait le complément, et une réponse perdue par tour suffirait
             * à ne jamais finir (revue PR #62). « Recharger » (mn_duct_req) reste
             * possible. */
            for (int c = 0; c < 2; c++)
                if ((ask & (1u << c)) && duct_loaded[c] && !(duct_fill & (1u << c))
                    && now - duct_read_at[c] >= pdMS_TO_TICKS(DUCT_STALE_MS)) stale |= (uint8_t)(1u << c);
            taskENTER_CRITICAL(&duct_lock);
            mn_duct_req |= stale;
            duct_due = mn_duct_req != 0;
            taskEXIT_CRITICAL(&duct_lock);
            if (duct_fill && (int32_t)(now - duct_retry_at) >= 0) duct_due = true;
        }
        if (hot_turn && hot_n > 0) {
            mn_do_transaction(0x00, hot_addrs[hot_idx % hot_n], 0);
            hot_idx = (hot_idx + 1) % hot_n;
        } else if ((hist_active || mn_hist_pending) && hist_n > 0) {
            /* Historique du poêle demandé : ce tour-ci à la place de la liste
             * froide, jusqu'à ce que les 20 adresses soient lues. */
            if (!hist_active) {
                hist_active = true;
                mn_hist_pending = false;
                hist_idx = 0;
                hist_ok = 0;
            }
            uint16_t ha = hist_addrs[hist_idx];
            if (mn_do_transaction(0x00, ha, 0) && mn_ram_known_flag[ha]) hist_ok++;
            if (++hist_idx >= hist_n) {
                hist_idx = 0;
                hist_active = false;
                const bool complete = hist_ok == hist_n && hist_n == HIST_N;
                bool stable = false;
                hist_retry_at = 0;
                if (complete) {
                    uint8_t cur[HIST_N];
                    for (int i = 0; i < HIST_N; i++) cur[i] = mn_ram_shadow[hist_addrs[i]];
                    stable = hist_last_ok && memcmp(cur, hist_last, HIST_N) == 0;
                    memcpy(hist_last, cur, HIST_N);
                    hist_last_ok = true;
                    if (stable) {
                        hist_mismatch = 0;
                    } else if (++hist_mismatch < HIST_MISMATCH_MAX) {
                        mn_hist_pending = true;   /* un tour de plus pour confirmer */
                    } else {
                        hist_mismatch = 0;
                        hist_retry_at = xTaskGetTickCount() + pdMS_TO_TICKS(HIST_RETRY_MS);
                    }
                } else {
                    /* Un tour incomplet ne sert pas de référence : deux tours
                     * complets de suite sont nécessaires. */
                    hist_last_ok = false;
                    hist_retry_at = xTaskGetTickCount() + pdMS_TO_TICKS(HIST_RETRY_MS);
                }
                /* Publié seulement s'il est identique au tour complet d'avant
                 * et qu'aucune alarme n'a redemandé un tour pendant celui-ci :
                 * le tour redemandé publiera. */
                hist_pub_due = stable && !mn_hist_pending;
            }
        } else if ((duct_active || duct_due) && duct_n > 0) {
            /* Chrono des canaux : ce tour-ci à la place de la liste froide, une
             * adresse par tour. Une relecture demandée (mn_duct_req) passe
             * avant un complément et lit ses canaux en entier ; un complément
             * ne lit que les adresses qui n'ont pas répondu pendant la
             * relecture de leur canal. */
            if (!duct_active) {
                uint8_t req;
                taskENTER_CRITICAL(&duct_lock);
                req = mn_duct_req;
                mn_duct_req = 0;
                taskEXIT_CRITICAL(&duct_lock);
                if (req) {
                    duct_mask = req;
                    duct_tour_fill = false;
                    duct_fill &= (uint8_t)~req;   /* relu en entier : le complément tombe */
                } else {
                    duct_mask = duct_fill;
                    duct_tour_fill = true;
                }
                const int lo = (duct_mask & 1) ? duct_seg[0] : duct_seg[1];
                duct_hi = (duct_mask & 2) ? duct_seg[2] : duct_seg[1];
                if (!duct_tour_fill) for (int i = lo; i < duct_hi; i++) duct_got[i] = 0;
                duct_idx = lo;
                duct_active = true;
            }
            while (duct_tour_fill && duct_idx < duct_hi && duct_got[duct_idx]) duct_idx++;
            if (duct_idx < duct_hi) {
                const uint16_t da = duct_addrs[duct_idx];
                duct_got[duct_idx] = mn_do_transaction(0x00, da, 0) && mn_ram_known_flag[da];
                duct_idx++;
            }
            if (duct_idx >= duct_hi) {
                duct_active = false;
                const TickType_t now = xTaskGetTickCount();
                for (int c = 0; c < 2; c++) {
                    const uint8_t bit = (uint8_t)(1u << c);
                    if (!(duct_mask & bit)) continue;
                    bool all = true;
                    for (int i = duct_seg[c]; i < duct_seg[c + 1] && all; i++) all = duct_got[i] != 0;
                    if (all) {
                        duct_fill &= (uint8_t)~bit;
                        duct_read_at[c] = now;
                        duct_loaded[c] = true;
                    } else {
                        duct_fill |= bit;
                    }
                }
                if (duct_fill) duct_retry_at = now + pdMS_TO_TICKS(DUCT_RETRY_MS);
            }
        } else if (poll_list_count > 0) {
            uint16_t addr = poll_list[poll_idx % poll_list_count];
            mn_do_transaction(0x00, addr, 0);
            poll_idx = (poll_idx + 1) % poll_list_count;
        }
        hot_turn = !hot_turn;

        vTaskDelay(pdMS_TO_TICKS(poll_interval_ms));
    }
}

/* Public API: capture raw UART bytes for duration_ms with the master task paused.
 * Returns heap-allocated JSON:
 *   { "duration_ms": N, "bytes_read": M, "hex": "AA BB CC ...", "ascii": "..." }
 * Also emits a single "hello ping" 0x00 0x21 mid-window so we can see if the
 * stove replies to a specific stimulus without our master task's noise.
 * Caller frees the returned string. */
char *mn_sniffer_capture(int duration_ms)
{
    if (duration_ms < 100) duration_ms = 100;
    if (duration_ms > 15000) duration_ms = 15000;

    mn_sniffer_pause = true;
    vTaskDelay(pdMS_TO_TICKS(250));  /* let the master task settle */
    uart_flush(STOVE_UART_NUM);

    uint8_t buf[512];
    size_t total = 0;
    int64_t start_us = esp_timer_get_time();
    int64_t end_us   = start_us + (int64_t)duration_ms * 1000;

    /* Fire a single ping halfway through the window. */
    bool ping_sent = false;
    int64_t ping_at = start_us + (int64_t)(duration_ms * 500);

    while (esp_timer_get_time() < end_us) {
        int got = uart_read_bytes(STOVE_UART_NUM, buf + total,
                                  sizeof(buf) - total,
                                  pdMS_TO_TICKS(50));
        if (got > 0) total += got;
        if (total >= sizeof(buf)) break;

        if (!ping_sent && esp_timer_get_time() >= ping_at) {
            uint8_t ping[2] = { 0x00, 0x21 };  /* Micronova read STOVE_STATUS */
            mn_uart_send(ping, sizeof(ping), pdMS_TO_TICKS(50));
            ping_sent = true;
        }
    }

    mn_sniffer_pause = false;

    /* Build hex + ascii */
    size_t hex_len = total * 3 + 1;
    char *hex = malloc(hex_len);
    char *asc = malloc(total + 1);
    if (!hex || !asc) { free(hex); free(asc); return NULL; }
    hex[0] = 0;
    for (size_t i = 0; i < total; i++) {
        char tmp[4];
        snprintf(tmp, sizeof(tmp), "%02X ", buf[i]);
        strcat(hex, tmp);
        asc[i] = (buf[i] >= 32 && buf[i] < 127) ? (char)buf[i] : '.';
    }
    asc[total] = 0;

    cJSON *o = cJSON_CreateObject();
    cJSON_AddNumberToObject(o, "duration_ms", duration_ms);
    cJSON_AddNumberToObject(o, "bytes_read", (double)total);
    cJSON_AddBoolToObject  (o, "ping_sent", ping_sent);
    cJSON_AddStringToObject(o, "ping_hex", "00 21");
    cJSON_AddStringToObject(o, "hex", hex);
    cJSON_AddStringToObject(o, "ascii", asc);
    char *s = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    free(hex);
    free(asc);
    return s;
}

/* Parse a space/comma-separated hex string into a byte buffer.
 * Accepts "20 00", "20,00", "0x20 0x00", "2000" (no separator).
 * Returns number of bytes parsed, or -1 on error. */
static int parse_hex_bytes(const char *s, uint8_t *out, int out_max)
{
    int n = 0;
    while (*s && n < out_max) {
        while (*s && (*s == ' ' || *s == ',' || *s == '\t')) s++;
        if (!*s) break;
        if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) s += 2;
        if (!isxdigit((unsigned char)s[0])) return -1;
        char buf[3] = { s[0], 0, 0 };
        if (isxdigit((unsigned char)s[1])) { buf[1] = s[1]; s += 2; } else { s += 1; }
        out[n++] = (uint8_t)strtoul(buf, NULL, 16);
    }
    return n;
}

/* SLIP encode a payload into out. Returns encoded length. */
static int slip_encode(const uint8_t *in, int in_len, uint8_t *out, int out_max)
{
    int o = 0;
    if (o < out_max) out[o++] = 0xC0;      /* leading END */
    for (int i = 0; i < in_len; i++) {
        if (o + 1 >= out_max) break;
        if (in[i] == 0xC0)      { out[o++] = 0xDB; out[o++] = 0xDC; }
        else if (in[i] == 0xDB) { out[o++] = 0xDB; out[o++] = 0xDD; }
        else                    { out[o++] = in[i]; }
    }
    if (o < out_max) out[o++] = 0xC0;      /* trailing END */
    return o;
}

char *mn_raw_tx(const char *tx_hex, int timeout_ms)
{
    return mn_raw_tx_ex(tx_hex, timeout_ms, false);
}

char *mn_raw_tx_ex(const char *tx_hex, int timeout_ms, bool wrap_slip)
{
    if (mn_read_only()) return strdup("{\"ok\":false,\"error\":\"read only: the module sends no frame but reads\"}");
    if (!tx_hex) return NULL;
    if (timeout_ms < 50) timeout_ms = 50;
    if (timeout_ms > 5000) timeout_ms = 5000;

    uint8_t tx[64];
    int tx_len = parse_hex_bytes(tx_hex, tx, sizeof(tx));
    if (tx_len <= 0) {
        cJSON *e = cJSON_CreateObject();
        cJSON_AddBoolToObject(e, "ok", false);
        cJSON_AddStringToObject(e, "error", "bad hex input");
        char *s = cJSON_PrintUnformatted(e);
        cJSON_Delete(e);
        return s;
    }

    /* Safety: clear any stuck pause left over from a previous crashed scan. */
    mn_sniffer_pause = false;
    vTaskDelay(pdMS_TO_TICKS(50));
    mn_sniffer_pause = true;
    vTaskDelay(pdMS_TO_TICKS(150));
    uart_flush(STOVE_UART_NUM);

    uint8_t tx_wire[130];
    int tx_wire_len;
    if (wrap_slip) {
        tx_wire_len = slip_encode(tx, tx_len, tx_wire, sizeof(tx_wire));
    } else {
        tx_wire_len = tx_len;
        memcpy(tx_wire, tx, tx_len);
    }
    mn_uart_send(tx_wire, tx_wire_len, pdMS_TO_TICKS(100));

    uint8_t rx[128];
    int rx_len = uart_read_bytes(STOVE_UART_NUM, rx, sizeof(rx),
                                 pdMS_TO_TICKS(timeout_ms));
    if (rx_len < 0) rx_len = 0;

    mn_sniffer_pause = false;

    char hex_out[3 * 128 + 1] = {0};
    for (int i = 0; i < rx_len; i++) {
        char t[4]; snprintf(t, sizeof(t), "%02X ", rx[i]);
        strcat(hex_out, t);
    }
    char hex_in[3 * 64 + 1] = {0};
    for (int i = 0; i < tx_len; i++) {
        char t[4]; snprintf(t, sizeof(t), "%02X ", tx[i]);
        strcat(hex_in, t);
    }

    cJSON *o = cJSON_CreateObject();
    cJSON_AddBoolToObject  (o, "ok", true);
    cJSON_AddStringToObject(o, "tx", hex_in);
    cJSON_AddNumberToObject(o, "tx_len", tx_len);
    cJSON_AddStringToObject(o, "rx", hex_out);
    cJSON_AddNumberToObject(o, "rx_len", rx_len);
    cJSON_AddNumberToObject(o, "timeout_ms", timeout_ms);
    char *s = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    return s;
}

char *mn_tx_self_check(void)
{
    if (mn_read_only()) return strdup("{\"ok\":false,\"error\":\"read only: the module sends no frame but reads\"}");
    mn_sniffer_pause = true;
    vTaskDelay(pdMS_TO_TICKS(150));

    /* Start a background sampling of GPIO23 at maximum speed while we
     * send a burst. The pin remains muxed to UART TX; we just read its
     * live level via gpio_get_level. */
    uint32_t samples = 0, transitions = 0, high_count = 0;
    int64_t start_us = esp_timer_get_time();

    /* Fire a 50-byte 0x55 burst (=alternating bits, plenty of transitions
     * at 38400 baud = ~13ms). */
    uint8_t burst[50];
    memset(burst, 0x55, sizeof(burst));
    mn_rx_block(true);
    uart_write_bytes(STOVE_UART_NUM, (const char *)burst, sizeof(burst));

    /* Sample during the burst - ~30ms window covers the 13ms actual TX
     * plus post-TX idle. */
    int64_t end_us = start_us + 30000;
    int prev = gpio_get_level((gpio_num_t)STOVE_UART_TX_PIN);
    while (esp_timer_get_time() < end_us) {
        int lvl = gpio_get_level((gpio_num_t)STOVE_UART_TX_PIN);
        if (lvl != prev) { transitions++; prev = lvl; }
        if (lvl) high_count++;
        samples++;
    }
    if (uart_wait_tx_done(STOVE_UART_NUM, pdMS_TO_TICKS(50)) == ESP_ERR_TIMEOUT
        && (int)STOVE_RX_ENABLE_PIN >= 0) {
        uart_wait_tx_done(STOVE_UART_NUM, pdMS_TO_TICKS(2000));
    }
    mn_rx_block(false);

    int duty_pct = samples > 0 ? (int)((high_count * 100) / samples) : 0;

    cJSON *o = cJSON_CreateObject();
    cJSON_AddNumberToObject(o, "samples",     samples);
    cJSON_AddNumberToObject(o, "transitions", transitions);
    cJSON_AddNumberToObject(o, "high_pct",    duty_pct);
    cJSON_AddNumberToObject(o, "burst_bytes", (int)sizeof(burst));
    const char *diag;
    if (transitions < 10) {
        diag = "TX pin STUCK - line not pulsing (=TX driver failed?)";
    } else {
        diag = "TX pin pulses OK - signal physically driven";
    }
    cJSON_AddStringToObject(o, "diagnosis", diag);
    char *s = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);

    mn_sniffer_pause = false;
    return s;
}

char *mn_rx_raw_sample(int duration_ms)
{
    if (duration_ms < 50)   duration_ms = 50;
    if (duration_ms > 2000) duration_ms = 2000;

    mn_sniffer_pause = true;
    vTaskDelay(pdMS_TO_TICKS(150));

    /* Detach GPIO5 from UART temporarily and use as GPIO input. */
    gpio_reset_pin((gpio_num_t)STOVE_UART_RX_PIN);
    gpio_set_direction((gpio_num_t)STOVE_UART_RX_PIN, GPIO_MODE_INPUT);
    gpio_pullup_en((gpio_num_t)STOVE_UART_RX_PIN);

    /* Tight loop sampling. Target ~100kHz = 10us/sample. */
    int64_t start_us = esp_timer_get_time();
    int64_t end_us   = start_us + (int64_t)duration_ms * 1000;

    uint32_t samples = 0, transitions = 0, high_count = 0;
    int prev = gpio_get_level((gpio_num_t)STOVE_UART_RX_PIN);
    int64_t first_low_us = -1, first_high_us = -1;

    while (esp_timer_get_time() < end_us) {
        int lvl = gpio_get_level((gpio_num_t)STOVE_UART_RX_PIN);
        if (lvl != prev) {
            transitions++;
            if (first_low_us < 0 && lvl == 0)  first_low_us  = esp_timer_get_time() - start_us;
            if (first_high_us < 0 && lvl == 1) first_high_us = esp_timer_get_time() - start_us;
            prev = lvl;
        }
        if (lvl) high_count++;
        samples++;
    }

    /* Restore UART on this pin */
    uart_set_pin(STOVE_UART_NUM, STOVE_UART_TX_PIN, STOVE_UART_RX_PIN,
                 UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
    /* Re-enable inversion (=we reset the pin so line-inverse might have been lost).
     * Only on boards that invert (uart.invert, default true). */
    if (MN_UART_INV_MASK) {
        uart_set_line_inverse(STOVE_UART_NUM, MN_UART_INV_MASK);
    }
    gpio_set_pull_mode((gpio_num_t)STOVE_UART_RX_PIN, GPIO_PULLUP_ONLY);

    int duty_pct = samples > 0 ? (int)((high_count * 100) / samples) : 0;

    cJSON *o = cJSON_CreateObject();
    cJSON_AddNumberToObject(o, "duration_ms",   duration_ms);
    cJSON_AddNumberToObject(o, "samples",       samples);
    cJSON_AddNumberToObject(o, "transitions",   transitions);
    cJSON_AddNumberToObject(o, "high_percent",  duty_pct);
    cJSON_AddNumberToObject(o, "first_low_us",  (double)first_low_us);
    cJSON_AddNumberToObject(o, "first_high_us", (double)first_high_us);
    /* Interpretation hint */
    const char *diag;
    if (transitions == 0) {
        diag = (duty_pct >= 90) ? "line stuck HIGH (=idle, poele silent)" :
               (duty_pct <= 10) ? "line stuck LOW (=abnormal)" : "line stuck mid-level";
    } else if (transitions < 10) {
        diag = "few transitions (=some noise or single event)";
    } else {
        diag = "many transitions (=signal PRESENT, UART decoding likely wrong)";
    }
    cJSON_AddStringToObject(o, "diagnosis", diag);
    char *s = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);

    mn_sniffer_pause = false;
    return s;
}

char *mn_reconfig_uart(int baud, int rx_inv, int tx_inv)
{
    return mn_reconfig_uart_ex(baud, rx_inv, tx_inv, 0);
}

char *mn_reconfig_uart_ex(int baud, int rx_inv, int tx_inv, int stop_bits)
{
    mn_sniffer_pause = true;
    vTaskDelay(pdMS_TO_TICKS(200));

    if (baud >= 1200 && baud <= 460800) {
        uart_set_baudrate(STOVE_UART_NUM, baud);
    }
    if (stop_bits == 1) {
        uart_set_stop_bits(STOVE_UART_NUM, UART_STOP_BITS_1);
    } else if (stop_bits == 2) {
        uart_set_stop_bits(STOVE_UART_NUM, UART_STOP_BITS_2);
    }
    uint32_t inv_mask = 0;
    if (rx_inv > 0) inv_mask |= UART_SIGNAL_RXD_INV;
    if (tx_inv > 0) inv_mask |= UART_SIGNAL_TXD_INV;
    uart_set_line_inverse(STOVE_UART_NUM, 0);
    if (inv_mask) uart_set_line_inverse(STOVE_UART_NUM, inv_mask);

    uart_flush(STOVE_UART_NUM);

    cJSON *o = cJSON_CreateObject();
    cJSON_AddBoolToObject  (o, "ok", true);
    cJSON_AddNumberToObject(o, "baud_applied", baud);
    cJSON_AddNumberToObject(o, "stop_bits_applied", stop_bits);
    cJSON_AddBoolToObject  (o, "rx_inv", rx_inv > 0);
    cJSON_AddBoolToObject  (o, "tx_inv", tx_inv > 0);
    cJSON_AddNumberToObject(o, "inv_mask", inv_mask);
    char *s = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);

    mn_sniffer_pause = false;
    return s;
}

char *mn_addr_scan(uint8_t opcode, uint8_t start, uint8_t end, int per_addr_ms)
{
    if (mn_read_only() && !read_only_frame_allowed((const uint8_t[2]){ opcode, start }, 2))
        return strdup("{\"ok\":false,\"error\":\"read only: only read opcodes 0x00, 0x20 and 0x21\"}");
    if (per_addr_ms < 30)  per_addr_ms = 30;
    if (per_addr_ms > 500) per_addr_ms = 500;
    if (end < start) { uint8_t t = start; start = end; end = t; }
    /* Keep scan tight so the httpd handler returns well before its recv/send
     * timeout (=5s default). At 150 ms/addr the max is 32 addresses. */
    if ((int)end - (int)start > 32) end = start + 32;

    /* Safety net: always start from a known state, even if a previous scan
     * left the pause stuck. */
    mn_sniffer_pause = false;
    vTaskDelay(pdMS_TO_TICKS(50));
    mn_sniffer_pause = true;
    vTaskDelay(pdMS_TO_TICKS(150));

    cJSON *o = cJSON_CreateObject();
    cJSON *hits = cJSON_CreateArray();
    int addr_tried = 0, addr_hit = 0;

    for (int a = start; a <= (int)end; a++) {
        uart_flush(STOVE_UART_NUM);
        uint8_t tx[2] = { opcode, (uint8_t)a };
        mn_uart_send(tx, 2, pdMS_TO_TICKS(50));

        uint8_t rx[16];
        int got = uart_read_bytes(STOVE_UART_NUM, rx, sizeof(rx),
                                  pdMS_TO_TICKS(per_addr_ms));
        addr_tried++;
        if (got > 0) {
            addr_hit++;
            cJSON *h = cJSON_CreateObject();
            cJSON_AddNumberToObject(h, "addr", a);
            char hs[3 * 16 + 1] = {0};
            for (int i = 0; i < got; i++) {
                char t[4]; snprintf(t, sizeof(t), "%02X ", rx[i]);
                strcat(hs, t);
            }
            cJSON_AddStringToObject(h, "rx", hs);
            cJSON_AddNumberToObject(h, "rx_len", got);
            cJSON_AddItemToArray(hits, h);
        }
    }

    mn_sniffer_pause = false;

    cJSON_AddNumberToObject(o, "opcode", opcode);
    cJSON_AddNumberToObject(o, "start", start);
    cJSON_AddNumberToObject(o, "end", end);
    cJSON_AddNumberToObject(o, "per_addr_ms", per_addr_ms);
    cJSON_AddNumberToObject(o, "tried", addr_tried);
    cJSON_AddNumberToObject(o, "hits_count", addr_hit);
    cJSON_AddItemToObject   (o, "hits", hits);
    char *s = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    return s;
}

/* Legacy slave-style handler retained under #if 0 for reference.
 * The real bus wants us to be master (=rwms_master.c in the factory
 * firmware), which is now handled above. */
#if 0
static void mn_legacy_slave_body(void)
{
    for (;;) {
        uint8_t cmd_byte;
        int r = uart_read_bytes(STOVE_UART_NUM, &cmd_byte, 1, portMAX_DELAY);
        if (r != 1) continue;

        if (xSemaphoreTake(mn_mutex, pdMS_TO_TICKS(200)) == pdTRUE) {
            mn_snapshot.rx_frames_count++;
            mn_snapshot.online = true;
            xSemaphoreGive(mn_mutex);
        }
        xEventGroupSetBits(app_event_group, STOVE_ONLINE_BIT);

        if ((cmd_byte & 0x80) == 0) {
            /* READ request : next byte = addr */
            uint8_t addr;
            r = uart_read_bytes(STOVE_UART_NUM, &addr, 1, pdMS_TO_TICKS(MN_TIMEOUT_MS));
            if (r != 1) continue;

            uint8_t value = mn_get_ram((mn_ram_addr_t)addr);
            uint8_t response[2] = { value, (uint8_t)~value };
            mn_debug_push(MN_DIR_RX_READ,  addr, 0);
            uart_write_bytes(STOVE_UART_NUM, (const char *)response, sizeof(response));
            uart_wait_tx_done(STOVE_UART_NUM, pdMS_TO_TICKS(100));
            mn_debug_push(MN_DIR_TX_REPLY, addr, value);

            ESP_LOGD(TAG, "READ  addr=0x%02x -> value=0x%02x", addr, value);
        } else {
            /* WRITE request : next bytes = value, ~value */
            uint8_t addr = cmd_byte & 0x7F;
            uint8_t buf[2];
            r = uart_read_bytes(STOVE_UART_NUM, buf, 2, pdMS_TO_TICKS(MN_TIMEOUT_MS));
            if (r != 2) continue;

            /* Vérif checksum */
            if ((uint8_t)~buf[0] != buf[1]) {
                ESP_LOGW(TAG, "WRITE addr=0x%02x bad checksum: 0x%02x 0x%02x",
                         addr, buf[0], buf[1]);
                continue;
            }

            /* Applique + ACK */
            mn_set_ram((mn_ram_addr_t)addr, buf[0]);
            mn_debug_push(MN_DIR_RX_WRITE, addr, buf[0]);
            uart_write_bytes(STOVE_UART_NUM, (const char *)buf, sizeof(buf));
            uart_wait_tx_done(STOVE_UART_NUM, pdMS_TO_TICKS(100));
            mn_debug_push(MN_DIR_TX_REPLY, addr, buf[0]);

            ESP_LOGD(TAG, "WRITE addr=0x%02x <- 0x%02x", addr, buf[0]);
        }

        if (xSemaphoreTake(mn_mutex, pdMS_TO_TICKS(200)) == pdTRUE) {
            mn_snapshot.tx_frames_count++;
            xSemaphoreGive(mn_mutex);
        }

        /* Rafraichit le snapshot (=pour MQTT publish) */
        update_snapshot_from_shadow();
    }
}
#endif /* legacy slave body */

/* Refresh snapshot task - keeps the MQTT-facing view in sync with the shadow.
 * Runs independently of the master poll loop so publish cadence doesn't
 * skew when the bus is slow. */
static void mn_snapshot_task(void *arg)
{
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(1000));
        update_snapshot_from_shadow();
    }
}

/* Watchdog : détecte perte de communication avec le poêle */
static void mn_watchdog_task(void *arg)
{
    uint32_t last_rx_count = 0;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(5000));
        uint32_t cur;
        if (xSemaphoreTake(mn_mutex, pdMS_TO_TICKS(200)) == pdTRUE) {
            cur = mn_snapshot.rx_frames_count;
            xSemaphoreGive(mn_mutex);
        } else continue;

        if (cur == last_rx_count) {
            /* Aucun byte reçu depuis 5s = poêle offline */
            if (xSemaphoreTake(mn_mutex, pdMS_TO_TICKS(200)) == pdTRUE) {
                mn_snapshot.online = false;
                mn_state_read = false;
                xSemaphoreGive(mn_mutex);
            }
            xEventGroupClearBits(app_event_group, STOVE_ONLINE_BIT);
        }
        last_rx_count = cur;
    }
}

esp_err_t micronova_start(void)
{
    /* Listes du type choisi, avant la tâche (mutex pas encore créé : rien d'autre
     * ne les lit à ce stade). */
    build_poll_lists(mn_detected_stove_type());
    /* Config série RWMS Micronova (=doc reverse v3 2026-07-07) :
     * UART1 @ 1200 baud, 8 data, 2 stop, no parity, no flow control.
     * PAS 38400 8N1 (=c'est la config initiale SOTA2/OTA, différent canal). */
    ESP_LOGI(TAG, "Init UART%d TX=%d RX=%d @ 1200 baud 8N2 (RWMS)",
             STOVE_UART_NUM, STOVE_UART_TX_PIN, STOVE_UART_RX_PIN);

    uart_config_t cfg = {
        .baud_rate  = 1200,
        .data_bits  = UART_DATA_8_BITS,
        .parity     = UART_PARITY_DISABLE,
        .stop_bits  = UART_STOP_BITS_2,
        .flow_ctrl  = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };

    /* Ordre d'init exact du firmware navel v4.3 (=doc reverse V3) :
     *   uart_param_config → uart_set_line_inverse(0x24) → uart_set_pin
     *   → uart_driver_install
     * L'inversion doit être posée AVANT uart_set_pin car sur ESP-IDF v5.x,
     * uart_set_pin() peut interférer avec le bit d'inversion du GPIO matrix. */
    /* Broche de blocage RX (si la carte en déclare une) : sortie BASSE dès le
     * boot, avant toute émission. */
    const int rx_en_pin = (int)STOVE_RX_ENABLE_PIN;
    if (rx_en_pin >= 0) {
        gpio_config_t rx_en_cfg = {
            .pin_bit_mask = (1ULL << (rx_en_pin & 0x3F)),  /* & : -1 est filtre plus haut */
            .mode = GPIO_MODE_OUTPUT,
        };
        ESP_ERROR_CHECK(gpio_set_level((gpio_num_t)rx_en_pin, 0));
        ESP_ERROR_CHECK(gpio_config(&rx_en_cfg));
        ESP_ERROR_CHECK(gpio_set_level((gpio_num_t)rx_en_pin, 0));
        ESP_LOGI(TAG, "GPIO%d = RX enable (LOW idle, HIGH while transmitting)", rx_en_pin);
    }

    ESP_ERROR_CHECK(uart_param_config(STOVE_UART_NUM, &cfg));

    if (MN_UART_INV_MASK) {
        ESP_ERROR_CHECK(uart_set_line_inverse(STOVE_UART_NUM, MN_UART_INV_MASK));
        ESP_LOGI(TAG, "UART%d line inversion set (0x24 = RXD_INV|TXD_INV)", STOVE_UART_NUM);
    } else {
        ESP_LOGI(TAG, "UART%d line inversion disabled by board", STOVE_UART_NUM);
    }

    ESP_ERROR_CHECK(uart_set_pin(STOVE_UART_NUM,
                                 STOVE_UART_TX_PIN,
                                 STOVE_UART_RX_PIN,
                                 UART_PIN_NO_CHANGE,
                                 UART_PIN_NO_CHANGE));

    ESP_ERROR_CHECK(uart_driver_install(STOVE_UART_NUM,
                                        MN_RX_BUFFER_SIZE,
                                        MN_TX_BUFFER_SIZE,
                                        0, NULL, 0));

    /* Re-poser l'inversion APRÈS uart_set_pin, au cas où v5.x l'aurait clearée.
     * L'appel est idempotent et fixe CONF0.RXD_INV=1 CONF0.TXD_INV=1. */
    if (MN_UART_INV_MASK) {
        ESP_ERROR_CHECK(uart_set_line_inverse(STOVE_UART_NUM, MN_UART_INV_MASK));
        ESP_LOGI(TAG, "UART%d line inversion re-applied post pin/driver", STOVE_UART_NUM);
    }

    /* Bus open-collector: force le pull-up interne sur RX pour maintenir l'idle
     * HIGH quand le poêle ne parle pas. uart_set_pin() désactive les pull-ups
     * par défaut donc on les réactive explicitement. */
    ESP_ERROR_CHECK(gpio_set_pull_mode((gpio_num_t)STOVE_UART_RX_PIN, GPIO_PULLUP_ONLY));
    ESP_ERROR_CHECK(gpio_pullup_en((gpio_num_t)STOVE_UART_RX_PIN));
    ESP_LOGI(TAG, "GPIO%d (RX) pull-up enabled", STOVE_UART_RX_PIN);

    /* GPIO22 = probable ENABLE d'un transceiver/level-shifter côté bus poêle
     * (=observé HIGH dans la capture QEMU du firmware original 2026-07-03).
     * Si ce pin n'est pas driven HIGH, le canal RX/TX peut être electriquement
     * gated coupant toute communication avec le poêle.
     * La broche vient de la carte (uart.bus_enable_pin, absente = 22 ; -1 = rien). */
    const int bus_en_pin = (int)STOVE_BUS_ENABLE_PIN;
    if (bus_en_pin >= 0) {
        gpio_config_t bus_en_cfg = {
            .pin_bit_mask = (1ULL << (bus_en_pin & 0x3F)),  /* & : -1 est filtre plus haut */
            .mode = GPIO_MODE_OUTPUT,
        };
        ESP_ERROR_CHECK(gpio_config(&bus_en_cfg));
        ESP_ERROR_CHECK(gpio_set_level((gpio_num_t)bus_en_pin, 1));
        ESP_LOGI(TAG, "GPIO%d driven HIGH (=probable transceiver enable)", bus_en_pin);
    }

    mn_mutex = xSemaphoreCreateMutex();
    mn_cmd_mutex = xSemaphoreCreateMutex();
    mn_scan_done = xSemaphoreCreateBinary();
    memset(&mn_snapshot, 0, sizeof(mn_snapshot));
    memset(mn_ram_shadow, 0, sizeof(mn_ram_shadow));

    /* Master polling loop + snapshot refresh + watchdog.
     * priority 4 = below the httpd server task, so bus activity can never
     * starve the web UI. */
    xTaskCreate(mn_slave_task,   "mn_master", 4096, NULL, 4, NULL);
    xTaskCreate(mn_snapshot_task,"mn_snap",   3072, NULL, 3, NULL);
    xTaskCreate(mn_watchdog_task,"mn_wdog",   2048, NULL, 3, NULL);
    return ESP_OK;
}


/* ============ Debug ring buffer ============
 * Circular log of the last MN_DEBUG_LOG_SIZE Micronova frames seen or emitted
 * on the bus. Exposed to the web UI via /debug/uart for a real-time console.
 */

typedef struct {
    int64_t  t_us;
    uint8_t  dir;
    uint8_t  addr;
    uint8_t  data;
} mn_dbg_entry_t;

static mn_dbg_entry_t mn_dbg_log[MN_DEBUG_LOG_SIZE];
static int            mn_dbg_head = 0;
static uint32_t       mn_dbg_seq  = 0;
static SemaphoreHandle_t mn_dbg_mutex = NULL;

static void mn_debug_lazy_init(void)
{
    if (!mn_dbg_mutex) mn_dbg_mutex = xSemaphoreCreateMutex();
}

void mn_debug_push(uint8_t dir, uint8_t addr, uint8_t data)
{
    mn_debug_lazy_init();
    if (xSemaphoreTake(mn_dbg_mutex, pdMS_TO_TICKS(10)) != pdTRUE) return;
    mn_dbg_log[mn_dbg_head].t_us = esp_timer_get_time();
    mn_dbg_log[mn_dbg_head].dir  = dir;
    mn_dbg_log[mn_dbg_head].addr = addr;
    mn_dbg_log[mn_dbg_head].data = data;
    mn_dbg_head = (mn_dbg_head + 1) % MN_DEBUG_LOG_SIZE;
    mn_dbg_seq++;
    xSemaphoreGive(mn_dbg_mutex);
}

uint32_t mn_debug_seq(void)
{
    return mn_dbg_seq;
}

/* Dump the whole 256-byte RAM shadow as a JSON array. Register names
 * are attached where we have symbols so the reader knows what each
 * address is without opening the source. */
char *mn_ram_dump_json(void)
{
    static const struct { uint16_t addr; const char *name; } LABELS[] = {
        /* Bank 0 (=addressable via standard read/write) */
        {MN_RAM_TAMB,             "TAMB"},
        {MN_RAM_TH20,             "TH20"},
        {MN_RAM_STOVE_STATE,      "STOVE_STATE"},
        {MN_RAM_FLAME_POWER,      "FLAME_POWER"},
        {MN_RAM_WATER_PRESSURE,   "WATER_PRES"},
        {MN_RAM_FUMES_TEMP,       "FUMES_TEMP"},
        {MN_RAM_TEMP_SET,         "TEMP_SET"},
        {MN_RAM_POWER_SET,        "POWER_SET"},
        {MN_RAM_TEMP_GET,         "TEMP_GET"},
        {MN_RAM_POWER_GET,        "POWER_GET"},
    };

    cJSON *arr = cJSON_CreateArray();
    if (xSemaphoreTake(mn_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        for (size_t i = 0; i < sizeof(LABELS)/sizeof(LABELS[0]); i++) {
            cJSON *r = cJSON_CreateObject();
            uint16_t a = LABELS[i].addr;
            char hex[8]; snprintf(hex, sizeof(hex), "0x%03X", a);
            cJSON_AddNumberToObject(r, "addr",  a);
            cJSON_AddStringToObject(r, "hex",   hex);
            cJSON_AddStringToObject(r, "name",  LABELS[i].name);
            cJSON_AddNumberToObject(r, "bank",  (a >> 8) & 0xFF);
            cJSON_AddNumberToObject(r, "value", (a < MN_RAM_MAX) ? mn_ram_shadow[a] : 0);
            cJSON_AddItemToArray(arr, r);
        }
        xSemaphoreGive(mn_mutex);
    }
    cJSON *out = cJSON_CreateObject();
    cJSON_AddItemToObject(out, "registers", arr);
    char *s = cJSON_PrintUnformatted(out);
    cJSON_Delete(out);
    return s;
}

/* Return runtime UART stats for audit: total frames RX + TX, ms since
 * last stove read, checksum error count, uptime. */
/* Ce que la table du type choisi sait du poêle, en plus du snapshot commun :
 * identité du type, et seulement les registres qui EXISTENT pour ce type.
 * Lit l'ombre (aucun trafic bus). Températures RAM : seules ambiance et eau
 * ont une échelle connue (×2) ; les autres sont rendues brutes. */
char *mn_stove_extra_json(void)
{
    stove_type_t t = mn_detected_stove_type();
    const stove_map_t *m = stove_map_get(t);
    uint8_t alarm = 0;

    cJSON *o = cJSON_CreateObject();
    cJSON_AddNumberToObject(o, "type_id", t);
    cJSON_AddStringToObject(o, "type_name", m->name);
    /* Black Label : le type vient de secret1 (mn_detected_stove_type), le
     * choix enregistré n'y est pas lu ; la page cache alors le sélecteur. */
#ifdef TARGET_BLACKLABEL
    const bool selectable = false;
#else
    const bool selectable = true;
#endif
    cJSON_AddBoolToObject  (o, "type_selectable", selectable);
    cJSON_AddBoolToObject  (o, "type_chosen", selectable && mn_cfg_ref && stove_map_type_valid((int)mn_cfg_ref->stove_type));
    cJSON_AddBoolToObject  (o, "verified", m->verified);
    cJSON_AddStringToObject(o, "status", stove_map_status_name(m->status));
    cJSON_AddBoolToObject  (o, "pr_table", m->pr_table);
    cJSON_AddBoolToObject  (o, "fan_modes", m->fan_modes);
    cJSON_AddNumberToObject(o, "amb_min",  m->amb_min);
    cJSON_AddNumberToObject(o, "amb_max",  m->amb_max);
    cJSON_AddNumberToObject(o, "temp_min", m->temp_min);
    cJSON_AddNumberToObject(o, "temp_max", m->temp_max);
    cJSON_AddNumberToObject(o, "duct_temp_min", m->duct_temp_min);
    cJSON_AddNumberToObject(o, "duct_temp_max", m->duct_temp_max);

    cJSON *x = cJSON_CreateObject();
    /* mn_mutex est NULL en safe mode (tâche bus non démarrée). */
    if (mn_mutex && xSemaphoreTake(mn_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        alarm = mn_ram_shadow[MN_RAM_ALLARM];
#define X_RAW(key, addr)  do { if ((addr) != SM_NA) cJSON_AddNumberToObject(x, key, mn_ram_shadow[(addr)]); } while (0)
#define X_HALF(key, addr) do { if ((addr) != SM_NA) cJSON_AddNumberToObject(x, key, mn_ram_shadow[(addr)] / 2.0); } while (0)
        X_HALF("t_water",        m->th20);
        X_RAW ("modulation",     m->mod);
        X_RAW ("causa_st7",      m->causa_st7);
        X_RAW ("tank_empty",     m->serbatoio_vuoto);
        X_RAW ("t_chamber_raw",  m->t_camera);
        /* chambTemp du module d'origine = octet × 4 (°C). */
        if (m->t_camera != SM_NA) cJSON_AddNumberToObject(x, "t_chamber_x4", mn_ram_shadow[m->t_camera] * 4);
        X_RAW ("t_chamber_k",    m->t_chamber_k);
        X_HALF("t_board",        m->t_board);
        X_RAW ("brazier_pos",    m->brazier_pos);
        X_RAW ("t_puffer_top_raw", m->t_puffer_sup);
        X_RAW ("t_puffer_bot_raw", m->t_puffer_inf);
        X_RAW ("t_boiler_raw",   m->t_boiler);
        X_RAW ("t_return_raw",   m->t_h2o_rit);
        X_RAW ("set_water",      m->set_temp);
        X_RAW ("fan_amb_enable", m->tang_enable);
        /* Ce que la page règle (mode, consigne de canalisation) : rendu
         * seulement une fois lu ou écrit, jamais le zéro du démarrage. */
#define X_VALUED(key, addr) do { const uint16_t a_ = (addr); \
            if (a_ != SM_NA && mn_ram_has_value(a_)) cJSON_AddNumberToObject(x, key, mn_ram_shadow[a_]); } while (0)
        X_VALUED("fan_amb",      m->tang_vel);
        X_VALUED("fan_can1",     m->can1_vel);
        X_VALUED("fan_can2",     m->can2_vel);
        X_VALUED("set_can1",     m->can1_temp);
        X_VALUED("set_can2",     m->can2_temp);
#undef X_VALUED
        /* Sonde de canalisation : rendue seulement lue et dans l'échelle
         * (entrée pontée ou libre = hors échelle, pas une température). */
#define X_DUCT(key, addr) do { const uint16_t a_ = (addr); \
            if (a_ != SM_NA && a_ < MN_RAM_MAX && mn_ram_known_flag[a_] && duct_probe_present(mn_ram_shadow[a_])) \
                cJSON_AddNumberToObject(x, key, mn_ram_shadow[a_] / 2.0); } while (0)
        X_DUCT("t_can1",         m->t_duct[0]);
        X_DUCT("t_can2",         m->t_duct[1]);
#undef X_DUCT
        X_RAW ("chrono_master",  m->chrono_enable);
        X_RAW ("checkpellet",    m->checkpellet);
        /* tr/min = octet × 10 + offset ; octet 0 = extracteur arrêté (0, pas l'offset). */
#define X_RPM(key, addr)  do { if ((addr) != SM_NA) { uint8_t b_ = mn_ram_shadow[(addr)]; \
            cJSON_AddNumberToObject(x, key, b_ ? b_ * 10 + m->fumes_rpm_offset : 0); } } while (0)
        X_RPM ("fumes_fan",      m->fumes_fan);
#undef X_RPM
#undef X_RAW
#undef X_HALF
        /* Horloge du poêle : BCD -> nombres. Rendue seulement si chaque octet
         * est un BCD plausible (sinon pas encore lu, ou registre différent). */
        if (m->clock != SM_NA) {
            const uint8_t *c = &mn_ram_shadow[m->clock];
            int v[6]; bool ok = true;
            for (int i = 0; i < 6; i++) {
                if ((c[i] & 0x0F) > 9 || (c[i] >> 4) > 9) ok = false;
                v[i] = (c[i] >> 4) * 10 + (c[i] & 0x0F);
            }
            ok = ok && v[0] >= 1 && v[0] <= 7 && v[1] <= 23 && v[2] <= 59
                    && v[3] >= 1 && v[3] <= 31 && v[4] >= 1 && v[4] <= 12;
            if (ok) {
                cJSON *ck = cJSON_CreateObject();
                cJSON_AddNumberToObject(ck, "wday",   v[0]);   /* 1 = lundi */
                cJSON_AddNumberToObject(ck, "hour",   v[1]);
                cJSON_AddNumberToObject(ck, "minute", v[2]);
                cJSON_AddNumberToObject(ck, "day",    v[3]);
                cJSON_AddNumberToObject(ck, "month",  v[4]);
                cJSON_AddNumberToObject(ck, "year",   2000 + v[5]);
                cJSON_AddItemToObject(o, "clock", ck);
            }
        }
        /* Historique d'alarmes du poêle, la plus récente d'abord : rendu
         * seulement après deux tours de lecture complets et identiques
         * (hist_pub : jamais un mélange d'avant et d'après une alarme qui
         * décale l'historique). Une ligne vide (code 0)
         * ou une heure impossible est sautée. Le code 0xFF est une vraie
         * alarme (blackout pendant l'allumage) : gardé si son heure est
         * valide ; une case jamais écrite (0xFF partout) tombe sur l'heure
         * impossible. Le mois et l'année ne sont pas gardés par le poêle :
         * la page les déduit de son horloge. */
        if (hist_n == HIST_N) {
            if (hist_pub_ok) {
                cJSON *lg = cJSON_CreateArray();
                for (int i = 0; i < 5; i++) {
                    uint8_t code = hist_pub[i];
                    uint8_t mi = hist_pub[5 + i];
                    uint8_t hr = hist_pub[10 + i];
                    uint8_t dy = hist_pub[15 + i];
                    if (code == 0 || mi > 59 || hr > 23 || dy < 1 || dy > 31) continue;
                    cJSON *e = cJSON_CreateObject();
                    cJSON_AddNumberToObject(e, "code",   code);
                    cJSON_AddNumberToObject(e, "day",    dy);
                    cJSON_AddNumberToObject(e, "hour",   hr);
                    cJSON_AddNumberToObject(e, "minute", mi);
                    cJSON_AddItemToArray(lg, e);
                }
                cJSON_AddItemToObject(o, "alarm_log", lg);
            }
        }
        xSemaphoreGive(mn_mutex);
    }
    cJSON_AddItemToObject(o, "extra", x);
    const char *ak = stove_map_alarm_key(t, alarm);
    if (ak) cJSON_AddStringToObject(o, "alarm_key", ak);
    else    cJSON_AddNullToObject  (o, "alarm_key");
    /* Table code -> clé du type, pour que la page traduise l'historique. */
    cJSON *al = cJSON_CreateObject();
    for (int c = 1; c <= 0xFF; c++) {
        const char *k = stove_map_alarm_key(t, (uint8_t)c);
        if (k) { char cs[4]; snprintf(cs, sizeof(cs), "%d", c); cJSON_AddStringToObject(al, cs, k); }
    }
    cJSON_AddItemToObject(o, "alarms", al);

    char *s = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    return s;
}

/* Dumper les 4 programmes chrono depuis le shadow.
 * Chaque programme = start(8), stop(8), day1..7(1 chacun), temp(1). Adresses
 * contiguës, on lit à partir de MN_EEP_CHRONO<N>_START. */
char *mn_chrono_json(void)
{
    static const uint16_t prog_start_addr[4] = {
        MN_EEP_CHRONO1_START, MN_EEP_CHRONO2_START,
        MN_EEP_CHRONO3_START, MN_EEP_CHRONO4_START
    };
    static const char *day_names[7] = {"lun","mar","mer","jeu","ven","sam","dim"};
    const stove_map_t *m = mn_stove_map();   /* hors mutex */
    cJSON *o = cJSON_CreateObject();
    cJSON *progs = cJSON_CreateArray();
    if (xSemaphoreTake(mn_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        for (int i = 0; i < 4; i++) {
            uint16_t base = prog_start_addr[i];
            cJSON *p = cJSON_CreateObject();
            cJSON_AddNumberToObject(p, "id", i + 1);
            cJSON_AddBoolToObject(p, "enabled", mn_ram_shadow[m->chrono_en[i]] != 0);
            /* Puissance du programme, quand le type en a une (pas I_VENT_5). */
            if (m->chrono_power[i] != SM_NA)
                cJSON_AddNumberToObject(p, "power", mn_ram_shadow[m->chrono_power[i]]);
            /* Format : N × 10 minutes since midnight (=validé Teodora Evo) */
            uint8_t sraw = mn_ram_shadow[base + 0];
            uint8_t praw = mn_ram_shadow[base + 1];
            char sfmt[8], pfmt[8];
            mn_chrono_time_fmt(sraw, sfmt, sizeof(sfmt));   /* 144 = "OFF" */
            mn_chrono_time_fmt(praw, pfmt, sizeof(pfmt));
            cJSON_AddStringToObject(p, "start",     sfmt);
            cJSON_AddStringToObject(p, "stop",      pfmt);
            cJSON_AddNumberToObject(p, "start_raw", sraw);
            cJSON_AddNumberToObject(p, "stop_raw",  praw);
            cJSON_AddNumberToObject(p, "temp_c",    mn_ram_shadow[base + 9]);
            cJSON *days = cJSON_CreateArray();
            for (int d = 0; d < 7; d++) {
                cJSON *day = cJSON_CreateObject();
                cJSON_AddStringToObject(day, "name",    day_names[d]);
                cJSON_AddBoolToObject  (day, "enabled", mn_ram_shadow[base + 2 + d] != 0);
                cJSON_AddItemToArray(days, day);
            }
            cJSON_AddItemToObject(p, "days", days);
            cJSON_AddItemToArray(progs, p);
        }
        xSemaphoreGive(mn_mutex);
    }
    cJSON_AddItemToObject(o, "programs", progs);
    char *s = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    return s;
}

int mn_chrono_ducts(void)
{
    const stove_map_t *m = mn_stove_map();
    if (m->chrono_duct[0] == SM_NA) return 0;
    return m->chrono_duct[1] == SM_NA ? 1 : 2;
}

/* Rattache item à parent (sous key, ou au tableau si key est NULL). Refusé
 * (item NULL, plus de mémoire) : item est libéré, faux. */
static bool duct_attach(cJSON *parent, const char *key, cJSON *item)
{
    if (!item) return false;
    if (key ? cJSON_AddItemToObject(parent, key, item) : cJSON_AddItemToArray(parent, item)) return true;
    cJSON_Delete(item);
    return false;
}

/* Les 4 programmes du canal duct (1 ou 2), lus par le dernier tour (pas de
 * consigne ni de puissance : un programme de canal n'en a pas). NULL si le type
 * n'a pas ce canal ou si la mémoire manque ; "loaded": false tant qu'aucune
 * relecture de ce canal n'a abouti.
 * Chaque appel est une demande de la page : un tour plus vieux que
 * DUCT_STALE_MS est relu ; refresh (« Recharger ») relit ce canal tout de
 * suite. "reading" : une lecture est en cours ou demandée ; "age_s" : depuis
 * quand la dernière relecture complète de ce canal a abouti. Un jour ou un
 * programme compte comme actif seulement à 1 : 255 est un jour jamais réglé,
 * que la télécommande affiche OFF. */
char *mn_duct_chrono_json(int duct, bool refresh)
{
    static const char *day_names[7] = {"lun","mar","mer","jeu","ven","sam","dim"};
    const stove_map_t *m = mn_stove_map();   /* hors mutex */
    if (duct < 1 || duct > 2 || m->chrono_duct[duct - 1] == SM_NA) return NULL;
    const uint16_t base0 = m->chrono_duct[duct - 1];
    const uint16_t en0 = m->chrono_duct_en[duct - 1];
    const int c = duct - 1;
    const uint8_t bit = (uint8_t)(1u << c);
    /* Une relecture de ce canal est en cours, demandée ou à compléter : la
     * page la signale et redemande. */
    bool reading;
    taskENTER_CRITICAL(&duct_lock);
    mn_duct_ask |= bit;
    if (refresh) mn_duct_req |= bit;
    reading = (mn_duct_req & bit) || (duct_active && (duct_mask & bit)) || (duct_fill & bit);
    taskEXIT_CRITICAL(&duct_lock);
    cJSON *o = cJSON_CreateObject();
    if (!o) return NULL;
    /* Chaque élément est rattaché dès sa création : cJSON_Delete(o) libère
     * alors tout l'arbre, même s'il est incomplet. Un rattachement refusé (plus
     * de mémoire) ne prend pas l'élément : duct_attach le libère, et la
     * réponse est abandonnée (NULL). Sans cela, la relecture de la page toutes
     * les 2 à 10 s ferait d'un manque de mémoire passager une fuite durable
     * (revue PR #62). Les cJSON_Add...ToObject libèrent eux-mêmes ce qu'ils
     * n'ont pas pu rattacher et rendent NULL. */
    bool ok = true;
    bool loaded = false;   /* mutex occupé : "loaded": false, la page relira */
    cJSON *progs = cJSON_CreateArray();
    if (!duct_attach(o, "programs", progs)) { progs = NULL; ok = false; }
    if (progs && duct_loaded[c] && xSemaphoreTake(mn_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        loaded = true;
        for (int i = 0; i < DUCT_PROGS && ok; i++) {
            const uint16_t base = (uint16_t)(base0 + 10 * i);
            cJSON *p = cJSON_CreateObject();
            if (!duct_attach(progs, NULL, p)) { ok = false; break; }
            uint8_t sraw = mn_ram_shadow[base + 0];
            uint8_t praw = mn_ram_shadow[base + 1];
            char sfmt[8], pfmt[8];
            mn_chrono_time_fmt(sraw, sfmt, sizeof(sfmt));
            mn_chrono_time_fmt(praw, pfmt, sizeof(pfmt));
            ok = cJSON_AddNumberToObject(p, "id", i + 1)
              && cJSON_AddBoolToObject(p, "enabled", en0 != SM_NA && mn_ram_shadow[en0 + i] == 1)
              && cJSON_AddStringToObject(p, "start", sfmt)
              && cJSON_AddStringToObject(p, "stop", pfmt)
              && cJSON_AddNumberToObject(p, "start_raw", sraw)
              && cJSON_AddNumberToObject(p, "stop_raw", praw);
            /* Tableau créé seulement si tout ce qui précède a réussi : créé
             * avant, il resterait détaché, donc perdu (revue PR #62). */
            if (!ok) break;
            cJSON *days = cJSON_CreateArray();
            if (!duct_attach(p, "days", days)) { ok = false; break; }
            for (int d = 0; d < 7 && ok; d++) {
                cJSON *day = cJSON_CreateObject();
                ok = duct_attach(days, NULL, day)
                  && cJSON_AddStringToObject(day, "name", day_names[d])
                  && cJSON_AddBoolToObject(day, "enabled", mn_ram_shadow[base + 2 + d] == 1);
            }
        }
        xSemaphoreGive(mn_mutex);
    }
    ok = ok && cJSON_AddBoolToObject(o, "loaded", loaded)
            && cJSON_AddBoolToObject(o, "read_only", true)
            && cJSON_AddBoolToObject(o, "reading", reading);
    /* Âge des valeurs rendues, en secondes : la page dit de quand elles datent. */
    if (ok && loaded)
        ok = cJSON_AddNumberToObject(o, "age_s", (double)((xTaskGetTickCount() - duct_read_at[c]) * portTICK_PERIOD_MS / 1000)) != NULL;
    char *s = ok ? cJSON_PrintUnformatted(o) : NULL;
    cJSON_Delete(o);
    return s;
}

void mn_chrono_time_fmt(uint8_t raw, char *out, size_t len)
{
    if (raw >= MN_CHRONO_TIME_OFF) snprintf(out, len, "OFF");
    else snprintf(out, len, "%02d:%02d", (raw * 10) / 60, (raw * 10) % 60);
}

int mn_chrono_time_raw(const char *s)
{
    if (!s) return -1;
    while (*s == ' ') s++;
    if (strncasecmp(s, "OFF", 3) == 0) return MN_CHRONO_TIME_OFF;
    int h = -1, m = -1;
    if (sscanf(s, "%d:%d", &h, &m) != 2) return -1;
    if (h < 0 || h > 23 || m < 0 || m > 59) return -1;
    return (h * 60 + m) / 10;   /* 0..143 */
}

char *mn_stats_json(void)
{
    cJSON *o = cJSON_CreateObject();
    if (xSemaphoreTake(mn_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        cJSON_AddNumberToObject(o, "rx_frames_total", mn_snapshot.rx_frames_count);
        cJSON_AddNumberToObject(o, "tx_frames_total", mn_snapshot.tx_frames_count);
        cJSON_AddNumberToObject(o, "bad_cksum_rejected", mn_bad_cksum_count);
        cJSON_AddNumberToObject(o, "last_activity_ms", mn_snapshot.last_updated_ms);
        cJSON_AddBoolToObject(o,   "online",          mn_snapshot.online);
        xSemaphoreGive(mn_mutex);
    }
    cJSON_AddNumberToObject(o, "now_ms",   (double)((int64_t)(esp_timer_get_time() / 1000)));
    cJSON_AddNumberToObject(o, "debug_seq", mn_debug_seq());
    char *s = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    return s;
}

/* Live poll-list values with decoded scaling. Meant for the web UI table so
 * users can iterate on register semantics without reflashing. */
char *mn_registers_live_json(void)
{
    /* Libellés pris dans la table du type de poêle choisi : une adresse
     * absente pour ce type (SM_NA) n'est pas affichée. Les trois adresses
     * RAM empiriques 0x4F/0x54/0x42 n'ont été validées que sur Teodora
     * Evo (I_VENT) : ailleurs ce sont d'autres paramètres. */
    const stove_map_t *m = mn_stove_map();
    struct { uint16_t a; const char *name; const char *unit; const char *hint; } LABELS[16];
    int N = 0;
#define LBL(addr, n, u, h) do { if ((addr) != SM_NA && N < 16) { \
        LABELS[N].a = (addr); LABELS[N].name = (n); LABELS[N].unit = (u); \
        LABELS[N].hint = (h); N++; } } while (0)
    LBL(MN_RAM_STOVE_STATE, "MACHINE_STATE", "enum", "0x21 numérotation Micronova du bus : 0=Off 1=Allumage 2=Chargement 3=Ignition 4=En marche 5=Nettoyage brasier 6=Nettoyage final 7=Veille 8=Alarme 9=Alarme en attente de reset (mesuré Teodora Evo 26/11 et Terry Plus 13/12 ; la table du cloud TotalControl est une autre numérotation)");
    LBL(m->tamb,      "TAMB",       "°C",   "ambiante ×2 (÷2 pour °C)");
    LBL(m->th20,      "TH20",       "°C",   "eau ×2");
    if (m->t_fumes != SM_NA) LBL(m->t_fumes, "FUMES_TEMP", "°C", "sonde fumées du type (Terry Plus : RAM 0x15, sortie extracteur)");
    else                     LBL(MN_RAM_FUMES_TEMP, "FUMES_TEMP", "°C", "RAM 0x5A fumées");
    LBL(MN_RAM_POWER_REAL, "POWER_REAL", "step", "RAM 0x34 puissance réelle");
    LBL(m->mod,       "MODULATION", "raw",  "modulation");
    LBL(m->causa_st7, "CAUSA_ST7",  "raw",  "cause de l'état 7");
    if (m->pr_table) {
        LBL(MN_RAM_POWER_SET,  "POWER_SET",   "step", "RAM 0x4F (empirique, I_VENT)");
        LBL(MN_RAM_TEMP_SET,   "TEMP_SET",    "raw",  "RAM 0x54 (empirique, I_VENT)");
        LBL(MN_RAM_FLAME_POWER,"FLAME_POWER", "%",    "RAM 0x42 (empirique, I_VENT)");
    }
    LBL(m->set_power, "EEP_SET_POWER", "step", "EEPROM puissance réglée");
    LBL(m->set_amb,   "EEP_SET_AMB",   "°C",   "EEPROM consigne ambiante");
    LBL(m->set_temp,  "EEP_SET_TEMP",  "°C",   "EEPROM consigne eau");
    LBL(m->tang_vel,  "EEP_TANG_VEL",  "step", "EEPROM ventilation ambiante");
    LBL(m->can1_vel,  "EEP_CAN1_VEL",  "step", "EEPROM ventilation canal 1");
    LBL(m->can2_vel,  "EEP_CAN2_VEL",  "step", "EEPROM ventilation canal 2");
#undef LBL

    cJSON *arr = cJSON_CreateArray();
    if (xSemaphoreTake(mn_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        /* First: labeled entries. Bitmap : MN_RAM_MAX octets ne tiennent
         * pas confortablement dans la pile du serveur HTTP. */
        uint8_t emitted[MN_RAM_MAX / 8] = {0};
#define EMITTED(a)     (emitted[(a) >> 3] & (1u << ((a) & 7)))
#define SET_EMITTED(a) (emitted[(a) >> 3] |= (uint8_t)(1u << ((a) & 7)))
        for (int i = 0; i < N; i++) {
            uint16_t a = LABELS[i].a;
            if (a >= MN_RAM_MAX || EMITTED(a)) continue;
            SET_EMITTED(a);
            cJSON *r = cJSON_CreateObject();
            char hex[8]; snprintf(hex, sizeof(hex), "0x%03X", a);
            cJSON_AddNumberToObject(r, "addr",   a);
            cJSON_AddStringToObject(r, "hex",    hex);
            cJSON_AddNumberToObject(r, "bank",   (a >> 8) & 0xFF);
            cJSON_AddStringToObject(r, "name",   LABELS[i].name);
            cJSON_AddStringToObject(r, "unit",   LABELS[i].unit);
            cJSON_AddStringToObject(r, "hint",   LABELS[i].hint);
            uint8_t v = mn_ram_shadow[a];
            cJSON_AddNumberToObject(r, "raw",    v);
            char raw_hex[6]; snprintf(raw_hex, sizeof(raw_hex), "0x%02X", v);
            cJSON_AddStringToObject(r, "raw_hex", raw_hex);
            cJSON_AddBoolToObject(r, "polled", mn_is_polled(a));
            cJSON_AddItemToArray(arr, r);
        }
        /* Ensuite les registres lus sans libellé, chauds puis froids, nommés "RAW_<hex>" */
        for (int j = 0; j < hot_n + poll_list_count; j++) {
            uint16_t a = j < hot_n ? hot_addrs[j] : poll_list[j - hot_n];
            if (a >= MN_RAM_MAX || EMITTED(a)) continue;
            SET_EMITTED(a);
            cJSON *r = cJSON_CreateObject();
            char hex[8]; snprintf(hex, sizeof(hex), "0x%03X", a);
            char name[16]; snprintf(name, sizeof(name), "RAW_%03X", a);
            cJSON_AddNumberToObject(r, "addr",   a);
            cJSON_AddStringToObject(r, "hex",    hex);
            cJSON_AddNumberToObject(r, "bank",   (a >> 8) & 0xFF);
            cJSON_AddStringToObject(r, "name",   name);
            cJSON_AddStringToObject(r, "unit",   "?");
            cJSON_AddStringToObject(r, "hint",   "");
            uint8_t v = mn_ram_shadow[a];
            cJSON_AddNumberToObject(r, "raw",    v);
            char raw_hex[6]; snprintf(raw_hex, sizeof(raw_hex), "0x%02X", v);
            cJSON_AddStringToObject(r, "raw_hex", raw_hex);
            cJSON_AddBoolToObject(r, "polled", true);
            cJSON_AddItemToArray(arr, r);
        }
#undef EMITTED
#undef SET_EMITTED
        xSemaphoreGive(mn_mutex);
    }
    cJSON *out = cJSON_CreateObject();
    cJSON_AddItemToObject   (out, "registers", arr);
    cJSON_AddNumberToObject (out, "poll_interval_ms", poll_interval_ms);
    cJSON_AddNumberToObject (out, "poll_list_count",  poll_list_count);
    char *s = cJSON_PrintUnformatted(out);
    cJSON_Delete(out);
    return s;
}

esp_err_t mn_poll_list_set(const uint16_t *addrs, int count)
{
    if (count < 0 || count > POLL_LIST_MAX) return ESP_ERR_INVALID_ARG;
    if (xSemaphoreTake(mn_mutex, pdMS_TO_TICKS(100)) != pdTRUE) return ESP_ERR_TIMEOUT;
    for (int i = 0; i < count; i++) poll_list[i] = addrs[i];
    poll_list_count = count;
    xSemaphoreGive(mn_mutex);
    return ESP_OK;
}

char *mn_poll_list_get_json(void)
{
    cJSON *arr = cJSON_CreateArray();
    if (xSemaphoreTake(mn_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        for (int i = 0; i < poll_list_count; i++) {
            cJSON_AddItemToArray(arr, cJSON_CreateNumber(poll_list[i]));
        }
        xSemaphoreGive(mn_mutex);
    }
    cJSON *out = cJSON_CreateObject();
    cJSON_AddItemToObject   (out, "list", arr);
    cJSON_AddNumberToObject (out, "count", poll_list_count);
    cJSON_AddNumberToObject (out, "max",   POLL_LIST_MAX);
    char *s = cJSON_PrintUnformatted(out);
    cJSON_Delete(out);
    return s;
}

esp_err_t mn_poll_interval_set(int ms)
{
    if (ms < 20 || ms > 5000) return ESP_ERR_INVALID_ARG;
    poll_interval_ms = ms;
    return ESP_OK;
}

int mn_poll_interval_get(void) { return poll_interval_ms; }


char *mn_debug_dump_json(void)
{
    mn_debug_lazy_init();
    cJSON *arr = cJSON_CreateArray();
    if (xSemaphoreTake(mn_dbg_mutex, pdMS_TO_TICKS(10)) == pdTRUE) {
        /* Walk oldest -> newest */
        for (int i = 0; i < MN_DEBUG_LOG_SIZE; i++) {
            int idx = (mn_dbg_head + i) % MN_DEBUG_LOG_SIZE;
            if (mn_dbg_log[idx].t_us == 0) continue;
            cJSON *f = cJSON_CreateObject();
            cJSON_AddNumberToObject(f, "t_ms", (double)(mn_dbg_log[idx].t_us / 1000));
            cJSON_AddNumberToObject(f, "dir",  mn_dbg_log[idx].dir);
            cJSON_AddNumberToObject(f, "addr", mn_dbg_log[idx].addr);
            cJSON_AddNumberToObject(f, "data", mn_dbg_log[idx].data);
            cJSON_AddItemToArray(arr, f);
        }
        xSemaphoreGive(mn_dbg_mutex);
    }
    cJSON *out = cJSON_CreateObject();
    cJSON_AddNumberToObject(out, "seq", mn_dbg_seq);
    cJSON_AddItemToObject(out, "frames", arr);
    char *s = cJSON_PrintUnformatted(out);
    cJSON_Delete(out);
    return s;
}

static const char *const mn_state_labels[MN_STATE_COUNT] = {
    "Off", "Allumage", "Chargement pellets", "Ignition", "En marche",
    "Nettoyage brasier", "Nettoyage final", "Standby", "Alarme", "Alarme, en attente de reset",
};

const char *mn_state_label(int state)
{
    if (state < 0 || state >= MN_STATE_COUNT) return "Inconnu";
    return mn_state_labels[state];
}
