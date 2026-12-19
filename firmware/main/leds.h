/**
 * openextraflame - status LEDs
 *
 * Trois sortes de LED, selon ce que la carte DECLARE (boards/<carte>.json, `ui`) :
 *  - une LED RGB (`ui.led_rgb`, Super v1.1) : elle suit le Wi-Fi, avec le code
 *    couleur commun au launcher (status_led.h), et seul leds_set_wifi la change ;
 *  - une LED simple (`ui.led`) : allumee quand tout va bien (leds_set_state) ;
 *  - les quatre LEDs de la carte Black Label d'origine (`leds`) : leds_set_state.
 */

#pragma once

#include "status_led.h"

typedef enum {
    LED_STATE_UNKNOWN,
    LED_STATE_BOOT,
    LED_STATE_AP_MODE,
    LED_STATE_WIFI_OFFLINE,
    LED_STATE_MQTT_OFFLINE,
    LED_STATE_STOVE_OFFLINE,
    LED_STATE_ALL_OK,
    LED_STATE_ERROR,
} led_state_t;

void leds_init(void);
void leds_set_state(led_state_t state);

/* Le lien Wi-Fi, que wifi_bridge.c donne a chaque changement. C'est lui, et lui seul,
 * que montre une LED RGB. Sans LED RGB declaree : sans effet. */
void leds_set_wifi(wifi_link_t link);

/* Appui long en cours sur le bouton (launcher_return.c) : la LED le montre tant qu'il
 * dure, puis reprend son etat. */
void leds_set_button_held(bool held);
