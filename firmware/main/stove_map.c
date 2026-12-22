/**
 * openextraflame - carte des registres par type de poêle.
 *
 * Recopiée de docs/REGISTRES.md (table Addrs_dyn du module Black Label v1.8)
 * et docs/POELES.md (bornes). Une colonne de REGISTRES.md = une entrée ici.
 * Les adresses Extraflame à 3 chiffres (0x1EA, 0x1D0...) sont en EEPROM
 * banque 1 : E() les range en 0x2xx, lues avec loc 0x21.
 *
 * Vérifié sur poêle réel :
 *  - I_VENT (Teodora Evo) : état, TAMB, SET_POWER, SET_AMB, chrono, alarme.
 *  - I_CANAL_2 (Terry Plus, 2026-12-12) : état, TAMB, SET_POWER, SET_AMB et
 *    chrono conformes à l'écran ; heures totales et démarrages lus en
 *    banque 1 (0x1EA/0x1EB, 0x1EE/0x1EF) avec des valeurs plausibles, alors
 *    que les mêmes adresses en banque 0 ne sont pas des compteurs.
 * Tout le reste est relevé dans la table, non vérifié.
 */
#include <stddef.h>
#include "stove_map.h"

/* Adresse EEPROM Extraflame (0x00-0x1FF) -> adresse interne. */
#define E(x) ((uint16_t)((x) < 0x100 ? 0x100u + (x) : 0x200u + ((x) & 0xFFu)))

#define H_BANK0  .h_lsb = { E(0xD0), E(0xD2), E(0xD4), E(0xD6), E(0xD8) }, \
                 .h_msb = { E(0xD1), E(0xD3), E(0xD5), E(0xD7), E(0xD9) }
#define H_BANK1  .h_lsb = { E(0x1D0), E(0x1D2), E(0x1D4), E(0x1D6), E(0x1D8) }, \
                 .h_msb = { E(0x1D1), E(0x1D3), E(0x1D5), E(0x1D7), E(0x1D9) }
/* Compteurs, et l'historique d'alarmes du poêle dans la même banque (cf. al_hist). */
#define TOT_BANK0 .tot_lsb = E(0xEA),  .tot_msb = E(0xEB),  .starts_lsb = E(0xEE),  .starts_msb = E(0xEF), \
                  .al_hist = E(0xC0)
#define TOT_BANK1 .tot_lsb = E(0x1EA), .tot_msb = E(0x1EB), .starts_lsb = E(0x1EE), .starts_msb = E(0x1EF), \
                  .al_hist = E(0x1C0)
#define CHR_EN_AF .chrono_en = { E(0xAF), E(0xB0), E(0xB1), E(0xB2) }
#define CHR_EN_B9 .chrono_en = { E(0xB9), E(0xBA), E(0xBB), E(0xBC) }
#define CHR_P_8E  .chrono_power = { E(0x8E), E(0x8F), E(0x90), E(0x91) }
#define CHR_P_9E  .chrono_power = { E(0x9E), E(0x9F), E(0xA0), E(0xA1) }
#define AMB_6_38  .amb_min = 6, .amb_max = 38, .chrono_min = 6, .chrono_max = 38
/* Alarmes du circulateur et de l'eau : chaudière et hydros. */
#define AL_WATER  .al_press_min = 0x88, .al_sonda_boiler = 0x90, .al_sonda_puffer = 0xA0, \
                  .al_pwm_interf = 0xC2, .al_pwm_caldo = 0xC3, .al_pwm_stop = 0xC4, \
                  .al_pwm_stop2 = 0xC5, .al_pwm_blocco = 0xC6, .al_pwm_flusso = 0xC7, \
                  .al_press_max = 0x98
#define RAM_WATER .t_puffer_sup = 0xE0, .t_puffer_inf = 0xE2, .t_boiler = 0xDF, .t_h2o_rit = 0x6C

/* Modèles commerciaux d'un type (docs/POELES.md), pour le choix dans la page :
 * le firmware ne garde que le type, le modèle ne sert qu'à l'affichage. */
#define MODELS(...) ((const char *const[]){ __VA_ARGS__, NULL })
#define NO_MODELS   ((const char *const[]){ NULL })

