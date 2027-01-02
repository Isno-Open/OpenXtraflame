/**
 * openextraflame - carte des registres par type de poêle.
 *
 * Les types se déclarent dans stoves/<id>.json (un fichier par type, validé par
 * stoves/stove.schema.json) : adresses du bloc Black Label, bornes, codes
 * d'alarme, ajouts vérifiés sur un poêle, modèles commerciaux. La table MAPS en
 * est engendrée à la configuration par tools/gen_stoves.py (stove_table.h, dans
 * le dossier de construction) ; rien ici ne la recopie.
 */
#include <stddef.h>
#include "stove_map.h"

/* Adresse EEPROM Extraflame (0x00-0x1FF) -> adresse interne. */
#define E(x) ((uint16_t)((x) < 0x100 ? 0x100u + (x) : 0x200u + ((x) & 0xFFu)))

/* Modèles commerciaux d'un type (docs/POELES.md), pour le choix dans la page :
 * le firmware ne garde que le type, le modèle ne sert qu'à l'affichage. */
#define MODELS(...) ((const char *const[]){ __VA_ARGS__, NULL })
#define NO_MODELS   ((const char *const[]){ NULL })

/* MAPS, indexée par stove_type_t : engendrée depuis stoves/<id>.json. */
#include "stove_table.h"

bool stove_map_type_valid(int t)
{
    return t >= STOVE_TYPE_FIRST && t <= STOVE_TYPE_LAST;
}

const stove_map_t *stove_map_get(stove_type_t t)
{
    return stove_map_type_valid((int)t) ? &MAPS[t] : &MAPS[STOVE_TYPE_I_VENT];
}

/* Clé de chaque alarme = nom Extraflame sans _BIT, en minuscules : la page la
 * traduit (ui/src/model.ts ALARM_KEY_LABEL). Une seule table, indexée par
 * stove_alarm_t : le firmware compare les alarmes par leur nom d'enum. */
static const char *const ALARM_KEYS[STOVE_ALARM_COUNT] = {
    [STOVE_ALARM_NONE]                 = NULL,
    [STOVE_ALARM_SONDA_FUMI]           = "sonda_fumi",
    [STOVE_ALARM_HOT_FUMI]             = "hot_fumi",
    [STOVE_ALARM_SONDA_FUMI_CORTO]     = "sonda_fumi_corto",
    [STOVE_ALARM_ASPIRATORE_GUASTO]    = "aspiratore_guasto",
    [STOVE_ALARM_MANCATA_ACCENSIONE]   = "mancata_accensione",
    [STOVE_ALARM_MANCATA_FIAMMA]       = "mancata_fiamma",
    [STOVE_ALARM_ALL_DEPR]             = "all_depr",
    [STOVE_ALARM_ACCENSIONE_BLACKOUT]  = "accensione_blackout",
    [STOVE_ALARM_SONDA_H20]            = "sonda_h20",
    [STOVE_ALARM_COMANDO_COCLEA]       = "comando_coclea",
    [STOVE_ALARM_PRESSIONE_H20_MIN]    = "pressione_h20_min",
    [STOVE_ALARM_SONDA_BOILER]         = "sonda_boiler",
    [STOVE_ALARM_SONDA_PUFFER]         = "sonda_puffer",
    [STOVE_ALARM_PWM_INTERFACCIA]      = "pwm_interfaccia",
    [STOVE_ALARM_PWM_CALDO]            = "pwm_caldo",
    [STOVE_ALARM_PWM_STOP]             = "pwm_stop",
    [STOVE_ALARM_PWM_STOP2]            = "pwm_stop2",
    [STOVE_ALARM_PWM_BLOCCO]           = "pwm_blocco",
    [STOVE_ALARM_PWM_FLUSSO]           = "pwm_flusso",
    [STOVE_ALARM_PRESSIONE_H20_MAX]    = "pressione_h20_max",
    [STOVE_ALARM_SOVRATEMPERATURA_H2O] = "sovratemperatura_h2o",
    [STOVE_ALARM_GUASTO_BOTOLA]        = "guasto_botola",
    [STOVE_ALARM_BLOCCO_COCLEA]        = "blocco_coclea",
    [STOVE_ALARM_SONDA_CAMERA]         = "sonda_camera",
    [STOVE_ALARM_CORRENTE_MAX]         = "corrente_max",
    [STOVE_ALARM_PORTA_APERTA]         = "porta_aperta",
};

