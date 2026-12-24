/**
 * openextraflame - Wi-Fi manager implementation
 *
 * Minimal fork of tonyp7/esp32-wifi-manager patterns, no external dep.
 */

#include <string.h>
#include <stdio.h>
#include "wifi_bridge.h"
#include "click.h"
#include "hardware_config.h"
#include "esp_log.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_mac.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/semphr.h"
#include "cJSON.h"
#include "mdns.h"
#include "mdns_name.h"
#include "card_code.h"
#include "ble_prov.h"
#include "esp_system.h"
#if CONFIG_BT_ENABLED
#include "esp_bt.h"
#endif
#include "freertos/task.h"
#include "web_ui.h"
#include "leds.h"

/* --- mDNS discovery of the MQTT broker on the local network --- */
/* Multi-strategy lookup. Home Assistant Mosquitto addon does not publish
 * _mqtt._tcp by default (=only some standalone Mosquitto builds do), but
 * HA itself publishes _home-assistant._tcp and the HA OS hostname
 * 'homeassistant.local'. We try, in order:
 *
 *   1. _mqtt._tcp        (=if Mosquitto is configured to advertise)
 *   2. _home-assistant._tcp -> use its IP with port 1883 assumption
 *   3. mdns_query_a("homeassistant") for the plain hostname
 *
 * Returns "IP:port" in `out` (max size 48) on any success, empty on fail.
 * Total budget ~4.5 s. */
static bool try_ptr(const char *type, const char *proto, uint16_t default_port,
                    char *out, size_t out_size)
{
    mdns_result_t *results = NULL;
    esp_err_t err = mdns_query_ptr(type, proto, 1500, 5, &results);
    if (err != ESP_OK || !results) return false;
    bool found = false;
    for (mdns_result_t *r = results; r; r = r->next) {
        if (r->addr && r->addr->addr.type == ESP_IPADDR_TYPE_V4) {
            uint16_t port = r->port > 0 ? r->port : default_port;
            snprintf(out, out_size, IPSTR ":%d",
                     IP2STR(&r->addr->addr.u_addr.ip4), port);
            found = true;
            break;
        }
    }
    mdns_query_results_free(results);
    return found;
}

/* --- Annonce mDNS du module (<produit>-xxxx.local + _http._tcp) --- */
static const char *MDNS_TAG = "MDNS";
static char mdns_host[MDNS_NAME_MAX + 1] = "";
static bool mdns_started = false;
/* Deux taches peuvent demarrer la pile : la boucle d'evenements (IP obtenue) et le
 * serveur web (recherche du broker). Le verrou garantit un seul mdns_init. */
static SemaphoreHandle_t mdns_lock = NULL;

/* Demarre la pile mDNS une seule fois et annonce le module : nom d'hote propre a la
 * carte (mdns_name.h, meme regle qu'OpenProfalux) et service _http._tcp sur le port de
 * la page web (web_ui_port). Rend true si la pile tourne. Appele a l'obtention de
 * l'adresse IP, et par la recherche du broker qui reutilise la meme pile. */
static bool mdns_ensure_started(void)
{
    if (!mdns_lock) return false;   /* Wi-Fi pas encore initialise */
    xSemaphoreTake(mdns_lock, portMAX_DELAY);
    if (!mdns_started) {
        uint8_t mac[6] = {0};
        esp_read_mac(mac, ESP_MAC_WIFI_SOFTAP);
        if (mdns_name_default(PRODUCT_NAME, mac, mdns_host, sizeof(mdns_host)) == 0) {
            ESP_LOGE(MDNS_TAG, "nom d'hote impossible a former");
        } else if (mdns_init() != ESP_OK) {
            ESP_LOGE(MDNS_TAG, "mdns_init a echoue");
        } else {
            mdns_started = true;
            mdns_hostname_set(mdns_host);
            mdns_instance_name_set(mdns_host);
            const uint16_t port = web_ui_port();
            if (mdns_service_add(NULL, "_http", "_tcp", port, NULL, 0) == ESP_OK)
                ESP_LOGI(MDNS_TAG, "%s.local annonce, service _http._tcp port %u", mdns_host, (unsigned)port);
            else
                ESP_LOGW(MDNS_TAG, "%s.local annonce, service _http._tcp NON annonce", mdns_host);
        }
    }
    const bool ok = mdns_started;
    xSemaphoreGive(mdns_lock);
    return ok;
}

