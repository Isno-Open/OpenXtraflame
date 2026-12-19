/* L'appui long qui ramene au launcher : la decision. Voir button_hold.h, et
 * button_hold.sh pour les mutations. */
#include <stdio.h>
#include "button_hold.h"

static int fails;
#define CHECK(cond, msg) do { if (!(cond)) { printf("ÉCHEC : %s\n", msg); fails++; } } while (0)

/* Tient le bouton de `from` a `to` par pas de 20 ms (le pas de launcher_return.c) et
 * compte les decisions. */
static int fires_between(button_hold_t *h, uint32_t from, uint32_t to, bool pressed, uint32_t *first)
{
    int n = 0;
    for (uint32_t t = from; t <= to; t += 20) {
        if (button_hold_step(h, pressed, t) == BUTTON_FIRE) {
            if (n == 0 && first) *first = t;
            n++;
        }
    }
    return n;
}

int main(void)
{
    button_hold_t h;
    uint32_t at = 0;

    /* Un appui de 3 s qui commence pendant que le firmware tourne : une decision, a 3 s. */
    button_hold_init(&h);
    fires_between(&h, 0, 100, false, NULL);
    CHECK(button_hold_step(&h, true, 120) == BUTTON_HOLDING, "un appui ne se montre pas sur la LED");
    CHECK(fires_between(&h, 140, 120 + BUTTON_HOLD_MS - 20, true, NULL) == 0, "le retour part avant 3 s");
    CHECK(fires_between(&h, 120 + BUTTON_HOLD_MS, 120 + BUTTON_HOLD_MS, true, &at) == 1, "le retour ne part pas a 3 s");
    /* Le doigt reste dessus : pas de seconde decision. */
    CHECK(fires_between(&h, 120 + BUTTON_HOLD_MS + 20, 20000, true, NULL) == 0, "le retour part plusieurs fois pour un appui");

    /* Relache avant 3 s : annule, et l'appui suivant repart de zero. */
    button_hold_init(&h);
    button_hold_step(&h, false, 0);
    CHECK(fires_between(&h, 20, 2900, true, NULL) == 0, "un appui court ramene au launcher");
    CHECK(button_hold_step(&h, false, 2920) == BUTTON_IDLE, "un relachement ne rend pas la main");
    CHECK(fires_between(&h, 2940, 2940 + BUTTON_HOLD_MS - 20, true, NULL) == 0,
          "le temps d'un appui relache compte dans le suivant");
    CHECK(fires_between(&h, 2940 + BUTTON_HOLD_MS, 2940 + BUTTON_HOLD_MS, true, NULL) == 1,
          "un second appui complet ne ramene pas au launcher");

    /* Enfonce des le depart (ou colle) : rien, tant qu'il n'a pas ete relache. */
    button_hold_init(&h);
    CHECK(fires_between(&h, 0, 10000, true, NULL) == 0, "un bouton enfonce au depart ramene au launcher");
    CHECK(button_hold_step(&h, true, 10020) == BUTTON_IDLE, "un bouton enfonce au depart allume le retour de la LED");
    button_hold_step(&h, false, 10040);
    CHECK(fires_between(&h, 10060, 10060 + BUTTON_HOLD_MS, true, NULL) == 1, "apres un relachement, l'appui long ne marche pas");

    /* Bouton jamais touche : rien. */
    button_hold_init(&h);
    CHECK(fires_between(&h, 0, 60000, false, NULL) == 0, "un bouton au repos ramene au launcher");

    /* Passage de l'horloge a zero pendant l'appui. */
    button_hold_init(&h);
    button_hold_step(&h, false, 0xFFFFFF00u);
    button_hold_step(&h, true, 0xFFFFFF10u);
    CHECK(button_hold_step(&h, true, 0x00000010u) == BUTTON_HOLDING, "l'horloge qui repasse a zero declenche le retour");
    CHECK(button_hold_step(&h, true, 0xFFFFFF10u + BUTTON_HOLD_MS) == BUTTON_FIRE, "l'horloge qui repasse a zero bloque le retour");

    if (fails) return 1;
    printf("bouton : 3 s d'appui ramenent au launcher, une fois, jamais un bouton deja enfonce\n");
    return 0;
}
