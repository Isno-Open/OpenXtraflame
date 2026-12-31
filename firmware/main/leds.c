/**
 * openextraflame - LED status indicators
 *
 * Ce que la carte declare decide du pilote, a la COMPILATION (board_pins.h) :
 *  - LED RGB (STATUS_LED_RGB_KIND, Super v1.1) : trois canaux en PWM (LEDC), la
 *    polarite et la luminosite de la declaration, la couleur de status_led.c ;
 *  - LED adressable (STATUS_LED_KIND_RGB_ADDRESSABLE, ATOM Lite) : une SK6812, une
 *    seule broche, par le peripherique RMT ; meme code couleur, memes regles ;
 *  - LED simple (STATUS_LED_ENABLED) : allumee quand tout va bien ;
 *  - TARGET_BLACKLABEL : les 4 LEDs d'origine (POWER, BLE, WIFI, SERVER).
 *
 * ⚠️ UN SEUL PILOTE POSSEDE LES BROCHES DE LA LED RGB : ce fichier, par LEDC. Le
 * launcher l'a appris le 2026-12-18 (« gpio: conflict found for GPIO[26] ») : une
 * broche configuree en GPIO puis prise par LEDC n'est plus pilotable. gen_board.py
 * laisse donc STATUS_LED_ENABLED a 0 quand une LED RGB est declaree, et
 * firmware/test/run.sh verifie qu'aucun autre fichier ne nomme ces broches.
 *
 * Avant ce pilote, la Super v1.1 etait vue comme la v1.0 (une LED simple sur GPIO26,
 * active haute) : le bleu, actif BAS, brillait a pleine puissance des que tout
 * n'allait pas bien, et le rouge (tire a la masse par R92) restait allume.
 */

#include "leds.h"
#include "hardware_config.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "LED";

#if STATUS_LED_RGB_KIND != STATUS_LED_KIND_NONE

#include "esp_timer.h"

_Static_assert(STATUS_LED_RGB_KIND == STATUS_LED_KIND_RGB_DISCRETE || STATUS_LED_RGB_KIND == STATUS_LED_KIND_RGB_ADDRESSABLE,
               "LED RGB declaree d'une sorte que ce pilote ne sait pas piloter");

static const unsigned BRIGHTNESS_PCT[LED_CH_COUNT] = {
    [LED_CH_RED]   = STATUS_LED_BRIGHTNESS_RED_PCT,
    [LED_CH_GREEN] = STATUS_LED_BRIGHTNESS_GREEN_PCT,
    [LED_CH_BLUE]  = STATUS_LED_BRIGHTNESS_BLUE_PCT,
};

/* Le pas de la tache : bien sous la demi-periode du clignotement. */
#define LED_TICK_MS       50

static volatile wifi_link_t s_link = WIFI_LINK_AWAITING_SETUP;
/* Rien n'est montre avant que le Wi-Fi ait dit ou il en est : une carte configuree
 * ne passe pas par le magenta au demarrage. */
static volatile bool s_link_known;
static bool s_ready;

#if STATUS_LED_RGB_KIND == STATUS_LED_KIND_RGB_DISCRETE

#include "driver/ledc.h"

static const gpio_num_t PIN[LED_CH_COUNT] = {
    [LED_CH_RED]   = STATUS_LED_PIN_RED,
    [LED_CH_GREEN] = STATUS_LED_PIN_GREEN,
    [LED_CH_BLUE]  = STATUS_LED_PIN_BLUE,
};
/* Le PWM du launcher : 13 bits a 5 kHz, sans scintillement visible, et 3 % s'y ecrit
 * a 0,01 % pres. Le plein (100 %) vaut 2^13 dans LEDC, pas 2^13 - 1. */
#define LED_SPEED_MODE    LEDC_LOW_SPEED_MODE
#define LED_TIMER         LEDC_TIMER_0
#define LED_RESOLUTION    LEDC_TIMER_13_BIT
#define LED_DUTY_FULL     (1u << 13)
#define LED_FREQ_HZ       5000
/* Le premier canal LEDC pris ; les trois suivent. Aucun autre code du firmware ne se
 * sert de LEDC. */