void wifi_bridge_mdns_query_mqtt(char *out, size_t out_size)
{
    out[0] = '\0';
    /* Reutilise la pile demarree a l'obtention de l'adresse IP (pas de seconde
     * initialisation) ; ne la demarre ici que si elle ne tourne pas encore. */
    if (!mdns_ensure_started()) return;
    /* 1. Direct MQTT service (=SRV port trusted, this record IS the broker) */
    if (try_ptr("_mqtt", "_tcp", 1883, out, out_size)) return;

    /* 2. Plain hostname lookup for homeassistant.local (=HA OS advertises
     *    this hostname, and the broker on the Mosquitto add-on runs on the
     *    same IP, port 1883). We deliberately DO NOT chase _home-assistant.
     *    _tcp because its SRV record advertises HA HTTP on port 8123 and
     *    frequently returns a Docker-internal IP that VLAN 20 clients
     *    cannot reach. Beta11 users hit that trap. */
    esp_ip4_addr_t ip = {0};
    if (mdns_query_a("homeassistant", 1500, &ip) == ESP_OK) {
        snprintf(out, out_size, IPSTR ":1883", IP2STR(&ip));
        return;
    }

    /* 3. Same lookup, in case HA published as 'home-assistant' with a dash */
    if (mdns_query_a("home-assistant", 1500, &ip) == ESP_OK) {
        snprintf(out, out_size, IPSTR ":1883", IP2STR(&ip));
    }
}

extern EventGroupHandle_t app_event_group;
extern const int WIFI_STA_CONNECTED_BIT;

static const char *TAG = "WIFI";

static esp_netif_t *sta_netif = NULL;
static esp_netif_t *ap_netif  = NULL;
static char curr_ssid[64] = "";
static char curr_ip[16]   = "";
/* Un reseau est-il enregistre ? En mode APSTA la station tourne meme sans reseau
 * (pour le balayage) : ses evenements ne disent pas a eux seuls qu'on se connecte. */
static bool sta_configured = false;

/* La LED d'etat suit le lien : chaque changement du lien passe par ici. */
static void led_follow(bool sta_has_ip)
{
    leds_set_wifi(wifi_link_from(sta_configured, sta_has_ip));
}

/* Vrai tant que la mise en reseau Bluetooth tient la station (wifi_bridge_start_onboarding). */
static volatile bool s_ble_onboarding = false;

