#include "ble_prov.h"

#include <stdio.h>
#include <string.h>

#include <esp_event.h>
#include <esp_log.h>
#include <esp_wifi.h>
#include <network_provisioning/manager.h>
#include <network_provisioning/scheme_ble.h>
#include <protocomm_ble.h>

static const char *TAG = "ble_prov";

#define POP_MIN  8

static bool s_open;
static ble_prov_joined_cb_t s_on_joined;
static ble_prov_closed_cb_t s_on_closed;
/* Un telephone est connecte en Bluetooth ; la carte a rejoint le reseau qu'il a envoye. */
static bool s_phone_connected, s_joined;
/* Un reseau a ete recu et la carte essaie de le rejoindre : ni refuse, ni rejoint encore. */
static bool s_joining;

/* Le telephone n'a plus besoin de la carte : le dire, une seule fois. */
static void notify_closed(void)
{
    if (s_joined && s_on_closed != NULL) {
        ble_prov_closed_cb_t cb = s_on_closed;
        s_on_closed = NULL;
        cb();
    }
}

static void on_ble_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg; (void)base; (void)data;
    switch (id) {
    case PROTOCOMM_TRANSPORT_BLE_CONNECTED:
        s_phone_connected = true;
        break;
    case PROTOCOMM_TRANSPORT_BLE_DISCONNECTED:
        s_phone_connected = false;
        notify_closed();   /* sans effet tant que le reseau n'est pas rejoint */
        break;
    default:
        break;
    }
}
/* La preuve de possession : la bibliotheque en garde le POINTEUR pendant toute la session,
 * elle vit donc ici. 65 : un mot de passe de 64 caracteres au plus, et son zero. */
static char s_pop[65];
/* Le reseau recu, garde jusqu'a ce que la carte l'ait rejoint. 33 et 65 : bornes du 802.11
 * avec leur zero final. */
static char s_ssid[33], s_pass[65];

static void on_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg; (void)base;
    switch (id) {
    case NETWORK_PROV_WIFI_CRED_RECV: {
        const wifi_sta_config_t *c = data;
        /* Les champs de wifi_sta_config_t ne sont pas forcement termines par un zero. */
        memset(s_ssid, 0, sizeof s_ssid); memset(s_pass, 0, sizeof s_pass);
        memcpy(s_ssid, c->ssid, sizeof s_ssid - 1);
        memcpy(s_pass, c->password, sizeof s_pass - 1);
        s_joining = true;
        ESP_LOGI(TAG, "reseau recu par Bluetooth");   /* jamais le nom ni la clef */
        break;
    }
    case NETWORK_PROV_WIFI_CRED_FAIL: {
        const network_prov_wifi_sta_fail_reason_t *why = data;
        ESP_LOGW(TAG, "reseau refuse : %s",
                 (why && *why == NETWORK_PROV_WIFI_STA_AUTH_ERROR) ? "clef incorrecte" : "reseau introuvable");
        s_joining = false;
        /* Le telephone peut corriger et renvoyer, sans redemarrer la carte. */
        network_prov_mgr_reset_wifi_sm_state_on_failure();
        break;
    }
    case NETWORK_PROV_WIFI_CRED_SUCCESS:
        ESP_LOGI(TAG, "reseau rejoint");
        if (s_on_joined != NULL && s_ssid[0] != '\0') {
            ble_prov_joined_cb_t cb = s_on_joined;
            s_on_joined = NULL;   /* une seule fois */
            cb(s_ssid, s_pass);
            s_joined = true;
            if (!s_phone_connected) {
                notify_closed();   /* le telephone est deja parti : personne a attendre */
            }
        }
        break;
    case NETWORK_PROV_END:
        /* La bibliotheque a ferme le service (reseau rejoint, ou ble_prov_stop). */
        notify_closed();
        network_prov_mgr_deinit();
        break;
    case NETWORK_PROV_DEINIT:
        s_open = false;
        memset(s_pass, 0, sizeof s_pass);
        esp_event_handler_unregister(PROTOCOMM_TRANSPORT_BLE_EVENT, ESP_EVENT_ANY_ID, on_ble_event);
        break;
    default:
        break;
    }
}