/* Indexé par stove_type_t (1..12) ; l'ordre est celui des colonnes de REGISTRES.md. */
static const stove_map_t MAPS[13] = {
    [STOVE_TYPE_I_CALD] = {
        .name = "I_CALD", .models = NO_MODELS, .amb_min = 0, .amb_max = 0, .chrono_min = 65, .chrono_max = 80,
        .set_power = E(0x7F), .set_amb = E(0x7D), .tang_vel = E(0x44),
        .can1_vel = E(0xAB), .can1_temp = E(0x80),
        CHR_EN_AF, CHR_P_8E, H_BANK0, TOT_BANK0,
        /* RAM_T_CAMERA est 0x340 pour ce type : hors de la plage lue, laissé de côté. */
        .th20 = 0x01, .mod = 0xFC, .causa_st7 = 0xC1, RAM_WATER,
        AL_WATER, .al_sonda_h20 = 0x82, .al_comando_coclea = 0xC9, .al_guasto_botola = 0x84,
        .al_blocco_coclea = 0xCA, .al_sonda_camera = 0xCD, .al_corrente_max = 0xC1,
    },
    [STOVE_TYPE_I_CANAL] = {
        .name = "I_CANAL",
        .models = MODELS("Angela Plus Evo", "Dahiana Plus", "Gabriella Plus", "Giusy Plus Evo 2.0", "Klaudia Plus", "Leyla Elite (Dal Zotto)", "Marilena Plus", "Marilena Plus AD"),
        AMB_6_38,
        .set_power = E(0x7F), .set_amb = E(0x7D), .tang_vel = E(0x44),
        .can1_vel = E(0xAB), .can1_temp = E(0x80),
        CHR_EN_AF, CHR_P_8E, H_BANK0, TOT_BANK0,
        .tamb = 0x01, .mod = 0xA5,
        .al_comando_coclea = 0x82,
    },
    [STOVE_TYPE_I_CANAL_2] = {
        .name = "I_CANAL_2",
        .models = MODELS("Terry Plus"),
        .verified = true, .fan_modes = true, AMB_6_38,
        .set_power = E(0x7F), .set_amb = E(0x7D), .tang_vel = E(0x44),
        .can1_vel = E(0xAB), .can2_vel = E(0xAC), .can1_temp = E(0x80), .can2_temp = E(0x81),
        CHR_EN_AF, CHR_P_9E, H_BANK0, TOT_BANK1,
        /* Horloge BCD EEPROM 0xF8-0xFD, lue sur Terry Plus le 2026-12-12 :
         * 06 16 48 12 12 26 = samedi 16:48, 12/12/26. */
        .clock = E(0xF8),
        .tamb = 0x01,
        /* Extracteur de fumées, Terry Plus 2026-12-12 : en allumage 0x36 = 140
         * (140 × 10 + 250 = 1650, « fumi accensione » du menu 55 de l'écran),
         * 0x37 suit à 10-20 tr/min près ; état 3 : 2350 / 2360-2370. Seule la
         * vitesse mesurée (0x37) est lue ; la consigne 0x36 n'est pas affichée. */
        .fumes_fan = 0x37, .fumes_rpm_offset = 250,
        /* Sondes inversées par rapport à la Teodora Evo (2026-12-13). 0x5A
         * est le thermocouple de la chambre (« sonde K courbe en chambre » de
         * la vue éclatée) : retiré de son logement poêle éteint, il est
         * descendu à 28 °C, remis il remonte (76). La sonde des fumées, à la
         * sortie vers le conduit juste après l'extracteur, est 0x15. Les
         * ventilateurs des canaux démarrent quand 0x5A dépasse 150 °C
         * (docs/REGISTRES.md). °C sans conversion. */
        .t_fumes = 0x15,
        .t_chamber_k = 0x5A,
        /* Température de la carte, ÷ 2 : 59 et 58 quand le menu « Stato
         * stufa » de la télécommande affiche T.SCHEDA 29,5 puis 29 °C
         * (2026-12-13). */
        .t_board = 0xAD,
        /* Position du brasero : pendant le nettoyage final elle va de 0 à
         * 80 environ et revient à 0 une fois fermé, comme POS PUL à la
         * télécommande (19 à 88 en nettoyage, 0 fermé) ; 0 poêle en marche
         * (2026-12-13, deux nettoyages). */
        .brazier_pos = 0x7D,
        .al_comando_coclea = 0xC0, .al_guasto_botola = 0x84, .al_blocco_coclea = 0xA0,
        .al_sonda_camera = 0xCD, .al_corrente_max = 0x88,
        /* 0x90 tant qu'une porte est ouverte (réservoir de pellets, porte du
         * foyer ou tiroir à cendres : même code pour les trois, sans doute
         * des contacts en série), 0 une fois refermée ; la télécommande
         * affiche « CHIUDERE SERBATOIO-PORTA » (2026-12-13). */
        .al_porta_aperta = 0x90,
    },
    [STOVE_TYPE_I_CANAL_3] = {
        .name = "I_CANAL_3",
        .models = MODELS("Comfort P85 Plus", "Inserto 850 Elite (Dal Zotto)", "Teorema Plus"),
        AMB_6_38,
        .set_power = E(0x7F), .set_amb = E(0x7D), .tang_vel = E(0x44),
        .can1_vel = E(0xAB), .can2_vel = E(0xAC), .can1_temp = E(0x80), .can2_temp = E(0x81),
        CHR_EN_AF, CHR_P_9E, .checkpellet = E(0xC6), H_BANK0, TOT_BANK1,
        .tamb = 0x01, .mod = 0x73, .causa_st7 = 0x75, .serbatoio_vuoto = 0xB2,
        .al_comando_coclea = 0x82,
    },
    [STOVE_TYPE_I_CANAL_4] = {
        .name = "I_CANAL_4",
        .models = MODELS("Comfort P70 Air Plus"),
        AMB_6_38,
        .set_power = E(0x7F), .set_amb = E(0x7D), .tang_vel = E(0x44),
        .can1_vel = E(0xAB), .can1_temp = E(0x80),
        CHR_EN_AF, CHR_P_9E, .checkpellet = E(0xC6), H_BANK0, TOT_BANK1,
        .tamb = 0x01, .mod = 0x73, .causa_st7 = 0x75, .serbatoio_vuoto = 0xB2,
        .al_comando_coclea = 0x82,
    },
    [STOVE_TYPE_I_IDRO] = {
        .name = "I_IDRO",
        .models = MODELS("Raffaella Idro H15", "Raffaella Idro H18", "Rosanna Idro"),
        .amb_min = 6, .amb_max = 38, .temp_min = 65, .temp_max = 80,
        .chrono_min = 65, .chrono_max = 80,
        .set_power = E(0x45), .set_amb = E(0x30), .set_temp = E(0x31),
        .tang_enable = E(0x3F), .tang_vel = E(0x40),
        CHR_EN_B9, .chrono_power = { E(0x48), E(0x49), E(0x75), E(0xB7) },
        H_BANK1, TOT_BANK1,
        .tamb = 0xA6, .th20 = 0x01, .mod = 0xFC, .causa_st7 = 0x75, RAM_WATER,
        AL_WATER, .al_sonda_h20 = 0x81, .al_comando_coclea = 0xC9, .al_sovratemp_h2o = 0x82,
    },
    [STOVE_TYPE_I_IDRO_2] = {
        .name = "I_IDRO_2",
        .models = MODELS("Fiandra Idro Evo", "Guenda Idro"),
        .amb_min = 6, .amb_max = 40, .temp_min = 65, .temp_max = 80,
        .chrono_min = 65, .chrono_max = 80,
        .set_power = E(0x45), .set_amb = E(0x30), .set_temp = E(0x31),
        .tang_enable = E(0x3F), .tang_vel = E(0x40), .chrono_enable = E(0xB8),
        CHR_EN_B9, .chrono_power = { E(0xD4), E(0xD5), E(0xD6), E(0xD7) },
        H_BANK0, TOT_BANK1,
        .tamb = 0xA6, .th20 = 0x01, RAM_WATER,
        AL_WATER, .al_sonda_h20 = 0x81, .al_comando_coclea = 0xC9, .al_sovratemp_h2o = 0x82,
        .al_guasto_botola = 0x84, .al_corrente_max = 0xC1,
    },
    [STOVE_TYPE_I_VENT] = {
        .name = "I_VENT",
        .models = MODELS("Amika", "Angela Evo", "Annabella AD Evo", "Dahiana", "Debby", "Debby CX", "Giusy Evo 2.0", "Ketty Evo 2.0", "Klaudia", "Luce", "Moira Evo", "Pamela Crystal", "Pamela Steel", "Sabry", "Serafina Lux Evo", "Serafina Petra Evo", "Souvenir Lux Evo", "Souvenir Petra Evo", "Souvenir Steel Evo", "Teodora Evo", "Teorema"),
        .verified = true, .pr_table = true, AMB_6_38,
        .set_power = E(0x7F), .set_amb = E(0x7D), .tang_vel = E(0x44),
        CHR_EN_AF, CHR_P_8E, H_BANK0, TOT_BANK0,
        /* Horloge BCD EEPROM 0xF8-0xFD, lue sur Teodora Evo le 2026-12-17 :
         * 04 21 41 17 12 26 = jeudi 21:41, 17/12/26. */
        .clock = E(0xF8),
        .tamb = 0x01, .mod = 0xA5,
        .al_comando_coclea = 0x82, .al_blocco_coclea = 0x81,
    },
    [STOVE_TYPE_I_VENT_2] = {
        .name = "I_VENT_2",
        .models = MODELS("Comfort P70 Air", "Comfort P85", "Inserto 700 Air (Dal Zotto)"),
        AMB_6_38,
        .set_power = E(0x7F), .set_amb = E(0x7D), .tang_vel = E(0x44),
        CHR_EN_AF, CHR_P_9E, .checkpellet = E(0xC6), H_BANK0, TOT_BANK1,
        .tamb = 0x01, .mod = 0x73, .causa_st7 = 0x75, .serbatoio_vuoto = 0xB2,
        .al_comando_coclea = 0x82,
    },
    [STOVE_TYPE_I_VENT_3] = {
        .name = "I_VENT_3",
        .models = MODELS("Mietta Evo", "Sinfony"),
        AMB_6_38,
        .set_power = E(0x7F), .set_amb = E(0x7D), .tang_vel = E(0x44),
        .can1_vel = E(0xAB), .can1_temp = E(0x7E),
        CHR_EN_AF, CHR_P_9E, H_BANK0, TOT_BANK1,
        .tamb = 0x01, .mod = 0x73, .t_camera = 0xC0,
        .al_comando_coclea = 0xC0, .al_guasto_botola = 0x84, .al_blocco_coclea = 0xA0,
        .al_sonda_camera = 0xCD, .al_corrente_max = 0x88,
    },
    [STOVE_TYPE_I_VENT_4] = {
        .name = "I_VENT_4", .models = NO_MODELS, AMB_6_38,
        .set_power = E(0x7F), .set_amb = E(0x7D), .tang_vel = E(0x44),
        CHR_EN_AF, CHR_P_8E, H_BANK0, TOT_BANK0,
        .tamb = 0x01, .mod = 0xA5,
        .al_comando_coclea = 0x82, .al_blocco_coclea = 0x81,
    },
    [STOVE_TYPE_I_VENT_5] = {
        .name = "I_VENT_5", .models = NO_MODELS, .amb_min = 6, .amb_max = 41, .chrono_min = 6, .chrono_max = 41,
        .set_power = E(0x7F), .set_amb = E(0x7D),
        .tang_enable = E(0x3F), .tang_vel = E(0x40), .chrono_enable = E(0xAE),
        CHR_EN_AF, H_BANK0, TOT_BANK1,   /* pas de puissance par programme */
        .tamb = 0x01,
        .al_comando_coclea = 0x82, .al_guasto_botola = 0x84, .al_corrente_max = 0x88,
    },
};

bool stove_map_type_valid(int t)
{
    return t >= STOVE_TYPE_I_CALD && t <= STOVE_TYPE_I_VENT_5;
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
