/**
 * openextraflame - HTTP server
 *
 * Endpoints:
 *  GET  /            -> index.html
 *  GET  /style.css   -> style.css
 *  GET  /app.js      -> app.js (interface Vue, ui/)
 *  GET  /ap.json     -> Wi-Fi scan results
 *  GET  /status.json -> Wi-Fi + MQTT + stove status
 *  GET  /config.json -> current config
 *  POST /config.json -> update config
 *  POST /connect.json -> connect to Wi-Fi (=triggers reboot to STA)
 *  POST /reboot      -> reboot module
 *  POST /factory     -> factory reset NVS
 */

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>
#include <sys/param.h>   /* for MIN() macro */
#include "web_ui.h"
#include "click.h"
#include "hardware_config.h"   /* TARGET_NAME, OTA_ASSET_NAME (boards/<carte>.json) */
#include "wifi_bridge.h"
#include "mqtt_bridge.h"
#include "cloud_bridge.h"
#include "micronova.h"
#include "duct.h"
#include "bus_scan.h"
#include "collect_run.h"
#include "read_only.h"
#include "ha_text.h"
#include "ota.h"
#include "launcher_update.h"
#include "log_ring.h"
#include "alarm_history.h"
#include "params_diff.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "nvs.h"
#include "esp_sleep.h"
#include "esp_http_server.h"
#include "esp_app_desc.h"
#include "esp_wifi.h"
#include "cJSON.h"

/* Interface embarquee COMPRESSEE (gzip) : construite depuis ui/ (Vue + Vite, tools/build_ui.sh), compressee a la
 * configuration par tools/gzip_web.py (EMBED_FILES du CMakeLists). Envoyee telle quelle, le navigateur decompresse. */
extern const uint8_t index_html_start[] asm("_binary_index_html_gz_start");
extern const uint8_t index_html_end[]   asm("_binary_index_html_gz_end");
extern const uint8_t style_css_start[]  asm("_binary_style_css_gz_start");
extern const uint8_t style_css_end[]    asm("_binary_style_css_gz_end");
extern const uint8_t app_js_start[]     asm("_binary_app_js_gz_start");
extern const uint8_t app_js_end[]       asm("_binary_app_js_gz_end");

static const char *TAG = "WEB";
static app_config_t *g_cfg = NULL;

/* Les reponses dynamiques (statut, debug...) ne se gardent jamais en cache. */
#define SET_NO_CACHE(req) httpd_resp_set_hdr(req, "Cache-Control", "no-store, must-revalidate")

/* Un fichier de l'interface, en gzip. ETag = empreinte du firmware (app_elf_sha256) : tant qu'il ne change pas, la
 * revalidation (no-cache) recoit un 304 sans corps au lieu de toute l'interface ; apres une OTA, l'empreinte change
 * et la nouvelle interface arrive. EMBED_FILES n'ajoute pas de zero final : la taille est end - start. */
static esp_err_t send_asset(httpd_req_t *req, const char *type, const uint8_t *start, const uint8_t *end)
{
    char etag[19], inm[24];
    const uint8_t *h = esp_app_get_description()->app_elf_sha256;
    etag[0] = '"';
    for (int i = 0; i < 8; i++) snprintf(etag + 1 + 2 * i, 3, "%02x", h[i]);
    etag[17] = '"'; etag[18] = 0;
    httpd_resp_set_hdr(req, "Cache-Control", "no-cache");
    httpd_resp_set_hdr(req, "ETag", etag);
    /* Le type AVANT le 304 : le navigateur reprend les en-tetes du 304 dans son cache, et un text/html par defaut
     * sur /app.js ferait refuser le module JavaScript (page blanche a la revisite, revue Codex). */
    httpd_resp_set_type(req, type);
    if (httpd_req_get_hdr_value_str(req, "If-None-Match", inm, sizeof(inm)) == ESP_OK && !strcmp(inm, etag)) {
        httpd_resp_set_status(req, "304 Not Modified");
        return httpd_resp_send(req, NULL, 0);
    }
    httpd_resp_set_hdr(req, "Content-Encoding", "gzip");
    return httpd_resp_send(req, (const char *)start, end - start);
}

static esp_err_t handle_index(httpd_req_t *req)
{
    return send_asset(req, "text/html; charset=utf-8", index_html_start, index_html_end);
}

static esp_err_t handle_css(httpd_req_t *req)
{
    return send_asset(req, "text/css", style_css_start, style_css_end);
}

static esp_err_t handle_js(httpd_req_t *req)
{
    return send_asset(req, "application/javascript", app_js_start, app_js_end);
}

static esp_err_t handle_ap_json(httpd_req_t *req)
{
    char *json = wifi_bridge_scan_json();
    httpd_resp_set_type(req, "application/json");
    if (!json) {                              /* scan/alloc failed -> don't strlen(NULL) */
        return httpd_resp_sendstr(req, "[]");
    }
    httpd_resp_send(req, json, strlen(json));
    free(json);
    return ESP_OK;
}

/* Refus d'une écriture en lecture seule (mn_read_only) : 403 et la raison. */
static esp_err_t send_read_only(httpd_req_t *req)
{
    httpd_resp_set_status(req, "403 Forbidden");
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_sendstr(req, "{\"ok\":false,\"error\":\"read only: the module writes nothing to the stove\"}");
}

static esp_err_t handle_stove_cmd(httpd_req_t *req)
{
    /* Extract command from URL after /api/stove/ */
    const char *cmd = req->uri + strlen("/api/stove/");
    /* Les bornes vivent dans micronova.c : ici on ne fait que router. */
    esp_err_t r;
    if (strcmp(cmd, "on") == 0)               r = mn_turn_on();
    else if (strcmp(cmd, "off") == 0)         r = mn_turn_off();
    else if (strcmp(cmd, "reset_alarm") == 0) r = mn_clear_alarm();
    else if (strncmp(cmd, "setpoint/", 9) == 0) r = mn_set_setpoint(atoi(cmd + 9));
    else if (strncmp(cmd, "power/", 6) == 0)    r = mn_set_power(atoi(cmd + 6));
    else if (strncmp(cmd, "fan/", 4) == 0 || strncmp(cmd, "duct_setpoint/", 14) == 0) {
        duct_cmd_t dc;
        if (!duct_cmd_parse(cmd, &dc)) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "malformed command");
        r = dc.kind == DUCT_CMD_FAN_MODE ? mn_set_fan_mode((duct_fan_t)dc.target, dc.value)
                                         : mn_set_duct_setpoint(dc.target, dc.value);
        if (dc.kind == DUCT_CMD_SETPOINT && r == ESP_ERR_INVALID_STATE) {
            /* Consigne de canalisation sans sonde lue : la télécommande ne l'offre pas non plus. */
            httpd_resp_set_status(req, "409 Conflict");
            httpd_resp_set_type(req, "application/json");
            return httpd_resp_sendstr(req, "{\"ok\":false,\"error\":\"no duct probe read: the stove offers no duct setpoint\"}");
        }
    }
    else return httpd_resp_send_404(req);
    if (r == ESP_ERR_NOT_ALLOWED) return send_read_only(req);
    if (r == ESP_ERR_NOT_SUPPORTED) {
        httpd_resp_set_status(req, "409 Conflict");
        httpd_resp_set_type(req, "application/json");
        return httpd_resp_sendstr(req, "{\"ok\":false,\"error\":\"not supported by this stove type\"}");
    }
    if (r == ESP_ERR_INVALID_STATE) {
        /* Refus lié à l'état du poêle (alarme, bus hors ligne), pas à la valeur. */
        httpd_resp_set_status(req, "409 Conflict");
        httpd_resp_set_type(req, "application/json");
        return httpd_resp_sendstr(req, "{\"ok\":false,\"error\":\"refused by the module: alarm, shutdown in progress or unknown stove state\"}");
    }
    if (r != ESP_OK) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "value out of range");
    return httpd_resp_send(req, "{\"ok\":true}", 11);
}

extern EventGroupHandle_t app_event_group;
extern const int MQTT_CONNECTED_BIT;

static esp_err_t handle_status_json(httpd_req_t *req)
{
    mn_stove_state_snapshot_t s;
    mn_get_snapshot(&s);

    cJSON *o = cJSON_CreateObject();
    char *wifi_json = wifi_bridge_status_json();
    cJSON *wifi = cJSON_Parse(wifi_json);
    cJSON_AddItemToObject(o, "wifi", wifi);
    free(wifi_json);

    cJSON *mqtt = cJSON_CreateObject();
    EventBits_t bits = xEventGroupGetBits(app_event_group);
    cJSON_AddBoolToObject(mqtt, "connected", (bits & MQTT_CONNECTED_BIT) != 0);
    cJSON_AddItemToObject(o, "mqtt", mqtt);

    /* Heure du module (UTC, SNTP) ; 0 tant qu'elle n'est pas synchronisée. */
    {
        time_t now = 0;
        time(&now);
        cJSON_AddNumberToObject(o, "time_epoch", now > 1700000000 ? (double)now : 0);
    }

    cJSON *stove = cJSON_CreateObject();
    cJSON_AddBoolToObject(stove, "online", s.online);
    cJSON_AddNumberToObject(stove, "state", s.state);
    cJSON_AddStringToObject(stove, "state_label", mn_state_label(s.state));
    cJSON_AddNumberToObject(stove, "power", s.power_level);
    /* Bornes de la puissance demandee : la page construit son choix sur elles. */
    cJSON_AddNumberToObject(stove, "power_min", MN_POWER_MIN);
    cJSON_AddNumberToObject(stove, "power_max", MN_POWER_MAX);
    cJSON_AddNumberToObject(stove, "setpoint", s.set_temperature);
    /* Bornes de la consigne : celles du type de poêle choisi ; la page les
     * lit ici, elle ne les recopie pas. 0/0 = consigne non réglable. */
    const stove_map_t *map = mn_stove_map();
    cJSON_AddNumberToObject(stove, "setpoint_min", map->amb_min);
    cJSON_AddNumberToObject(stove, "setpoint_max", map->amb_max);
    /* Consigne réglable pour ce type (I_CALD n'en a pas) : la page la retire
     * sinon, comme l'entité Home Assistant. */
    cJSON_AddBoolToObject(stove, "setpoint_settable", mn_setpoint_settable());
    /* Lecture seule (discussion #64) : la page n'offre alors aucune commande ni réglage. */
    cJSON_AddBoolToObject(stove, "read_only", mn_read_only());
    /* Les commandes qui écriraient quelque chose maintenant, décidées par
     * stove_plan comme à l'exécution : la page n'active que celles-là. Les
     * clés sont les fins de route /api/stove/<commande>. « off » reste
     * toujours offert par le registre de commande (PR #13, revue Codex) :
     * 0xAA est sans danger, et la page ne relit l'état que toutes les 5 s,
     * elle ne doit pas cacher l'arrêt d'un allumage qu'elle ne voit pas
     * encore. Par le registre d'état, seulement quand il écrirait. */
    cJSON *commands = cJSON_CreateObject();
    cJSON_AddBoolToObject(commands, "on",          mn_command_would_write(STOVE_REQUEST_ON));
    cJSON_AddBoolToObject(commands, "off",         map->switching.method == STOVE_SWITCH_MANAGED_REGISTER
                                                   || mn_command_would_write(STOVE_REQUEST_OFF));
    cJSON_AddBoolToObject(commands, "reset_alarm", mn_command_would_write(STOVE_REQUEST_CLEAR_ALARM));
    cJSON_AddItemToObject(stove, "commands", commands);
    /* Programmes horaires déclarés pour ce type (mn_chrono_supported) : la page les retire sinon. */
    cJSON_AddBoolToObject(stove, "chrono_supported", mn_chrono_supported());
    /* Bornes de la consigne d'un programme horaire (eau sur chaudière et hydros). */
    cJSON_AddNumberToObject(stove, "chrono_temp_min", map->chrono_min);
    cJSON_AddNumberToObject(stove, "chrono_temp_max", map->chrono_max);
    /* Chronos des canaux de ventilation (0 à 2) : la page ajoute leurs onglets. */
    cJSON_AddNumberToObject(stove, "chrono_ducts", mn_chrono_ducts());
    cJSON_AddNumberToObject(stove, "hours_total",  s.hours_total);
    cJSON_AddNumberToObject(stove, "starts_total", s.starts_total);
    cJSON_AddNumberToObject(stove, "hours_p1", s.hours_p1);
    cJSON_AddNumberToObject(stove, "hours_p2", s.hours_p2);
    cJSON_AddNumberToObject(stove, "hours_p3", s.hours_p3);
    cJSON_AddNumberToObject(stove, "hours_p4", s.hours_p4);
    cJSON_AddNumberToObject(stove, "hours_p5", s.hours_p5);
    cJSON_AddNumberToObject(stove, "pellets_total_kg",      s.pellets_total_kg);
    cJSON_AddNumberToObject(stove, "pellets_since_refill_kg", s.pellets_since_refill_kg);
    cJSON_AddNumberToObject(stove, "pellets_remaining_kg",  s.pellets_remaining_kg);
    cJSON_AddNumberToObject(stove, "pellets_cost_lifetime_eur", s.pellets_cost_lifetime_eur);
    cJSON_AddNumberToObject(stove, "power_real", s.power_real);
    cJSON_AddStringToObject(stove, "stove_type", mn_stove_type_name(s.stove_type));
    cJSON_AddStringToObject(stove, "stove_model", mn_get_stove_model());
    cJSON_AddStringToObject(stove, "matricola",   mn_get_stove_matricola());
    cJSON_AddNumberToObject(stove, "t_ambient", s.t_ambient);
    cJSON_AddNumberToObject(stove, "t_smoke", s.t_smoke);
    /* Compteurs maintenance + diag data-driven */
    cJSON_AddNumberToObject(stove, "hours_since_service",  s.hours_since_service);
    cJSON_AddNumberToObject(stove, "hours_before_service", s.hours_before_service);
    cJSON_AddNumberToObject(stove, "starts_since_cleaning", s.starts_since_cleaning);
    cJSON_AddNumberToObject(stove, "starts_before_cleaning", s.starts_before_cleaning);
    cJSON_AddNumberToObject(stove, "alarm_code",           s.alarm_code);
    cJSON_AddNumberToObject(stove, "modulation",           s.modulation);
    /* Type choisi, sa table, et les registres propres à ce type. */
    char *model_json = mn_stove_extra_json();
    if (model_json) {
        cJSON *model = cJSON_Parse(model_json);
        if (model) cJSON_AddItemToObject(stove, "model", model);
        free(model_json);
    }
    cJSON_AddItemToObject(o, "stove", stove);

    char *out = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_send(req, out, strlen(out));
    free(out);
    return ESP_OK;
}

