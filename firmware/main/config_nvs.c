/**
 * openextraflame - NVS-backed configuration
 */

#include <string.h>
#include "config_nvs.h"
#include "card_code.h"
#include "read_only.h"
#include "ha_text.h"
#include "nvs_flash.h"
#include "nvs.h"
#include "esp_log.h"

#define NVS_NAMESPACE  "openxflame"
#define KEY_PROVISIONED       "prov"
#define KEY_WIFI_SSID         "wssid"
#define KEY_WIFI_PWD          "wpwd"
#define KEY_MQTT_HOST         "mhost"
#define KEY_MQTT_PORT         "mport"
#define KEY_MQTT_USER         "muser"
#define KEY_MQTT_PWD          "mpwd"
#define KEY_MQTT_PREFIX       "mprefix"
#define KEY_MQTT_TLS          "mtls"
/* Modèle de poêle CHOISI dans la page. Nouvelle clé : l'ancienne ("stype"),
 * écrite par v0.1.0-beta1 sans être lue sur les cartes externes, n'est plus
 * lue ; elle aurait sinon pris effet sans que l'utilisateur l'ait choisi
 * (revue d'Olivier, PR #13). */
#define KEY_STOVE_TYPE        "stype_user"
#define KEY_STOVE_NAME        "sname"
#define KEY_HA_DISCOVERY      "ha_disc"
#define KEY_PUBLISH_INTERVAL  "pub_ms"
#define KEY_READ_ONLY         "ro_mode"
#define KEY_HA_LANG           "ha_lang"

static const char *TAG = "CFG";

void config_nvs_defaults(app_config_t *cfg)
{
    memset(cfg, 0, sizeof(*cfg));
    cfg->provisioned          = false;
    cfg->mqtt_port            = 1883;
    strncpy(cfg->mqtt_topic_prefix, "extraflame", sizeof(cfg->mqtt_topic_prefix) - 1);
    strncpy(cfg->stove_name, ha_stove_name_missing(false), sizeof(cfg->stove_name) - 1);
    cfg->mqtt_use_tls         = false;
    cfg->stove_type           = STOVE_TYPE_UNKNOWN;
    cfg->ha_discovery_enabled = true;
    cfg->publish_interval_ms  = 2000;
    cfg->mn_baud_rate         = 38400;   // QEMU capture, some stoves need 1200
    cfg->mn_stop_bits         = 1;       // 1 or 2 (=Micronova legacy is 8N2)
    cfg->cloud_enabled        = false;   // Cloud TotalControl 2 OFF par défaut
    cfg->maint_service_h_threshold        = 1500;   // Extraflame default
    cfg->maint_service_h_at_reset         = 0;
    cfg->maint_cleaning_starts_threshold  = 100;
    cfg->maint_cleaning_starts_at_reset   = 0;
    cfg->safe_mode_next_boot  = false;
    cfg->read_only_mode       = READ_ONLY_AUTO;
    cfg->ha_lang              = (uint8_t)ha_lang_missing(false);
#ifdef TARGET_BLACKLABEL
    cfg->tc2_username[0] = '\0';
    cfg->tc2_password[0] = '\0';
    cfg->tc2_stove_id[0] = '\0';
    cfg->tc2_stove_model[0] = '\0';
#endif

    /* Pellet defaults Teodora Evo I_VENT */
    cfg->pellet_tank_capacity_kg   = 14.0f;
    cfg->stove_nominal_power_kw    = 8.0f;
    cfg->stove_min_power_kw        = 2.5f;
    cfg->stove_efficiency_pct      = 92.0f;  /* moyenne 90.8-94% Teodora Evo */
    cfg->pellet_calorific_kwh_kg   = 4.7f;
    cfg->pellet_sack_size_kg       = 15.0f;
    cfg->pellet_price_per_sack_eur = 6.0f;
    cfg->pellet_winter_days        = 180;
    /* Consommations dérivées calc immediately */
    float factor = 1.0f / ((cfg->stove_efficiency_pct / 100.0f) * cfg->pellet_calorific_kwh_kg);
    cfg->pellet_consumption_p1 = cfg->stove_min_power_kw * factor;
    cfg->pellet_consumption_p5 = cfg->stove_nominal_power_kw * factor;
    float step = (cfg->pellet_consumption_p5 - cfg->pellet_consumption_p1) / 4.0f;
    cfg->pellet_consumption_p2 = cfg->pellet_consumption_p1 + step;
    cfg->pellet_consumption_p3 = cfg->pellet_consumption_p1 + step * 2;
    cfg->pellet_consumption_p4 = cfg->pellet_consumption_p1 + step * 3;
    cfg->pellet_refill_h_p1        = 0;
    cfg->pellet_refill_h_p2        = 0;
    cfg->pellet_refill_h_p3        = 0;
    cfg->pellet_refill_h_p4        = 0;
    cfg->pellet_refill_h_p5        = 0;
    cfg->pellet_service_h_tot      = 0;
    cfg->pellet_service_epoch      = 0;
}

