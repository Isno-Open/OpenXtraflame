/* Essais de la décision allumer / éteindre / acquitter (main/stove_command.c),
 * sur l'ordinateur, sans poêle ni ESP-IDF :
 *
 *     sh firmware/test/run.sh
 *
 * Chaque cas dit ce que le module d'origine fait (docs/REGISTRES.md), et le cas
 * qui a produit la règle : jamais 1 dans 0x21, jamais d'allumage en alarme. */
#include <stdio.h>
#include <stdlib.h>
#include "stove_command.h"

/* Ce que le module d'origine écrit (docs/REGISTRES.md), la façon managed_register
 * des types Extraflame : les valeurs ATTENDUES, pas lues dans la déclaration. */
enum { STOVE_REG_MANAGED = 0xE8, STOVE_CMD_ON = 0x55, STOVE_CMD_OFF = 0xAA };
static const stove_switching_t BL = {
    .method = STOVE_SWITCH_MANAGED_REGISTER, .reg = STOVE_REG_MANAGED, .on = STOVE_CMD_ON, .off = STOVE_CMD_OFF,
};
/* Groupe MCZ (stoves/mcz-micronova.json, source micronova_controller) : 1 allume, 6 éteint. */
static const stove_switching_t MCZ = {
    .method = STOVE_SWITCH_STATE_REGISTER, .reg = STOVE_REG_STATE, .on = 0x01, .off = 0x06,
};

static int failures = 0;

#define CHECK(cond, msg) do { if (!(cond)) { printf("ÉCHEC : %s (ligne %d)\n", msg, __LINE__); failures++; } } while (0)

/* Aucune écriture de 0x21 autre que 0, quel que soit l'état et la demande. */
static void never_writes_state_except_zero(void)
{
    for (int r = STOVE_REQUEST_ON; r <= STOVE_REQUEST_CLEAR_ALARM; r++) {
        for (int s = 0; s <= 255; s++) {
            for (int online = 0; online <= 1; online++) for (int pd = STOVE_PENDING_NONE; pd <= STOVE_PENDING_OFF; pd++) {
                stove_plan_t p = stove_plan((stove_request_t)r, &BL, online, (uint8_t)s, (stove_pending_t)pd);
                for (int i = 0; i < p.count; i++) {
                    if (p.writes[i].reg == STOVE_REG_STATE) CHECK(p.writes[i].value == STOVE_STATE_CLEARED, "0x21 écrit avec autre chose que 0");
                    else CHECK(p.writes[i].reg == STOVE_REG_MANAGED, "registre écrit hors de 0xE8 et 0x21");
                }
                if (p.kind != STOVE_PLAN_WRITE) CHECK(p.count == 0, "écritures dans un plan sans écriture");
            }
        }
    }
}

static void on(void)
{
    stove_plan_t p = stove_plan(STOVE_REQUEST_ON, &BL, true, STOVE_STATE_OFF, STOVE_PENDING_NONE);
    CHECK(p.kind == STOVE_PLAN_WRITE && p.count == 1, "arrêt : allumer écrit une commande");
    CHECK(p.writes[0].reg == STOVE_REG_MANAGED && p.writes[0].value == STOVE_CMD_ON, "arrêt : allumer = 0xE8 <- 0x55");

    p = stove_plan(STOVE_REQUEST_ON, &BL, true, STOVE_STATE_FINAL_CLEANING, STOVE_PENDING_NONE);
    CHECK(p.kind == STOVE_PLAN_WRITE && p.writes[0].value == STOVE_CMD_ON, "nettoyage final : allumer = 0x55, comme le module d'origine");

    for (int s = 1; s <= 7; s++) {
        if (s == STOVE_STATE_FINAL_CLEANING) continue;
        CHECK(stove_plan(STOVE_REQUEST_ON, &BL, true, (uint8_t)s, STOVE_PENDING_NONE).kind == STOVE_PLAN_NOTHING, "en route : allumer ne fait rien");
    }
}