static esp_err_t handle_config_get(httpd_req_t *req)
{
    cJSON *o = cJSON_CreateObject();
    cJSON_AddBoolToObject(o,   "provisioned",  g_cfg->provisioned);
    cJSON_AddBoolToObject(o,   "click_available", click_available());
    cJSON_AddStringToObject(o, "wifi_ssid",    g_cfg->wifi_ssid);
    /* Never echo the passwords themselves, but flag whether they exist so
     * the UI can render 'already set, leave blank to keep' instead of an
     * empty field the user thinks he must retype. */
    cJSON_AddBoolToObject(o,   "wifi_password_set", g_cfg->wifi_password[0] != '\0');
    cJSON_AddBoolToObject(o,   "mqtt_password_set", g_cfg->mqtt_password[0] != '\0');
    cJSON_AddBoolToObject(o,   "mqtt_user_set",     g_cfg->mqtt_username[0] != '\0');
    cJSON_AddStringToObject(o, "mqtt_host",    g_cfg->mqtt_host);
    cJSON_AddNumberToObject(o, "mqtt_port",    g_cfg->mqtt_port);
    cJSON_AddStringToObject(o, "mqtt_user",    g_cfg->mqtt_username);
    cJSON_AddStringToObject(o, "mqtt_prefix",  g_cfg->mqtt_topic_prefix);
    cJSON_AddBoolToObject(o,   "mqtt_tls",     g_cfg->mqtt_use_tls);
    cJSON_AddNumberToObject(o, "stove_type",   g_cfg->stove_type);
    cJSON_AddNumberToObject(o, "read_only_mode", g_cfg->read_only_mode);
    /* Les types de poêle et leurs modèles commerciaux (stove_map.c), pour le
     * choix dans la page, et le type retenu sans choix. La page ne recopie
     * aucune de ces listes. */
    {
        cJSON *types = cJSON_CreateArray();
        for (int t = 0; t <= 0xFF; t++) {
            if (!stove_map_type_valid(t)) continue;
            const stove_map_t *m = stove_map_get((stove_type_t)t);
            cJSON *e = cJSON_CreateObject();
            cJSON_AddNumberToObject(e, "id", t);
            cJSON_AddStringToObject(e, "name", m->name);
            cJSON_AddStringToObject(e, "status", stove_map_status_name(m->status));
            cJSON *models = cJSON_CreateArray();
            for (const char *const *n = m->models; n && *n; n++) cJSON_AddItemToArray(models, cJSON_CreateString(*n));
            cJSON_AddItemToObject(e, "models", models);
            cJSON_AddItemToArray(types, e);
        }
        cJSON_AddItemToObject(o, "stove_types", types);
        cJSON_AddStringToObject(o, "stove_type_default", stove_map_get((stove_type_t)0)->name);
    }
    cJSON_AddStringToObject(o, "stove_name",   g_cfg->stove_name);
    cJSON_AddBoolToObject(o,   "ha_discovery", g_cfg->ha_discovery_enabled);
    cJSON_AddNumberToObject(o, "ha_lang",      g_cfg->ha_lang);
    cJSON_AddNumberToObject(o, "publish_interval_ms", g_cfg->publish_interval_ms);
    cJSON_AddBoolToObject(o,   "cloud_enabled", g_cfg->cloud_enabled);
    /* Le pont cloud suit le PROFIL (carte d'origine seulement), pas l'id de la carte :
     * la page le reçoit tel quel au lieu de le déduire de "target". */
#ifdef TARGET_BLACKLABEL
    cJSON_AddBoolToObject(o,   "cloud_supported", true);
#else
    cJSON_AddBoolToObject(o,   "cloud_supported", false);
#endif
#ifdef TARGET_BLACKLABEL
    cJSON_AddStringToObject(o, "tc2_username",   g_cfg->tc2_username);
    /* password non renvoyé (=indicateur si présent) */
    cJSON_AddBoolToObject(o,   "tc2_password_set", g_cfg->tc2_password[0] != '\0');
    cJSON_AddStringToObject(o, "tc2_stove_id",   g_cfg->tc2_stove_id);
    cJSON_AddStringToObject(o, "tc2_stove_model", g_cfg->tc2_stove_model);
#endif

    /* Pellet config */
    cJSON *pl = cJSON_CreateObject();
    cJSON_AddNumberToObject(pl, "tank_capacity_kg", g_cfg->pellet_tank_capacity_kg);
    cJSON_AddNumberToObject(pl, "consumption_p1",   g_cfg->pellet_consumption_p1);
    cJSON_AddNumberToObject(pl, "consumption_p2",   g_cfg->pellet_consumption_p2);
    cJSON_AddNumberToObject(pl, "consumption_p3",   g_cfg->pellet_consumption_p3);
    cJSON_AddNumberToObject(pl, "consumption_p4",   g_cfg->pellet_consumption_p4);
    cJSON_AddNumberToObject(pl, "consumption_p5",   g_cfg->pellet_consumption_p5);
    cJSON_AddNumberToObject(pl, "sack_size_kg",     g_cfg->pellet_sack_size_kg);
    cJSON_AddNumberToObject(pl, "price_per_sack",   g_cfg->pellet_price_per_sack_eur);
    cJSON_AddNumberToObject(pl, "winter_days",      g_cfg->pellet_winter_days);
    cJSON_AddNumberToObject(pl, "stove_nominal_kw", g_cfg->stove_nominal_power_kw);
    cJSON_AddNumberToObject(pl, "stove_min_kw",     g_cfg->stove_min_power_kw);
    cJSON_AddNumberToObject(pl, "stove_efficiency", g_cfg->stove_efficiency_pct);
    cJSON_AddNumberToObject(pl, "pellet_calorific", g_cfg->pellet_calorific_kwh_kg);
    cJSON_AddItemToObject(o, "pellet", pl);

    /* Guardian mode (=only meaningful on Blacklabel target) */
#ifdef TARGET_BLACKLABEL
    cJSON_AddBoolToObject(o,   "guardian_supported", true);
    cJSON_AddBoolToObject(o,   "guardian_enabled",   g_cfg->guardian_enabled);
    cJSON_AddStringToObject(o, "guardian_url",       g_cfg->guardian_archive_url);
    cJSON_AddNumberToObject(o, "guardian_action",    g_cfg->guardian_action_mode);
#else
    cJSON_AddBoolToObject(o,   "guardian_supported", false);
#endif

    /* Firmware version from app descriptor */
    const esp_app_desc_t *desc = esp_app_get_description();
    cJSON_AddStringToObject(o, "version", desc ? desc->version : "unknown");
    cJSON_AddStringToObject(o, "idf_version", desc ? desc->idf_ver : "unknown");
    /* La carte déclarée (l'id de boards/<carte>.json), et l'image publiée pour ELLE.
     * Le navigateur ne déduit pas l'image de la cible : il reçoit son nom. Une carte
     * d'appoint n'est pas « external » par défaut (external-opto n'a ni le même
     * brochage ni les mêmes lignes), et une carte sans image dans une version ne s'en
     * voit proposer aucune. */
    cJSON_AddStringToObject(o, "target", TARGET_NAME);
    cJSON_AddStringToObject(o, "ota_asset", OTA_ASSET_NAME);
    cJSON_AddBoolToObject(o, "ota_by_launcher", ota_by_launcher());   /* la page OTA renvoie alors au launcher */
    cJSON_AddBoolToObject(o, "launcher_update", launcher_update_offered());   /* et lui confie la mise à jour, s'il sait la faire */
    char *out = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_send(req, out, strlen(out));
    free(out);
    return ESP_OK;
}

static esp_err_t read_body(httpd_req_t *req, char *buf, size_t buf_len)
{
    int total = 0;
    int remaining = req->content_len;
    while (remaining > 0 && total < (int)buf_len - 1) {
        int r = httpd_req_recv(req, buf + total,
                                MIN(remaining, (int)(buf_len - 1 - total)));
        if (r <= 0) return ESP_FAIL;
        total += r;
        remaining -= r;
    }
    buf[total] = '\0';
    return ESP_OK;
}

