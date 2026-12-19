/*
 * La LED d'etat RGB : ce qu'elle dit, et comment elle le dit. Sans la puce : tout ce
 * qui DECIDE est ici, essaye sur l'ordinateur (firmware/test/test_status_led.c) ;
 * leds.c ne fait que poser ces valeurs sur les broches.
 *
 * Le code couleur est COMMUN au launcher ISNO et a nos deux firmwares (OpenProfalux,
 * OpenXtraflame), decide par Olivier le 2026-12-19 : « le meme schema pour nos 2
 * firmwares ». Il reprend celui du launcher (isno-launcher, embedded/components/
 * isno_core/status_led.h, commit 1683796e) :
 *   rouge fixe        la carte sans AUCUN logiciel : le rouge vient du materiel (R92
 *                     tire GPIO47 a la masse). Le firmware ne le montre JAMAIS ;
 *   magenta fixe      pas de reseau Wi-Fi configure (le point d'acces de
 *                     configuration est la seule porte) ;
 *   bleu clignotant   connexion au Wi-Fi en cours, ou lien perdu qui se retente ;
 *   bleu fixe         connecte.
 *
 * Et un etat bref, qui passe devant le Wi-Fi :
 *   magenta clignotant rapide   appui long en cours sur le bouton (button_hold.h) :
 *                               au bout de 3 s la carte revient au launcher, le
 *                               relacher avant annule. PROPOSITION du 2026-12-19, a
 *                               trancher avec OpenProfalux.
 *
 * Hors de cet appui, la LED ne suit que le Wi-Fi. Le poele, le MQTT et le cloud ne la
 * changent pas : un etat propre au poele se proposera, il ne s'ajoute pas ici sans
 * decision.
 */
#ifndef OPENXFLAME_STATUS_LED_H
#define OPENXFLAME_STATUS_LED_H

#include <stdbool.h>
#include <stdint.h>

/* Les canaux d'une LED RGB. */
typedef enum {
    LED_CH_RED = 0,
    LED_CH_GREEN,
    LED_CH_BLUE,
    LED_CH_COUNT,
} led_channel_t;

/* Les couleurs que le firmware montre, et rien d'autre (pas de rouge : voir plus haut). */
typedef enum {
    LED_COLOR_OFF = 0,
    LED_COLOR_MAGENTA,
    LED_COLOR_BLUE,
    LED_COLOR_COUNT,
} led_color_t;

/* Le lien Wi-Fi tel que wifi_bridge.c le vit. */
typedef enum {
    /* Aucun reseau enregistre : seul le point d'acces de configuration est leve. */
    WIFI_LINK_AWAITING_SETUP = 0,
    /* Station lancee vers le reseau enregistre, ou lien perdu qui se retente. */
    WIFI_LINK_CONNECTING,
    /* Adresse IP obtenue. */
    WIFI_LINK_CONNECTED,
} wifi_link_t;

/* Ce que la LED annonce. Un seul etat a la fois. */
typedef enum {
    LED_STATUS_WIFI_UNCONFIGURED = 0,
    LED_STATUS_WIFI_CONNECTING,
    LED_STATUS_WIFI_CONNECTED,
    LED_STATUS_BUTTON_HELD,
    LED_STATUS_COUNT,
} led_status_t;

typedef enum {
    LED_STEADY = 0,
    LED_BLINK,
    LED_BLINK_FAST,
} led_rhythm_t;

typedef struct {
    led_color_t color;
    led_rhythm_t rhythm;
} led_look_t;

/* Demi-periode du clignotement : allumee 500 ms, eteinte 500 ms, comme le launcher.
 * Un choix d'interface, pas une propriete de la carte. */
#define LED_BLINK_HALF_MS 500u
/* Le clignotement rapide de l'appui long : 100 ms allumee, 100 ms eteinte. */
#define LED_BLINK_FAST_HALF_MS 100u

/* Le lien, depuis ce que wifi_bridge.c sait : un reseau est-il enregistre, et la
 * station a-t-elle son adresse ? Sans reseau enregistre, la station du mode APSTA
 * tourne quand meme (pour le balayage) : elle ne « se connecte » a rien. */
wifi_link_t wifi_link_from(bool sta_configured, bool sta_has_ip);

/* L'etat a montrer : l'appui long en cours d'abord, le lien Wi-Fi sinon. */
led_status_t led_status_derive(wifi_link_t link, bool button_held);

/* LA table etat vers couleur et rythme. Un etat hors table rend OFF fixe. */
led_look_t led_status_look(led_status_t status);

/* Le canal `ch` brille-t-il dans la couleur `color` ? */
bool led_color_has(led_color_t color, led_channel_t ch);

/* La couleur a poser a l'instant `now_ms` : OFF pendant la phase eteinte d'un
 * clignotement, la couleur sinon. */
led_color_t led_color_at(led_look_t look, uint32_t now_ms);

/*
 * Le rapport cyclique d'un canal, sur une echelle de 0 a `duty_full` (100 %).
 * `lit` : le canal doit briller. `brightness_pct` : luminosite declaree, bornee a 100.
 * `active_high` : polarite declaree ; une LED a anode commune (allumee a l'etat BAS)
 * s'eteint en tenant sa broche haute, donc a `duty_full`.
 */
uint32_t led_duty(bool lit, unsigned brightness_pct, bool active_high, uint32_t duty_full);

/* Pour les journaux. Ne jamais s'en servir pour decider. */
const char *led_status_str(led_status_t status);

#endif /* OPENXFLAME_STATUS_LED_H */