static void wifi_event_handler(void *arg, esp_event_base_t base,
                                int32_t id, void *data)
{
    /* Pendant la mise en reseau Bluetooth, la station est a la bibliotheque : s'y connecter ici, ou
     * bloquer la boucle d'evenements cinq secondes, ferait echouer la jonction qu'elle mene. */
    if (s_ble_onboarding) return;
    if (base == WIFI_EVENT) {
        switch (id) {
        case WIFI_EVENT_STA_START:
            ESP_LOGI(TAG, "STA started, connecting...");
            esp_wifi_connect();
            break;
        case WIFI_EVENT_STA_DISCONNECTED: {
            wifi_event_sta_disconnected_t *ev = (wifi_event_sta_disconnected_t *)data;
            ESP_LOGW(TAG, "STA disconnected reason=%d (=see esp_wifi_types.h wifi_err_reason_t), reconnecting in 5s...", ev->reason);
            xEventGroupClearBits(app_event_group, WIFI_STA_CONNECTED_BIT);
            led_follow(false);
            vTaskDelay(pdMS_TO_TICKS(5000));
            esp_wifi_connect();
            break;
        }
        case WIFI_EVENT_AP_STACONNECTED:
            ESP_LOGI(TAG, "AP: client connected");
            break;
        case WIFI_EVENT_AP_STADISCONNECTED:
            ESP_LOGI(TAG, "AP: client disconnected");
            break;
        }
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *event = (ip_event_got_ip_t *)data;
        snprintf(curr_ip, sizeof(curr_ip), IPSTR, IP2STR(&event->ip_info.ip));
        ESP_LOGI(TAG, "STA got IP %s", curr_ip);
        xEventGroupSetBits(app_event_group, WIFI_STA_CONNECTED_BIT);
        led_follow(true);
        /* Annonce mDNS des que le reseau est rejoint, independamment de la
         * recherche du broker MQTT. Sans effet aux reconnexions suivantes : la
         * pile suit elle-meme les changements d'adresse. */
        mdns_ensure_started();
        oic_network_ready();   /* la recherche d'une carte Click peut lire l'index des pilotes */
    }
}

static void wifi_init_common(void)
{
    static bool initialized = false;
    if (initialized) return;
    initialized = true;
    mdns_lock = xSemaphoreCreateMutex();

    /* Crank the Wi-Fi driver's log level to VERBOSE so users can see the
     * full scan -> auth -> assoc transition instead of just the final
     * "reason=X" code. Costs some UART bandwidth but is invaluable when
     * a bare reason code doesn't point at the true failure mode. */
    esp_log_level_set("wifi",      ESP_LOG_VERBOSE);
    esp_log_level_set("wifi_init", ESP_LOG_VERBOSE);
    esp_log_level_set("phy",       ESP_LOG_VERBOSE);
    esp_log_level_set("net80211",  ESP_LOG_VERBOSE);

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID,
                                                        &wifi_event_handler, NULL, NULL));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP,
                                                        &wifi_event_handler, NULL, NULL));

    /* Explicit country: some ESP-IDF defaults ship with a restricted channel
     * set that excludes channels used by EU APs (=13). Setting FR/EU with
     * policy AUTO lets us honor the AP's country IE at association time and
     * still scan channels 1..13. Without this, reason=210 can happen when
     * the AP beacons on ch12/13 but the STA refuses to associate. */
    wifi_country_t country = {
        .cc = "FR",
        .schan = 1,
        .nchan = 13,
        .max_tx_power = 20,
        .policy = WIFI_COUNTRY_POLICY_AUTO,
    };
    ESP_ERROR_CHECK(esp_wifi_set_country(&country));
}

/* Le nom et le mot de passe du point d'acces. Un module prepare par ISNO porte le nom de sa carte et
 * exige le code de son etiquette ; un autre garde son nom d'avant et son reseau ouvert (card_code.h). */