static esp_err_t get_str_or_default(nvs_handle_t h, const char *key, char *out, size_t max_len)
{
    size_t len = max_len;
    esp_err_t err = nvs_get_str(h, key, out, &len);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        return ESP_OK; // keep default
    }
    return err;
}

esp_err_t config_nvs_load(app_config_t *cfg)
{
    config_nvs_defaults(cfg);

    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READONLY, &h);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        ESP_LOGI(TAG, "No config in NVS, using defaults");
        return ESP_OK;
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "nvs_open failed: %s", esp_err_to_name(err));
        /* Réglages illisibles : la lecture seule enregistrée est peut-être ON.
         * Comme pour une clé illisible, elle reste active. */
        cfg->read_only_mode = (uint8_t)read_only_mode_load(READ_ONLY_STORED_UNREADABLE, 0, cfg->provisioned);
        return err;
    }

    uint8_t u8 = 0;
    if (nvs_get_u8(h, KEY_PROVISIONED, &u8) == ESP_OK) {
        cfg->provisioned = (u8 != 0);
    }
    get_str_or_default(h, KEY_WIFI_SSID, cfg->wifi_ssid, sizeof(cfg->wifi_ssid));
    get_str_or_default(h, KEY_WIFI_PWD, cfg->wifi_password, sizeof(cfg->wifi_password));

    get_str_or_default(h, KEY_MQTT_HOST, cfg->mqtt_host, sizeof(cfg->mqtt_host));
    nvs_get_u16(h, KEY_MQTT_PORT, &cfg->mqtt_port);
    get_str_or_default(h, KEY_MQTT_USER, cfg->mqtt_username, sizeof(cfg->mqtt_username));
    get_str_or_default(h, KEY_MQTT_PWD, cfg->mqtt_password, sizeof(cfg->mqtt_password));
    get_str_or_default(h, KEY_MQTT_PREFIX, cfg->mqtt_topic_prefix, sizeof(cfg->mqtt_topic_prefix));
    if (nvs_get_u8(h, KEY_MQTT_TLS, &u8) == ESP_OK) {
        cfg->mqtt_use_tls = (u8 != 0);
    }

    int32_t i32 = 0;
    if (nvs_get_i32(h, KEY_STOVE_TYPE, &i32) == ESP_OK) {
        cfg->stove_type = (stove_type_t)i32;
    }
    /* Sans la clé, un module déjà en service garde "poele" : ses topics ne changent pas. */
    size_t sname_len = 0;
    if (nvs_get_str(h, KEY_STOVE_NAME, NULL, &sname_len) == ESP_ERR_NVS_NOT_FOUND)
        strlcpy(cfg->stove_name, ha_stove_name_missing(cfg->provisioned), sizeof(cfg->stove_name));
    else
        get_str_or_default(h, KEY_STOVE_NAME, cfg->stove_name, sizeof(cfg->stove_name));
    /* Langue des noms Home Assistant : sans la clé, un module déjà en service garde le français. */
    {
        uint8_t hl = 0;
        cfg->ha_lang = (nvs_get_u8(h, KEY_HA_LANG, &hl) == ESP_OK && hl < HA_LANG_COUNT)
            ? hl : (uint8_t)ha_lang_missing(cfg->provisioned);
    }

    if (nvs_get_u8(h, KEY_HA_DISCOVERY, &u8) == ESP_OK) {
        cfg->ha_discovery_enabled = (u8 != 0);
    }
    nvs_get_u16(h, KEY_PUBLISH_INTERVAL, &cfg->publish_interval_ms);
    nvs_get_u32(h, "mn_baud", &cfg->mn_baud_rate);
    nvs_get_u8 (h, "mn_stopb", &cfg->mn_stop_bits);

    /* Pellet config (float via u32 bit-cast) */
    #define GET_FLOAT(key, dst) do { \
        uint32_t v; if (nvs_get_u32(h, key, &v) == ESP_OK) memcpy(&(dst), &v, 4); \
    } while(0)
    GET_FLOAT("pl_tank",   cfg->pellet_tank_capacity_kg);
    GET_FLOAT("pl_c1",     cfg->pellet_consumption_p1);
    GET_FLOAT("pl_c2",     cfg->pellet_consumption_p2);
    GET_FLOAT("pl_c3",     cfg->pellet_consumption_p3);
    GET_FLOAT("pl_c4",     cfg->pellet_consumption_p4);
    GET_FLOAT("pl_c5",     cfg->pellet_consumption_p5);
    GET_FLOAT("pl_ssz",    cfg->pellet_sack_size_kg);
    GET_FLOAT("pl_prc",    cfg->pellet_price_per_sack_eur);
    #undef GET_FLOAT
    nvs_get_u16(h, "pl_wd", &cfg->pellet_winter_days);
    nvs_get_u16(h, "pl_rh1", &cfg->pellet_refill_h_p1);
    nvs_get_u16(h, "pl_rh2", &cfg->pellet_refill_h_p2);
    nvs_get_u16(h, "pl_rh3", &cfg->pellet_refill_h_p3);
    nvs_get_u16(h, "pl_rh4", &cfg->pellet_refill_h_p4);
    nvs_get_u16(h, "pl_rh5", &cfg->pellet_refill_h_p5);
    nvs_get_u16(h, "pl_sht", &cfg->pellet_service_h_tot);
    nvs_get_u32(h, "pl_sep", &cfg->pellet_service_epoch);
    if (nvs_get_u8(h, "cloud_en", &u8) == ESP_OK) cfg->cloud_enabled = (u8 != 0);
    nvs_get_u16(h, "m_svc_th",  &cfg->maint_service_h_threshold);
    nvs_get_u16(h, "m_svc_r",   &cfg->maint_service_h_at_reset);
    nvs_get_u16(h, "m_cln_th",  &cfg->maint_cleaning_starts_threshold);
    nvs_get_u16(h, "m_cln_r",   &cfg->maint_cleaning_starts_at_reset);
    if (nvs_get_u8(h, "safe_next", &u8) == ESP_OK) cfg->safe_mode_next_boot = (u8 != 0);
    /* Sans la clé : un module déjà provisionné vient d'une version sans lecture
     * seule et garde ses commandes ; un module neuf suit le type (AUTO). Une clé
     * illisible ou hors des valeurs connues laisse la lecture seule active. */
    {
        uint8_t ro = 0;
        const esp_err_t ro_err = nvs_get_u8(h, KEY_READ_ONLY, &ro);
        const read_only_stored_t ro_stored = ro_err == ESP_OK ? READ_ONLY_STORED_OK
            : ro_err == ESP_ERR_NVS_NOT_FOUND ? READ_ONLY_STORED_MISSING : READ_ONLY_STORED_UNREADABLE;
        cfg->read_only_mode = (uint8_t)read_only_mode_load(ro_stored, ro, cfg->provisioned);
    }