static void on_refused_in_alarm(void)
{
    /* Le cas de la Terry Plus : en alarme, aucune commande d'allumage ne part. */
    CHECK(stove_plan(STOVE_REQUEST_ON, &BL, true, STOVE_STATE_ALARM, STOVE_PENDING_NONE).kind == STOVE_PLAN_REFUSED, "alarme (8) : allumer refusé");
    CHECK(stove_plan(STOVE_REQUEST_ON, &BL, true, STOVE_STATE_IGNITION_ALARM, STOVE_PENDING_NONE).kind == STOVE_PLAN_REFUSED, "alarme d'allumage (9) : allumer refusé");
}

static void off(void)
{
    for (int s = 1; s <= STOVE_STATE_IGNITION_ALARM; s++) {
        if (s == STOVE_STATE_FINAL_CLEANING) continue;
        stove_plan_t p = stove_plan(STOVE_REQUEST_OFF, &BL, true, (uint8_t)s, STOVE_PENDING_NONE);
        CHECK(p.kind == STOVE_PLAN_WRITE && p.count == 1, "éteindre écrit une commande");
        CHECK(p.writes[0].reg == STOVE_REG_MANAGED && p.writes[0].value == STOVE_CMD_OFF, "éteindre = 0xE8 <- 0xAA");
    }
    CHECK(stove_plan(STOVE_REQUEST_OFF, &BL, true, STOVE_STATE_OFF, STOVE_PENDING_NONE).kind == STOVE_PLAN_NOTHING, "arrêt : éteindre ne fait rien");
    CHECK(stove_plan(STOVE_REQUEST_OFF, &BL, true, STOVE_STATE_FINAL_CLEANING, STOVE_PENDING_NONE).kind == STOVE_PLAN_NOTHING, "nettoyage final : éteindre ne fait rien");
}

static void clear_alarm(void)
{
    stove_plan_t p = stove_plan(STOVE_REQUEST_CLEAR_ALARM, &BL, true, STOVE_STATE_IGNITION_ALARM, STOVE_PENDING_NONE);
    CHECK(p.kind == STOVE_PLAN_WRITE && p.count == 2, "alarme d'allumage : deux écritures");
    CHECK(p.writes[0].reg == STOVE_REG_MANAGED && p.writes[0].value == STOVE_CMD_OFF, "d'abord 0xE8 <- 0xAA");
    CHECK(p.writes[1].reg == STOVE_REG_STATE && p.writes[1].value == STOVE_STATE_CLEARED, "puis 0x21 <- 0");

    p = stove_plan(STOVE_REQUEST_CLEAR_ALARM, &BL, true, STOVE_STATE_ALARM, STOVE_PENDING_NONE);
    CHECK(p.kind == STOVE_PLAN_WRITE && p.count == 1 && p.writes[0].reg == STOVE_REG_MANAGED, "alarme (8) : 0xAA seul, jamais 0x21");

    CHECK(stove_plan(STOVE_REQUEST_CLEAR_ALARM, &BL, true, 4, STOVE_PENDING_NONE).kind == STOVE_PLAN_NOTHING, "en marche : rien à acquitter");
}

/* La règle centrale, balayée en entier : 0x55 ne part jamais quand l'état est
 * inconnu, en alarme (8, 9) ou au-delà de 9, quelle que soit l'attente. */
static void never_ignites_blind_or_in_alarm(void)
{
    for (int s = 0; s <= 255; s++)
        for (int online = 0; online <= 1; online++)
            for (int pd = STOVE_PENDING_NONE; pd <= STOVE_PENDING_OFF; pd++)
                for (int r = STOVE_REQUEST_ON; r <= STOVE_REQUEST_CLEAR_ALARM; r++) {
                    if (online && s < STOVE_STATE_ALARM) continue;
                    stove_plan_t p = stove_plan((stove_request_t)r, &BL, online, (uint8_t)s, (stove_pending_t)pd);
                    for (int i = 0; i < p.count; i++)
                        CHECK(!(p.writes[i].reg == STOVE_REG_MANAGED && p.writes[i].value == STOVE_CMD_ON), "0x55 hors ligne, en alarme ou état inconnu");
                }
}