static void ap_identity(wifi_ap_config_t *ap)
{
    uint8_t mac[6];
    esp_read_mac(mac, ESP_MAC_WIFI_SOFTAP);
    char name[CARD_NAME_BUF], code[CARD_CODE_BUF];
    if (config_nvs_card_code(code, sizeof code) && card_name_build(BOARD_CARD_NAME, mac, name, sizeof name)) {
        strlcpy((char *)ap->ssid, name, sizeof ap->ssid);
        strlcpy((char *)ap->password, code, sizeof ap->password);
        ap->authmode = WIFI_AUTH_WPA2_PSK;
    } else {
        /* Use a temporary buffer wide enough to avoid -Wformat-truncation */
        char ssid_tmp[64];
        snprintf(ssid_tmp, sizeof(ssid_tmp),
                 "%s%02X%02X%02X%02X%02X%02X",
                 AP_SSID_PREFIX, mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
        strlcpy((char *)ap->ssid, ssid_tmp, sizeof ap->ssid);
        ap->authmode = WIFI_AUTH_OPEN;
    }
    ap->ssid_len = strlen((char *)ap->ssid);
}

static const char *ap_security(const wifi_ap_config_t *ap) { return ap->authmode == WIFI_AUTH_OPEN ? "open" : "WPA2"; }

esp_err_t wifi_bridge_start_ap(void)
{
    wifi_init_common();
    sta_configured = false;
    led_follow(false);

    ap_netif = esp_netif_create_default_wifi_ap();

    wifi_config_t wcfg = {0};
    ap_identity(&wcfg.ap);
    wcfg.ap.channel        = 5;
    wcfg.ap.max_connection = 4;

    /* APSTA (=AP + STA simultanés) au lieu de AP-only, pour que esp_wifi_scan_start()
     * puisse lister les Wi-Fi environnants pendant que le SoftAP reste up.
     * En mode AP-only, esp_wifi_scan_start renvoie ESP_ERR_WIFI_MODE. */
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_APSTA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &wcfg));
    ESP_ERROR_CHECK(esp_wifi_start());

    ESP_LOGI(TAG, "SoftAP up : SSID='%s' (%s) IP=192.168.4.1", wcfg.ap.ssid, ap_security(&wcfg.ap));
    return ESP_OK;
}

/* Dual APSTA: SoftAP stays up permanently as a fallback (=user can always
 * reconnect to openxtraflame-XXXX to fix Wi-Fi credentials if the STA fails
 * to obtain a DHCP lease from the configured router). Cost is ~20KB of Wi-Fi
 * driver overhead, worth it for the never-brick guarantee. */
esp_err_t wifi_bridge_start_dual(const char *ssid, const char *password)
{
    wifi_init_common();
    sta_configured = true;
    led_follow(false);
    ap_netif  = esp_netif_create_default_wifi_ap();
    sta_netif = esp_netif_create_default_wifi_sta();

    /* --- SoftAP config (=fallback access point) --- */
    wifi_config_t ap_cfg = {0};
    ap_identity(&ap_cfg.ap);
    /* channel=0 => the driver will pick a channel matching the STA once
     * associated. Forcing a fixed channel (=e.g. 5) in APSTA mode creates
     * a hard conflict when the STA's AP is on a different channel:
     * ESP32 has only one Wi-Fi radio, and the SoftAP holds its channel
     * while the STA needs to move to the AP's. Result: reason=210 loop
     * introduced by the beta11 dual-mode change. */
    ap_cfg.ap.channel        = 0;
    ap_cfg.ap.max_connection = 4;

    /* --- STA config (=connect to user's Wi-Fi) --- */
    wifi_config_t sta_cfg = {0};
    strncpy((char *)sta_cfg.sta.ssid, ssid, sizeof(sta_cfg.sta.ssid) - 1);
    strncpy((char *)sta_cfg.sta.password, password, sizeof(sta_cfg.sta.password) - 1);
    strncpy(curr_ssid, ssid, sizeof(curr_ssid) - 1);
    sta_cfg.sta.threshold.authmode = WIFI_AUTH_OPEN;
    sta_cfg.sta.pmf_cfg.capable    = true;
    sta_cfg.sta.pmf_cfg.required   = false;

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_APSTA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP,  &ap_cfg));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &sta_cfg));
    ESP_ERROR_CHECK(esp_wifi_start());

    ESP_LOGI(TAG, "Dual mode : SoftAP='%s' (%s) + STA connecting to '%s'",
             ap_cfg.ap.ssid, ap_security(&ap_cfg.ap), ssid);
    return ESP_OK;
}

esp_err_t wifi_bridge_start_sta(const char *ssid, const char *password)
{
    /* Legacy entry point kept for source compat; forwards to dual mode. */
    return wifi_bridge_start_dual(ssid, password);
}

