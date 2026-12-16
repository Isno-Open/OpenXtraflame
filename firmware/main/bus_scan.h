/**
 * Balayage en LECTURE SEULE d'un espace du poêle (RAM ou EEPROM, 0x00..0xFF),
 * adresse par adresse, pour cartographier ce que le contrôleur expose.
 *
 * Ce module ne connaît pas le bus : il reçoit un lecteur (bus_scan_reader_t)
 * dont le type ne porte AUCUNE valeur à écrire. Le seul lecteur du firmware est
 * mn_scan_read (micronova.c), qui n'émet que la trame de lecture [loc, addr].
 * Sans ESP-IDF : essayé sur l'ordinateur (firmware/test/test_bus_scan.c).
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

/* Codes de lecture Micronova (octet « loc » de la trame), bit 7 BAISSÉ. Le
 * même code avec le bit 7 levé est une écriture (0x80, 0xA0) : il n'existe pas
 * ici. SEULE définition, aussi utilisée par mn_do_transaction. */
#define MN_LOC_RAM_READ     0x00
#define MN_LOC_EEPROM_READ  0x20
/* EEPROM banque 1 (adresses 0x2xx du firmware, Extraflame 0x100-0x1FF) :
 * compteurs d'heures et d'allumages de plusieurs types (stove_map.c). Le
 * balayage la parcourt comme un espace à part (BUS_SCAN_EEPROM_BANK1). */
#define MN_LOC_EEPROM_BANK1_READ 0x21
#define MN_LOC_WRITE_BIT    0x80

/* Nombre d'adresses d'un espace : 0x00..0xFF. En banque 1, l'adresse lue sur
 * le bus est l'octet bas : 0x1EA se lit à 0xEA avec le code 0x21. */
#define BUS_SCAN_ADDR_COUNT 256
/* Après autant d'adresses consécutives sans réponse, le poêle est tenu pour
 * muet et le balayage s'arrête : chaque silence coûte une seconde d'attente. */
#define BUS_SCAN_ABORT_STREAK 16

typedef enum {
    BUS_SCAN_RAM = 0,
    BUS_SCAN_EEPROM,
    BUS_SCAN_EEPROM_BANK1,   /* 0x100..0x1FF : programmes des canaux et menu 55 y sont peut-être (Terry Plus) */
    BUS_SCAN_SPACE_COUNT,
} bus_scan_space_t;

/* Ce qu'une adresse a donné. Les noms partent dans le JSON (bus_scan_json). */
typedef enum {
    BUS_CELL_NOT_READ = 0,   /* balayage arrêté avant cette adresse */
    BUS_CELL_OK,             /* réponse à la somme juste */
    BUS_CELL_NO_REPLY,       /* rien reçu dans le délai */
    BUS_CELL_BAD_CHECKSUM,   /* réponse reçue, somme fausse : valeur douteuse */
    BUS_CELL_STATUS_COUNT,
} bus_cell_status_t;

typedef struct {
    uint8_t status;     /* bus_cell_status_t */
    uint8_t value;      /* valeur reçue (OK ou BAD_CHECKSUM) */
    uint8_t checksum;   /* somme reçue (OK ou BAD_CHECKSUM) */
} bus_scan_cell_t;

/* Le lecteur : une adresse d'un espace, rien d'autre. */
typedef bus_scan_cell_t (*bus_scan_reader_t)(bus_scan_space_t space, uint8_t addr);

typedef struct {
    bus_scan_space_t space;
    uint16_t         next;             /* prochaine adresse à lire */
    uint16_t         no_reply_streak;
    bool             aborted;          /* arrêté par BUS_SCAN_ABORT_STREAK */
    int64_t          started_unix;     /* 0 si l'heure n'est pas réglée */
    int64_t          started_uptime_ms;
    int64_t          duration_ms;
    bus_scan_cell_t  cells[BUS_SCAN_ADDR_COUNT];
} bus_scan_t;

/* Code de lecture d'un espace : MN_LOC_RAM_READ, MN_LOC_EEPROM_READ ou MN_LOC_EEPROM_BANK1_READ. */
uint8_t bus_scan_read_loc(bus_scan_space_t space);
const char *bus_scan_space_name(bus_scan_space_t space);
const char *bus_cell_status_name(bus_cell_status_t status);

/* Somme attendue d'une réponse Micronova : (loc + addr + valeur) & 0xFF. */
uint8_t bus_reply_checksum(uint8_t loc, uint8_t addr, uint8_t value);
/* Verdict d'une réponse [checksum, valeur] ; got = false si rien reçu. */
bus_scan_cell_t bus_scan_decode(uint8_t loc, uint8_t addr, const uint8_t rx[2], bool got);

void bus_scan_reset(bus_scan_t *s, bus_scan_space_t space);
/* Lit UNE adresse par le lecteur. Rend true quand le balayage est fini
 * (toutes les adresses lues, ou arrêt sur silence prolongé). */
bool bus_scan_step(bus_scan_t *s, bus_scan_reader_t read);
/* JSON du résultat, alloué (l'appelant libère). NULL si mémoire insuffisante. */
char *bus_scan_json(const bus_scan_t *s);

/* Un seul balayage à la fois, sur les deux espaces : le bus est unique.
 * claim rend false si un balayage est déjà en cours (HTTP 409). */
bool bus_scan_claim(void);
void bus_scan_release(void);