static void refused_when_unknown(void)
{
    /* Hors ligne, la mémoire vaut 0 (« arrêt ») sans rien avoir lu : allumer
     * enverrait 0x55 à un poêle peut-être en alarme. */
    CHECK(stove_plan(STOVE_REQUEST_ON, &BL, false, STOVE_STATE_OFF, STOVE_PENDING_NONE).kind == STOVE_PLAN_REFUSED, "état inconnu : allumer refusé");
    CHECK(stove_plan(STOVE_REQUEST_CLEAR_ALARM, &BL, false, STOVE_STATE_IGNITION_ALARM, STOVE_PENDING_NONE).kind == STOVE_PLAN_REFUSED, "état inconnu : acquitter refusé");
    /* Éteindre reste toujours possible : 0xAA est sans danger. */
    stove_plan_t off = stove_plan(STOVE_REQUEST_OFF, &BL, false, STOVE_STATE_OFF, STOVE_PENDING_NONE);
    CHECK(off.kind == STOVE_PLAN_WRITE && off.count == 1 && off.writes[0].value == STOVE_CMD_OFF, "état inconnu : éteindre écrit 0xAA");
    CHECK(stove_plan(STOVE_REQUEST_ON, &BL, true, 12, STOVE_PENDING_NONE).kind == STOVE_PLAN_REFUSED, "état au-delà de 9 : refusé");
}

static void pending_commands(void)
{
    /* Allumer puis éteindre avant que l'état ne bouge : l'extinction part. */
    stove_plan_t p = stove_plan(STOVE_REQUEST_OFF, &BL, true, STOVE_STATE_OFF, STOVE_PENDING_ON);
    CHECK(p.kind == STOVE_PLAN_WRITE && p.count == 1 && p.writes[0].value == STOVE_CMD_OFF, "allumage en attente : éteindre écrit 0xAA");
    /* Éteindre puis allumer avant que l'état ne bouge : refusé, pas ignoré. */
    CHECK(stove_plan(STOVE_REQUEST_ON, &BL, true, 4, STOVE_PENDING_OFF).kind == STOVE_PLAN_REFUSED, "extinction en attente : allumer refusé");
    CHECK(stove_plan(STOVE_REQUEST_ON, &BL, true, STOVE_STATE_OFF, STOVE_PENDING_OFF).kind == STOVE_PLAN_REFUSED, "extinction en attente, à l'arrêt : allumer refusé");
    /* Demande répétée : elle repart. Une commande perdue (file pleine, pas de
     * réponse) ne doit pas bloquer la suivante. */
    stove_plan_t again = stove_plan(STOVE_REQUEST_OFF, &BL, true, 4, STOVE_PENDING_OFF);
    CHECK(again.kind == STOVE_PLAN_WRITE && again.writes[0].value == STOVE_CMD_OFF, "extinction répétée : 0xAA repart");
    again = stove_plan(STOVE_REQUEST_ON, &BL, true, STOVE_STATE_OFF, STOVE_PENDING_ON);
    CHECK(again.kind == STOVE_PLAN_WRITE && again.writes[0].value == STOVE_CMD_ON, "allumage répété : 0x55 repart");
    /* L'alarme prime sur tout : jamais 0x55 en alarme, même avec une commande en attente. */
    for (int pd = STOVE_PENDING_NONE; pd <= STOVE_PENDING_OFF; pd++) {
        CHECK(stove_plan(STOVE_REQUEST_ON, &BL, true, STOVE_STATE_ALARM, (stove_pending_t)pd).kind == STOVE_PLAN_REFUSED, "alarme : allumer refusé, quelle que soit l'attente");
    }
}

/* Le registre d'état : la valeur déclarée, dans 0x21, et jamais sur un état
 * inconnu, jamais pendant une alarme, pas d'acquittement. */
