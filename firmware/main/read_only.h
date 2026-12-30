/**
 * Mode lecture seule du module : aucune écriture ne part vers le poêle.
 *
 * Pour un poêle non documenté (Viviana, Comfort Idro L80...), dont aucune
 * adresse n'est connue : une commande partirait sur un registre au hasard.
 * Un interrupteur général, utilisable avec tout type (un type connu peut aussi
 * être faux), décidé dans la discussion #64.
 *
 * Sans ESP-IDF : essayé sur l'ordinateur (firmware/test/test_read_only.c).
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Réglage enregistré (config_nvs, clé "ro_mode"). */
typedef enum {
    READ_ONLY_AUTO = 0,   /* actif tant qu'aucun type de poêle n'est choisi */
    READ_ONLY_ON   = 1,
    READ_ONLY_OFF  = 2,
    READ_ONLY_MODE_COUNT,
} read_only_mode_t;

/* Le réglage d'un module qui n'a pas encore la clé : un module neuf suit le
 * type (AUTO), un module déjà en service avant cette version garde ses
 * commandes (OFF). Un module déjà en service est un module provisionné. */
read_only_mode_t read_only_mode_missing(bool provisioned);

/* Ce que la lecture de la clé a donné. */
typedef enum {
    READ_ONLY_STORED_OK = 0,      /* lue */
    READ_ONLY_STORED_MISSING,     /* absente (ESP_ERR_NVS_NOT_FOUND) : version précédente ou module neuf */
    READ_ONLY_STORED_UNREADABLE,  /* toute autre erreur de lecture */
} read_only_stored_t;

/* Le réglage au démarrage. Seule une clé absente suit read_only_mode_missing ;
 * une clé illisible ou hors des valeurs connues donne READ_ONLY_ON : un réglage
 * abîmé ne lève jamais la protection. value n'est lu que si stored vaut OK. */
read_only_mode_t read_only_mode_load(read_only_stored_t stored, uint8_t value, bool provisioned);

/* Lecture seule en vigueur. type_selectable : la carte laisse choisir le type
 * (faux sur Black Label, où il vient de secret1) ; type_chosen : un type
 * connu a été choisi. Un réglage inconnu compte comme actif. */
bool read_only_effective(uint8_t mode, bool type_selectable, bool type_chosen);

/* Trame que le module peut émettre en lecture seule : exactement deux octets
 * [code de lecture, adresse], avec un code de lecture connu (0x00 RAM, 0x20
 * EEPROM, 0x21 EEPROM banque 1). Tout le reste (écriture, code inconnu,
 * trame brute plus longue) est refusé. */
bool read_only_frame_allowed(const uint8_t *tx, size_t len);
