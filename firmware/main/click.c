/* Voir click.h. */
#include "click.h"

#include <string.h>

#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "micronova.h"
#include "mqtt_bridge.h"
#include "nvs.h"
#include "oic.h"   /* engendré : ce que la carte offre au mikroBUS */
#include "screens.h"
#include "wifi_bridge.h"

#define NVS_NAMESPACE "click"
#define NVS_CHOICE    "choice"
#define ANNOUNCE_STACK 4096

static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
static bool s_wanted, s_running;
static bool s_started;   /* click_start est passée : pas en safe mode */

static void announce_task(void *arg)
{
    (void)arg;
    for (;;) {
        portENTER_CRITICAL(&s_mux);
        const bool more = s_wanted;
        s_wanted = false;
        if (!more) s_running = false;
        portEXIT_CRITICAL(&s_mux);
        if (!more) break;
        oic_service_announce();
    }
    vTaskDelete(NULL);
}

void click_announce_soon(void)
{
    if (!click_available()) return;
    portENTER_CRITICAL(&s_mux);
    s_wanted = true;
    const bool launch = !s_running;
    s_running = true;
    portEXIT_CRITICAL(&s_mux);
    if (launch && xTaskCreate(announce_task, "click_ha", ANNOUNCE_STACK, NULL, 3, NULL) != pdPASS) {
        portENTER_CRITICAL(&s_mux);   /* sans mémoire : la prochaine demande réessaiera */
        s_running = false;
        portEXIT_CRITICAL(&s_mux);
    }
}

/* Un écran : l'état du poêle, relu une fois par image (dans `pick`, puis au tour suivant). À la tâche de la Click seule. */
static const app_config_t *s_cfg;
static screens_state_t s_state;
static screens_memory_t s_memory;
static void read_state(void)
{
    mn_get_snapshot(&s_state.stove);
    s_state.name = s_cfg->stove_name;
    wifi_bridge_address(s_state.address, sizeof(s_state.address));
}
static bool value(const char *entity, oic_value_t *out, void *ctx)
{
    (void)ctx;
    if (!s_state.name) read_state();   /* la toute première image */
    return screens_value(&s_state, entity, out);
}
static const char *pick(uint8_t *brightness, void *ctx)
{
    (void)ctx;
    const char *screen = screens_pick(&s_state, &s_memory, (uint32_t)(esp_timer_get_time() / 1000), brightness);
    read_state();
    return screen;
}
static const oic_display_t DISPLAY = { .source = value, .pick = pick };

static const oic_service_host_t HOST = {
    .get = oic_https_get, .publish = mqtt_bridge_publish_retained, .announce_soon = click_announce_soon,
    .box = mqtt_bridge_box, .display = &DISPLAY, .nvs_namespace = NVS_NAMESPACE,
};

bool click_available(void) { return OIC_BOARD_PINS != 0 && OIC_MAX_MA_3V3 + OIC_MAX_MA_5V > 0; }

void click_start(const app_config_t *cfg)
{
    char choice[OIC_ID_MAX] = OIC_AUTO;
    size_t size = sizeof(choice);
    nvs_handle_t h;
    if (!click_available()) return;
    s_cfg = cfg;
    s_started = true;
    if (nvs_open(NVS_NAMESPACE, NVS_READONLY, &h) == ESP_OK) {
        if (nvs_get_str(h, NVS_CHOICE, choice, &size) != ESP_OK) strlcpy(choice, OIC_AUTO, sizeof(choice));
        nvs_close(h);
    }
    oic_service_apply(&HOST, choice, false);
}

bool click_choose(const char *choice)
{
    nvs_handle_t h;
    if (!click_available() || !oic_choice_ok(choice) || nvs_open(NVS_NAMESPACE, NVS_READWRITE, &h) != ESP_OK) return false;
    const bool saved = nvs_set_str(h, NVS_CHOICE, choice) == ESP_OK && nvs_commit(h) == ESP_OK;
    nvs_close(h);
    if (saved && s_started) oic_service_apply(&HOST, choice, false);
    return saved;
}

void click_forget_choice(void)
{
    nvs_handle_t h;
    if (nvs_open(NVS_NAMESPACE, NVS_READWRITE, &h) != ESP_OK) return;
    nvs_erase_key(h, NVS_CHOICE);
    nvs_commit(h);
    nvs_close(h);
}
