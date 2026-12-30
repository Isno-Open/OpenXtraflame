/**
 * Collecte de données d'un poêle non documenté (discussion #64) : les trois
 * balayages en lecture seule (RAM, EEPROM banque 0, EEPROM banque 1) d'un
 * même moment, sous une étiquette (« poêle éteint », « en marche »...).
 *
 * Ce fichier ne connaît ni le bus ni la NVS : il range un balayage
 * (bus_scan_t) dans un enregistrement compact, gardé tel quel en NVS (un blob
 * par collecte, COLLECT_MAX au plus), et écrit le JSON du paquet à
 * télécharger. Le paquet ne porte QUE des valeurs de registres : ni journal,
 * ni nom de Wi-Fi, ni adresse IP ou MAC (les gens le publieront).
 *
 * Sans ESP-IDF : essayé sur l'ordinateur (firmware/test/test_collect.c).
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "bus_scan.h"

/* La NVS est petite (16 à 20 Ko, partagée avec les réglages) : 4 collectes
 * d'environ 1 Ko. Pleine, la page le dit ; aucune n'est remplacée. */
#define COLLECT_MAX 4
#define COLLECT_LABEL_MAX 32      /* octets, zéro final compris */
#define COLLECT_FIRMWARE_MAX 32
#define COLLECT_SPACES BUS_SCAN_SPACE_COUNT
/* Version de l'enregistrement en NVS : un blob d'une autre version n'est pas lu. */
#define COLLECT_RECORD_VERSION 1
/* Version du format du paquet téléchargé. */
#define COLLECT_FORMAT_VERSION 1
#define COLLECT_FORMAT_NAME "openxtraflame-collect"

typedef struct {
    uint8_t  complete;            /* les 256 adresses lues */
    uint8_t  aborted;             /* arrêté : poêle muet (BUS_SCAN_ABORT_STREAK) */
    uint16_t reserved;
    uint32_t duration_ms;
    uint8_t  status[BUS_SCAN_ADDR_COUNT / 4];   /* bus_cell_status_t, 2 bits par adresse */
    uint8_t  value[BUS_SCAN_ADDR_COUNT];
} collect_space_t;

typedef struct {
    uint8_t  version;             /* COLLECT_RECORD_VERSION */
    uint8_t  read_only;           /* le module était en lecture seule */
    uint16_t stove_type;          /* type en service pendant la collecte */
    int64_t  started_unix;        /* 0 : heure inconnue */
    uint32_t uptime_s;            /* depuis le démarrage du module */
    char     label[COLLECT_LABEL_MAX];
    char     firmware[COLLECT_FIRMWARE_MAX];
    collect_space_t space[COLLECT_SPACES];
} collect_record_t;

/* Étiquette acceptée : non vide une fois les espaces retirés, sans caractère
 * de contrôle, et qui tient dans COLLECT_LABEL_MAX. */
bool collect_label_valid(const char *label);

/* Prépare un enregistrement vide. label doit être valide (sinon « ? »). */
void collect_record_init(collect_record_t *r, const char *label, const char *firmware,
                         uint16_t stove_type, bool read_only, int64_t started_unix, uint32_t uptime_s);

/* Range le balayage s (son espace dit où). */
void collect_record_space(collect_record_t *r, const bus_scan_t *s);

bus_cell_status_t collect_cell_status(const collect_record_t *r, int space, int addr);

/* Un blob relu de la NVS est-il un enregistrement de cette version ? */
bool collect_record_valid(const void *blob, size_t len);

/* Ce que la lecture d'un emplacement NVS a donné. */
typedef enum {
    COLLECT_READ_OK = 0,      /* blob lu */
    COLLECT_READ_ABSENT,      /* pas de blob (ESP_ERR_NVS_NOT_FOUND) */
    COLLECT_READ_FOREIGN,     /* un blob d'une autre taille (autre version) */
    COLLECT_READ_FAILED,      /* toute autre erreur : l'emplacement peut être plein */
} collect_read_t;

typedef enum {
    COLLECT_SLOT_EMPTY = 0,   /* libre : rien, ou un blob qui n'est pas une collecte de cette version */
    COLLECT_SLOT_KEPT,        /* une collecte */
    COLLECT_SLOT_UNREADABLE,  /* inconnu : ni à remplacer, ni à passer sous silence */
} collect_slot_t;

/* valid : le blob lu est une collecte de cette version (collect_record_valid). */
collect_slot_t collect_slot_classify(collect_read_t read, bool valid);

#define COLLECT_PICK_FULL   (-1)
#define COLLECT_PICK_FAILED (-2)

/* Le premier emplacement libre ; COLLECT_PICK_FULL si les COLLECT_MAX sont
 * pris ; COLLECT_PICK_FAILED si l'un est illisible (il peut contenir une
 * collecte : on n'en choisit aucun plutôt que d'en écraser une). */
int collect_pick_slot(const collect_slot_t states[COLLECT_MAX]);

/* Nombre d'adresses d'un espace par verdict (counts[BUS_CELL_STATUS_COUNT]). */
void collect_space_counts(const collect_record_t *r, int space, int counts[BUS_CELL_STATUS_COUNT]);

/* JSON d'une collecte (id = son emplacement), alloué ; NULL si la mémoire
 * manque. with_values faux : le résumé seulement (liste de la page). */
char *collect_record_json(const collect_record_t *r, int id, const char *stove_type_name, bool with_values);

/* Début et fin du paquet ; les collectes vont entre les deux, séparées par
 * des virgules. Rendent la longueur écrite, ou -1 si cap ne suffit pas. */
int collect_package_head(char *out, size_t cap, const char *board, const char *firmware);
int collect_package_tail(char *out, size_t cap);