#define LED_FIRST_CHANNEL LEDC_CHANNEL_0
static void show(led_color_t color)
{
    for (int ch = 0; ch < LED_CH_COUNT; ch++) {
        uint32_t duty = led_duty(led_color_has(color, (led_channel_t)ch), BRIGHTNESS_PCT[ch],
                                 STATUS_LED_RGB_ACTIVE_HIGH != 0, LED_DUTY_FULL);
        ledc_set_duty(LED_SPEED_MODE, (ledc_channel_t)(LED_FIRST_CHANNEL + ch), duty);
        ledc_update_duty(LED_SPEED_MODE, (ledc_channel_t)(LED_FIRST_CHANNEL + ch));
    }
}

static bool output_init(void)
{
    ledc_timer_config_t timer = {
        .speed_mode      = LED_SPEED_MODE,
        .duty_resolution = LED_RESOLUTION,
        .timer_num       = LED_TIMER,
        .freq_hz         = LED_FREQ_HZ,
        .clk_cfg         = LEDC_AUTO_CLK,
    };
    if (ledc_timer_config(&timer) != ESP_OK) {
        ESP_LOGE(TAG, "minuterie PWM refusee : LED non pilotee");
        return false;
    }
    for (int ch = 0; ch < LED_CH_COUNT; ch++) {
        /* Eteinte au depart, polarite comprise : une anode commune s'eteint HAUTE, ce
         * qui eteint aussi le rouge que R92 allume sans logiciel. */
        ledc_channel_config_t c = {
            .gpio_num   = PIN[ch],
            .speed_mode = LED_SPEED_MODE,
            .channel    = (ledc_channel_t)(LED_FIRST_CHANNEL + ch),
            .timer_sel  = LED_TIMER,
            .duty       = led_duty(false, BRIGHTNESS_PCT[ch], STATUS_LED_RGB_ACTIVE_HIGH != 0,
                                   LED_DUTY_FULL),
            .hpoint     = 0,
        };
        if (ledc_channel_config(&c) != ESP_OK) {
            ESP_LOGE(TAG, "canal PWM de la broche %d refuse : LED non pilotee", (int)PIN[ch]);
            return false;
        }
    }
    return true;
}

#else /* STATUS_LED_KIND_RGB_ADDRESSABLE */

#include "driver/rmt_encoder.h"
#include "driver/rmt_tx.h"

/* Le bit d'une SK6812, en pas de 0,1 us (sa fiche : 0 = 0,3 us haut puis 0,9 bas ; 1 = 0,6 puis 0,6, a 0,15 us
 * pres). Une WS2812B accepte les memes durees. La remise a zero (80 us bas) vient du repos de la ligne : deux
 * envois sont separes d'au moins LED_TICK_MS. */
#define LED_RMT_HZ        10000000
#define LED_BIT0_HIGH     3
#define LED_BIT0_LOW      9
#define LED_BIT1_HIGH     6
#define LED_BIT1_LOW      6
#define LED_RMT_SYMBOLS   64   /* un bloc de memoire RMT de l'ESP32 : 24 bits y tiennent */
#define LED_SEND_MS       20

static rmt_channel_handle_t s_rmt;
static rmt_encoder_handle_t s_encoder;

static void show(led_color_t color)
{
    /* Statique : le RMT lit ces octets apres le retour de rmt_transmit. */
    static uint8_t pixel[LED_PIXEL_BYTES];
    const rmt_transmit_config_t once = { .loop_count = 0 };
    led_pixel(color, BRIGHTNESS_PCT, pixel);
    if (rmt_transmit(s_rmt, s_encoder, pixel, sizeof pixel, &once) == ESP_OK) rmt_tx_wait_all_done(s_rmt, LED_SEND_MS);
}

static bool output_init(void)
{
    const rmt_tx_channel_config_t channel = {
        .gpio_num          = STATUS_LED_PIN_DATA,
        .clk_src           = RMT_CLK_SRC_DEFAULT,
        .resolution_hz     = LED_RMT_HZ,
        .mem_block_symbols = LED_RMT_SYMBOLS,
        .trans_queue_depth = 1,
    };
    const rmt_bytes_encoder_config_t bytes = {
        .bit0 = { .level0 = 1, .duration0 = LED_BIT0_HIGH, .level1 = 0, .duration1 = LED_BIT0_LOW },
        .bit1 = { .level0 = 1, .duration0 = LED_BIT1_HIGH, .level1 = 0, .duration1 = LED_BIT1_LOW },
        .flags.msb_first = 1,
    };
    if (rmt_new_tx_channel(&channel, &s_rmt) != ESP_OK || rmt_new_bytes_encoder(&bytes, &s_encoder) != ESP_OK ||
        rmt_enable(s_rmt) != ESP_OK) {
        ESP_LOGE(TAG, "RMT refuse : LED adressable non pilotee");
        return false;
    }
    return true;
}