bool ble_prov_start(const char *card_name, const char *pop, ble_prov_joined_cb_t on_joined,
                    ble_prov_closed_cb_t on_closed, char *announced)
{
    static char service_name[BLE_PROV_NAME_BUFSZ];
    if (s_open) {
        if (announced != NULL) memcpy(announced, service_name, sizeof service_name);
        return true;
    }
    if (card_name == NULL || card_name[0] == '\0' || pop == NULL || strlen(pop) < POP_MIN) {
        ESP_LOGE(TAG, "nom ou preuve de possession refuses");
        return false;
    }
    int n = snprintf(service_name, sizeof service_name, "%s%s", BLE_PROV_NAME_PREFIX, card_name);
    if (n < 0 || (size_t)n >= sizeof service_name) {
        ESP_LOGE(TAG, "nom de carte trop long pour l'annonce Bluetooth");
        return false;
    }
    if (announced != NULL) memcpy(announced, service_name, sizeof service_name);

    if (strlen(pop) >= sizeof s_pop) {
        ESP_LOGE(TAG, "preuve de possession trop longue");
        return false;
    }
    strcpy(s_pop, pop);

    if (esp_event_handler_register(NETWORK_PROV_EVENT, ESP_EVENT_ANY_ID, on_event, NULL) != ESP_OK) {
        return false;
    }
    /* Sans cet evenement on attendrait toujours l'echeance de la bibliotheque : la carte
     * marche quand meme, donc un refus ici n'empeche pas l'onboarding. */
    s_phone_connected = false;
    s_joined = false;
    s_joining = false;
    s_on_closed = on_closed;
    if (esp_event_handler_register(PROTOCOMM_TRANSPORT_BLE_EVENT, ESP_EVENT_ANY_ID, on_ble_event, NULL) != ESP_OK) {
        ESP_LOGW(TAG, "deconnexion du telephone non suivie");
    }
    network_prov_mgr_config_t cfg = {
        .scheme = network_prov_scheme_ble,
        /* Libere la pile Bluetooth, memoire comprise, a la fin : elle ne sert qu'a l'onboarding. */
        .scheme_event_handler = NETWORK_PROV_SCHEME_BLE_EVENT_HANDLER_FREE_BTDM,
    };
    if (network_prov_mgr_init(cfg) != ESP_OK) {
        ESP_LOGE(TAG, "init refusee");
        esp_event_handler_unregister(NETWORK_PROV_EVENT, ESP_EVENT_ANY_ID, on_event);
        esp_event_handler_unregister(PROTOCOMM_TRANSPORT_BLE_EVENT, ESP_EVENT_ANY_ID, on_ble_event);
        return false;
    }
    s_on_joined = on_joined;
    if (network_prov_mgr_start_provisioning(NETWORK_PROV_SECURITY_1, s_pop, service_name, NULL) != ESP_OK) {
        ESP_LOGE(TAG, "demarrage refuse");
        network_prov_mgr_deinit();
        esp_event_handler_unregister(NETWORK_PROV_EVENT, ESP_EVENT_ANY_ID, on_event);
        esp_event_handler_unregister(PROTOCOMM_TRANSPORT_BLE_EVENT, ESP_EVENT_ANY_ID, on_ble_event);
        return false;
    }
    s_open = true;
    ESP_LOGI(TAG, "onboarding Bluetooth ouvert : %s", service_name);
    return true;
}

bool ble_prov_is_open(void) { return s_open; }

bool ble_prov_in_use(void) { return s_open && (s_phone_connected || s_joining); }

void ble_prov_stop(void)
{
    if (s_open) {
        network_prov_mgr_stop_provisioning();   /* emet END, puis DEINIT */
    }
}
