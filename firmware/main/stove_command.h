/* Allumer, éteindre, acquitter : QUOI écrire sur le bus, selon l'état du poêle.
 *
 * C'est la logique du module Wi-Fi d'origine (Black Label v1.8), décodée dans
 * docs/REGISTRES.md : il ne commande le poêle QUE par le registre RAM 0xE8
 * (0x55 allume, 0xAA éteint), et n'écrit le registre d'état 0x21 qu'une seule
 * fois, à 0, pour acquitter l'alarme d'allumage (état 9).
 *
 * Pourquoi plus jamais 1 dans 0x21 : relevé d'Alessio le 2026-12-13 sur une
 * Terry Plus (docs/STOVE-TYPES.md), écrire 1 dans 0x21 pendant une alarme a mis
 * les ventilateurs au maximum, suivi des alarmes de dépression et d'extracteur.
 *
 * Fichier sans dépendance à ESP-IDF : la décision s'éprouve sur l'ordinateur
 * (firmware/test/test_stove_command.c), sans poêle. */
#pragma once

#include <stdbool.h>
#include <stdint.h>

/* Registres et valeurs de commande, noms du firmware d'origine. */
enum {
    STOVE_REG_STATE       = 0x21, /* RAM_STOVE_STATUS_ADDR : état, numérotation Micronova */
    STOVE_REG_MANAGED     = 0xE8, /* RAM_STATO_GESTITO : commande du module d'origine */
    STOVE_CMD_ON          = 0x55, /* rangée sous RAM_ACCENDI : une valeur, pas une adresse */
    STOVE_CMD_OFF         = 0xAA, /* rangée sous RAM_SPEGNI */
    STOVE_STATE_CLEARED   = 0x00, /* seule valeur jamais écrite dans 0x21 */
};

/* États du poêle qui décident de la commande (numérotation Micronova du bus). */
enum {
    STOVE_STATE_OFF            = 0,
    STOVE_STATE_FINAL_CLEANING = 6,
    STOVE_STATE_ALARM          = 8,
    STOVE_STATE_IGNITION_ALARM = 9, /* alarme d'allumage : la seule que le module acquitte */
};

typedef enum {
    STOVE_REQUEST_ON,
    STOVE_REQUEST_OFF,
    STOVE_REQUEST_CLEAR_ALARM,
} stove_request_t;

/* Commande déjà envoyée dont le poêle n'a pas encore changé d'état. Une
 * écriture n'est que mise en file, et l'état se relit plus tard : sans ce
 * suivi, « éteindre » juste après « allumer » voyait encore l'arrêt, ne
 * faisait rien, et l'allumage partait quand même (revue Codex, 2026-12-13). */
typedef enum {
    STOVE_PENDING_NONE,
    STOVE_PENDING_ON,
    STOVE_PENDING_OFF,
} stove_pending_t;

typedef enum {
    STOVE_PLAN_WRITE,     /* écrire `writes`, dans l'ordre */
    STOVE_PLAN_NOTHING,   /* déjà dans l'état demandé : rien à écrire, pas une erreur */
    STOVE_PLAN_REFUSED,   /* état inconnu ou incompatible : ne rien écrire, le dire */
} stove_plan_kind_t;

typedef struct { uint16_t reg; uint8_t value; } stove_write_t;

#define STOVE_PLAN_MAX_WRITES 2

typedef struct {
    stove_plan_kind_t kind;
    uint8_t           count;
    stove_write_t     writes[STOVE_PLAN_MAX_WRITES];
    const char       *reason; /* pour le journal, en clair */
} stove_plan_t;

/* `online` : l'état a été réellement lu, ce n'est pas le zéro d'une mémoire
 * jamais remplie. Sinon, seule l'extinction part (0xAA, sans danger).
 * `pending` : la commande envoyée que l'état ne reflète pas encore.
 * Éteindre l'emporte toujours et se répète à chaque demande ; allumer est
 * refusé pendant une extinction. */
stove_plan_t stove_plan(stove_request_t request, bool online, uint8_t state, stove_pending_t pending);
