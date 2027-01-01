/* Essais du mode lecture seule (read_only.c), sans ESP-IDF. Que le firmware
 * consulte ces règles avant d'écrire (mn_do_transaction, mn_uart_send...) est
 * vérifié par run.sh. */
#include <stdio.h>
#include "read_only.h"

static int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { printf("ÉCHEC : %s\n", msg); failures++; } } while (0)

int main(void)
{
    /* Le réglage d'un module sans la clé : neuf, il suit le type ; déjà en service, il garde ses commandes. */
    CHECK(read_only_mode_missing(false) == READ_ONLY_AUTO, "un module neuf n'est pas en lecture seule automatique");
    CHECK(read_only_mode_missing(true) == READ_ONLY_OFF, "un module déjà en service perd ses commandes après la mise à jour");

    /* Au démarrage : seule une clé absente suit la règle ci-dessus ; illisible ou hors valeurs, la lecture seule reste. */
    CHECK(read_only_mode_load(READ_ONLY_STORED_OK, READ_ONLY_OFF, true) == READ_ONLY_OFF, "réglage coupé enregistré non relu");
    CHECK(read_only_mode_load(READ_ONLY_STORED_OK, READ_ONLY_AUTO, true) == READ_ONLY_AUTO, "réglage auto enregistré non relu");
    CHECK(read_only_mode_load(READ_ONLY_STORED_MISSING, 0, true) == READ_ONLY_OFF, "clé absente sur un module en service : commandes perdues");
    CHECK(read_only_mode_load(READ_ONLY_STORED_MISSING, 0, false) == READ_ONLY_AUTO, "clé absente sur un module neuf : pas en automatique");
    CHECK(read_only_mode_load(READ_ONLY_STORED_OK, READ_ONLY_MODE_COUNT, true) == READ_ONLY_ON, "réglage hors valeurs lève la lecture seule");
    CHECK(read_only_mode_load(READ_ONLY_STORED_OK, 0xFF, true) == READ_ONLY_ON, "réglage 0xFF lève la lecture seule");
    CHECK(read_only_mode_load(READ_ONLY_STORED_UNREADABLE, READ_ONLY_OFF, true) == READ_ONLY_ON, "clé illisible lève la lecture seule");
    /* Réglages qu'on ne peut pas ouvrir : provisioned garde sa valeur par défaut (faux). */
    CHECK(read_only_mode_load(READ_ONLY_STORED_UNREADABLE, 0, false) == READ_ONLY_ON, "réglages illisibles sur un module neuf : lecture seule levée");

    /* AUTO : actif tant qu'aucun type n'est choisi, seulement là où le type se choisit. */
    CHECK(read_only_effective(READ_ONLY_AUTO, true, false), "auto sans type choisi laisse écrire");
    CHECK(!read_only_effective(READ_ONLY_AUTO, true, true), "auto avec un type choisi bloque les commandes");
    CHECK(!read_only_effective(READ_ONLY_AUTO, false, false), "auto bloque la Black Label, dont le type vient de secret1");
    /* ON et OFF valent quel que soit le type : un type connu peut être faux. */
    CHECK(read_only_effective(READ_ONLY_ON, true, true), "lecture seule active ignorée avec un type choisi");
    CHECK(read_only_effective(READ_ONLY_ON, false, true), "lecture seule active ignorée sur Black Label");
    CHECK(!read_only_effective(READ_ONLY_OFF, true, false), "lecture seule coupée encore active sans type");
    /* Un réglage inconnu (NVS abîmée) ne laisse pas écrire. */
    CHECK(read_only_effective(READ_ONLY_MODE_COUNT, true, true), "un réglage inconnu laisse écrire");
    CHECK(read_only_effective(0xFF, false, true), "un réglage 0xFF laisse écrire");

    /* Les trames permises : deux octets, code de lecture connu. */
    const uint8_t ram[2] = { 0x00, 0x21 }, ee0[2] = { 0x20, 0x7F }, ee1[2] = { 0x21, 0xEA };
    CHECK(read_only_frame_allowed(ram, 2), "lecture RAM refusée");
    CHECK(read_only_frame_allowed(ee0, 2), "lecture EEPROM refusée");
    CHECK(read_only_frame_allowed(ee1, 2), "lecture EEPROM banque 1 refusée");
    /* Les écritures (bit 7), un code inconnu, une autre longueur, rien. */
    const uint8_t w_ram[4] = { 0x80, 0x58, 0x55, 0xD5 }, w_ee[4] = { 0xA0, 0xAB, 0x01, 0x4C }, w_ee1[4] = { 0xA1, 0x73, 0x01, 0x15 };
    CHECK(!read_only_frame_allowed(w_ram, 4), "écriture RAM permise");
    CHECK(!read_only_frame_allowed(w_ee, 4), "écriture EEPROM permise");
    CHECK(!read_only_frame_allowed(w_ee1, 4), "écriture EEPROM banque 1 permise");
    CHECK(!read_only_frame_allowed(w_ee, 2), "code d'écriture 0xA0 permis sur deux octets");
    const uint8_t odd[2] = { 0x40, 0x10 }, burst[2] = { 0x55, 0x55 };
    CHECK(!read_only_frame_allowed(odd, 2), "code inconnu 0x40 permis");
    CHECK(!read_only_frame_allowed(burst, 2), "rafale 0x55 permise");
    CHECK(!read_only_frame_allowed(ram, 1), "trame d'un octet permise");
    CHECK(!read_only_frame_allowed(ram, 3), "trame de trois octets permise");
    CHECK(!read_only_frame_allowed(NULL, 2), "trame absente permise");

    if (failures) return 1;
    printf("read_only : réglage par défaut, règle par type, seules les trames de lecture partent\n");
    return 0;
}
