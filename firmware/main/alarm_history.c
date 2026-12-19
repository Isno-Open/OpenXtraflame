#include "alarm_history.h"
#include "cJSON.h"
#include "nvs.h"
#include "esp_log.h"
#include "esp_timer.h"
#include <string.h>
#include <time.h>

static const char *TAG = "alarm_hist";
static const char *NVS_NS = "alarmhist";
static const char *NVS_KEY_BUF = "buf";
static const char *NVS_KEY_HEAD = "head";
static const char *NVS_KEY_CNT  = "cnt";

/* La regle (alarmes breves ecartees, ligne ouverte apres ALARM_BRIEF_S) est
 * dans alarm_log.c ; ici, seulement la NVS et le JSON. Le format en NVS ne
 * change pas : un historique deja garde se relit tel quel. */
static alarm_log_t s_log;

static void persist(void)
{
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READWRITE, &h) != ESP_OK) return;
    nvs_set_blob(h, NVS_KEY_BUF, s_log.buf, sizeof(s_log.buf));
    nvs_set_u16(h, NVS_KEY_HEAD, s_log.head);
    nvs_set_u16(h, NVS_KEY_CNT, s_log.count);
    nvs_commit(h);
    nvs_close(h);
}

void alarm_history_init(void)
{
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READONLY, &h) == ESP_OK) {
        size_t sz = sizeof(s_log.buf);
        nvs_get_blob(h, NVS_KEY_BUF, s_log.buf, &sz);
        nvs_get_u16(h, NVS_KEY_HEAD, &s_log.head);
        nvs_get_u16(h, NVS_KEY_CNT, &s_log.count);
        nvs_close(h);
    }
    alarm_log_restore(&s_log);
    ESP_LOGI(TAG, "restored %u events (open code %u)", (unsigned)s_log.count, (unsigned)s_log.code);
}

/* Appele a chaque lecture du code d'alarme (heure valide) : la NVS n'est
 * ecrite que quand l'historique change vraiment (ligne ouverte apres 30 s,
 * ligne fermee), jamais pour une alarme breve. */
void alarm_history_on_code_change(uint8_t new_code, uint32_t now_epoch)
{
    /* La duree sur l'horloge monotone du module (esp_timer, depuis le
     * demarrage) : une correction SNTP ne la fausse pas. */
    const uint32_t mono_s = (uint32_t)(esp_timer_get_time() / 1000000);
    if (alarm_log_update(&s_log, new_code, now_epoch, mono_s)) persist();
}

char *alarm_history_dump_json(void)
{
    cJSON *arr = cJSON_CreateArray();
    uint16_t start = (s_log.count < ALARM_HISTORY_SIZE)
        ? 0
        : s_log.head;
    for (uint16_t i = 0; i < s_log.count; i++) {
        uint16_t idx = (start + i) % ALARM_HISTORY_SIZE;
        const alarm_event_t *e = &s_log.buf[idx];
        cJSON *o = cJSON_CreateObject();
        cJSON_AddNumberToObject(o, "code", e->code);
        cJSON_AddNumberToObject(o, "ts_start", e->ts_start);
        cJSON_AddNumberToObject(o, "ts_end", e->ts_end);
        if (e->ts_end > e->ts_start) {
            cJSON_AddNumberToObject(o, "duration_s", e->ts_end - e->ts_start);
        }
        cJSON_AddItemToArray(arr, o);
    }
    char *out = cJSON_PrintUnformatted(arr);
    cJSON_Delete(arr);
    return out;
}

uint16_t alarm_history_count(void) { return s_log.count; }
