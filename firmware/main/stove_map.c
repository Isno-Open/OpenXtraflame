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
#include <string.h>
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

const char *stove_map_alarm_key(stove_type_t t, uint8_t code)
{
    /* Clés = noms Extraflame sans _BIT, en minuscules : la page les traduit. */
    switch (code) {   /* communs à tous les types */
        case 0x00: return NULL;
        case 0x01: return "sonda_fumi";
        case 0x02: return "hot_fumi";
        case 0x03: return "sonda_fumi_corto";
        case 0x04: return "aspiratore_guasto";
        case 0x08: return "mancata_accensione";
        case 0x10: return "mancata_fiamma";
        case 0x20: return "all_depr";
        case 0xFF: return "accensione_blackout";
        default: break;
    }
    const stove_map_t *m = stove_map_get(t);
    const struct { uint8_t code; const char *label; } own[] = {
        { m->al_sonda_h20,      "sonda_h20" },
        { m->al_comando_coclea, "comando_coclea" },
        { m->al_press_min,      "pressione_h20_min" },
        { m->al_sonda_boiler,   "sonda_boiler" },
        { m->al_sonda_puffer,   "sonda_puffer" },
        { m->al_pwm_interf,     "pwm_interfaccia" },
        { m->al_pwm_caldo,      "pwm_caldo" },
        { m->al_pwm_stop,       "pwm_stop" },
        { m->al_pwm_stop2,      "pwm_stop2" },
        { m->al_pwm_blocco,     "pwm_blocco" },
        { m->al_pwm_flusso,     "pwm_flusso" },
        { m->al_press_max,      "pressione_h20_max" },
        { m->al_sovratemp_h2o,  "sovratemperatura_h2o" },
        { m->al_guasto_botola,  "guasto_botola" },
        { m->al_blocco_coclea,  "blocco_coclea" },
        { m->al_sonda_camera,   "sonda_camera" },
        { m->al_corrente_max,   "corrente_max" },
        { m->al_porta_aperta,   "porta_aperta" },
    };
    for (size_t i = 0; i < sizeof(own) / sizeof(own[0]); i++) {
        if (own[i].code != 0 && own[i].code == code) return own[i].label;
    }
    return NULL;
}

stove_alarm_flags_t stove_map_alarm_flags(stove_type_t t, uint8_t code)
{
    const char *k = stove_map_alarm_key(t, code);
#define IS(key) (k != NULL && strcmp(k, key) == 0)
    const stove_alarm_flags_t f = {
        .sonda_fumi    = IS("sonda_fumi"),
        .hot_fumi      = IS("hot_fumi"),
        .fumi_corto    = IS("sonda_fumi_corto"),
        .aspiratore    = IS("aspiratore_guasto"),
        .no_accensione = IS("mancata_accensione"),
        .no_fiamma     = IS("mancata_fiamma"),
        .depression    = IS("all_depr"),
        .coclea_cmd    = IS("comando_coclea"),
    };
#undef IS
    return f;
}

const char *stove_map_status_name(stove_status_t s)
{
    return (unsigned)s < STOVE_STATUS_COUNT ? STATUS_NAMES[s] : "unknown";
}
