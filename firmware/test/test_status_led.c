/* La LED d'etat RGB : le code couleur commun au launcher, la polarite et la
 * luminosite declarees. Essais sur l'ordinateur, sans ESP-IDF (voir led_status.sh,
 * qui les fait aussi echouer sur des mutations). */
#include <stdio.h>
#include "status_led.h"

static int fails;
#define CHECK(cond, msg) do { if (!(cond)) { printf("ÉCHEC : %s\n", msg); fails++; } } while (0)

/* La declaration de la Super v1.1 (boards/isno-super.json, ui) : anode commune, donc
 * active basse, rouge 8 %, vert 0, bleu 3 %. Le pilote reel les lit dans board_pins.h ;
 * led_status.sh verifie que l'en-tete engendre dit bien ces valeurs. */
#define FULL (1u << 13)
static const unsigned PCT[LED_CH_COUNT] = { [LED_CH_RED] = 8, [LED_CH_GREEN] = 0, [LED_CH_BLUE] = 3 };

static uint32_t duty_of(led_status_t s, led_channel_t ch, uint32_t now_ms)
{
    led_color_t c = led_color_at(led_status_look(s), now_ms);
    return led_duty(led_color_has(c, ch), PCT[ch], false, FULL);
}

int main(void)
{
    /* Le lien, depuis ce que sait le Wi-Fi. */
    CHECK(wifi_link_from(false, false) == WIFI_LINK_AWAITING_SETUP, "sans reseau enregistre : pas en attente de configuration");
    CHECK(wifi_link_from(false, true) == WIFI_LINK_AWAITING_SETUP, "sans reseau enregistre, une adresse ne fait pas « connecte »");
    CHECK(wifi_link_from(true, false) == WIFI_LINK_CONNECTING, "reseau enregistre sans adresse : pas « connexion en cours »");
    CHECK(wifi_link_from(true, true) == WIFI_LINK_CONNECTED, "adresse obtenue : pas « connecte »");

    /* Chaque lien a son etat, distinct des autres. */
    CHECK(led_status_derive(WIFI_LINK_AWAITING_SETUP, false) == LED_STATUS_WIFI_UNCONFIGURED, "attente de configuration mal derivee");
    CHECK(led_status_derive(WIFI_LINK_CONNECTING, false) == LED_STATUS_WIFI_CONNECTING, "connexion en cours mal derivee");
    CHECK(led_status_derive(WIFI_LINK_CONNECTED, false) == LED_STATUS_WIFI_CONNECTED, "connecte mal derive");

    /* L'appui long passe devant le Wi-Fi, quel que soit le lien ; relache, le lien revient. */
    for (int l = WIFI_LINK_AWAITING_SETUP; l <= WIFI_LINK_CONNECTED; l++)
        CHECK(led_status_derive((wifi_link_t)l, true) == LED_STATUS_BUTTON_HELD, "l'appui long ne se voit pas sur la LED");
    led_look_t h = led_status_look(LED_STATUS_BUTTON_HELD);
    CHECK(h.color == LED_COLOR_MAGENTA && h.rhythm == LED_BLINK_FAST, "appui long : pas magenta clignotant rapide");
    CHECK(led_color_at(h, 0) == LED_COLOR_MAGENTA && led_color_at(h, LED_BLINK_FAST_HALF_MS) == LED_COLOR_OFF
          && led_color_at(h, 2 * LED_BLINK_FAST_HALF_MS) == LED_COLOR_MAGENTA, "appui long : le clignotement rapide ne bat pas");

    /* Le code couleur commun. */
    led_look_t u = led_status_look(LED_STATUS_WIFI_UNCONFIGURED);
    led_look_t c = led_status_look(LED_STATUS_WIFI_CONNECTING);
    led_look_t k = led_status_look(LED_STATUS_WIFI_CONNECTED);
    CHECK(u.color == LED_COLOR_MAGENTA && u.rhythm == LED_STEADY, "pas de Wi-Fi configure : pas magenta fixe");
    CHECK(c.color == LED_COLOR_BLUE && c.rhythm == LED_BLINK, "connexion en cours : pas bleu clignotant");
    CHECK(k.color == LED_COLOR_BLUE && k.rhythm == LED_STEADY, "connecte : pas bleu fixe");
    led_look_t bad = led_status_look(LED_STATUS_COUNT);
    CHECK(bad.color == LED_COLOR_OFF, "un etat hors table allume la LED");

    /* Les couleurs en canaux. Le rouge seul n'existe pas : c'est le materiel sans logiciel. */
    CHECK(led_color_has(LED_COLOR_MAGENTA, LED_CH_RED) && led_color_has(LED_COLOR_MAGENTA, LED_CH_BLUE)
          && !led_color_has(LED_COLOR_MAGENTA, LED_CH_GREEN), "magenta n'est pas rouge et bleu");
    CHECK(!led_color_has(LED_COLOR_BLUE, LED_CH_RED) && led_color_has(LED_COLOR_BLUE, LED_CH_BLUE)
          && !led_color_has(LED_COLOR_BLUE, LED_CH_GREEN), "bleu n'est pas le bleu seul");
    for (int ch = 0; ch < LED_CH_COUNT; ch++)
        CHECK(!led_color_has(LED_COLOR_OFF, (led_channel_t)ch), "eteinte allume un canal");
    for (int col = 0; col < LED_COLOR_COUNT; col++)
        CHECK(!(led_color_has((led_color_t)col, LED_CH_RED) && !led_color_has((led_color_t)col, LED_CH_BLUE)),
              "une couleur du firmware montre du rouge sans bleu (le rouge est reserve au materiel)");

    /* Le rythme : le clignotement alterne, le fixe ne s'eteint jamais. */
    CHECK(led_color_at(c, 0) == LED_COLOR_BLUE, "clignotement : premiere phase eteinte");
    CHECK(led_color_at(c, LED_BLINK_HALF_MS) == LED_COLOR_OFF, "clignotement : la LED ne s'eteint jamais (etat fige)");
    CHECK(led_color_at(c, 2 * LED_BLINK_HALF_MS) == LED_COLOR_BLUE, "clignotement : la LED ne se rallume pas");
    CHECK(led_color_at(k, LED_BLINK_HALF_MS) == LED_COLOR_BLUE, "bleu fixe : la LED clignote");
    CHECK(led_color_at(u, LED_BLINK_HALF_MS) == LED_COLOR_MAGENTA, "magenta fixe : la LED clignote");

    /* La polarite : active basse, une LED eteinte tient sa broche HAUTE tout le temps. */
    CHECK(led_duty(false, 8, false, FULL) == FULL, "active basse : eteinte ne tient pas la broche haute");
    CHECK(led_duty(false, 8, true, FULL) == 0, "active haute : eteinte ne tient pas la broche basse");
    /* La luminosite : 8 % de 8192 = 655, 3 % = 246 (arrondis au plus proche). */
    CHECK(led_duty(true, 8, true, FULL) == 655, "active haute : 8 % mal calcule");
    CHECK(led_duty(true, 8, false, FULL) == FULL - 655, "active basse : 8 % mal calcule");
    CHECK(led_duty(true, 3, false, FULL) == FULL - 246, "active basse : 3 % mal calcule");
    CHECK(led_duty(true, 0, false, FULL) == FULL, "un canal a 0 % s'allume");
    CHECK(led_duty(true, 250, true, FULL) == FULL, "une luminosite au-dela de 100 % n'est pas bornee");

    /* Bout a bout sur la Super : jamais un canal a pleine puissance (le « bleu petant »
     * de la rc9), et le vert, a 0 %, toujours eteint. */
    for (int s = 0; s < LED_STATUS_COUNT; s++) {
        for (uint32_t t = 0; t < 4 * LED_BLINK_HALF_MS; t += LED_BLINK_HALF_MS / 2) {
            for (int ch = 0; ch < LED_CH_COUNT; ch++) {
                uint32_t d = duty_of((led_status_t)s, (led_channel_t)ch, t);
                CHECK(d >= FULL - (FULL * PCT[ch] + 50) / 100, "un canal brille plus que sa luminosite declaree");
            }
            CHECK(duty_of((led_status_t)s, LED_CH_GREEN, t) == FULL, "le vert s'allume");
        }
    }
    CHECK(duty_of(LED_STATUS_WIFI_UNCONFIGURED, LED_CH_RED, 0) == FULL - 655
          && duty_of(LED_STATUS_WIFI_UNCONFIGURED, LED_CH_BLUE, 0) == FULL - 246, "magenta : rouge 8 % et bleu 3 % attendus");
    CHECK(duty_of(LED_STATUS_WIFI_CONNECTED, LED_CH_RED, 0) == FULL, "bleu fixe : le rouge n'est pas tenu eteint");

    if (fails) return 1;
    printf("led : code couleur commun, polarite et luminosite declarees\n");
    return 0;
}
