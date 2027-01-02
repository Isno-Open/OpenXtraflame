/**
 * openextraflame - carte des registres par type de poêle.
 *
 * Un type se déclare dans stoves/<id>.json (adresses, bornes de consigne, codes
 * d'alarme propres) ; tools/gen_stoves.py en engendre la table, chaque champ
 * ci-dessous étant nommé par `x-field` dans stoves/stove.schema.json.
 * Le type est CHOISI par l'utilisateur (config stove_type) ; sans choix, I_VENT.
 *
 * Adresses internes du firmware (celles du shadow et de mn_do_transaction) :
 *   0x000-0x0FF  RAM            (loc 0x00)
 *   0x100-0x1FF  EEPROM banque 0 (loc 0x20)  = adresse Extraflame 0x00-0xFF
 *   0x200-0x2FF  EEPROM banque 1 (loc 0x21)  = adresse Extraflame 0x100-0x1FF
 * 0 = le type n'a pas ce registre.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "stove_command.h"
/* stove_type_t et stove_status_t, engendrés depuis stoves/<id>.json : rien
 * d'ESP-IDF, la table se compile aussi sur l'ordinateur (firmware/test). */
#include "stove_types.h"

#define SM_NA 0

/* Valeurs de TANG_VEL / CAN1_VEL / CAN2_VEL quand fan_modes est vrai (Terry
 * Plus, comparé à l'écran le 2026-12-13). La page les nomme d'après ici. */
enum {
    SM_FAN_MODE_OFF     = 0,
    SM_FAN_MODE_COMFORT = 1,
    SM_FAN_MODE_AUTO    = 2,
};

typedef struct {
    const char *name;        /* "I_CANAL_2" */
    /* Modèles commerciaux de ce type (docs/POELES.md), terminés par NULL :
     * la page les propose au choix, le firmware ne retient que le type. */
    const char *const *models;
    /* Ce qui fonde les adresses du type (`status`) ; `verified` en est le
     * cas « contrôlé sur un poêle réel », gardé pour ceux qui ne lisent que lui. */
    stove_status_t status;
    bool verified;
    /* Comment le type s'allume et s'éteint (`switching`), lu par stove_plan. */
    stove_switching_t switching;
    /* Le tableau Pr01-Pr30 de la page (valeurs « factory » I023 aria) vaut pour
     * ce type. Seulement I_VENT (Teodora Evo) : partout ailleurs les mêmes
     * adresses portent d'autres réglages, l'écrire serait dangereux. */
    bool pr_table;
    /* TANG_VEL / CAN1_VEL / CAN2_VEL sont des MODES, pas des vitesses :
     * 0 = OFF, 1 = COMFORT, 2 = AUTO (Terry Plus, comparé à l'écran
     * 2026-12-13). Faux = niveau numérique, comme avant. */
    bool fan_modes;
    uint8_t amb_min, amb_max;     /* bornes SET_AMB ; 0/0 = non réglable */
    uint8_t temp_min, temp_max;   /* bornes SET_TEMP (eau) ; 0/0 = absent */
    /* Bornes de la consigne d'un programme horaire (SET_CHRONOx_TEMP),
     * propres au type : I_CALD n'a ni consigne ambiante ni consigne d'eau,
     * mais ses programmes vont de 65 à 80 (docs/REGISTRES.md). 0/0 = absent. */
    uint8_t chrono_min, chrono_max;

    /* EEPROM */
    uint16_t set_power, set_amb, set_temp;
    uint16_t tang_enable, tang_vel;
    uint16_t can1_vel, can2_vel, can1_temp, can2_temp;
    uint16_t chrono_enable;       /* interrupteur général (I_IDRO_2, I_VENT_5) */
    uint16_t chrono_en[4];
    uint16_t chrono_power[4];
    uint16_t checkpellet;
    uint16_t h_lsb[5], h_msb[5];  /* heures par niveau de puissance */
    uint16_t tot_lsb, tot_msb;    /* heures totales */
    uint16_t starts_lsb, starts_msb;
    /* Horloge du poêle, 6 octets BCD consécutifs : jour de semaine (1=lun..
     * 7=dim), heure, minute, jour, mois, année (2 chiffres). Seulement là où
     * elle a été vérifiée ; SM_NA ailleurs. */
    uint16_t clock;
    /* Les 5 dernières alarmes gardées par le poêle, la plus récente d'abord.
     * Codes en EEPROM 0xE0-0xE4 (banque 0 pour tous les types) ; minute, heure
     * et jour du mois (octets simples, pas du BCD) à al_hist +0..4, +5..9 et
     * +10..14. al_hist suit la banque du compteur d'heures : 0xC0 en banque 0
     * (Teodora Evo, I_VENT), 0x1C0 en banque 1 (Terry Plus, I_CANAL_2), les
     * deux vérifiés en 2026-12 ; les autres types suivent la même règle. */
    uint16_t al_hist;
    /* Programmes horaires des canaux de ventilation 1 et 2 (Terry Plus, banque
     * EEPROM 1) : début de P1, puis un programme tous les 10 octets (début,
     * fin, 7 jours, un octet) ; activation de P1 à chrono_duct_en, P2 à P4 aux
     * octets suivants. Lus seulement, par tours à la demande comme
     * l'historique, pas dans la liste froide. SM_NA = pas de chrono de canal. */
    uint16_t chrono_duct[2];
    uint16_t chrono_duct_en[2];

    /* RAM */
    uint16_t tamb, th20, mod, causa_st7, serbatoio_vuoto, t_camera;
    uint16_t t_puffer_sup, t_puffer_inf, t_boiler, t_h2o_rit;
    /* Extracteur de fumées, vitesse mesurée : tr/min = octet × 10
     * + fumes_rpm_offset (0 = arrêté). Hors table Black Label : seulement là
     * où c'est vérifié sur un poêle (Terry Plus, offset 250). */
    uint16_t fumes_fan;
    uint16_t fumes_rpm_offset;
    /* Sonde des fumées, °C = octet. SM_NA = RAM 0x5A, l'adresse commune
     * (Teodora Evo) ; un type la change seulement si c'est vérifié. */
    uint16_t t_fumes;
    /* Thermocouple de la chambre de combustion (« sonde K courbe en
     * chambre » de la vue éclatée), °C = octet (Terry Plus) ; hors table
     * Black Label. */
    uint16_t t_chamber_k;
    /* Température de la carte, °C = octet / 2 (« T.SCHEDA » du menu état du
     * Terry Plus) ; hors table Black Label. */
    uint16_t t_board;
    /* Position du brasero mobile, comme « POS PUL » de la télécommande
     * (0 = fermé) ; hors table Black Label. */
    uint16_t brazier_pos;

    /* Codes d'alarme propres au type (RAM 0x33) ; 0 = sans objet. */
    uint8_t al_sonda_h20, al_comando_coclea, al_press_min, al_sonda_boiler;
    uint8_t al_sonda_puffer, al_pwm_interf, al_pwm_caldo, al_pwm_stop;
    uint8_t al_pwm_stop2, al_pwm_blocco, al_pwm_flusso, al_press_max;
    uint8_t al_sovratemp_h2o, al_guasto_botola, al_blocco_coclea;
    uint8_t al_sonda_camera, al_corrente_max;
    /* Une porte ouverte : réservoir de pellets, porte du foyer ou tiroir à
     * cendres, sans distinction (Terry Plus) ; hors table Black Label. */
    uint8_t al_porta_aperta;
} stove_map_t;