static void state_register(void)
{
    stove_plan_t p = stove_plan(STOVE_REQUEST_ON, &MCZ, true, STOVE_STATE_OFF, STOVE_PENDING_NONE);
    CHECK(p.kind == STOVE_PLAN_WRITE && p.count == 1, "registre d'état : allumer écrit une commande");
    CHECK(p.writes[0].reg == STOVE_REG_STATE && p.writes[0].value == 0x01, "registre d'état : allumer = 0x21 <- 1");
    p = stove_plan(STOVE_REQUEST_OFF, &MCZ, true, 4, STOVE_PENDING_NONE);
    CHECK(p.kind == STOVE_PLAN_WRITE && p.count == 1, "registre d'état : éteindre écrit une commande");
    CHECK(p.writes[0].reg == STOVE_REG_STATE && p.writes[0].value == 0x06, "registre d'état : éteindre = 0x21 <- 6");
    p = stove_plan(STOVE_REQUEST_OFF, &MCZ, true, STOVE_STATE_OFF, STOVE_PENDING_ON);
    CHECK(p.kind == STOVE_PLAN_WRITE && p.writes[0].value == 0x06, "registre d'état : allumage en file, éteindre part");
    for (int r = STOVE_REQUEST_ON; r <= STOVE_REQUEST_CLEAR_ALARM; r++) {
        for (int pd = STOVE_PENDING_NONE; pd <= STOVE_PENDING_OFF; pd++) {
            for (int s = 0; s <= 255; s++) {
                p = stove_plan((stove_request_t)r, &MCZ, false, (uint8_t)s, (stove_pending_t)pd);
                CHECK(p.kind == STOVE_PLAN_REFUSED && p.count == 0, "registre d'état : rien sur un état inconnu");
                p = stove_plan((stove_request_t)r, &MCZ, true, (uint8_t)s, (stove_pending_t)pd);
                for (int i = 0; i < p.count; i++) {
                    CHECK(p.writes[i].reg == STOVE_REG_STATE, "registre d'état : rien d'écrit ailleurs que dans 0x21");
                    CHECK(p.writes[i].value == 0x01 || p.writes[i].value == 0x06, "registre d'état : une autre valeur que celles déclarées");
                    CHECK(s != STOVE_STATE_ALARM && s != STOVE_STATE_IGNITION_ALARM, "registre d'état : écrit pendant une alarme");
                }
            }
        }
    }
    CHECK(stove_plan(STOVE_REQUEST_CLEAR_ALARM, &MCZ, true, STOVE_STATE_IGNITION_ALARM, STOVE_PENDING_NONE).kind == STOVE_PLAN_REFUSED,
          "registre d'état : pas d'acquittement");
    CHECK(stove_plan(STOVE_REQUEST_ON, NULL, true, STOVE_STATE_OFF, STOVE_PENDING_NONE).kind == STOVE_PLAN_REFUSED,
          "sans déclaration : refusé");
    stove_switching_t bad = MCZ;
    bad.method = (stove_switch_method_t)7;
    CHECK(stove_plan(STOVE_REQUEST_OFF, &bad, true, 4, STOVE_PENDING_NONE).kind == STOVE_PLAN_REFUSED, "façon inconnue : refusé");
}

/* L'interrupteur marche/arrêt de Home Assistant publie "1" et "0" sur
 * <prefix>/cmd/on : "0" doit éteindre, jamais allumer. */
static void cmd_on_payload(void)
{
    CHECK(stove_request_from_cmd_on("0", 1) == STOVE_REQUEST_OFF, "l'arrêt de Home Assistant (\"0\" sur cmd/on) allume le poêle");
    CHECK(stove_request_from_cmd_on("1", 1) == STOVE_REQUEST_ON, "\"1\" sur cmd/on n'allume pas");
    CHECK(stove_request_from_cmd_on("", 0) == STOVE_REQUEST_ON, "cmd/on vide (documenté) n'allume plus");
    CHECK(stove_request_from_cmd_on(NULL, 0) == STOVE_REQUEST_ON, "cmd/on sans contenu n'allume plus");
    CHECK(stove_request_from_cmd_on("ON", 2) == STOVE_REQUEST_ON, "cmd/on \"ON\" n'allume plus");
    CHECK(stove_request_from_cmd_on("00", 2) == STOVE_REQUEST_ON, "\"00\" éteint : seul \"0\" éteint");
    CHECK(stove_request_from_cmd_on("0x", 1) == STOVE_REQUEST_OFF, "la longueur reçue n'est pas respectée");
}

int main(void)
{
    cmd_on_payload();
    state_register();
    pending_commands();
    never_ignites_blind_or_in_alarm();
    never_writes_state_except_zero();
    on();
    on_refused_in_alarm();
    off();
    clear_alarm();
    refused_when_unknown();
    if (failures) { printf("%d échec(s)\n", failures); return EXIT_FAILURE; }
    printf("stove_command : tous les essais passent\n");
    return EXIT_SUCCESS;
}
