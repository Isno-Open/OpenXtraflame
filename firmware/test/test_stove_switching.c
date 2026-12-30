/* De la déclaration à l'écriture : la table engendrée depuis stoves/<id>.json
 * (tools/gen_stoves.py) donne à stove_plan la façon d'allumer de chaque type.
 * Les valeurs attendues sont écrites ici, d'après leur source : le module
 * d'origine pour Extraflame (docs/REGISTRES.md), micronova_controller pour MCZ.
 *
 *     sh firmware/test/stove_switching.sh */
#include <stdio.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include "stove_map.h"

static int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { printf("ÉCHEC : %s (ligne %d)\n", msg, __LINE__); failures++; } } while (0)

static stove_plan_t plan(stove_type_t t, stove_request_t r, uint8_t state)
{
    return stove_plan(r, &stove_map_get(t)->switching, true, state, STOVE_PENDING_NONE);
}

/* La décision de main (4298f1c, stove_command.c), FIGÉE ici comme oracle : pour
 * les 12 types Extraflame, l'allumage déclaré doit produire exactement ces
 * écritures, avec les mêmes gardes par état (demande de Zippos92 sur #40 :
 * jamais 0x21 en état 8, acquittement en état 9 = 0xE8 <- 0xAA puis
 * 0x21 <- 0). Ce n'est pas une seconde définition de la règle : c'est le
 * comportement vérifié sur poêle qu'on s'interdit de changer. Seuls les
 * libellés du journal ont changé, ils ne sont pas comparés. */
typedef struct { stove_plan_kind_t kind; int count; uint16_t reg[2]; uint8_t val[2]; } frozen_t;

static frozen_t frozen_write1(uint16_t reg, uint8_t val)
{
    frozen_t f = { STOVE_PLAN_WRITE, 1, { reg, 0 }, { val, 0 } };
    return f;
}

static frozen_t frozen_plan(stove_request_t r, bool online, uint8_t s, stove_pending_t pd)
{
    const frozen_t refused = { STOVE_PLAN_REFUSED, 0, { 0, 0 }, { 0, 0 } };
    const frozen_t nothing = { STOVE_PLAN_NOTHING, 0, { 0, 0 }, { 0, 0 } };
    const bool stopped = s == 0 || s == 6, alarm = s == 8 || s == 9, running = (s >= 1 && s <= 5) || s == 7;
    if (!online) return r == STOVE_REQUEST_OFF ? frozen_write1(0xE8, 0xAA) : refused;
    if (s > 9) return refused;
    switch (r) {
    case STOVE_REQUEST_ON:
        if (alarm || pd == STOVE_PENDING_OFF) return refused;
        if (running) return nothing;
        return frozen_write1(0xE8, 0x55);
    case STOVE_REQUEST_OFF:
        if (stopped && pd != STOVE_PENDING_ON) return nothing;
        return frozen_write1(0xE8, 0xAA);
    case STOVE_REQUEST_CLEAR_ALARM:
        if (s == 9) { frozen_t f = { STOVE_PLAN_WRITE, 2, { 0xE8, 0x21 }, { 0xAA, 0x00 } }; return f; }
        if (s == 8) return frozen_write1(0xE8, 0xAA);
        return nothing;
    }
    return refused;
}

/* Chaque type Extraflame, chaque demande, état connu ou non, les 256 états et
 * les 3 attentes : même sorte de plan, mêmes registres, mêmes valeurs, même ordre. */
static void extraflame_same_as_main(void)
{
    static const stove_type_t EXTRAFLAME[] = {
        STOVE_TYPE_I_CALD, STOVE_TYPE_I_CANAL, STOVE_TYPE_I_CANAL_2, STOVE_TYPE_I_CANAL_3,
        STOVE_TYPE_I_CANAL_4, STOVE_TYPE_I_IDRO, STOVE_TYPE_I_IDRO_2, STOVE_TYPE_I_VENT,
        STOVE_TYPE_I_VENT_2, STOVE_TYPE_I_VENT_3, STOVE_TYPE_I_VENT_4, STOVE_TYPE_I_VENT_5,
    };
    int compared = 0, diverged = 0;
    for (size_t k = 0; k < sizeof EXTRAFLAME / sizeof EXTRAFLAME[0]; k++) {
        const stove_switching_t *sw = &stove_map_get(EXTRAFLAME[k])->switching;
        for (int r = STOVE_REQUEST_ON; r <= STOVE_REQUEST_CLEAR_ALARM; r++)
        for (int o = 0; o <= 1; o++) for (int s = 0; s <= 255; s++) for (int pd = STOVE_PENDING_NONE; pd <= STOVE_PENDING_OFF; pd++) {
            const stove_plan_t p = stove_plan((stove_request_t)r, sw, o, (uint8_t)s, (stove_pending_t)pd);
            const frozen_t f = frozen_plan((stove_request_t)r, o, (uint8_t)s, (stove_pending_t)pd);
            bool same = p.kind == f.kind && p.count == f.count;
            for (int i = 0; same && i < f.count; i++) same = p.writes[i].reg == f.reg[i] && p.writes[i].value == f.val[i];
            compared++;
            if (!same && diverged++ < 5) {
                printf("ÉCHEC : %s, demande %d, %s, état %d, attente %d : pas la séquence de main\n",
                       stove_map_get(EXTRAFLAME[k])->name, r, o ? "état lu" : "état inconnu", s, pd);
            }
        }
    }
    CHECK(diverged == 0, "un type Extraflame ne s'allume plus exactement comme sur main");
    CHECK(compared == 12 * 3 * 2 * 256 * 3, "comparaison incomplète");
}

int main(void)
{
    extraflame_same_as_main();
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
    /* Eva Calòr N100 (stoves/eva-calor-n100.json, adresses d'ESPHome) : comme MCZ, sauf les fumées à l'adresse commune. */
    const stove_map_t *eva = stove_map_get(STOVE_TYPE_EVA_CALOR_N100);
    p = plan(STOVE_TYPE_EVA_CALOR_N100, STOVE_REQUEST_ON, 0);
    CHECK(p.count == 1 && p.writes[0].reg == 0x21 && p.writes[0].value == 0x01, "Eva Calòr : allumer = 0x21 <- 1");
    p = plan(STOVE_TYPE_EVA_CALOR_N100, STOVE_REQUEST_OFF, 4);
    CHECK(p.count == 1 && p.writes[0].reg == 0x21 && p.writes[0].value == 0x06, "Eva Calòr : éteindre = 0x21 <- 6");
    CHECK(eva->status == STOVE_STATUS_REPORTED && !eva->verified, "Eva Calòr : statut autre que reported");
    CHECK(eva->tamb == mcz->tamb && eva->set_power == mcz->set_power && eva->set_power != SM_NA, "Eva Calòr : ambiance ou puissance");
    CHECK(eva->t_fumes != mcz->t_fumes, "Eva Calòr : fumées à l'adresse de MCZ");
    CHECK(eva->set_amb == SM_NA && eva->amb_max == 0, "Eva Calòr : consigne déclarée");
    if (failures) { printf("stove_switching : %d échec(s)\n", failures); return 1; }
    printf("stove_switching : chaque type s'allume comme il le déclare\n");
    return 0;
}