#ifdef TARGET_BLACKLABEL
    {
        size_t sz;
        sz = sizeof(cfg->tc2_username);
        nvs_get_str(h, "tc2_user", cfg->tc2_username, &sz);
        sz = sizeof(cfg->tc2_password);
        nvs_get_str(h, "tc2_pwd",  cfg->tc2_password, &sz);
        sz = sizeof(cfg->tc2_stove_id);
        nvs_get_str(h, "tc2_sid",  cfg->tc2_stove_id, &sz);
        sz = sizeof(cfg->tc2_stove_model);
        nvs_get_str(h, "tc2_smod", cfg->tc2_stove_model, &sz);
    }
#endif
    /* Read stove specs */
    #define GET_FLOAT(key, dst) do { \
        uint32_t v; if (nvs_get_u32(h, key, &v) == ESP_OK) memcpy(&(dst), &v, 4); \
    } while(0)
    GET_FLOAT("st_nom", cfg->stove_nominal_power_kw);
    GET_FLOAT("st_min", cfg->stove_min_power_kw);
    GET_FLOAT("st_eff", cfg->stove_efficiency_pct);
    GET_FLOAT("pl_cal", cfg->pellet_calorific_kwh_kg);
    #undef GET_FLOAT

    /* Recalcule consommations dérivées */
    if (cfg->stove_efficiency_pct > 0.01f && cfg->pellet_calorific_kwh_kg > 0.01f) {
        float factor = 1.0f / ((cfg->stove_efficiency_pct / 100.0f) * cfg->pellet_calorific_kwh_kg);
        cfg->pellet_consumption_p1 = cfg->stove_min_power_kw * factor;
        cfg->pellet_consumption_p5 = cfg->stove_nominal_power_kw * factor;
        float step = (cfg->pellet_consumption_p5 - cfg->pellet_consumption_p1) / 4.0f;
        cfg->pellet_consumption_p2 = cfg->pellet_consumption_p1 + step;
        cfg->pellet_consumption_p3 = cfg->pellet_consumption_p1 + step * 2;
        cfg->pellet_consumption_p4 = cfg->pellet_consumption_p1 + step * 3;
    }

    nvs_close(h);
    return ESP_OK;
}

