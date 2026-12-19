/**
 * openextraflame - retour au launcher ISNO par un appui long sur le bouton.
 *
 * Le contrat est celui du launcher (depot prive Isno-Open/isno-launcher,
 * docs/GARDE-FOU-BOOT-C2.md, §4) : la note de demarrage vit dans une partition data de
 * sous-type 0x42 (« lchr_boot »), un secteur. Une note illisible vaut NONE, et NONE
 * demarre le launcher. Revenir au launcher, c'est donc effacer cette partition et
 * redemarrer. Elle se trouve par esp_partition_find, JAMAIS par une adresse : la table
 * des partitions est celle du launcher, pas celle de ce depot.
 *
 * La decision (duree, annulation, bouton deja enfonce) est dans button_hold.c, essayee
 * sur l'ordinateur ; ici, on lit la broche et on agit.
 */
#include "launcher_return.h"

#include <inttypes.h>
#include "button_hold.h"
#include "hardware_config.h"
#include "leds.h"

#include "esp_log.h"
#include "esp_partition.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "LAUNCHER";

/* Le sous-type de la partition de note du launcher : une valeur du CONTRAT avec le
 * launcher (GARDE-FOU-BOOT-C2.md §4), pas une propriete de la carte. Dite ici seulement. */
#define LAUNCHER_NOTE_SUBTYPE ((esp_partition_subtype_t)0x42)

/* Le pas de lecture du bouton : assez fin pour un appui, sans charger le processeur. */
#define BUTTON_POLL_MS 20

#if CONFIG_BUTTON_ENABLED

static const esp_partition_t *s_note;

static bool button_pressed(void)
{
    int level = gpio_get_level(CONFIG_BUTTON_PIN);
    return CONFIG_BUTTON_ACTIVE_LOW ? level == 0 : level != 0;
}

/* Efface la note et redemarre. Ne rend la main que si l'effacement a echoue. */
static void return_to_launcher(void)
{
    ESP_LOGW(TAG, "appui long : retour au launcher (effacement de la note '%s', 0x%" PRIx32 ")",
             s_note->label, s_note->address);
    esp_err_t err = esp_partition_erase_range(s_note, 0, s_note->size);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "effacement de la note refuse (%s) : on reste ici", esp_err_to_name(err));
        return;
    }
    esp_restart();
}

static void button_task(void *arg)
{
    (void)arg;
    button_hold_t hold;
    button_hold_init(&hold);
    bool shown = false;
    for (;;) {
        uint32_t now_ms = (uint32_t)(esp_timer_get_time() / 1000);
        button_event_t ev = button_hold_step(&hold, button_pressed(), now_ms);
        bool held = ev == BUTTON_HOLDING;
        if (held != shown) {
            leds_set_button_held(held);
            shown = held;
        }
        if (ev == BUTTON_FIRE) {
            return_to_launcher();
            leds_set_button_held(false);
            shown = false;
        }
        vTaskDelay(pdMS_TO_TICKS(BUTTON_POLL_MS));
    }
}

void launcher_return_start(void)
{
    s_note = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, LAUNCHER_NOTE_SUBTYPE, NULL);
    if (s_note == NULL) {
        ESP_LOGI(TAG, "pas de partition de note du launcher : l'appui long ne fait rien");
        return;
    }
    gpio_config_t io = {
        .pin_bit_mask = 1ULL << CONFIG_BUTTON_PIN,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = CONFIG_BUTTON_ACTIVE_LOW ? GPIO_PULLUP_ENABLE : GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
    };
    if (gpio_config(&io) != ESP_OK) {
        ESP_LOGE(TAG, "broche du bouton %d refusee : pas de retour au launcher", (int)CONFIG_BUTTON_PIN);
        return;
    }
    if (xTaskCreate(button_task, "launcher_btn", 3072, NULL, 3, NULL) != pdPASS) {
        ESP_LOGE(TAG, "tache du bouton non creee : pas de retour au launcher");
        return;
    }
    ESP_LOGI(TAG, "appui de %u s sur le bouton (GPIO%d) : retour au launcher",
             BUTTON_HOLD_MS / 1000u, (int)CONFIG_BUTTON_PIN);
}

#else /* pas de bouton declare : rien a surveiller */

void launcher_return_start(void)
{
    (void)TAG;
}

#endif