/* Carte du type ; jamais NULL (type inconnu = I_VENT). */
const stove_map_t *stove_map_get(stove_type_t t);

/* Type déclaré (STOVE_TYPE_FIRST..STOVE_TYPE_LAST) ? */
bool stove_map_type_valid(int t);

/* Les alarmes connues, communes ou propres à un type. Le registre 0x33 porte
 * un code unique ; stove_map_alarm dit lequel pour ce type. */
typedef enum {
    STOVE_ALARM_NONE = 0,              /* pas d'alarme, ou code inconnu du type */
    STOVE_ALARM_SONDA_FUMI,
    STOVE_ALARM_HOT_FUMI,
    STOVE_ALARM_SONDA_FUMI_CORTO,
    STOVE_ALARM_ASPIRATORE_GUASTO,
    STOVE_ALARM_MANCATA_ACCENSIONE,
    STOVE_ALARM_MANCATA_FIAMMA,
    STOVE_ALARM_ALL_DEPR,
    STOVE_ALARM_ACCENSIONE_BLACKOUT,
    STOVE_ALARM_SONDA_H20,
    STOVE_ALARM_COMANDO_COCLEA,
    STOVE_ALARM_PRESSIONE_H20_MIN,
    STOVE_ALARM_SONDA_BOILER,
    STOVE_ALARM_SONDA_PUFFER,
    STOVE_ALARM_PWM_INTERFACCIA,
    STOVE_ALARM_PWM_CALDO,
    STOVE_ALARM_PWM_STOP,
    STOVE_ALARM_PWM_STOP2,
    STOVE_ALARM_PWM_BLOCCO,
    STOVE_ALARM_PWM_FLUSSO,
    STOVE_ALARM_PRESSIONE_H20_MAX,
    STOVE_ALARM_SOVRATEMPERATURA_H2O,
    STOVE_ALARM_GUASTO_BOTOLA,
    STOVE_ALARM_BLOCCO_COCLEA,
    STOVE_ALARM_SONDA_CAMERA,
    STOVE_ALARM_CORRENTE_MAX,
    STOVE_ALARM_PORTA_APERTA,
    STOVE_ALARM_COUNT
} stove_alarm_t;

/* L'alarme que ce code veut dire pour ce type ; STOVE_ALARM_NONE pour 0 ou
 * un code que le type ne déclare pas. */
stove_alarm_t stove_map_alarm(stove_type_t t, uint8_t code);

/* Clé d'une alarme ("blocco_coclea"...), traduite par la page ; NULL pour
 * STOVE_ALARM_NONE. */
const char *stove_alarm_key(stove_alarm_t a);

/* Clé du code d'alarme pour ce type : stove_alarm_key(stove_map_alarm(t, code)). */
const char *stove_map_alarm_key(stove_type_t t, uint8_t code);

/* Les huit alarmes que le module publie une à une (binary_sensor Home
 * Assistant, entités d'un écran). Le registre 0x33 porte UN code, pas des
 * bits : chaque alarme est vraie quand le code est le sien pour ce type,
 * d'après stove_map_alarm. Un code qui n'est aucune des huit (porte
 * ouverte, sonde eau...) les laisse toutes fausses. */
typedef struct {
    bool sonda_fumi, hot_fumi, fumi_corto, aspiratore;
    bool no_accensione, no_fiamma, depression, coclea_cmd;
} stove_alarm_flags_t;
stove_alarm_flags_t stove_map_alarm_flags(stove_type_t t, uint8_t code);

/* Le statut tel que l'API le rend : "verified", "module_table", "reported". */
const char *stove_map_status_name(stove_status_t s);