/* Le WiFi depose par le launcher ISNO : contrat du launcher (son isno_core/wifi_share.h,
 * decrit dans son docs/WIFI-PARTAGE.md). Ces trois noms en sont la copie, ce sont des
 * valeurs sur le fil. Bornes du 802.11 : SSID de 1 a 32 octets, clef de 8 a 64. */
#define LAUNCHER_WIFI_NS       "isno_wifi"
#define LAUNCHER_WIFI_KEY_SSID "ssid"
#define LAUNCHER_WIFI_KEY_PASS "pass"
#define LAUNCHER_SSID_BUF      33
#define LAUNCHER_PASS_BUF      65
#define LAUNCHER_PASS_MIN      8

bool config_nvs_adopt_launcher_wifi(app_config_t *cfg)
{
    if (cfg == NULL || cfg->provisioned) {
        return false;   /* le module a son reseau : il prime */
    }

    char ssid[LAUNCHER_SSID_BUF] = "", pass[LAUNCHER_PASS_BUF] = "";
    nvs_handle_t src;
    if (nvs_open(LAUNCHER_WIFI_NS, NVS_READONLY, &src) != ESP_OK) {
        return false;   /* pas de launcher sur cette carte */
    }
    size_t ls = sizeof ssid, lp = sizeof pass;
    /* Une valeur plus longue que le tampon rend une erreur : refusee, jamais tronquee. */
    bool ok = nvs_get_str(src, LAUNCHER_WIFI_KEY_SSID, ssid, &ls) == ESP_OK && ssid[0] != '\0';
    if (ok && nvs_get_str(src, LAUNCHER_WIFI_KEY_PASS, pass, &lp) != ESP_OK) {
        ok = false;     /* clef absente ou hors bornes : le depot est incomplet */
    }
    nvs_close(src);
    size_t plen = strlen(pass);
    if (!ok || (plen != 0 && plen < LAUNCHER_PASS_MIN)) {
        return false;
    }

    if (!config_nvs_adopt_wifi(cfg, ssid, pass)) {
        return false;
    }
    ESP_LOGI(TAG, "reseau repris du launcher ISNO");   /* jamais le nom ni la clef */
    return true;
}

bool config_nvs_card_code(char *out, size_t cap)
{
    if (out == NULL || cap == 0) return false;
    out[0] = '\0';
    nvs_handle_t h;
    if (nvs_open(CARD_CODE_NVS_NS, NVS_READONLY, &h) != ESP_OK) return false;
    size_t len = cap;
    const bool ok = nvs_get_str(h, CARD_CODE_NVS_KEY, out, &len) == ESP_OK && card_code_valid(out);
    nvs_close(h);
    if (!ok) out[0] = '\0';
    return ok;
}