const char *stove_alarm_key(stove_alarm_t a)
{
    return (unsigned)a < STOVE_ALARM_COUNT ? ALARM_KEYS[a] : NULL;
}

stove_alarm_t stove_map_alarm(stove_type_t t, uint8_t code)
{
    switch (code) {   /* communs à tous les types */
        case 0x00: return STOVE_ALARM_NONE;
        case 0x01: return STOVE_ALARM_SONDA_FUMI;
        case 0x02: return STOVE_ALARM_HOT_FUMI;
        case 0x03: return STOVE_ALARM_SONDA_FUMI_CORTO;
        case 0x04: return STOVE_ALARM_ASPIRATORE_GUASTO;
        case 0x08: return STOVE_ALARM_MANCATA_ACCENSIONE;
        case 0x10: return STOVE_ALARM_MANCATA_FIAMMA;
        case 0x20: return STOVE_ALARM_ALL_DEPR;
        case 0xFF: return STOVE_ALARM_ACCENSIONE_BLACKOUT;
        default: break;
    }
    const stove_map_t *m = stove_map_get(t);
    const struct { uint8_t code; stove_alarm_t alarm; } own[] = {
        { m->al_sonda_h20,      STOVE_ALARM_SONDA_H20 },
        { m->al_comando_coclea, STOVE_ALARM_COMANDO_COCLEA },
        { m->al_press_min,      STOVE_ALARM_PRESSIONE_H20_MIN },
        { m->al_sonda_boiler,   STOVE_ALARM_SONDA_BOILER },
        { m->al_sonda_puffer,   STOVE_ALARM_SONDA_PUFFER },
        { m->al_pwm_interf,     STOVE_ALARM_PWM_INTERFACCIA },
        { m->al_pwm_caldo,      STOVE_ALARM_PWM_CALDO },
        { m->al_pwm_stop,       STOVE_ALARM_PWM_STOP },
        { m->al_pwm_stop2,      STOVE_ALARM_PWM_STOP2 },
        { m->al_pwm_blocco,     STOVE_ALARM_PWM_BLOCCO },
        { m->al_pwm_flusso,     STOVE_ALARM_PWM_FLUSSO },
        { m->al_press_max,      STOVE_ALARM_PRESSIONE_H20_MAX },
        { m->al_sovratemp_h2o,  STOVE_ALARM_SOVRATEMPERATURA_H2O },
        { m->al_guasto_botola,  STOVE_ALARM_GUASTO_BOTOLA },
        { m->al_blocco_coclea,  STOVE_ALARM_BLOCCO_COCLEA },
        { m->al_sonda_camera,   STOVE_ALARM_SONDA_CAMERA },
        { m->al_corrente_max,   STOVE_ALARM_CORRENTE_MAX },
        { m->al_porta_aperta,   STOVE_ALARM_PORTA_APERTA },
    };
    for (size_t i = 0; i < sizeof(own) / sizeof(own[0]); i++) {
        if (own[i].code != 0 && own[i].code == code) return own[i].alarm;
    }
    return STOVE_ALARM_NONE;
}

const char *stove_map_alarm_key(stove_type_t t, uint8_t code)
{
    return stove_alarm_key(stove_map_alarm(t, code));
}

stove_alarm_flags_t stove_map_alarm_flags(stove_type_t t, uint8_t code)
{
    const stove_alarm_t a = stove_map_alarm(t, code);
    const stove_alarm_flags_t f = {
        .sonda_fumi    = a == STOVE_ALARM_SONDA_FUMI,
        .hot_fumi      = a == STOVE_ALARM_HOT_FUMI,
        .fumi_corto    = a == STOVE_ALARM_SONDA_FUMI_CORTO,
        .aspiratore    = a == STOVE_ALARM_ASPIRATORE_GUASTO,
        .no_accensione = a == STOVE_ALARM_MANCATA_ACCENSIONE,
        .no_fiamma     = a == STOVE_ALARM_MANCATA_FIAMMA,
        .depression    = a == STOVE_ALARM_ALL_DEPR,
        .coclea_cmd    = a == STOVE_ALARM_COMANDO_COCLEA,
    };
    return f;
}

const char *stove_map_status_name(stove_status_t s)
{
    return (unsigned)s < STOVE_STATUS_COUNT ? STATUS_NAMES[s] : "unknown";
}
