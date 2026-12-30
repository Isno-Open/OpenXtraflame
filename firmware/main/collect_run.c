/**
 * Collecte de données sur le module (collect_run.h). Les balayages passent par
 * mn_bus_scan_run (micronova.c), en lecture seule par construction (bus_scan.h) ;
 * ce fichier n'émet rien sur le bus.
 */
#include "collect_run.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "bus_scan.h"
#include "micronova.h"
#include "cJSON.h"
#include "esp_app_desc.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "nvs.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "COLLECT";

#define COLLECT_NVS_NS "oxf_collect"
#define COLLECT_TASK_STACK 4096

/* Ce que la page lit pendant une collecte, sous collect_lock. */
static portMUX_TYPE collect_lock = portMUX_INITIALIZER_UNLOCKED;
static bool running = false;
static int  run_space = 0;            /* espace en cours de balayage */
static int  run_slot = -1;            /* emplacement qui recevra la collecte */
static char run_label[COLLECT_LABEL_MAX];
static const char *last_error = "";   /* "", "stove_silent", "save_failed" */

/* Une seule collecte à la fois : son enregistrement, hors de la pile. */
static collect_record_t work;

static void slot_key(int slot, char key[4])
{
    key[0] = 'c'; key[1] = (char)('0' + slot); key[2] = '\0';
}

/* Charge l'emplacement slot dans *out ; faux s'il est vide ou illisible. */
static bool slot_load(nvs_handle_t h, int slot, collect_record_t *out)
{
    char key[4];
    slot_key(slot, key);
    size_t len = sizeof(*out);
    if (nvs_get_blob(h, key, out, &len) != ESP_OK) return false;
    return collect_record_valid(out, len);
}

static bool slot_used(nvs_handle_t h, int slot)
{
    char key[4];
    slot_key(slot, key);
    size_t len = 0;
    return nvs_get_blob(h, key, NULL, &len) == ESP_OK;
}

/* Premier emplacement libre, -1 si tout est pris. Sans espace de noms : tout est libre. */
static int free_slot(void)
{
    nvs_handle_t h;
    if (nvs_open(COLLECT_NVS_NS, NVS_READONLY, &h) != ESP_OK) return 0;
    int slot = -1;
    for (int i = 0; i < COLLECT_MAX && slot < 0; i++) if (!slot_used(h, i)) slot = i;
    nvs_close(h);
    return slot;
}

static void collect_task(void *arg)
{
    (void)arg;
    const char *error = "";
    for (int s = 0; s < COLLECT_SPACES; s++) {
        taskENTER_CRITICAL(&collect_lock);
        run_space = s;
        taskEXIT_CRITICAL(&collect_lock);
        const bus_scan_t *res = mn_bus_scan_run((bus_scan_space_t)s);
        if (res == NULL) { error = "busy"; break; }
        collect_record_space(&work, res);
        /* Le poêle ne répond à rien dès la RAM : rien à garder, aucun emplacement pris. */
        if (s == BUS_SCAN_RAM) {
            int counts[BUS_CELL_STATUS_COUNT];
            collect_space_counts(&work, s, counts);
            if (counts[BUS_CELL_OK] == 0 && counts[BUS_CELL_BAD_CHECKSUM] == 0) { error = "stove_silent"; break; }
        }
    }
    if (error[0] == '\0') {
        /* La seule écriture de la collecte : un blob, une fois, à la fin. */
        char key[4];
        slot_key(run_slot, key);
        nvs_handle_t h;
        esp_err_t err = nvs_open(COLLECT_NVS_NS, NVS_READWRITE, &h);
        if (err == ESP_OK) {
            err = nvs_set_blob(h, key, &work, sizeof(work));
            if (err == ESP_OK) err = nvs_commit(h);
            nvs_close(h);
        }
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "collection not saved: %s", esp_err_to_name(err));
            error = "save_failed";
        } else {
            ESP_LOGI(TAG, "collection saved in slot %d", run_slot);
        }
    }
    taskENTER_CRITICAL(&collect_lock);
    running = false;
    last_error = error;
    run_slot = -1;
    taskEXIT_CRITICAL(&collect_lock);
    bus_scan_release();
    vTaskDelete(NULL);
}

