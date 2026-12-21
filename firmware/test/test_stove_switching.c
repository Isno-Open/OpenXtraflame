/* De la déclaration à l'écriture : la table engendrée depuis stoves/<id>.json
 * (tools/gen_stoves.py) donne à stove_plan la façon d'allumer de chaque type.
 * Les valeurs attendues sont écrites ici, d'après leur source : le module
 * d'origine pour Extraflame (docs/REGISTRES.md), micronova_controller pour MCZ.
 *
 *     sh firmware/test/stove_switching.sh */
#include <stdio.h>
#include <string.h>
#include "stove_map.h"

static int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { printf("ÉCHEC : %s (ligne %d)\n", msg, __LINE__); failures++; } } while (0)

static stove_plan_t plan(stove_type_t t, stove_request_t r, uint8_t state)
{
    return stove_plan(r, &stove_map_get(t)->switching, true, state, STOVE_PENDING_NONE);
}

int main(void)
{
    for (int t = STOVE_TYPE_FIRST; t <= STOVE_TYPE_LAST; t++) {
        const stove_map_t *m = stove_map_get((stove_type_t)t);
        CHECK(m->verified == (m->status == STOVE_STATUS_VERIFIED), "verified ne suit pas status");
        if (m->switching.method == STOVE_SWITCH_MANAGED_REGISTER) {
            CHECK(m->switching.reg == 0xE8 && m->switching.on == 0x55 && m->switching.off == 0xAA,
                  "managed_register : pas 0xE8, 0x55, 0xAA du module d'origine");
        }
    }
    /* Extraflame : 0xE8 <- 0x55 pour allumer, 0xAA pour éteindre. */
    stove_plan_t p = plan(STOVE_TYPE_I_VENT, STOVE_REQUEST_ON, 0);
    CHECK(p.count == 1 && p.writes[0].reg == 0xE8 && p.writes[0].value == 0x55, "I_VENT : allumer = 0xE8 <- 0x55");
    p = plan(STOVE_TYPE_I_CANAL_2, STOVE_REQUEST_OFF, 4);
    CHECK(p.count == 1 && p.writes[0].reg == 0xE8 && p.writes[0].value == 0xAA, "I_CANAL_2 : éteindre = 0xE8 <- 0xAA");
    /* MCZ : 0x21 <- 1 pour allumer, 6 pour éteindre, et rien d'autre. */
    const stove_map_t *mcz = stove_map_get(STOVE_TYPE_MCZ_MICRONOVA);
    CHECK(mcz->switching.method == STOVE_SWITCH_STATE_REGISTER, "MCZ : pas par le registre d'état");
    p = plan(STOVE_TYPE_MCZ_MICRONOVA, STOVE_REQUEST_ON, 0);
    CHECK(p.count == 1 && p.writes[0].reg == 0x21 && p.writes[0].value == 0x01, "MCZ : allumer = 0x21 <- 1");
    p = plan(STOVE_TYPE_MCZ_MICRONOVA, STOVE_REQUEST_OFF, 4);
    CHECK(p.count == 1 && p.writes[0].reg == 0x21 && p.writes[0].value == 0x06, "MCZ : éteindre = 0x21 <- 6");
    CHECK(plan(STOVE_TYPE_MCZ_MICRONOVA, STOVE_REQUEST_CLEAR_ALARM, 9).kind == STOVE_PLAN_REFUSED, "MCZ : pas d'acquittement");
    /* MCZ n'est vérifié nulle part, et le dit : statut reported, jamais verified. */
    CHECK(mcz->status == STOVE_STATUS_REPORTED && !mcz->verified, "MCZ : statut autre que reported");
    CHECK(strcmp(stove_map_status_name(mcz->status), "reported") == 0, "MCZ : l'API ne dit pas reported");
    CHECK(strcmp(stove_map_status_name(stove_map_get(STOVE_TYPE_I_VENT)->status), "verified") == 0, "I_VENT : l'API ne dit pas verified");
    CHECK(strcmp(stove_map_status_name(stove_map_get(STOVE_TYPE_I_CALD)->status), "module_table") == 0, "I_CALD : l'API ne dit pas module_table");
    /* MCZ : pas de consigne tant que son échelle (× 2) n'est pas prise en charge. */
    CHECK(mcz->set_amb == SM_NA && mcz->amb_max == 0, "MCZ : consigne déclarée");
    if (failures) { printf("stove_switching : %d échec(s)\n", failures); return 1; }
    printf("stove_switching : chaque type s'allume comme il le déclare\n");
    return 0;
}