bool config_nvs_adopt_wifi(app_config_t *cfg, const char *ssid, const char *pass)
{
    /* On travaille sur une copie : `cfg` ne change que si l'enregistrement a tenu, sinon
     * le reseau servirait ce demarrage-ci puis serait redemande au suivant. */
    static app_config_t next;   /* ~1 Ko : hors de la pile de la tache principale */
    next = *cfg;
    strlcpy(next.wifi_ssid, ssid, sizeof(next.wifi_ssid));
    strlcpy(next.wifi_password, pass, sizeof(next.wifi_password));
    next.provisioned = true;   /* sans ce drapeau, main.c ignore le reseau */
    if (config_nvs_save(&next) != ESP_OK) {
        return false;
    }
    *cfg = next;
    return true;
}

esp_err_t config_nvs_save(const app_config_t *cfg)
{
    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &h);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "nvs_open rw failed: %s", esp_err_to_name(err));
        return err;
    }

    nvs_set_u8(h, KEY_PROVISIONED, cfg->provisioned ? 1 : 0);
    nvs_set_str(h, KEY_WIFI_SSID, cfg->wifi_ssid);
    nvs_set_str(h, KEY_WIFI_PWD, cfg->wifi_password);
    nvs_set_str(h, KEY_MQTT_HOST, cfg->mqtt_host);
    nvs_set_u16(h, KEY_MQTT_PORT, cfg->mqtt_port);
    nvs_set_str(h, KEY_MQTT_USER, cfg->mqtt_username);
    nvs_set_str(h, KEY_MQTT_PWD, cfg->mqtt_password);
    nvs_set_str(h, KEY_MQTT_PREFIX, cfg->mqtt_topic_prefix);
    nvs_set_u8(h, KEY_MQTT_TLS, cfg->mqtt_use_tls ? 1 : 0);
    nvs_set_i32(h, KEY_STOVE_TYPE, (int32_t)cfg->stove_type);
    nvs_set_str(h, KEY_STOVE_NAME, cfg->stove_name);
    nvs_set_u8(h, KEY_HA_DISCOVERY, cfg->ha_discovery_enabled ? 1 : 0);
    nvs_set_u8(h, KEY_HA_LANG, cfg->ha_lang);
    nvs_set_u16(h, KEY_PUBLISH_INTERVAL, cfg->publish_interval_ms);
    nvs_set_u32(h, "mn_baud",  cfg->mn_baud_rate);
    nvs_set_u8 (h, "mn_stopb", cfg->mn_stop_bits);

    /* Pellet config */
    #define SET_FLOAT(key, val) do { \
        uint32_t v; memcpy(&v, &(val), 4); nvs_set_u32(h, key, v); \
    } while(0)
    SET_FLOAT("pl_tank", cfg->pellet_tank_capacity_kg);
    SET_FLOAT("pl_c1",   cfg->pellet_consumption_p1);
    SET_FLOAT("pl_c2",   cfg->pellet_consumption_p2);
    SET_FLOAT("pl_c3",   cfg->pellet_consumption_p3);
    SET_FLOAT("pl_c4",   cfg->pellet_consumption_p4);
    SET_FLOAT("pl_c5",   cfg->pellet_consumption_p5);
    SET_FLOAT("pl_ssz",  cfg->pellet_sack_size_kg);
    SET_FLOAT("pl_prc",  cfg->pellet_price_per_sack_eur);
    #undef SET_FLOAT
    nvs_set_u16(h, "pl_wd", cfg->pellet_winter_days);
    nvs_set_u16(h, "pl_rh1", cfg->pellet_refill_h_p1);
    nvs_set_u16(h, "pl_rh2", cfg->pellet_refill_h_p2);
    nvs_set_u16(h, "pl_rh3", cfg->pellet_refill_h_p3);
    nvs_set_u16(h, "pl_rh4", cfg->pellet_refill_h_p4);
    nvs_set_u16(h, "pl_rh5", cfg->pellet_refill_h_p5);
    nvs_set_u16(h, "pl_sht", cfg->pellet_service_h_tot);
    nvs_set_u32(h, "pl_sep", cfg->pellet_service_epoch);
    nvs_set_u8 (h, "cloud_en", cfg->cloud_enabled ? 1 : 0);
    nvs_set_u16(h, "m_svc_th", cfg->maint_service_h_threshold);
    nvs_set_u16(h, "m_svc_r",  cfg->maint_service_h_at_reset);
    nvs_set_u16(h, "m_cln_th", cfg->maint_cleaning_starts_threshold);
    nvs_set_u16(h, "m_cln_r",  cfg->maint_cleaning_starts_at_reset);
    nvs_set_u8 (h, "safe_next", cfg->safe_mode_next_boot ? 1 : 0);
    /* La lecture seule protège le poêle : son écriture ratée n'est jamais un
     * succès, sinon le réglage annoncé enregistré reviendrait au redémarrage. */
    const esp_err_t ro_err = nvs_set_u8(h, KEY_READ_ONLY, cfg->read_only_mode);
