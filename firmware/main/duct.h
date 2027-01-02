/**
 * Ventilations et canaux de ventilation (Terry Plus, I_CANAL_2) : la sonde
 * d'un canal et les modes qu'on peut écrire. Sans ESP-IDF : essayé sur
 * l'ordinateur (firmware/test/test_duct.c).
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

/* Sonde NTC d'une entrée Z1 / Z2 : °C = octet / 2. Une entrée pontée (sans
 * sonde, comme le poêle sort d'usine) lit hors échelle : 223 sur Z2, 251 sur
 * Z1 (Terry Plus, 2026-12-31) ; le poêle la traite comme un contact fermé et
 * la télécommande ne propose alors pas de consigne. 0 n'a pas été vu : il est
 * tenu pour inconnu (entrée ouverte ?). Au-delà de DUCT_PROBE_RAW_MAX (99,5 °C,
 * bien au-dessus d'une pièce chauffée), pas de sonde. */
#define DUCT_PROBE_RAW_MAX 199

/* Une lecture de sonde est-elle une température ? */
bool duct_probe_present(uint8_t raw);

/* Les modes d'une ventilation, comme SM_FAN_MODE_* de stove_map.h (vérifié
 * à la compilation dans micronova.c). */
enum { DUCT_MODE_OFF = 0, DUCT_MODE_COMFORT = 1, DUCT_MODE_AUTO = 2 };

/* Les ventilations dont le module écrit le mode (stove_map_t, fan_modes). */
typedef enum {
    DUCT_FAN_AMB = 0,   /* ventilation ambiante (TANG_VEL) */
    DUCT_FAN_CAN1,      /* canal 1 (CAN1_VEL) */
    DUCT_FAN_CAN2,      /* canal 2 (CAN2_VEL) */
    DUCT_FAN_COUNT,
} duct_fan_t;

/* Le mode qu'on peut écrire, tel que la télécommande le propose : COMFORT ou
 * AUTO pour l'ambiante, OFF, COMFORT ou AUTO pour un canal. La table Black Label permet 3 pour un canal : jamais vu sur la
 * télécommande, refusé. */
bool duct_fan_mode_allowed(duct_fan_t fan, int mode);

/* « amb », « can1 », « can2 » -> la ventilation ; DUCT_FAN_COUNT si inconnu. */
duct_fan_t duct_fan_from_name(const char *name, int len);

/* Une commande de la page, après « /api/stove/ » :
 *   fan/<amb|can1|can2>/<mode>     -> DUCT_CMD_FAN_MODE, target = duct_fan_t
 *   duct_setpoint/<1|2>/<°C>       -> DUCT_CMD_SETPOINT, target = 1 ou 2
 * La valeur est 1 ou 2 chiffres, rien d'autre (pas de signe, d'espace ni de
 * suite) : un texte mal formé n'est jamais lu comme 0. Bornes et modes sont
 * vérifiés ensuite, par micronova.c. */
typedef enum { DUCT_CMD_FAN_MODE = 1, DUCT_CMD_SETPOINT } duct_cmd_kind_t;
typedef struct {
    duct_cmd_kind_t kind;
    int target;
    int value;
} duct_cmd_t;
bool duct_cmd_parse(const char *cmd, duct_cmd_t *out);

/* Un réglage EEPROM (mode de ventilation, consigne de canalisation) ne part
 * que s'il change : sauté quand le poêle a déjà été LU à cette valeur
 * (`known`, mn_ram_known). Une valeur voulue mais pas encore relue repart
 * (relecture de la PR #22). */
bool duct_write_needed(bool known, uint8_t current, uint8_t wanted);