static esp_err_t handle_config_post(httpd_req_t *req)
{
    char buf[1024];
    if (read_body(req, buf, sizeof(buf)) != ESP_OK) {
        return httpd_resp_send_500(req);
    }
    cJSON *o = cJSON_Parse(buf);
    if (!o) return httpd_resp_send_500(req);

#define GET_STR(k, dst) do { \
    cJSON *v = cJSON_GetObjectItem(o, k); \
    if (cJSON_IsString(v)) { \
        strncpy(dst, v->valuestring, sizeof(dst) - 1); \
        dst[sizeof(dst) - 1] = '\0';  /* strncpy leaves no \0 if src full-width */ \
    } \
} while(0)
/* Password fields: browsers do not autofill password inputs on POST
 * so a form submitted from any other tab (=Stove, MQTT, Advanced)
 * sends an empty string, which used to overwrite the stored Wi-Fi
 * / MQTT credentials. Skip empty strings for password fields. */
#define GET_STR_KEEP_EMPTY(k, dst) do { \
    cJSON *v = cJSON_GetObjectItem(o, k); \
    if (cJSON_IsString(v) && v->valuestring[0] != '\0') { \
        strncpy(dst, v->valuestring, sizeof(dst) - 1); \
        dst[sizeof(dst) - 1] = '\0'; \
    } \
} while(0)
#define GET_NUM(k, dst, cast) do { \
    cJSON *v = cJSON_GetObjectItem(o, k); \
    if (cJSON_IsNumber(v)) dst = (cast)v->valuedouble; \
} while(0)
#define GET_BOOL(k, dst) do { \
    cJSON *v = cJSON_GetObjectItem(o, k); \
    if (cJSON_IsBool(v)) dst = cJSON_IsTrue(v); \
} while(0)

    /* Identity fields (=SSID, broker, topic prefix, friendly name) use
     * KEEP_EMPTY too: a save from any tab must never wipe them by
     * accident. Users who genuinely want to clear a field can use the
     * Factory Reset button. mqtt_user stays with GET_STR because empty
     * is a legitimate value (=broker without auth). */
    GET_STR_KEEP_EMPTY("wifi_ssid",    g_cfg->wifi_ssid);
    GET_STR_KEEP_EMPTY("wifi_pwd",     g_cfg->wifi_password);
    GET_STR_KEEP_EMPTY("mqtt_host",    g_cfg->mqtt_host);
    GET_NUM("mqtt_port",               g_cfg->mqtt_port, uint16_t);
    GET_STR_KEEP_EMPTY("mqtt_user",    g_cfg->mqtt_username);
    GET_STR_KEEP_EMPTY("mqtt_pwd",     g_cfg->mqtt_password);
    GET_STR_KEEP_EMPTY("mqtt_prefix",  g_cfg->mqtt_topic_prefix);
    GET_BOOL("mqtt_tls",               g_cfg->mqtt_use_tls);
    /* Type de poêle choisi : 0 (aucun choix) ou un type connu, sinon ignoré.
     * Le changement est pris par la tâche bus au tour suivant (listes de
     * lecture reconstruites), sans redémarrage. */
    {
        cJSON *v = cJSON_GetObjectItem(o, "stove_type");
        if (cJSON_IsNumber(v) && (v->valueint == 0 || stove_map_type_valid(v->valueint)))
            g_cfg->stove_type = (stove_type_t)v->valueint;
    }
    GET_STR_KEEP_EMPTY("stove_name",   g_cfg->stove_name);
    /* Lecture seule : 0 auto, 1 active, 2 coupée (read_only_mode_t), sinon ignoré. */
    {
        cJSON *v = cJSON_GetObjectItem(o, "read_only_mode");
        if (cJSON_IsNumber(v) && v->valueint >= 0 && v->valueint < READ_ONLY_MODE_COUNT)
            g_cfg->read_only_mode = (uint8_t)v->valueint;
    }
    GET_BOOL("ha_discovery", g_cfg->ha_discovery_enabled);
    /* Langue des noms Home Assistant : 0 fr, 1 it, 2 en (ha_lang_t), sinon ignoré. */
    {
        cJSON *v = cJSON_GetObjectItem(o, "ha_lang");
        if (cJSON_IsNumber(v) && v->valueint >= 0 && v->valueint < HA_LANG_COUNT)
            g_cfg->ha_lang = (uint8_t)v->valueint;
    }
    GET_NUM("publish_interval_ms", g_cfg->publish_interval_ms, uint16_t);
    GET_BOOL("cloud_enabled", g_cfg->cloud_enabled);
#ifndef TARGET_BLACKLABEL
    /* Cloud non supporté sur TARGET_EXTERNAL — force off quel que soit le POST */
    g_cfg->cloud_enabled = false;
#endif
#ifdef TARGET_BLACKLABEL
    /* Skip empty strings pour TC2 aussi. Même problème que WiFi/MQTT :
     * si on POSTe depuis un autre onglet, ces champs arrivent vides et
     * effaceraient les creds stockés. */
    GET_STR_KEEP_EMPTY("tc2_username", g_cfg->tc2_username);
    GET_STR_KEEP_EMPTY("tc2_password", g_cfg->tc2_password);
    /* Invalider le cache seulement si un champ non-vide arrive
     * (=un vrai changement de creds, pas une soumission autre onglet). */
    {
        cJSON *vu = cJSON_GetObjectItem(o, "tc2_username");
        cJSON *vp = cJSON_GetObjectItem(o, "tc2_password");
        if ((cJSON_IsString(vu) && vu->valuestring[0]) ||
            (cJSON_IsString(vp) && vp->valuestring[0])) {
            g_cfg->tc2_stove_id[0]    = '\0';
            g_cfg->tc2_stove_model[0] = '\0';
        }
    }
#endif

    /* Pellet config (=nested object "pellet" pour clean UI) */
    cJSON *pl_in = cJSON_GetObjectItem(o, "pellet");
    if (cJSON_IsObject(pl_in)) {
        #define GET_F(k, dst) do { \
            cJSON *v = cJSON_GetObjectItem(pl_in, k); \
            if (cJSON_IsNumber(v)) dst = (float)v->valuedouble; \
        } while(0)
        GET_F("tank_capacity_kg",  g_cfg->pellet_tank_capacity_kg);
        GET_F("consumption_p1",    g_cfg->pellet_consumption_p1);
        GET_F("consumption_p2",    g_cfg->pellet_consumption_p2);
        GET_F("consumption_p3",    g_cfg->pellet_consumption_p3);
        GET_F("consumption_p4",    g_cfg->pellet_consumption_p4);
        GET_F("consumption_p5",    g_cfg->pellet_consumption_p5);
        GET_F("sack_size_kg",      g_cfg->pellet_sack_size_kg);
        GET_F("price_per_sack",    g_cfg->pellet_price_per_sack_eur);
        GET_F("stove_nominal_kw",  g_cfg->stove_nominal_power_kw);
        GET_F("stove_min_kw",      g_cfg->stove_min_power_kw);
        GET_F("stove_efficiency",  g_cfg->stove_efficiency_pct);
        GET_F("pellet_calorific",  g_cfg->pellet_calorific_kwh_kg);
        #undef GET_F
        cJSON *wd = cJSON_GetObjectItem(pl_in, "winter_days");
        if (cJSON_IsNumber(wd)) g_cfg->pellet_winter_days = (uint16_t)wd->valueint;
    }

    /* Provisioning done as soon as the user gave us a Wi-Fi SSID: MQTT can
     * be configured later from the same UI once the module is in STA mode.
     * Previously we required mqtt_host too, which trapped users who only
     * filled the Wi-Fi form and rebooted (=module fell back to SoftAP). */
    if (strlen(g_cfg->wifi_ssid) > 0) {
        g_cfg->provisioned = true;
    }

    cJSON_Delete(o);
    /* Un enregistrement raté n'est pas annoncé réussi : la page le dit, et
     * l'utilisateur sait que le réglage ne tiendra pas au redémarrage. */
    const esp_err_t saved = config_nvs_save(g_cfg);
    if (saved != ESP_OK) {
        httpd_resp_set_status(req, "500 Internal Server Error");
        httpd_resp_set_type(req, "application/json");
        return httpd_resp_sendstr(req, "{\"ok\":false,\"error\":\"settings not saved\"}");
    }
    return httpd_resp_send(req, "{\"ok\":true}", 11);
}

static esp_err_t handle_reboot(httpd_req_t *req)
{
    httpd_resp_send(req, "{\"ok\":true}", 11);
    vTaskDelay(pdMS_TO_TICKS(500));
    esp_restart();
    return ESP_OK;
}

static esp_err_t handle_factory(httpd_req_t *req)
{
    config_nvs_reset();
    click_forget_choice();
    httpd_resp_send(req, "{\"ok\":true,\"rebooting\":true}", 27);
    vTaskDelay(pdMS_TO_TICKS(500));
    esp_restart();
    return ESP_OK;
}

/* Refus d'une mise à jour sur une carte installée par ISNO Launcher (ota_by_launcher, ota.h). */
static const char OTA_LAUNCHER_REFUSAL[] = "les mises à jour de cette carte viennent d'ISNO Launcher";

/* POST /ota/upload : streamed firmware binary -> inactive OTA slot, then reboot */
static esp_err_t handle_ota_upload(httpd_req_t *req)
{
    int total = req->content_len;
    if (total <= 0) {
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "empty body");
    }
    if (ota_by_launcher()) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, OTA_LAUNCHER_REFUSAL);
    if (ota_upload_begin(total) != ESP_OK) {
        return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "ota begin failed");
    }

    /* Wi-Fi modem sleep would freeze the RX ring while the flash is being
     * written on ESP32 v1.0 => browser sees the connection go silent and
     * aborts. Force full-power for the OTA and restore afterwards. */
    wifi_ps_type_t saved_ps = WIFI_PS_MIN_MODEM;
    esp_wifi_get_ps(&saved_ps);
    esp_wifi_set_ps(WIFI_PS_NONE);

    /* Buffer on the heap, not on the stack: the httpd task's 4096-byte
     * stack is not enough to hold 1460 bytes + the SHA256 verification
     * context that esp_ota_end() will consume at the end of the upload
     * (=beta15 stack overflowed here). */
    char *buf = malloc(1460);
    if (!buf) {
        esp_wifi_set_ps(WIFI_PS_MIN_MODEM);
        ota_upload_abort();
        return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "malloc failed");
    }
    int remaining = total;
    int chunk_count = 0;
    esp_err_t result = ESP_OK;
    while (remaining > 0) {
        int r = httpd_req_recv(req, buf, MIN(remaining, 1460));
        if (r == HTTPD_SOCK_ERR_TIMEOUT) {
            /* Wi-Fi hiccup or browser pause; keep the OTA alive and retry
             * instead of failing the whole upload. Common on ESP32 v1.0
             * when a burst of flash writes stalls the RX task for >5s. */
            continue;
        }
        if (r <= 0) {
            result = ESP_FAIL;
            break;
        }
        if (ota_upload_data(buf, r) != ESP_OK) {
            result = ESP_FAIL;
            break;
        }
        remaining -= r;
        /* Yield to Wi-Fi driver every ~16 chunks (=~24KB) instead of every
         * chunk. Every-chunk yield added ~6s to a 900KB upload for no gain;
         * every 16 chunks is enough to let beacons + acks pass through. */
        if ((++chunk_count & 0x0F) == 0) {
            vTaskDelay(1);
        }
    }

    /* Restore original power-save mode before we return either way. */
    esp_wifi_set_ps(saved_ps);
    free(buf);

    if (result != ESP_OK) {
        ota_upload_abort();
        return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "upload failed");
    }
    /* Reply BEFORE finalizing: ota_upload_end() verifies + reboots on success. */
    httpd_resp_send(req, "{\"ok\":true}", 11);
    ota_upload_end();
    return ESP_OK;
}