char *wifi_bridge_scan_json(void)
{
    /* PASSIVE scan with a short per-channel dwell: an active all-channel scan
     * blocks this (single) httpd task for 13-39 s, wedging the whole web UI.
     * Passive @120ms/channel completes in ~1.5 s. */
    wifi_scan_config_t scan_cfg = {
        .show_hidden        = false,
        .scan_type          = WIFI_SCAN_TYPE_PASSIVE,
        .scan_time.passive  = 120,
    };
    if (esp_wifi_scan_start(&scan_cfg, true) != ESP_OK) {
        return cJSON_PrintUnformatted(cJSON_CreateArray());  /* empty [] on error */
    }

    uint16_t num = 0;
    esp_wifi_scan_get_ap_num(&num);
    if (num > 20) num = 20;

    wifi_ap_record_t records[20];
    esp_wifi_scan_get_ap_records(&num, records);

    cJSON *arr = cJSON_CreateArray();
    for (int i = 0; i < num; i++) {
        cJSON *ap = cJSON_CreateObject();
        cJSON_AddStringToObject(ap, "ssid", (char *)records[i].ssid);
        cJSON_AddNumberToObject(ap, "chan", records[i].primary);
        cJSON_AddNumberToObject(ap, "rssi", records[i].rssi);
        cJSON_AddNumberToObject(ap, "auth", records[i].authmode);
        cJSON_AddItemToArray(arr, ap);
    }
    char *out = cJSON_PrintUnformatted(arr);
    cJSON_Delete(arr);
    return out;
}

void wifi_bridge_address(char *out, size_t size)
{
    const bool joined = xEventGroupGetBits(app_event_group) & WIFI_STA_CONNECTED_BIT;
    strlcpy(out, joined ? curr_ip : "", size);
}

char *wifi_bridge_status_json(void)
{
    cJSON *o = cJSON_CreateObject();
    EventBits_t bits = xEventGroupGetBits(app_event_group);
    cJSON_AddBoolToObject(o, "connected", (bits & WIFI_STA_CONNECTED_BIT) != 0);
    cJSON_AddStringToObject(o, "ssid", curr_ssid);
    cJSON_AddStringToObject(o, "ip", curr_ip);
    /* Nom mDNS annonce (vide tant que la pile ne tourne pas) : la page l'affiche. */
    cJSON_AddStringToObject(o, "hostname", mdns_started ? mdns_host : "");
    char *out = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    return out;
}

#if CONFIG_BT_ENABLED
/* Combien de temps le Bluetooth reste ouvert apres le demarrage, comme sur le launcher ISNO : l'etiquette
 * l'affiche (« dans les 3 minutes »). La valeur n'existe qu'ici. */
#define ONBOARDING_BLE_WINDOW_S 180
#define BLE_CLOSE_POLL_MS 100
#define BLE_CLOSE_TIMEOUT_MS 5000

static app_config_t *s_onboarding_cfg;
static volatile bool s_ble_done, s_ble_saved;

static void restart_soon(void *arg)
{
    (void)arg;
    vTaskDelay(pdMS_TO_TICKS(300));   /* le temps de laisser partir le journal */
    esp_restart();
}

static void on_ble_joined(const char *ssid, const char *pass)
{
    s_ble_done = true;
    s_ble_saved = config_nvs_adopt_wifi(s_onboarding_cfg, ssid, pass);
    if (s_ble_saved) ESP_LOGI(TAG, "reseau recu par Bluetooth et range");   /* jamais le nom ni la clef */
    else ESP_LOGE(TAG, "reseau recu par Bluetooth mais non range");
}

/* Le telephone a lu le succes : on redemarre sur le reseau range. Pas range, on ne redemarre pas : le
 * module reviendrait en mise en reseau sans avoir rien dit. */
static void on_ble_closed(void)
{
    if (s_ble_saved) xTaskCreate(restart_soon, "ble_restart", 2560, NULL, 5, NULL);
}