#ifdef TARGET_BLACKLABEL
    nvs_set_str(h, "tc2_user", cfg->tc2_username);
    nvs_set_str(h, "tc2_pwd",  cfg->tc2_password);
    nvs_set_str(h, "tc2_sid",  cfg->tc2_stove_id);
    nvs_set_str(h, "tc2_smod", cfg->tc2_stove_model);
#endif
    /* Stove specs */
    #define SETF(k, val) do { uint32_t v; memcpy(&v, &(val), 4); nvs_set_u32(h, k, v); } while(0)
    SETF("st_nom", cfg->stove_nominal_power_kw);
    SETF("st_min", cfg->stove_min_power_kw);
    SETF("st_eff", cfg->stove_efficiency_pct);
    SETF("pl_cal", cfg->pellet_calorific_kwh_kg);
    #undef SETF

    err = nvs_commit(h);
    nvs_close(h);
    if (ro_err != ESP_OK) {
        ESP_LOGE(TAG, "read-only setting not saved: %s", esp_err_to_name(ro_err));
        return ro_err;
    }
    return err;
}

esp_err_t config_nvs_reset(void)
{
    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &h);
    if (err != ESP_OK) {
        return err;
    }
    nvs_erase_all(h);
    err = nvs_commit(h);
    nvs_close(h);
    return err;
}

#ifdef TARGET_BLACKLABEL

/* Original Extraflame partition/namespaces (=reverse engineered from dump) */
#define SECRET_PARTITION    "secret1"
#define SECRET_NS_PRODUCT   "product"     /* secure_code, stove_model */
#define SECRET_NS_COLLAUDO  "collaudo"    /* matricola (=serial number) */

/* Read one string key from a namespace of the secret1 partition.
 * Leaves *out as empty string if the key is missing/blank. */
static void secret_get_str(const char *ns, const char *key, char *out, size_t out_len)
{
    if (!out || out_len == 0) {
        return;
    }
    out[0] = '\0';

    nvs_handle_t h;
    esp_err_t err = nvs_open_from_partition(SECRET_PARTITION, ns, NVS_READONLY, &h);
    if (err != ESP_OK) {
        ESP_LOGD(TAG, "secret1: open ns '%s' failed: %s", ns, esp_err_to_name(err));
        return;
    }

    size_t len = out_len;
    err = nvs_get_str(h, key, out, &len);
    if (err != ESP_OK) {
        out[0] = '\0';   /* keep empty on NOT_FOUND / errors */
        ESP_LOGD(TAG, "secret1: key '%s/%s' not read: %s", ns, key, esp_err_to_name(err));
    }
    nvs_close(h);
}

esp_err_t config_nvs_read_stove_secrets(char *secure_code, size_t secure_code_len,
                                        char *stove_model, size_t stove_model_len,
                                        char *matricola,   size_t matricola_len)
{
    /* Mount the preserved Extraflame partition as a secondary NVS store. */
    esp_err_t err = nvs_flash_init_partition(SECRET_PARTITION);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "secret1 partition not available: %s", esp_err_to_name(err));
        return err;
    }

    secret_get_str(SECRET_NS_PRODUCT,  "secure_code", secure_code, secure_code_len);
    secret_get_str(SECRET_NS_PRODUCT,  "stove_model", stove_model, stove_model_len);
    secret_get_str(SECRET_NS_COLLAUDO, "matricola",   matricola,   matricola_len);

    nvs_flash_deinit_partition(SECRET_PARTITION);
    return ESP_OK;
}

#endif /* TARGET_BLACKLABEL */
