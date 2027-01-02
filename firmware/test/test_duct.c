/* Essais des ventilations et des sondes de canal (duct.c), sans ESP-IDF. Que
 * le firmware s'en serve avant d'écrire est vérifié par run.sh. */
#include <stdio.h>
#include "duct.h"

static int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { printf("ÉCHEC : %s\n", msg); failures++; } } while (0)

int main(void)
{
    /* Sonde : les lectures de la Terry Plus du 2026-12-31. */
    CHECK(duct_probe_present(38), "sonde à 19 °C non reconnue");
    CHECK(duct_probe_present(101), "sonde à 50,5 °C non reconnue");
    CHECK(duct_probe_present(DUCT_PROBE_RAW_MAX), "sonde à 99,5 °C non reconnue");
    CHECK(!duct_probe_present(223), "Z2 pontée prise pour une sonde (111,5 °C)");
    CHECK(!duct_probe_present(251), "Z1 pontée prise pour une sonde (125,5 °C)");
    CHECK(!duct_probe_present(DUCT_PROBE_RAW_MAX + 1), "lecture hors échelle prise pour une sonde");
    CHECK(!duct_probe_present(0), "lecture 0 prise pour une sonde");

    /* Un réglage ne part que s'il change sur le poêle (EEPROM). */
    CHECK(!duct_write_needed(true, 25, 25), "consigne déjà lue à 25 réécrite");
    CHECK(duct_write_needed(true, 25, 24), "consigne changée non écrite");
    CHECK(duct_write_needed(false, 25, 25), "valeur jamais relue sautée (l'écriture doit repartir)");
    CHECK(duct_write_needed(false, 0, 0), "mémoire du démarrage prise pour une lecture");

    /* Modes : ceux de la télécommande. */
    CHECK(duct_fan_mode_allowed(DUCT_FAN_AMB, DUCT_MODE_COMFORT), "ambiante COMFORT refusée");
    CHECK(duct_fan_mode_allowed(DUCT_FAN_AMB, DUCT_MODE_AUTO), "ambiante AUTO refusée");
    CHECK(!duct_fan_mode_allowed(DUCT_FAN_AMB, DUCT_MODE_OFF), "ambiante OFF permise (la télécommande ne l'a pas)");
    for (int f = DUCT_FAN_CAN1; f <= DUCT_FAN_CAN2; f++) {
        CHECK(duct_fan_mode_allowed((duct_fan_t)f, DUCT_MODE_OFF), "canal OFF refusé");
        CHECK(duct_fan_mode_allowed((duct_fan_t)f, DUCT_MODE_COMFORT), "canal COMFORT refusé");
        CHECK(duct_fan_mode_allowed((duct_fan_t)f, DUCT_MODE_AUTO), "canal AUTO refusé");
        CHECK(!duct_fan_mode_allowed((duct_fan_t)f, 3), "canal mode 3 permis (jamais vu sur la télécommande)");
        CHECK(!duct_fan_mode_allowed((duct_fan_t)f, -1), "canal mode -1 permis");
    }
    CHECK(!duct_fan_mode_allowed(DUCT_FAN_COUNT, DUCT_MODE_AUTO), "ventilation inconnue permise");

    /* Noms des routes. */
    CHECK(duct_fan_from_name("amb", 3) == DUCT_FAN_AMB, "amb mal reconnu");
    CHECK(duct_fan_from_name("can1/2", 4) == DUCT_FAN_CAN1, "can1 mal reconnu");
    CHECK(duct_fan_from_name("can2", 4) == DUCT_FAN_CAN2, "can2 mal reconnu");
    CHECK(duct_fan_from_name("can", 3) == DUCT_FAN_COUNT, "préfixe can accepté");
    CHECK(duct_fan_from_name("can3", 4) == DUCT_FAN_COUNT, "can3 accepté");
    CHECK(duct_fan_from_name(NULL, 3) == DUCT_FAN_COUNT, "nom absent accepté");

    /* Commandes de la page. */
    duct_cmd_t c;
    CHECK(duct_cmd_parse("fan/amb/2", &c) && c.kind == DUCT_CMD_FAN_MODE && c.target == DUCT_FAN_AMB && c.value == 2, "fan/amb/2 mal lu");
    CHECK(duct_cmd_parse("fan/can2/0", &c) && c.kind == DUCT_CMD_FAN_MODE && c.target == DUCT_FAN_CAN2 && c.value == 0, "fan/can2/0 mal lu");
    CHECK(duct_cmd_parse("duct_setpoint/1/25", &c) && c.kind == DUCT_CMD_SETPOINT && c.target == 1 && c.value == 25, "duct_setpoint/1/25 mal lu");
    CHECK(duct_cmd_parse("duct_setpoint/2/7", &c) && c.kind == DUCT_CMD_SETPOINT && c.target == 2 && c.value == 7, "duct_setpoint/2/7 mal lu");
    static const char *const bad[] = {
        "fan/amb/", "fan/amb/x", "fan/amb/1x", "fan/amb/-1", "fan/amb/ 1", "fan/amb/123", "fan/amb",
        "fan/can3/1", "fan//1", "fan/amb/1?x=2", "duct_setpoint/3/25", "duct_setpoint/0/25",
        "duct_setpoint/1/", "duct_setpoint/1/abc", "duct_setpoint/12/25", "duct_setpoint/1", "duct_setpoint/1/250",
        "setpoint/20", "",
    };
    for (unsigned i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        if (duct_cmd_parse(bad[i], &c)) { printf("ÉCHEC : commande mal formée acceptée : \"%s\"\n", bad[i]); failures++; }
    }
    CHECK(!duct_cmd_parse(NULL, &c), "commande absente acceptée");

    if (failures) return 1;
    printf("duct : sonde présente seulement dans l'échelle, modes de la télécommande, commandes lues strictement\n");
    return 0;
}