/* Fin de la fenetre Bluetooth sans reseau recu : point d'acces, protege par le code de l'etiquette. */
static void ble_window_task(void *arg)
{
    (void)arg;
    vTaskDelay(pdMS_TO_TICKS(ONBOARDING_BLE_WINDOW_S * 1000));
    /* On ne ferme pas sous quelqu'un qui tape sa clef. */
    while (!s_ble_done && ble_prov_in_use()) vTaskDelay(pdMS_TO_TICKS(BLE_CLOSE_POLL_MS));
    if (!s_ble_done) {
        ESP_LOGW(TAG, "mise en reseau Bluetooth : rien recu en %d s -> point d'acces", ONBOARDING_BLE_WINDOW_S);
        ble_prov_stop();
        /* La bibliotheque rend la pile plus tard, et repasse alors le Wi-Fi en station : un point d'acces
         * leve avant serait defait dans la seconde. */
        for (int waited = 0; ble_prov_is_open() && waited < BLE_CLOSE_TIMEOUT_MS; waited += BLE_CLOSE_POLL_MS) {
            vTaskDelay(pdMS_TO_TICKS(BLE_CLOSE_POLL_MS));
        }
        esp_wifi_stop();
        s_ble_onboarding = false;
        wifi_bridge_start_ap();
    }
    vTaskDelete(NULL);
}

bool wifi_bridge_start_onboarding(app_config_t *cfg)
{
    char name[CARD_NAME_BUF], code[CARD_CODE_BUF];
    uint8_t mac[6];
    esp_read_mac(mac, ESP_MAC_WIFI_SOFTAP);
    if (!config_nvs_card_code(code, sizeof code) || !card_name_build(BOARD_CARD_NAME, mac, name, sizeof name)) return false;
    s_onboarding_cfg = cfg;
    s_ble_onboarding = true;
    wifi_init_common();
    sta_configured = false;
    led_follow(false);
    if (!sta_netif) sta_netif = esp_netif_create_default_wifi_sta();
    if (esp_wifi_set_mode(WIFI_MODE_STA) != ESP_OK || esp_wifi_start() != ESP_OK ||
        !ble_prov_start(name, code, on_ble_joined, on_ble_closed, NULL)) {
        ESP_LOGE(TAG, "mise en reseau Bluetooth impossible : point d'acces");
        esp_wifi_stop();
        s_ble_onboarding = false;
        return false;
    }
    /* APRES l'ouverture : la page Materiel y lit la preuve que le Bluetooth marche. Les donnees de
     * l'etiquette, au format du launcher ISNO (ligne ISNO_LABEL), sortent par le cable. printf et non
     * ESP_LOG : le journal est rejoue par la page web (log_ring.c), le code n'y va pas. */
    char host[MDNS_NAME_MAX + 1] = "";
    mdns_name_default(PRODUCT_NAME, mac, host, sizeof host);
    printf("ISNO_LABEL {\"ssid\":\"%s\",\"ble_name\":\"" BLE_PROV_NAME_PREFIX "%s\",\"pop\":\"%s\",\"host\":\"%s.local\",\"ble_window_s\":%d}\n",
           name, name, code, host, ONBOARDING_BLE_WINDOW_S);
    if (xTaskCreate(ble_window_task, "ble_window", 4096, NULL, 4, NULL) != pdPASS) ESP_LOGE(TAG, "fenetre Bluetooth sans fin : memoire");
    return true;
}

void wifi_bridge_release_bluetooth(void)
{
    const esp_err_t err = esp_bt_mem_release(ESP_BT_MODE_BTDM);
    if (err != ESP_OK) ESP_LOGW(TAG, "memoire du Bluetooth non rendue : %s", esp_err_to_name(err));
}
#else
bool wifi_bridge_start_onboarding(app_config_t *cfg) { (void)cfg; return false; }
void wifi_bridge_release_bluetooth(void) {}
#endif