esp_err_t collect_start(const char *label, int64_t client_unix)
{
    if (!collect_label_valid(label)) return ESP_ERR_INVALID_ARG;
    /* Le bus n'a qu'un balayage à la fois : la collecte le garde jusqu'au bout. */
    if (!bus_scan_claim()) return ESP_ERR_INVALID_STATE;
    const int slot = free_slot();
    if (slot < 0) { bus_scan_release(); return ESP_ERR_NO_MEM; }

    const time_t now = time(NULL);
    const int64_t started = now > 1700000000 ? (int64_t)now : (client_unix > 1700000000 ? client_unix : 0);
    const esp_app_desc_t *desc = esp_app_get_description();
    collect_record_init(&work, label, desc ? desc->version : "", (uint16_t)mn_detected_stove_type(),
                        mn_read_only(), started, (uint32_t)(esp_timer_get_time() / 1000000));

    taskENTER_CRITICAL(&collect_lock);
    running = true;
    run_space = 0;
    run_slot = slot;
    last_error = "";
    strlcpy(run_label, label, sizeof(run_label));
    taskEXIT_CRITICAL(&collect_lock);

    if (xTaskCreate(collect_task, "collect", COLLECT_TASK_STACK, NULL, 3, NULL) != pdPASS) {
        taskENTER_CRITICAL(&collect_lock);
        running = false;
        run_slot = -1;
        taskEXIT_CRITICAL(&collect_lock);
        bus_scan_release();
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

char *collect_slot_json(int slot)
{
    if (slot < 0 || slot >= COLLECT_MAX) return NULL;
    collect_record_t *r = malloc(sizeof(*r));
    if (!r) return NULL;
    char *out = NULL;
    nvs_handle_t h;
    if (nvs_open(COLLECT_NVS_NS, NVS_READONLY, &h) == ESP_OK) {
        if (slot_load(h, slot, r)) out = collect_record_json(r, slot, mn_stove_type_name((stove_type_t)r->stove_type), true);
        nvs_close(h);
    }
    free(r);
    return out;
}

char *collect_status_json(void)
{
    bool is_running;
    int space;
    char label[COLLECT_LABEL_MAX];
    const char *error;
    taskENTER_CRITICAL(&collect_lock);
    is_running = running;
    space = run_space;
    error = last_error;
    memcpy(label, run_label, sizeof(label));
    taskEXIT_CRITICAL(&collect_lock);

    cJSON *o = cJSON_CreateObject();
    if (!o) return NULL;
    cJSON *list = cJSON_AddArrayToObject(o, "collections");
    bool ok = list != NULL
        && cJSON_AddBoolToObject(o, "running", is_running)
        && cJSON_AddNumberToObject(o, "max", COLLECT_MAX)
        && cJSON_AddNumberToObject(o, "spaces", COLLECT_SPACES)
        && cJSON_AddNumberToObject(o, "addresses", BUS_SCAN_ADDR_COUNT)
        && cJSON_AddStringToObject(o, "error", error);
    if (ok && is_running) {
        ok = cJSON_AddStringToObject(o, "label", label)
          && cJSON_AddNumberToObject(o, "space_index", space)
          && cJSON_AddStringToObject(o, "space", bus_scan_space_name((bus_scan_space_t)space))
          && cJSON_AddNumberToObject(o, "done", mn_bus_scan_progress());
    }
    /* Le résumé de chaque collecte gardée (sans les valeurs). */
    collect_record_t *r = ok ? malloc(sizeof(*r)) : NULL;
    nvs_handle_t h;
    if (r && nvs_open(COLLECT_NVS_NS, NVS_READONLY, &h) == ESP_OK) {
        for (int i = 0; i < COLLECT_MAX && ok; i++) {
            if (!slot_load(h, i, r)) continue;
            char *js = collect_record_json(r, i, mn_stove_type_name((stove_type_t)r->stove_type), false);
            cJSON *item = js ? cJSON_Parse(js) : NULL;
            free(js);
            if (!item || !cJSON_AddItemToArray(list, item)) { cJSON_Delete(item); ok = false; }
        }
        nvs_close(h);
    }
    if (ok && !r) ok = false;
    free(r);
    char *s = ok ? cJSON_PrintUnformatted(o) : NULL;
    cJSON_Delete(o);
    return s;
}

esp_err_t collect_delete(int slot)
{
    if (slot < 0 || slot >= COLLECT_MAX) return ESP_ERR_INVALID_ARG;
    bool busy;
    taskENTER_CRITICAL(&collect_lock);
    busy = running;
    taskEXIT_CRITICAL(&collect_lock);
    if (busy) return ESP_ERR_INVALID_STATE;
    char key[4];
    slot_key(slot, key);
    nvs_handle_t h;
    esp_err_t err = nvs_open(COLLECT_NVS_NS, NVS_READWRITE, &h);
    if (err != ESP_OK) return err == ESP_ERR_NVS_NOT_FOUND ? ESP_OK : err;
    err = nvs_erase_key(h, key);
    if (err == ESP_ERR_NVS_NOT_FOUND) err = ESP_OK;
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    return err;
}
