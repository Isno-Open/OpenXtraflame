/* Essais des textes et de l'identité Home Assistant (ha_text.c), sans ESP-IDF.
 * Que mqtt_bridge.c s'en serve est vérifié par run.sh. */
#include <stdio.h>
#include <string.h>
#include "ha_text.h"

static int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { printf("ÉCHEC : %s\n", msg); failures++; } } while (0)

static int slug_is(const char *name, const char *want)
{
    char out[40];
    return ha_slug(name, out, sizeof out) && strcmp(out, want) == 0;
}

int main(void)
{
    /* Chaque texte existe dans les trois langues. */
    for (int id = 0; id < HA_T_COUNT; id++)
        for (int l = 0; l < HA_LANG_COUNT; l++)
            if (ha_text((ha_text_t)id, (uint8_t)l)[0] == '\0') {
                printf("ÉCHEC : texte %d vide en langue %d\n", id, l);
                failures++;
            }
    CHECK(strcmp(ha_text(HA_T_T_AMBIENT, HA_LANG_FR), "Température ambiante") == 0, "nom français changé");
    CHECK(strcmp(ha_text(HA_T_T_AMBIENT, HA_LANG_IT), "Temperatura ambiente") == 0, "nom italien absent");
    CHECK(strcmp(ha_text(HA_T_T_AMBIENT, HA_LANG_EN), "Room temperature") == 0, "nom anglais absent");
    CHECK(strcmp(ha_text(HA_T_T_AMBIENT, HA_LANG_COUNT), "Température ambiante") == 0, "une langue inconnue ne donne pas le français");
    CHECK(strcmp(ha_text(HA_T_T_AMBIENT, 0xFF), "Température ambiante") == 0, "la langue 0xFF ne donne pas le français");
    CHECK(ha_text(HA_T_COUNT, HA_LANG_FR)[0] == '\0', "un texte inconnu n'est pas vide");

    /* Les états : ceux de micronova.h, « inconnu » hors de l'échelle. Ils vont
     * entre apostrophes dans le gabarit Jinja de l'état : aucune apostrophe. */
    CHECK(strcmp(ha_state_text(0, HA_LANG_FR), "Off") == 0, "état 0 n'est pas Off");
    CHECK(strcmp(ha_state_text(4, HA_LANG_IT), "In funzione") == 0, "état 4 italien faux");
    CHECK(strcmp(ha_state_text(9, HA_LANG_EN), "Alarm, waiting for reset") == 0, "état 9 anglais faux");
    CHECK(strcmp(ha_state_text(-1, HA_LANG_EN), "Unknown") == 0, "état -1 n'est pas inconnu");
    CHECK(strcmp(ha_state_text(HA_STATE_COUNT, HA_LANG_IT), "Sconosciuto") == 0, "état hors échelle n'est pas inconnu");
    for (int l = 0; l < HA_LANG_COUNT; l++) {
        for (int s = -1; s <= HA_STATE_COUNT; s++)
            if (strpbrk(ha_state_text(s, (uint8_t)l), "'{}%\\")) {
                printf("ÉCHEC : l'état %d en langue %d casse le gabarit Jinja\n", s, l);
                failures++;
            }
        CHECK(!strpbrk(ha_text(HA_T_CHRONO_ON_WORD, (uint8_t)l), "'{}%\\"), "le mot « actif » casse le gabarit Jinja");
    }

    /* Un module déjà en service garde le français et "poele" ; un neuf part en anglais et "stove". */
    CHECK(ha_lang_missing(true) == HA_LANG_FR, "un module en service perd ses noms français");
    CHECK(ha_lang_missing(false) == HA_LANG_EN, "un module neuf n'est pas en anglais");
    CHECK(strcmp(ha_stove_name_missing(true), "poele") == 0, "un module en service change de topics");
    CHECK(strcmp(ha_stove_name_missing(false), "stove") == 0, "un module neuf s'appelle encore poele");

    /* Le début de l'entity_id. */
    CHECK(slug_is("stove", "stove"), "slug simple");
    CHECK(slug_is("Stufa Soggiorno", "stufa_soggiorno"), "majuscules et espace");
    CHECK(slug_is("Poêle salon", "poele_salon"), "accent non retiré");
    CHECK(slug_is("ÉTÉ à Noël", "ete_a_noel"), "accents majuscules et minuscules");
    CHECK(slug_is("ÇàÑöÜ", "canou"), "cédille, tilde ou tréma non retirés");
    CHECK(slug_is("  --a--b--  ", "a_b"), "séparateurs au bord ou doublés");
    CHECK(slug_is("stufa 2", "stufa_2"), "chiffre perdu");
    CHECK(slug_is("a\xE2\x82\xAC" "b", "a_b"), "caractère de trois octets (€) mal sauté");
    char out[40];
    CHECK(!ha_slug("", out, sizeof out), "nom vide accepté");
    CHECK(!ha_slug("---", out, sizeof out), "nom sans lettre accepté");
    CHECK(!ha_slug("\xE2\x82\xAC", out, sizeof out), "nom d'un seul € accepté");
    CHECK(!ha_slug(NULL, out, sizeof out), "nom NULL accepté");
    char small[4];
    CHECK(!ha_slug("abcd", small, sizeof small), "slug coupé accepté");
    CHECK(ha_slug("abc", small, sizeof small) && strcmp(small, "abc") == 0, "slug qui tient juste refusé");
    CHECK(!ha_slug("ab c", small, sizeof small), "slug coupé au séparateur accepté");

    if (failures) return 1;
    printf("ha_text : noms en trois langues, états sans apostrophe, slug de l'entity_id\n");
    return 0;
}