/* POST /ota/rollback : boot the previous OTA slot and reboot */
static esp_err_t handle_ota_rollback(httpd_req_t *req)
{
    httpd_resp_send(req, "{\"ok\":true}", 11);
    vTaskDelay(pdMS_TO_TICKS(300));
    ota_rollback();
    return ESP_OK;
}

/* GET /mqtt/debug : quick introspection of what's actually stored in NVS
 * for MQTT credentials. Returns the username in clear + lengths for the
 * password fields (=never the value). Lets users diagnose 'save didn't
 * really persist my mdp' without having to reboot + read miniterm.  */
static esp_err_t handle_mqtt_debug(httpd_req_t *req)
{
    cJSON *o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "host",       g_cfg->mqtt_host);
    cJSON_AddNumberToObject(o, "port",       g_cfg->mqtt_port);
    cJSON_AddStringToObject(o, "user",       g_cfg->mqtt_username);
    cJSON_AddNumberToObject(o, "user_len",   (int)strlen(g_cfg->mqtt_username));
    cJSON_AddNumberToObject(o, "pwd_len",    (int)strlen(g_cfg->mqtt_password));
    cJSON_AddStringToObject(o, "prefix",     g_cfg->mqtt_topic_prefix);
    cJSON_AddBoolToObject(o,   "tls",        g_cfg->mqtt_use_tls);
    /* Live connection state (=MQTT_CONNECTED_BIT flag maintained by
     * mqtt_bridge event handler). */
    extern EventGroupHandle_t app_event_group;
    extern const int MQTT_CONNECTED_BIT;
    EventBits_t bits = xEventGroupGetBits(app_event_group);
    cJSON_AddBoolToObject(o, "connected", (bits & MQTT_CONNECTED_BIT) != 0);

    char *out = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    httpd_resp_set_type(req, "application/json");
    SET_NO_CACHE(req);
    httpd_resp_send(req, out, strlen(out));
    free(out);
    return ESP_OK;
}

/* POST /mqtt/test : quick broker connectivity test with the params in the
 * JSON body. Empty user/pwd -> anonymous or use stored (=if provided as
 * empty via UI intent). Returns {ok, message}. */
static esp_err_t handle_mqtt_test(httpd_req_t *req)
{
    /* Hote, utilisateur et mot de passe a leur taille maximale (128 + 128 + 256 octets, config_nvs.h) plus le JSON :
     * 512 octets coupaient le corps, l'analyse echouait et la page recevait un 500. La meme taille que
     * handle_config_post. */
    char buf[1024];
    if (read_body(req, buf, sizeof(buf)) != ESP_OK) {
        return httpd_resp_send_500(req);
    }
    cJSON *o = cJSON_Parse(buf);
    if (!o) return httpd_resp_send_500(req);

    const cJSON *h  = cJSON_GetObjectItem(o, "host");
    const cJSON *p  = cJSON_GetObjectItem(o, "port");
    const cJSON *u  = cJSON_GetObjectItem(o, "user");
    const cJSON *w  = cJSON_GetObjectItem(o, "pwd");
    const cJSON *tls = cJSON_GetObjectItem(o, "tls");

    const char *host = (cJSON_IsString(h) && h->valuestring[0]) ? h->valuestring : NULL;
    int         port = cJSON_IsNumber(p) ? (int)p->valuedouble : 1883;
    const char *user = (cJSON_IsString(u) && u->valuestring[0]) ? u->valuestring : g_cfg->mqtt_username;
    /* Empty password from UI = use the stored one (=lets user test without retyping). */
    const char *pwd  = (cJSON_IsString(w) && w->valuestring[0]) ? w->valuestring : g_cfg->mqtt_password;
    bool use_tls     = cJSON_IsBool(tls) ? cJSON_IsTrue(tls) : g_cfg->mqtt_use_tls;

    if (!host) {
        cJSON_Delete(o);
        cJSON *r = cJSON_CreateObject();
        cJSON_AddBoolToObject(r, "ok", false);
        cJSON_AddStringToObject(r, "message", "Host manquant");
        char *out = cJSON_PrintUnformatted(r);
        httpd_resp_set_type(req, "application/json");
        httpd_resp_send(req, out, strlen(out));
        free(out); cJSON_Delete(r);
        return ESP_OK;
    }

    char msg[96] = {0};
    esp_err_t err = mqtt_bridge_test(host, (uint16_t)port, user, pwd, use_tls,
                                      msg, sizeof(msg));
    cJSON_Delete(o);

    cJSON *r = cJSON_CreateObject();
    cJSON_AddBoolToObject(r, "ok", err == ESP_OK);
    cJSON_AddStringToObject(r, "message", msg);
    char *out = cJSON_PrintUnformatted(r);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_send(req, out, strlen(out));
    free(out); cJSON_Delete(r);
    return ESP_OK;
}

/* GET /mqtt/discover : do a live mDNS lookup for _mqtt._tcp and return
 * {"host":"192.168.1.10","port":1883} or {"host":""} on timeout. */
static esp_err_t handle_mqtt_discover(httpd_req_t *req)
{
    char found[48] = "";
    wifi_bridge_mdns_query_mqtt(found, sizeof(found));

    cJSON *o = cJSON_CreateObject();
    if (found[0] != '\0') {
        char *colon = strchr(found, ':');
        if (colon) {
            *colon = '\0';
            cJSON_AddStringToObject(o, "host", found);
            cJSON_AddNumberToObject(o, "port", atoi(colon + 1));
        } else {
            cJSON_AddStringToObject(o, "host", found);
            cJSON_AddNumberToObject(o, "port", 1883);
        }
    } else {
        cJSON_AddStringToObject(o, "host", "");
        cJSON_AddStringToObject(o, "message", "Aucun broker MQTT trouvé sur le LAN (=mDNS timeout)");
    }
    char *out = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_send(req, out, strlen(out));
    free(out);
    return ESP_OK;
}

/* GET /ota/status : current OTA progress/state as JSON */
static esp_err_t handle_ota_status(httpd_req_t *req)
{
    ota_status_t st;
    ota_get_status(&st);
    cJSON *o = cJSON_CreateObject();
    cJSON_AddNumberToObject(o, "state",   st.state);
    cJSON_AddNumberToObject(o, "total",   st.total_bytes);
    cJSON_AddNumberToObject(o, "written", st.written_bytes);
    cJSON_AddStringToObject(o, "message", st.message);
    cJSON_AddStringToObject(o, "version", st.active_version);
    char *out = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_send(req, out, strlen(out));
    free(out);
    return ESP_OK;
}

/* --- Debug : dump Micronova ring buffer to the browser --- */

/* GET /debug/ram : dump the Micronova RAM shadow (=all known registers
 * with their current shadow value) so users can audit exactly what the
 * module thinks the stove reported / what will be replayed to it. */
static esp_err_t handle_debug_ram(httpd_req_t *req)
{
    char *json = mn_ram_dump_json();
    if (!json) return httpd_resp_send_500(req);
    httpd_resp_set_type(req, "application/json");
    SET_NO_CACHE(req);
    httpd_resp_send(req, json, strlen(json));
    free(json);
    return ESP_OK;
}

/* GET /api/registers : live register table with names and decoded hints. */
static esp_err_t handle_registers_live(httpd_req_t *req)
{
    char *json = mn_registers_live_json();
    if (!json) return httpd_resp_send_500(req);
    httpd_resp_set_type(req, "application/json");
    SET_NO_CACHE(req);
    httpd_resp_send(req, json, strlen(json));
    free(json);
    return ESP_OK;
}

/* GET  /api/chrono → dump les 4 programmes ; ?duct=N → ceux du canal N.
 * POST /api/chrono → applique modifs. Body :
 *   { "programs": [ { "id":1..4, "enabled":bool, "start":"HH:MM", "stop":"HH:MM",
 *                     "temp_c": int, "days": [bool×7] } ] } */
static esp_err_t handle_chrono(httpd_req_t *req)
{
    /* ?duct=1 ou 2 : chrono d'un canal de ventilation, en lecture seule tant
     * que l'écriture de la banque EEPROM 1 n'a pas été essayée sur un poêle. */
    int duct = 0;
    bool refresh = false;   /* ?refresh=1 : relire le canal sur le poêle tout de suite */
    char q[48];
    if (httpd_req_get_url_query_str(req, q, sizeof(q)) == ESP_OK) {
        char v[8];
        if (httpd_query_key_value(q, "duct", v, sizeof(v)) == ESP_OK) duct = atoi(v);
        if (httpd_query_key_value(q, "refresh", v, sizeof(v)) == ESP_OK) refresh = atoi(v) != 0;
    }
    if (duct) {
        if (req->method != HTTP_GET)
            return httpd_resp_send_err(req, HTTPD_405_METHOD_NOT_ALLOWED, "duct chrono is read-only");
        if (duct < 1 || duct > mn_chrono_ducts())
            return httpd_resp_send_err(req, HTTPD_404_NOT_FOUND, "no such duct chrono");
        char *json = mn_duct_chrono_json(duct, refresh);
        if (!json) return httpd_resp_send_500(req);   /* plus de mémoire */
        httpd_resp_set_type(req, "application/json");
        SET_NO_CACHE(req);
        httpd_resp_send(req, json, strlen(json));
        free(json);
        return ESP_OK;
    }
    if (req->method == HTTP_GET) {
        char *json = mn_chrono_json();
        if (!json) return httpd_resp_send_500(req);
        httpd_resp_set_type(req, "application/json");
        SET_NO_CACHE(req);
        httpd_resp_send(req, json, strlen(json));
        free(json);
        return ESP_OK;
    }
    /* POST. Rien n'est écrit pour un type sans programmes déclarés : ni
     * heures, ni jours, dont les adresses ne sont connues que chez Extraflame. */
    if (mn_read_only()) return send_read_only(req);
    if (!mn_chrono_supported()) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "no schedule declared for this stove type");
    char body[2048] = {0};
    int rd = httpd_req_recv(req, body, sizeof(body) - 1);
    if (rd <= 0) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "no body");
    cJSON *root = cJSON_Parse(body);
    if (!root) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "bad json");

    static const uint16_t prog_start_addr[4] = {
        MN_EEP_CHRONO1_START, MN_EEP_CHRONO2_START,
        MN_EEP_CHRONO3_START, MN_EEP_CHRONO4_START
    };
    /* Activation des programmes : adresse propre au type de poêle choisi. */
    const uint16_t *prog_en_addr = mn_stove_map()->chrono_en;
    const uint16_t *prog_pw_addr = mn_stove_map()->chrono_power;
    /* Seules les valeurs qui changent partent au poêle : une écriture est
     * sautée quand la mémoire du bus a déjà LU cette valeur sur le poêle
     * (mn_ram_known ; juste après le démarrage, rien n'est sauté). Moins
     * d'écritures EEPROM, et la file d'écriture ne déborde pas. Une écriture
     * refusée (file pleine, valeur hors bornes) est comptée et rend ok:false,
     * la page le dit. */
    int writes = 0, failed = 0;