#endif

static void led_task(void *arg)
{
    (void)arg;
    led_status_t last_status = LED_STATUS_COUNT;
    led_color_t last_color = LED_COLOR_COUNT;
    for (;;) {
        led_color_t color = LED_COLOR_OFF;
        if (s_link_known) {
            led_status_t status = led_status_derive(s_link);
            if (status != last_status) {
                ESP_LOGI(TAG, "etat : %s", led_status_str(status));
                last_status = status;
            }
            uint32_t now_ms = (uint32_t)(esp_timer_get_time() / 1000);
            color = led_color_at(led_status_look(status), now_ms);
        }
        if (color != last_color) {
            show(color);
            last_color = color;
        }
        vTaskDelay(pdMS_TO_TICKS(LED_TICK_MS));
    }
}

void leds_init(void)
{
    if (s_ready) return;
    if (!output_init()) return;
    if (xTaskCreate(led_task, "status_led", 2560, NULL, 2, NULL) != pdPASS) {
        ESP_LOGE(TAG, "tache de la LED d'etat non creee");
        return;
    }
    s_ready = true;
}

/* La LED RGB ne suit que le Wi-Fi (status_led.h) : l'etat applicatif ne la change pas. */
void leds_set_state(led_state_t state)
{
    (void)state;
}

void leds_set_wifi(wifi_link_t link)
{
    s_link = link;
    s_link_known = true;
}

#else /* pas de LED RGB declaree : LED simple et/ou LEDs d'origine, comme avant */

#if STATUS_LED_ENABLED || defined(TARGET_BLACKLABEL)
static void gpio_output(int pin)
{
    if (pin < 0) return;
    gpio_config_t io = {
        .pin_bit_mask = (1ULL << pin),
        .mode = GPIO_MODE_OUTPUT,
    };
    gpio_config(&io);
}
#endif

void leds_init(void)
{
#if STATUS_LED_ENABLED
    gpio_output(STATUS_LED_PIN);
#endif
#ifdef TARGET_BLACKLABEL
    gpio_output(LED_POWER_PIN);
    gpio_output(LED_BLE_PIN);
    gpio_output(LED_WIFI_PIN);
    gpio_output(LED_SERVER_PIN);
#endif
    leds_set_state(LED_STATE_BOOT);
}

#ifdef TARGET_BLACKLABEL
static void set_pin(int pin, int on)
{
    if (pin < 0) return;
    /* LED_ACTIVE_HIGH vaut 0 ou 1 (gen_board.py) : #if, pas #ifdef, qui la disait
     * toujours vraie et ignorait la polarite declaree. */
#if LED_ACTIVE_HIGH
    gpio_set_level(pin, on ? 1 : 0);
#else
    gpio_set_level(pin, on ? 0 : 1);
#endif
}
#endif

void leds_set_state(led_state_t state)
{
#if STATUS_LED_ENABLED
    /* Simple on/off for the single onboard LED */
    int on = (state == LED_STATE_ALL_OK) ? 1 : 0;
    #if STATUS_LED_INVERTED
    gpio_set_level(STATUS_LED_PIN, on ? 0 : 1);
    #else
    gpio_set_level(STATUS_LED_PIN, on ? 1 : 0);
    #endif
#endif

#ifdef TARGET_BLACKLABEL
    /* Reuse Extraflame's 4 LEDs as our own status */
    set_pin(LED_POWER_PIN,  1);                     /* always on when powered */
    set_pin(LED_BLE_PIN,    state == LED_STATE_AP_MODE);
    set_pin(LED_WIFI_PIN,   state != LED_STATE_WIFI_OFFLINE
                          && state != LED_STATE_AP_MODE
                          && state != LED_STATE_BOOT);
    set_pin(LED_SERVER_PIN, state == LED_STATE_ALL_OK
                          || state == LED_STATE_STOVE_OFFLINE);
#endif
    (void)state;
    (void)TAG;
}

/* Une LED simple ne sait pas dire l'etat du Wi-Fi : leds_set_state s'en charge. */
void leds_set_wifi(wifi_link_t link)
{
    (void)link;
}

#endif
