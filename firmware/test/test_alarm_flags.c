/* Les huit alarmes que le module publie une à une (binary_sensor Home
 * Assistant, entités d'un écran) : le registre 0x33 porte UN code, pas des
 * bits. Avant ce correctif, le code était lu comme un champ de bits : un échec
 * d'allumage (0x08) allumait « extracteur », une porte ouverte du Terry Plus
 * (0x90) allumait « échec allumage » et « vis sans fin ».
 *
 *     sh firmware/test/alarm_sensors.sh */
#include <stdio.h>
#include <stdbool.h>
#include <stddef.h>
#include "stove_map.h"

static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { printf("ÉCHEC (ligne %d) : ", __LINE__); printf(__VA_ARGS__); puts(""); failures++; } } while (0)

enum { SONDA, HOT, CORTO, ASPIRATORE, ACCENSIONE, FIAMMA, DEPRESSIONE, COCLEA, NONE };
static const char *const NAMES[] = { "sonda_fumi", "hot_fumi", "fumi_corto", "aspiratore", "no_accensione", "no_fiamma", "depression", "coclea_cmd" };

/* Vrai seulement pour l'alarme `only` (NONE : aucune). */
static bool just(stove_type_t t, uint8_t code, int only)
{
    const stove_alarm_flags_t f = stove_map_alarm_flags(t, code);
    const bool on[] = { f.sonda_fumi, f.hot_fumi, f.fumi_corto, f.aspiratore, f.no_accensione, f.no_fiamma, f.depression, f.coclea_cmd };
    bool ok = true;
    for (int i = 0; i < 8; i++) {
        if (on[i] != (i == only)) { printf("  type %d, code 0x%02X : %s %s\n", (int)t, code, NAMES[i], on[i] ? "vraie" : "fausse"); ok = false; }
    }
    return ok;
}

int main(void)
{
    /* Les codes communs à tous les types (docs/MAINTENANCE.md), sur chaque type. */
    static const struct { uint8_t code; int only; } COMMON[] = {
        { 0x00, NONE }, { 0x01, SONDA }, { 0x02, HOT }, { 0x03, CORTO }, { 0x04, ASPIRATORE },
        { 0x08, ACCENSIONE }, { 0x10, FIAMMA }, { 0x20, DEPRESSIONE }, { 0xFF, NONE },
    };
    for (int t = STOVE_TYPE_FIRST; t <= STOVE_TYPE_LAST; t++) {
        for (size_t i = 0; i < sizeof COMMON / sizeof COMMON[0]; i++)
            CHECK(just((stove_type_t)t, COMMON[i].code, COMMON[i].only), "code commun 0x%02X sur le type %d", COMMON[i].code, t);
        /* La vis sans fin : le code propre au type, et lui seul. */
        const uint8_t auger = stove_map_get((stove_type_t)t)->al_comando_coclea;
        if (auger) CHECK(just((stove_type_t)t, auger, COCLEA), "vis sans fin 0x%02X sur le type %d", auger, t);
    }

    /* Ce que la lecture en bits faisait, nommé : chacun doit rester faux. */
    CHECK(just(STOVE_TYPE_I_CANAL_2, 0x90, NONE), "porte ouverte du Terry Plus (0x90) : aucune des huit");
    CHECK(just(STOVE_TYPE_I_CANAL_2, 0x84, NONE), "trappe du Terry Plus (0x84) : aucune des huit");
    CHECK(just(STOVE_TYPE_I_CANAL_2, 0xC0, COCLEA), "vis sans fin du Terry Plus : 0xC0");
    CHECK(just(STOVE_TYPE_I_VENT, 0xC0, NONE), "0xC0 n'est pas la vis sans fin d'I_VENT");
    CHECK(just(STOVE_TYPE_I_VENT, 0x82, COCLEA), "vis sans fin d'I_VENT : 0x82");
    CHECK(just(STOVE_TYPE_I_IDRO, 0x81, NONE), "sonde eau (0x81) : aucune des huit");
    CHECK(just(STOVE_TYPE_I_VENT, 0x40, NONE), "0x40 n'est aucune alarme connue");
    CHECK(just(STOVE_TYPE_I_VENT, 0x80, NONE), "0x80 n'est aucune alarme connue");

    if (!failures) puts("Alarmes publiées une à une : OK");
    return failures ? 1 : 0;
}