#define CHRONO_CHANGED(addr, val) \
        (!mn_ram_known((mn_ram_addr_t)(addr)) || mn_get_ram((mn_ram_addr_t)(addr)) != (uint8_t)(val))
#define CHRONO_WRITE(addr, val) do { \
        uint16_t a_ = (addr); uint8_t v_ = (uint8_t)(val); \
        if (CHRONO_CHANGED(a_, v_)) { \
            if (mn_write_register((mn_ram_addr_t)a_, v_) == ESP_OK) writes++; else failed++; \
        } } while (0)
    cJSON *progs = cJSON_GetObjectItem(root, "programs");
    if (cJSON_IsArray(progs)) {
        cJSON *pr;
        cJSON_ArrayForEach(pr, progs) {
            cJSON *id_j = cJSON_GetObjectItem(pr, "id");
            if (!cJSON_IsNumber(id_j)) continue;
            int idx = id_j->valueint - 1;
            if (idx < 0 || idx > 3) continue;
            uint16_t base = prog_start_addr[idx];
            cJSON *en = cJSON_GetObjectItem(pr, "enabled");
            if (cJSON_IsBool(en) && prog_en_addr[idx] != SM_NA) {
                CHRONO_WRITE(prog_en_addr[idx], cJSON_IsTrue(en) ? 1 : 0);
            }
            /* "HH:MM" → raw × 10 min : (H*60 + M) / 10, ou "OFF" → 144
             * (mn_chrono_time_raw). Une heure invalide compte comme refusée ;
             * une chaîne vide (champ effacé dans la page) n'écrit rien. */
            for (int se = 0; se < 2; se++) {
                cJSON *tj = cJSON_GetObjectItem(pr, se ? "stop" : "start");
                if (!cJSON_IsString(tj) || !tj->valuestring[0]) continue;
                int raw = mn_chrono_time_raw(tj->valuestring);
                if (raw < 0) failed++;
                else CHRONO_WRITE(base + se, raw);
            }
            cJSON *temp = cJSON_GetObjectItem(pr, "temp_c");
            if (cJSON_IsNumber(temp)) {
                if (CHRONO_CHANGED(base + 9, temp->valueint)) {
                    if (mn_set_chrono_setpoint(base + 9, temp->valueint) == ESP_OK) writes++;
                    else failed++;
                }
            }
            /* Puissance du programme : adresse propre au type (vérifiée sur
             * Terry Plus : EEPROM 0x9E pour P1, comme la télécommande). */
            cJSON *pw = cJSON_GetObjectItem(pr, "power");
            if (cJSON_IsNumber(pw) && prog_pw_addr[idx] != SM_NA) {
                if (pw->valueint >= MN_POWER_MIN && pw->valueint <= MN_POWER_MAX)
                    CHRONO_WRITE(prog_pw_addr[idx], pw->valueint);
                else
                    failed++;
            }
            cJSON *days = cJSON_GetObjectItem(pr, "days");
            if (cJSON_IsArray(days)) {
                int d = 0;
                cJSON *day;
                cJSON_ArrayForEach(day, days) {
                    if (d >= 7) break;
                    bool v = false;
                    if (cJSON_IsBool(day))      v = cJSON_IsTrue(day);
                    else if (cJSON_IsNumber(day)) v = day->valueint != 0;
                    CHRONO_WRITE(base + 2 + d, v ? 1 : 0);
                    d++;
                }
            }
        }
    }
#undef CHRONO_WRITE
#undef CHRONO_CHANGED
    cJSON_Delete(root);

    char resp[64];
    snprintf(resp, sizeof(resp), "{\"ok\":%s,\"writes\":%d,\"failed\":%d}",
             failed ? "false" : "true", writes, failed);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_send(req, resp, strlen(resp));
    return ESP_OK;
}

/* GET/POST /debug/poll-list :
 *   GET  → current poll list (=list of uint16 addresses).
 *   POST body {"list":[209,208,...]} → replace poll list. */
static esp_err_t handle_poll_list(httpd_req_t *req)
{
    if (req->method == HTTP_POST) {
        char body[2048] = {0};
        int rd = httpd_req_recv(req, body, sizeof(body) - 1);
        if (rd <= 0) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "no body");
        cJSON *root = cJSON_Parse(body);
        if (!root) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "bad json");
        cJSON *list = cJSON_GetObjectItem(root, "list");
        if (!cJSON_IsArray(list)) { cJSON_Delete(root); return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "no list array"); }
        int n = cJSON_GetArraySize(list);
        uint16_t addrs[256]; int nn = 0;
        for (int i = 0; i < n && nn < 256; i++) {
            cJSON *e = cJSON_GetArrayItem(list, i);
            if (cJSON_IsNumber(e)) addrs[nn++] = (uint16_t)e->valueint;
        }
        cJSON_Delete(root);
        esp_err_t err = mn_poll_list_set(addrs, nn);
        if (err != ESP_OK) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "set failed");
    }
    char *json = mn_poll_list_get_json();
    if (!json) return httpd_resp_send_500(req);
    httpd_resp_set_type(req, "application/json");
    SET_NO_CACHE(req);
    httpd_resp_send(req, json, strlen(json));
    free(json);
    return ESP_OK;
}

/* GET/POST /debug/poll-interval :
 *   GET → {"ms":N}
 *   POST body {"ms":N} → set (=20..5000). */
static esp_err_t handle_poll_interval(httpd_req_t *req)
{
    if (req->method == HTTP_POST) {
        char body[64] = {0};
        int rd = httpd_req_recv(req, body, sizeof(body) - 1);
        if (rd <= 0) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "no body");
        cJSON *root = cJSON_Parse(body);
        if (!root) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "bad json");
        cJSON *ms = cJSON_GetObjectItem(root, "ms");
        int m = cJSON_IsNumber(ms) ? ms->valueint : 0;
        cJSON_Delete(root);
        if (mn_poll_interval_set(m) != ESP_OK)
            return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "invalid ms");
    }
    char resp[48];
    snprintf(resp, sizeof(resp), "{\"ms\":%d}", mn_poll_interval_get());
    httpd_resp_set_type(req, "application/json");
    SET_NO_CACHE(req);
    return httpd_resp_send(req, resp, strlen(resp));
}

/* GET /debug/mnstats : Micronova UART runtime stats for audit. */
static esp_err_t handle_debug_mnstats(httpd_req_t *req)
{
    char *json = mn_stats_json();
    if (!json) return httpd_resp_send_500(req);
    httpd_resp_set_type(req, "application/json");
    SET_NO_CACHE(req);
    httpd_resp_send(req, json, strlen(json));
    free(json);
    return ESP_OK;
}

/* GET /debug/logs : dump the ESP_LOG ring buffer as a plain text stream. */
static esp_err_t handle_debug_logs(httpd_req_t *req)
{
    char *dump = log_ring_dump();
    if (!dump) return httpd_resp_send_500(req);
    httpd_resp_set_type(req, "text/plain; charset=utf-8");
    SET_NO_CACHE(req);
    httpd_resp_send(req, dump, strlen(dump));
    free(dump);
    return ESP_OK;
}

static esp_err_t handle_debug_uart(httpd_req_t *req)
{
    char *json = mn_debug_dump_json();
    if (!json) return httpd_resp_sendstr(req, "{\"frames\":[]}");
    httpd_resp_set_type(req, "application/json");
    SET_NO_CACHE(req);
    httpd_resp_send(req, json, strlen(json));
    free(json);
    return ESP_OK;
}

/* POST /debug/tx-check - verify our TX pin actually pulses by sampling
 * GPIO23 as input while UART sends a burst. */
static esp_err_t handle_debug_tx_check(httpd_req_t *req)
{
    char *out = mn_tx_self_check();
    if (!out) return httpd_resp_send_500(req);
    httpd_resp_set_type(req, "application/json");
    SET_NO_CACHE(req);
    httpd_resp_send(req, out, strlen(out));
    free(out);
    return ESP_OK;
}

/* POST /debug/rx-raw?ms=500 - bypass UART, sample GPIO5 raw at ~100kHz. */
static esp_err_t handle_debug_rx_raw(httpd_req_t *req)
{
    int ms = 500;
    char q[32];
    if (httpd_req_get_url_query_str(req, q, sizeof(q)) == ESP_OK) {
        char v[16];
        if (httpd_query_key_value(q, "ms", v, sizeof(v)) == ESP_OK) ms = atoi(v);
    }
    char *out = mn_rx_raw_sample(ms);
    if (!out) return httpd_resp_send_500(req);
    httpd_resp_set_type(req, "application/json");
    SET_NO_CACHE(req);
    httpd_resp_send(req, out, strlen(out));
    free(out);
    return ESP_OK;
}

/* POST /debug/uart-set  body: {"baud":38400,"rx_inv":true,"tx_inv":false}
 * Live UART reconfig without reboot. */
static esp_err_t handle_debug_uart_set(httpd_req_t *req)
{
    char body[128] = {0};
    int rd = httpd_req_recv(req, body, sizeof(body) - 1);
    if (rd <= 0) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "no body");
    cJSON *root = cJSON_Parse(body);
    if (!root) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "bad json");
    int baud   = 0, rx_inv = -1, tx_inv = -1, stop_bits = 0;
    cJSON *j;
    j = cJSON_GetObjectItem(root, "baud");      if (cJSON_IsNumber(j)) baud      = j->valueint;
    j = cJSON_GetObjectItem(root, "rx_inv");    if (cJSON_IsBool(j))   rx_inv    = cJSON_IsTrue(j) ? 1 : 0;
    j = cJSON_GetObjectItem(root, "tx_inv");    if (cJSON_IsBool(j))   tx_inv    = cJSON_IsTrue(j) ? 1 : 0;
    j = cJSON_GetObjectItem(root, "stop_bits"); if (cJSON_IsNumber(j)) stop_bits = j->valueint;
    cJSON_Delete(root);

    char *out = mn_reconfig_uart_ex(baud, rx_inv, tx_inv, stop_bits);
    if (!out) return httpd_resp_send_500(req);
    httpd_resp_set_type(req, "application/json");
    SET_NO_CACHE(req);
    httpd_resp_send(req, out, strlen(out));
    free(out);
    return ESP_OK;
}

/* POST /debug/uart-tx  body: {"hex":"20 00","timeout_ms":500}
 * Fires arbitrary bytes on UART1 and returns whatever comes back. */
static esp_err_t handle_debug_uart_tx(httpd_req_t *req)
{
    char body[256] = {0};
    int rd = httpd_req_recv(req, body, sizeof(body) - 1);
    if (rd <= 0) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "no body");
    cJSON *root = cJSON_Parse(body);
    if (!root) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "bad json");
    const cJSON *hex  = cJSON_GetObjectItem(root, "hex");
    const cJSON *tm   = cJSON_GetObjectItem(root, "timeout_ms");
    const cJSON *slip = cJSON_GetObjectItem(root, "slip");
    if (!cJSON_IsString(hex)) { cJSON_Delete(root); return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "no hex"); }
    int timeout_ms = cJSON_IsNumber(tm) ? tm->valueint : 500;
    bool wrap = cJSON_IsBool(slip) && cJSON_IsTrue(slip);

    char *out = mn_raw_tx_ex(hex->valuestring, timeout_ms, wrap);
    cJSON_Delete(root);
    if (!out) return httpd_resp_send_500(req);
    httpd_resp_set_type(req, "application/json");
    SET_NO_CACHE(req);
    httpd_resp_send(req, out, strlen(out));
    free(out);
    return ESP_OK;
}

