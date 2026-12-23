/* Voir click.h. */
#include "click.h"

#include <string.h>

#include "entities.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "micronova.h"
#include "mqtt_bridge.h"
#include "nvs.h"
#include "oic.h"   /* engendré : ce que la carte offre au mikroBUS */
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

/* La valeur d'une de nos entités, pour une Click à écran. Quelle vue, et quand : c'est l'affaire de son pilote. */
static const app_config_t *s_cfg;
static bool value(const char *entity, oic_value_t *out)
{
    static entities_state_t state;   /* à la tâche de la Click seule ; trop gros pour sa pile */
    mn_get_snapshot(&state.stove);
    state.name = s_cfg->stove_name;
    wifi_bridge_address(state.address, sizeof(state.address));
    return entities_value(&state, entity, out);
}

static const oic_service_host_t HOST = {
    .get = oic_https_get, .publish = mqtt_bridge_publish_retained, .announce_soon = click_announce_soon,
    .box = mqtt_bridge_box, .value = value, .nvs_namespace = NVS_NAMESPACE,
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