/* POST /debug/uart-scan?opcode=32&start=0&end=63&ms=100
 * Sweeps a Micronova opcode across a byte-address range and reports which
 * addresses returned a reply. Good for locating matricola (=EEPROM opcode 0x20). */
static esp_err_t handle_debug_uart_scan(httpd_req_t *req)
{
    int opcode = 0x20, start = 0, end = 63, ms = 100;
    char q[64];
    if (httpd_req_get_url_query_str(req, q, sizeof(q)) == ESP_OK) {
        char v[16];
        if (httpd_query_key_value(q, "opcode", v, sizeof(v)) == ESP_OK) opcode = (int)strtol(v, NULL, 0);
        if (httpd_query_key_value(q, "start",  v, sizeof(v)) == ESP_OK) start  = (int)strtol(v, NULL, 0);
        if (httpd_query_key_value(q, "end",    v, sizeof(v)) == ESP_OK) end    = (int)strtol(v, NULL, 0);
        if (httpd_query_key_value(q, "ms",     v, sizeof(v)) == ESP_OK) ms     = atoi(v);
    }
    char *out = mn_addr_scan((uint8_t)opcode, (uint8_t)start, (uint8_t)end, ms);
    if (!out) return httpd_resp_send_500(req);
    httpd_resp_set_type(req, "application/json");
    SET_NO_CACHE(req);
    httpd_resp_send(req, out, strlen(out));
    free(out);
    return ESP_OK;
}

/* GET /api/eeprom/scan et GET /api/ram/scan : balayage en LECTURE SEULE de
 * 0x00..0xFF (bus_scan.h). L'espace vient de la table des routes (user_ctx).
 * La réponse part d'une tâche à part (requête asynchrone d'ESP-IDF) : le
 * balayage dure de l'ordre de 90 s et le serveur doit rester disponible.
 * Un seul balayage à la fois : 409 pour le second. */
static void bus_scan_worker(void *arg)
{
    httpd_req_t *req = arg;
    const bus_scan_space_t space = (bus_scan_space_t)(uintptr_t)req->user_ctx;
    char *out = mn_bus_scan(space);
    if (out) {
        httpd_resp_set_type(req, "application/json");
        SET_NO_CACHE(req);
        httpd_resp_send(req, out, strlen(out));
        free(out);
    } else {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "scan failed");
    }
    httpd_req_async_handler_complete(req);
    bus_scan_release();
    vTaskDelete(NULL);
}

static esp_err_t handle_bus_scan(httpd_req_t *req)
{
    if (!bus_scan_claim()) {
        httpd_resp_set_status(req, "409 Conflict");
        httpd_resp_set_type(req, "application/json");
        return httpd_resp_sendstr(req, "{\"error\":\"scan already running\"}");
    }
    httpd_req_t *copy = NULL;
    if (httpd_req_async_handler_begin(req, &copy) != ESP_OK) {
        bus_scan_release();
        return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "async");
    }
    if (xTaskCreate(bus_scan_worker, "bus_scan", 4096, copy, 3, NULL) != pdPASS) {
        httpd_resp_send_err(copy, HTTPD_500_INTERNAL_SERVER_ERROR, "task");
        httpd_req_async_handler_complete(copy);
        bus_scan_release();
    }
    return ESP_OK;
}

/* POST /debug/uart-sniffer?ms=5000 - pause master task, capture raw UART bytes,
 * emit one probe ping halfway, return hex dump. */
static esp_err_t handle_debug_uart_sniffer(httpd_req_t *req)
{
    int duration_ms = 5000;
    char q[32];
    if (httpd_req_get_url_query_str(req, q, sizeof(q)) == ESP_OK) {
        char v[16];
        if (httpd_query_key_value(q, "ms", v, sizeof(v)) == ESP_OK) {
            duration_ms = atoi(v);
        }
    }
    char *json = mn_sniffer_capture(duration_ms);
    if (!json) return httpd_resp_send_500(req);
    httpd_resp_set_type(req, "application/json");
    SET_NO_CACHE(req);
    httpd_resp_send(req, json, strlen(json));
    free(json);
    return ESP_OK;
}

/* --- Pull an OTA image from an arbitrary URL (github release, mirror, etc.) --- */

static void ota_pull_bg_task(void *arg)
{
    char *url = (char *)arg;
    esp_err_t err = ota_pull_from_url(url);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "ota_pull_from_url(%s) failed: %s", url, esp_err_to_name(err));
    }
    free(url);
    vTaskDelete(NULL);
}

/* Trim stray trailing punctuation that users often paste along with a URL
 * (=closing parens, brackets, dots, commas). Keeps schemes intact. */
static void sanitize_url(char *s)
{
    size_t n = strlen(s);
    while (n > 0) {
        char c = s[n - 1];
        if (c == ')' || c == ']' || c == '}' || c == ',' || c == '.' ||
            c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '"' || c == '\'') {
            s[--n] = '\0';
        } else break;
    }
}

static esp_err_t handle_cloud_status(httpd_req_t *req)
{
    cloud_bridge_stats_t s;
    cloud_bridge_get_stats(&s);
    cJSON *o = cJSON_CreateObject();
    cJSON_AddBoolToObject(o, "enabled",       s.enabled);
    cJSON_AddBoolToObject(o, "started",       s.started);
    cJSON_AddBoolToObject(o, "connected",     s.connected);
    cJSON_AddNumberToObject(o, "connect_count", s.connect_count);
    cJSON_AddNumberToObject(o, "error_count",  s.error_count);
    cJSON_AddNumberToObject(o, "last_error",   s.last_error);
    cJSON_AddStringToObject(o, "last_error_str", s.last_error_str);
    cJSON_AddStringToObject(o, "broker_uri",   s.broker_uri);
    cJSON_AddStringToObject(o, "matricola",    s.matricola);
    char *js = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    httpd_resp_set_type(req, "application/json");
    esp_err_t r = httpd_resp_sendstr(req, js ? js : "{}");
    free(js);
    return r;
}

extern bool safe_mode_request(void);

static void safe_reboot_task(void *arg)
{
    /* Task séparée - httpd send OK avant qu'on commit. Pas de nvs_deinit
     * ni deep_sleep qui panic dans notre contexte (=RST_PANIC observé). */
    vTaskDelay(pdMS_TO_TICKS(2000));
    nvs_handle_t hs;
    if (nvs_open("safeflag", NVS_READWRITE, &hs) == ESP_OK) {
        nvs_set_u8(hs, "next", 1);
        nvs_commit(hs);
        nvs_close(hs);
    }
    vTaskDelay(pdMS_TO_TICKS(500));
    esp_restart();
}

static esp_err_t handle_safe_mode(httpd_req_t *req)
{
    /* Set RTC flag maintenant (=synchrone, mémoire RAM) */
    safe_mode_request();
    httpd_resp_set_type(req, "application/json");
    const char *resp = "{\"ok\":true,\"rebooting\":true}";
    httpd_resp_send(req, resp, strlen(resp));
    /* Déclenche le save + restart dans une task séparée pour éviter que
     * httpd cleanup ne kill le nvs_commit avant qu'il soit flush. */
    xTaskCreate(safe_reboot_task, "safe_reboot", 4096, NULL, 5, NULL);
    return ESP_OK;
}

/* Debug endpoint : lit direct le NVS bootcheck pour voir ce qui est vraiment
 * persisté. Sans passer par le cache config. */
static esp_err_t handle_debug_bootcheck(httpd_req_t *req)
{
    nvs_handle_t hb;
    uint8_t safe_next = 255, crash_cnt = 255;
    esp_err_t r = nvs_open("bootcheck", NVS_READONLY, &hb);
    if (r == ESP_OK) {
        nvs_get_u8(hb, "safe_next", &safe_next);
        nvs_get_u8(hb, "crash_cnt", &crash_cnt);
        nvs_close(hb);
    }
    char out[128];
    int n = snprintf(out, sizeof(out),
        "{\"nvs_open\":%d,\"safe_next\":%d,\"crash_cnt\":%d}",
        (int)r, (int)safe_next, (int)crash_cnt);
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_send(req, out, n);
}

/* GET /api/params/tech : dump EEPROM 0x40-0x5F (=zone params techniciens Pr01-Pr30) */
static esp_err_t handle_params_tech(httpd_req_t *req)
{
    cJSON *o = cJSON_CreateObject();
    cJSON *params = cJSON_CreateArray();
    for (int i = 0; i < 0x40; i++) {
        uint16_t addr = 0x140 + i;
        cJSON *p = cJSON_CreateObject();
        cJSON_AddNumberToObject(p, "eep_addr", 0x40 + i);
        cJSON_AddNumberToObject(p, "value", mn_get_ram(addr));
        cJSON_AddItemToArray(params, p);
    }
    cJSON_AddItemToObject(o, "params", params);
    cJSON_AddNumberToObject(o, "base_addr", 0x40);
    cJSON_AddNumberToObject(o, "count", 0x40);
    /* La page n'affiche les libellés Pr (et ne propose l'écriture) que si la
     * table vaut pour le type choisi ; sinon valeurs brutes en lecture. */
    cJSON_AddBoolToObject(o, "pr_table", mn_stove_map()->pr_table);
    /* Écriture coupée pour tous les types (voir handle_params_write). */
    cJSON_AddBoolToObject(o, "pr_write", false);
    char *out = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    httpd_resp_set_type(req, "application/json");
    esp_err_t r = httpd_resp_send(req, out, strlen(out));
    free(out);
    return r;
}

/* POST /api/params/tech/write : écrit un param tech Pr01-Pr30 dans EEPROM.
 * Body: {"addr":<0x40..0x5F>, "value":<0..255>}
 * Sécurité: refuse addresses hors zone 0x40-0x5F. */
static esp_err_t handle_params_write(httpd_req_t *req)
{
    char buf[128];
    int len = MIN(req->content_len, sizeof(buf) - 1);
    if (httpd_req_recv(req, buf, len) <= 0) {
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "no body");
    }
    buf[len] = 0;
    cJSON *o = cJSON_Parse(buf);
    if (!o) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "bad json");
    cJSON *a = cJSON_GetObjectItem(o, "addr");
    cJSON *v = cJSON_GetObjectItem(o, "value");
    if (!cJSON_IsNumber(a) || !cJSON_IsNumber(v)) {
        cJSON_Delete(o);
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "addr+value required");
    }
    int addr = a->valueint;
    int val = v->valueint;
    cJSON_Delete(o);
    if (addr < 0x40 || addr > 0x5F) {
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "addr must be 0x40-0x5F");
    }
    if (val < 0 || val > 255) {
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "value must be 0-255");
    }
    /* Écriture coupée pour TOUS les types tant que les adresses Pr ne sont
     * pas vérifiées. Les libellés Pr01-Pr30 (valeurs « factory » I023 aria)
     * n'ont jamais été confrontés à un poêle : sur I_VENT, EEPROM 0x40-0x5F
     * porte aussi les programmes horaires (0x4E = arrêt du programme 1,
     * docs/REGISTRES.md), et l'ancienne adresse 0x140 + addr tombait sur
     * EEPROM 0x80-0x9F, où sont les puissances des programmes. Aucune des
     * deux ne change le réglage annoncé (revue Codex, PR #13). */
    (void)addr; (void)val;
    httpd_resp_set_status(req, "403 Forbidden");
    return httpd_resp_sendstr(req, "Pr writes disabled: Pr addresses not verified");
}

static esp_err_t handle_params_snapshot(httpd_req_t *req)
{
    params_diff_snapshot();
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_send(req, "{\"ok\":true}", 11);
}

static esp_err_t handle_params_diff(httpd_req_t *req)
{
    char *json = params_diff_json();
    if (!json) return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "no mem");
    httpd_resp_set_type(req, "application/json");
    esp_err_t r = httpd_resp_send(req, json, strlen(json));
    free(json);
    return r;
}

static esp_err_t handle_params_watcher(httpd_req_t *req)
{
    char *json = params_diff_watcher_dump_json();
    if (!json) return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "no mem");
    httpd_resp_set_type(req, "application/json");
    esp_err_t r = httpd_resp_send(req, json, strlen(json));
    free(json);
    return r;
}

static esp_err_t handle_eeprom_snapshot(httpd_req_t *req)
{
    char *out = malloc(0x100 * 4 + 128);
    if (!out) return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "no mem");
    time_t now = 0; time(&now);
    int n = sprintf(out, "{\"count\":256,\"ts\":%lld,\"eeprom\":[", (long long)now);
    for (int i = 0; i < 0x100; i++) {
        n += sprintf(out + n, "%s%u", i ? "," : "", mn_get_ram(0x100 + i));
    }
    n += sprintf(out + n, "]}");
    httpd_resp_set_type(req, "application/json");
    esp_err_t r = httpd_resp_send(req, out, n);
    free(out);
    return r;
}

/* POST /api/maint/reset_service : snapshot h_total = zéro du compteur service */
static esp_err_t handle_maint_reset_service(httpd_req_t *req)
{
    mn_stove_state_snapshot_t s; mn_get_snapshot(&s);
    g_cfg->maint_service_h_at_reset = s.hours_total;
    config_nvs_save(g_cfg);
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_send(req, "{\"ok\":true}", 11);
}

/* POST /api/maint/reset_cleaning : snapshot starts_total = zéro du compteur nettoyage */
static esp_err_t handle_maint_reset_cleaning(httpd_req_t *req)
{
    mn_stove_state_snapshot_t s; mn_get_snapshot(&s);
    g_cfg->maint_cleaning_starts_at_reset = s.starts_total;
    config_nvs_save(g_cfg);
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_send(req, "{\"ok\":true}", 11);
}

/* GET /api/collect : l'avancement et les collectes gardées.
 * POST /api/collect {"label":"...","client_unix":N} : démarre une collecte (discussion #64). */
static esp_err_t handle_collect(httpd_req_t *req)
{
    if (req->method == HTTP_POST) {
        char buf[256];
        if (req->content_len >= sizeof(buf) || read_body(req, buf, sizeof(buf)) != ESP_OK)
            return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "body too long");
        cJSON *o = cJSON_Parse(buf);
        if (!o) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "bad json");
        cJSON *l = cJSON_GetObjectItem(o, "label");
        cJSON *t = cJSON_GetObjectItem(o, "client_unix");
        const esp_err_t r = collect_start(cJSON_IsString(l) ? l->valuestring : NULL,
                                          cJSON_IsNumber(t) ? (int64_t)t->valuedouble : 0);
        cJSON_Delete(o);
        httpd_resp_set_type(req, "application/json");
        if (r == ESP_ERR_INVALID_ARG) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "label: 1 to 31 bytes, no control character");
        if (r == ESP_ERR_INVALID_STATE) {
            httpd_resp_set_status(req, "409 Conflict");
            return httpd_resp_sendstr(req, "{\"ok\":false,\"error\":\"busy\"}");
        }
        if (r == ESP_ERR_NVS_NOT_ENOUGH_SPACE) {
            httpd_resp_set_status(req, "507 Insufficient Storage");
            return httpd_resp_sendstr(req, "{\"ok\":false,\"error\":\"full\"}");
        }
        if (r != ESP_OK) return httpd_resp_send_500(req);
        return httpd_resp_sendstr(req, "{\"ok\":true}");
    }
    char *json = collect_status_json();
    if (!json) return httpd_resp_send_500(req);
    httpd_resp_set_type(req, "application/json");
    SET_NO_CACHE(req);
    httpd_resp_send(req, json, strlen(json));
    free(json);
    return ESP_OK;
}

/* GET /api/collect/package : toutes les collectes, un fichier à envoyer. Que
 * des valeurs de registres : ni journal, ni Wi-Fi, ni adresse IP ou MAC.
 * Chaque collecte est relue avant le premier octet envoyé (quelques Ko
 * chacune) : si l'une ne peut pas l'être (mémoire, NVS), la réponse est une
 * erreur 500, jamais un paquet qui la tairait et qu'on croirait complet. */
static esp_err_t handle_collect_package(httpd_req_t *req)
{
    char *parts[COLLECT_MAX] = { 0 };
    esp_err_t err = ESP_OK;
    for (int i = 0; i < COLLECT_MAX && err == ESP_OK; i++) err = collect_slot_json(i, &parts[i]);
    char head[256];
    const esp_app_desc_t *desc = esp_app_get_description();
    int n = err == ESP_OK ? collect_package_head(head, sizeof(head), TARGET_NAME, desc ? desc->version : "") : -1;
    if (n < 0) {
        for (int i = 0; i < COLLECT_MAX; i++) free(parts[i]);
        ESP_LOGW(TAG, "collect package refused: %s", esp_err_to_name(err));
        return httpd_resp_send_500(req);
    }
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Content-Disposition", "attachment; filename=\"openxtraflame-collect.json\"");
    SET_NO_CACHE(req);
    esp_err_t r = httpd_resp_send_chunk(req, head, n);
    bool first = true;
    for (int i = 0; i < COLLECT_MAX; i++) {
        if (r == ESP_OK && parts[i]) {
            if (!first) r = httpd_resp_send_chunk(req, ",", 1);
            if (r == ESP_OK) r = httpd_resp_send_chunk(req, parts[i], strlen(parts[i]));
            first = false;
        }
        free(parts[i]);
    }
    if (r != ESP_OK) return ESP_FAIL;
    n = collect_package_tail(head, sizeof(head));
    if (n < 0 || httpd_resp_send_chunk(req, head, n) != ESP_OK) return ESP_FAIL;
    return httpd_resp_send_chunk(req, NULL, 0);
}

/* POST /api/collect/delete {"id":N} : efface la collecte N. */
static esp_err_t handle_collect_delete(httpd_req_t *req)
{
    char buf[64];
    if (req->content_len >= sizeof(buf) || read_body(req, buf, sizeof(buf)) != ESP_OK)
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "bad body");
    cJSON *o = cJSON_Parse(buf);
    cJSON *id = o ? cJSON_GetObjectItem(o, "id") : NULL;
    const int slot = cJSON_IsNumber(id) ? id->valueint : -1;
    cJSON_Delete(o);
    const esp_err_t r = collect_delete(slot);
    if (r == ESP_ERR_INVALID_ARG) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "bad id");
    httpd_resp_set_type(req, "application/json");
    if (r == ESP_ERR_INVALID_STATE) {
        httpd_resp_set_status(req, "409 Conflict");
        return httpd_resp_sendstr(req, "{\"ok\":false,\"error\":\"busy\"}");
    }
    if (r != ESP_OK) return httpd_resp_send_500(req);
    return httpd_resp_sendstr(req, "{\"ok\":true}");
}

static esp_err_t handle_history_alarms(httpd_req_t *req)
{
    char *json = alarm_history_dump_json();
    if (!json) return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "no mem");
    httpd_resp_set_type(req, "application/json");
    esp_err_t r = httpd_resp_send(req, json, strlen(json));
    free(json);
    return r;
}

/* POST /ota/launcher : la carte repart sur ISNO Launcher, qui prend la dernière image au hub, l'installe et relance. */
static esp_err_t handle_ota_launcher(httpd_req_t *req)
{
    if (!ota_ask_launcher()) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, OTA_LAUNCHER_REFUSAL);
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_sendstr(req, "{\"ok\":true}");
}

static esp_err_t handle_ota_pull(httpd_req_t *req)
{
    if (ota_by_launcher()) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, OTA_LAUNCHER_REFUSAL);
    char buf[512];
    if (read_body(req, buf, sizeof(buf)) != ESP_OK) {
        return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "read body");
    }
    cJSON *o = cJSON_Parse(buf);
    cJSON *u = o ? cJSON_GetObjectItem(o, "url") : NULL;
    if (!cJSON_IsString(u) || strlen(u->valuestring) < 8) {
        if (o) cJSON_Delete(o);
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "url required");
    }
    char *url_copy = strdup(u->valuestring);
    cJSON_Delete(o);
    if (url_copy) sanitize_url(url_copy);
    if (!url_copy) return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "no mem");
    if (xTaskCreate(ota_pull_bg_task, "ota_pull", 8192, url_copy, 5, NULL) != pdPASS) {
        free(url_copy);
        return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "task fail");
    }
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_send(req, "{\"ok\":true}", 11);
}

/* La carte Click du mikroBUS (click.c). GET : choix, état, mesures. POST {"choice"} : le met en service ; POST
 * {"order","value"} : commande une de ses entités (relais, lumière). */
static esp_err_t send_json_owned(httpd_req_t *req, char *js)
{
    if (!js) {
        httpd_resp_set_status(req, "503 Service Unavailable");
        return httpd_resp_sendstr(req, "indisponible");
    }
    httpd_resp_set_type(req, "application/json");
    esp_err_t e = httpd_resp_sendstr(req, js);
    free(js);
    return e;
}
static esp_err_t handle_click(httpd_req_t *req)
{
    if (req->method == HTTP_POST) {
        char buf[128];
        if (read_body(req, buf, sizeof(buf)) != ESP_OK) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "body");
        cJSON *o = cJSON_Parse(buf);
        const cJSON *c = cJSON_GetObjectItem(o, "choice"), *order = cJSON_GetObjectItem(o, "order"), *v = cJSON_GetObjectItem(o, "value");
        const bool ok = cJSON_IsString(order) ? cJSON_IsString(v) && oic_service_order(order->valuestring, v->valuestring)
                                              : cJSON_IsString(c) && click_choose(c->valuestring);
        cJSON_Delete(o);
        if (!ok) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "choice ou order");
    }
    return send_json_owned(req, oic_service_status_json());
}
/* Les Click publiées pour cette carte. Lit GitHub : quelques secondes. */
static esp_err_t handle_click_catalog(httpd_req_t *req) { return send_json_owned(req, oic_service_catalog_json()); }

esp_err_t web_ui_start(app_config_t *cfg)
{
    g_cfg = cfg;

    /* Table des routes, declaree AVANT la configuration du serveur : sa taille
     * donne max_uri_handlers. ESP-IDF abandonne en silence les routes au-dela de
     * cette limite (un simple avertissement dans le journal). */
    static const httpd_uri_t routes[] = {
        { .uri = "/",                     .method = HTTP_GET,  .handler = handle_index,        },
        { .uri = "/style.css",            .method = HTTP_GET,  .handler = handle_css,          },
        { .uri = "/app.js",               .method = HTTP_GET,  .handler = handle_js,           },
        { .uri = "/ap.json",              .method = HTTP_GET,  .handler = handle_ap_json,      },
        { .uri = "/status.json",          .method = HTTP_GET,  .handler = handle_status_json,  },
        { .uri = "/config.json",          .method = HTTP_GET,  .handler = handle_config_get,   },
        { .uri = "/config.json",          .method = HTTP_POST, .handler = handle_config_post,  },
        { .uri = "/reboot",               .method = HTTP_POST, .handler = handle_reboot,       },
        { .uri = "/factory",              .method = HTTP_POST, .handler = handle_factory,      },
        { .uri = "/api/safe_mode",        .method = HTTP_POST, .handler = handle_safe_mode,    },
        { .uri = "/debug/bootcheck",      .method = HTTP_GET,  .handler = handle_debug_bootcheck, },
        { .uri = "/api/history/alarms",   .method = HTTP_GET,  .handler = handle_history_alarms, },
        { .uri = "/api/maint/reset_service",  .method = HTTP_POST, .handler = handle_maint_reset_service, },
        { .uri = "/api/maint/reset_cleaning", .method = HTTP_POST, .handler = handle_maint_reset_cleaning, },
        { .uri = "/api/eeprom/snapshot",  .method = HTTP_GET,  .handler = handle_eeprom_snapshot, },
        { .uri = "/api/eeprom/scan",      .method = HTTP_GET,  .handler = handle_bus_scan,
          .user_ctx = (void *)(uintptr_t)BUS_SCAN_EEPROM, },
        { .uri = "/api/eeprom1/scan",     .method = HTTP_GET,  .handler = handle_bus_scan,
          .user_ctx = (void *)(uintptr_t)BUS_SCAN_EEPROM_BANK1, },
        { .uri = "/api/ram/scan",         .method = HTTP_GET,  .handler = handle_bus_scan,
          .user_ctx = (void *)(uintptr_t)BUS_SCAN_RAM, },
        { .uri = "/api/collect",          .method = HTTP_GET,  .handler = handle_collect, },
        { .uri = "/api/collect",          .method = HTTP_POST, .handler = handle_collect, },
        { .uri = "/api/collect/package",  .method = HTTP_GET,  .handler = handle_collect_package, },
        { .uri = "/api/collect/delete",   .method = HTTP_POST, .handler = handle_collect_delete, },
        { .uri = "/api/params/tech",      .method = HTTP_GET,  .handler = handle_params_tech, },
        { .uri = "/api/params/tech/write", .method = HTTP_POST, .handler = handle_params_write, },
        { .uri = "/api/params/tech/snapshot", .method = HTTP_POST, .handler = handle_params_snapshot, },
        { .uri = "/api/params/tech/diff", .method = HTTP_GET,  .handler = handle_params_diff, },
        { .uri = "/api/params/tech/watcher", .method = HTTP_GET, .handler = handle_params_watcher, },
        /* stove commands (were defined but not registered -> 404) */
        { .uri = "/api/stove/on",         .method = HTTP_POST, .handler = handle_stove_cmd,    },
        { .uri = "/api/stove/off",        .method = HTTP_POST, .handler = handle_stove_cmd,    },
        { .uri = "/api/stove/reset_alarm",.method = HTTP_POST, .handler = handle_stove_cmd,    },
        { .uri = "/api/stove/setpoint/*", .method = HTTP_POST, .handler = handle_stove_cmd,    },
        { .uri = "/api/stove/power/*",    .method = HTTP_POST, .handler = handle_stove_cmd,    },
        { .uri = "/api/stove/fan/*",      .method = HTTP_POST, .handler = handle_stove_cmd,    },
        { .uri = "/api/stove/duct_setpoint/*", .method = HTTP_POST, .handler = handle_stove_cmd, },
        { .uri = "/api/click",            .method = HTTP_GET,  .handler = handle_click,             },
        { .uri = "/api/click",            .method = HTTP_POST, .handler = handle_click,             },
        { .uri = "/api/click/catalog",    .method = HTTP_GET,  .handler = handle_click_catalog,     },
        /* OTA */
        { .uri = "/ota/upload",           .method = HTTP_POST, .handler = handle_ota_upload,   },
        { .uri = "/ota/rollback",         .method = HTTP_POST, .handler = handle_ota_rollback, },
        { .uri = "/ota/pull",             .method = HTTP_POST, .handler = handle_ota_pull,     },
        { .uri = "/ota/launcher",         .method = HTTP_POST, .handler = handle_ota_launcher, },
        { .uri = "/debug/uart",           .method = HTTP_GET,  .handler = handle_debug_uart,   },
        { .uri = "/debug/logs",           .method = HTTP_GET,  .handler = handle_debug_logs,   },
        { .uri = "/debug/ram",            .method = HTTP_GET,  .handler = handle_debug_ram,    },
        { .uri = "/debug/mnstats",        .method = HTTP_GET,  .handler = handle_debug_mnstats,},
        { .uri = "/ota/status",           .method = HTTP_GET,  .handler = handle_ota_status,   },
        { .uri = "/cloud/status",         .method = HTTP_GET,  .handler = handle_cloud_status, },
        { .uri = "/mqtt/discover",        .method = HTTP_GET,  .handler = handle_mqtt_discover,},
        { .uri = "/mqtt/debug",           .method = HTTP_GET,  .handler = handle_mqtt_debug,   },
        { .uri = "/mqtt/test",            .method = HTTP_POST, .handler = handle_mqtt_test,    },
        { .uri = "/debug/uart-sniffer",   .method = HTTP_POST, .handler = handle_debug_uart_sniffer,},
        { .uri = "/debug/uart-tx",        .method = HTTP_POST, .handler = handle_debug_uart_tx,     },
        { .uri = "/debug/uart-scan",      .method = HTTP_POST, .handler = handle_debug_uart_scan,   },
        { .uri = "/debug/uart-set",       .method = HTTP_POST, .handler = handle_debug_uart_set,    },
        { .uri = "/debug/rx-raw",         .method = HTTP_POST, .handler = handle_debug_rx_raw,      },
        { .uri = "/debug/tx-check",       .method = HTTP_POST, .handler = handle_debug_tx_check,    },
        { .uri = "/api/registers",        .method = HTTP_GET,  .handler = handle_registers_live,   },
        { .uri = "/api/chrono",           .method = HTTP_GET,  .handler = handle_chrono,           },
        { .uri = "/api/chrono",           .method = HTTP_POST, .handler = handle_chrono,           },
        { .uri = "/debug/poll-list",      .method = HTTP_GET,  .handler = handle_poll_list,        },
        { .uri = "/debug/poll-list",      .method = HTTP_POST, .handler = handle_poll_list,        },
        { .uri = "/debug/poll-interval",  .method = HTTP_GET,  .handler = handle_poll_interval,    },
        { .uri = "/debug/poll-interval",  .method = HTTP_POST, .handler = handle_poll_interval,    },
    };
    const size_t route_count = sizeof(routes) / sizeof(routes[0]);

    httpd_config_t hd = HTTPD_DEFAULT_CONFIG();
    hd.server_port         = web_ui_port();
    /* Enable wildcard matching pour /api/stove/power et setpoint routes.
     * Sans ça, l'étoile est literal et POST /api/stove/power/3 -> 404.
     * Bug latent : HA passe par MQTT donc marche, mais l'UI web POST 404. */
    hd.uri_match_fn        = httpd_uri_match_wildcard;
    hd.max_uri_handlers   = route_count;
    hd.stack_size         = 6144; /* default 4096 stack-overflows during esp_ota_end()
                                   * SHA256 verify at the end of an OTA upload (=beta15
                                   * dump). 6144 leaves headroom without triggering the
                                   * LwIP RST issue that a full 8192 bump did. */
    /* Everything else stays at the ESP-IDF default. Earlier revisions bumped
     * max_open_sockets, recv/send_wait_timeout and set lru_purge_enable=true.
     * On Black Label hardware those combinations produced a silent LwIP RST
     * on the first browser GET with zero httpd_* log line, so we still keep
     * them at the default. Only the stack_size bump was necessary. */
#ifndef TARGET_BLACKLABEL
    /* Cartes externes : connexions mortes. Le serveur garde 7 sockets. Un
     * navigateur en ouvre jusqu'à 6, et quand le téléphone passe d'un Wi-Fi
     * à l'autre page ouverte, ses sockets restent ouverts côté module sans
     * plus rien recevoir : toute nouvelle connexion attend alors plusieurs
     * minutes (ping OK, page muette), puis tout repart seul. Relevé sur
     * external-opto le 2026-12-14 : status.json muet 5 minutes pendant
     * qu'une connexion déjà ouverte restait servie.
     * - lru_purge_enable : socket plein, le moins récemment utilisé est
     *   fermé pour accepter le nouveau ;
     * - keep-alive TCP : un client disparu est détecté et fermé en ~25 s
     *   (10 s sans trafic, puis 3 sondes à 5 s).
     * Black Label inchangée (voir ci-dessus), faute d'essai sur ce module.
     *
     * La purge LRU n'agit qu'à sessions pleines : il faut que les sockets
     * lwIP ne s'épuisent pas avant. Sessions = sockets lwIP moins ceux des
     * autres : 3 internes au httpd (écoute + 2 de contrôle), 1 par client
     * MQTT permanent (broker local, mqtt_bridge.c, et cloud, cloud_bridge.c),
     * 1 pour le client ponctuel (OTA par URL, cloud_rest.c, /mqtt/test : un
     * à la fois). Avec les 7 par défaut, six sessions plus MQTT prenaient
     * les 10 sockets et accept() échouait (ENFILE) avant la purge (relecture
     * PR #25, même cas qu'OpenProfalux). Une carte qui monte
     * CONFIG_LWIP_MAX_SOCKETS gagne des sessions d'elle-même. */
#define HTTPD_INTERNAL_SOCKETS 3
#define MQTT_SOCKETS           2   /* broker local + broker cloud */
#define CLIENT_SOCKETS         1   /* OTA par URL, cloud_rest, /mqtt/test */
#define RESERVED_SOCKETS (HTTPD_INTERNAL_SOCKETS + MQTT_SOCKETS + CLIENT_SOCKETS)
#if CONFIG_LWIP_MAX_SOCKETS < RESERVED_SOCKETS + 2
#error "CONFIG_LWIP_MAX_SOCKETS trop bas : il faut au moins 2 sessions web en plus des sockets réservés"
#endif
    hd.max_open_sockets    = CONFIG_LWIP_MAX_SOCKETS - RESERVED_SOCKETS;
    hd.lru_purge_enable    = true;
    hd.keep_alive_enable   = true;
    hd.keep_alive_idle     = 10;
    hd.keep_alive_interval = 5;
    hd.keep_alive_count    = 3;
#endif
    httpd_handle_t server = NULL;
    ESP_ERROR_CHECK(httpd_start(&server, &hd));

    for (size_t i = 0; i < route_count; i++) {
        esp_err_t reg = httpd_register_uri_handler(server, &routes[i]);
        if (reg != ESP_OK) {
            ESP_LOGE(TAG, "route %s not registered: %s", routes[i].uri, esp_err_to_name(reg));
        }
    }

    ESP_LOGI(TAG, "Web UI listening on :%u", (unsigned)hd.server_port);
    return ESP_OK;
}

uint16_t web_ui_port(void)
{
    /* Le port par defaut d'ESP-IDF (80) : le changer ici le change pour le serveur
     * ET pour l'annonce mDNS. */
    const httpd_config_t hd = HTTPD_DEFAULT_CONFIG();
    return hd.server_port;
}
