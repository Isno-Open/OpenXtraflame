/* Essais du balayage en lecture seule (bus_scan.c), sans ESP-IDF. Le lecteur
 * est remplacé par un faux poêle qui note ce qu'on lui demande. Que le lecteur
 * du firmware n'émette qu'une trame de lecture est vérifié par run.sh. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "bus_scan.h"

static int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { printf("ÉCHEC : %s\n", msg); failures++; } } while (0)

/* Faux poêle : valeur = adresse ^ 0x5A, somme juste sauf aux adresses 0x10
 * (somme fausse) et 0x11 (pas de réponse). */
static int calls;
static int last_addr;
static bus_scan_space_t seen_space;
static bus_scan_cell_t fake_reader(bus_scan_space_t space, uint8_t addr)
{
    calls++;
    CHECK(addr == last_addr + 1, "les adresses ne sont pas lues dans l'ordre, une par une");
    last_addr = addr;
    seen_space = space;
    const uint8_t loc = bus_scan_read_loc(space);
    const uint8_t v = (uint8_t)(addr ^ 0x5A);
    uint8_t rx[2] = { bus_reply_checksum(loc, addr, v), v };
    if (addr == 0x10) rx[0] ^= 0xFF;
    return bus_scan_decode(loc, addr, rx, addr != 0x11);
}

static bus_scan_cell_t silent_reader(bus_scan_space_t space, uint8_t addr)
{
    (void)space; (void)addr;
    calls++;
    return bus_scan_decode(0, 0, (const uint8_t[2]){0, 0}, false);
}

int main(void)
{
    /* Les codes de lecture sont ceux de Micronova, bit d'écriture baissé. */
    CHECK(bus_scan_read_loc(BUS_SCAN_RAM) == 0x00, "code de lecture RAM différent de 0x00");
    CHECK(bus_scan_read_loc(BUS_SCAN_EEPROM) == 0x20, "code de lecture EEPROM différent de 0x20");
    CHECK(bus_scan_read_loc(BUS_SCAN_EEPROM_BANK1) == 0x21, "code de lecture EEPROM banque 1 différent de 0x21");
    CHECK(strcmp(bus_scan_space_name(BUS_SCAN_EEPROM_BANK1), "eeprom_bank1") == 0, "nom de l'espace banque 1");
    for (int sp = 0; sp <= BUS_SCAN_SPACE_COUNT; sp++) {
        CHECK((bus_scan_read_loc((bus_scan_space_t)sp) & MN_LOC_WRITE_BIT) == 0,
              "un code du balayage porte le bit d'écriture");
    }

    /* Décodage d'une réponse. */
    const uint8_t ok[2] = { (uint8_t)(0x20 + 0xA9 + 0x55), 0x55 };
    CHECK(bus_scan_decode(0x20, 0xA9, ok, true).status == BUS_CELL_OK, "somme juste refusée");
    const uint8_t bad[2] = { 0x00, 0x55 };
    CHECK(bus_scan_decode(0x20, 0xA9, bad, true).status == BUS_CELL_BAD_CHECKSUM, "somme fausse acceptée");
    CHECK(bus_scan_decode(0x20, 0xA9, ok, false).status == BUS_CELL_NO_REPLY, "silence pris pour une réponse");

    /* Un balayage complet : 256 lectures, dans l'ordre, dans l'espace demandé. */
    static bus_scan_t s;
    bus_scan_reset(&s, BUS_SCAN_EEPROM);
    calls = 0; last_addr = -1;
    int steps = 0;
    while (!bus_scan_step(&s, fake_reader)) steps++;
    CHECK(calls == BUS_SCAN_ADDR_COUNT, "le balayage ne lit pas exactement 256 adresses");
    CHECK(steps == BUS_SCAN_ADDR_COUNT - 1, "le balayage ne s'arrête pas à la dernière adresse");
    CHECK(seen_space == BUS_SCAN_EEPROM, "le lecteur n'a pas reçu l'espace demandé");
    CHECK(bus_scan_step(&s, fake_reader) && calls == BUS_SCAN_ADDR_COUNT, "un pas après la fin relit le bus");
    CHECK(s.cells[0x10].status == BUS_CELL_BAD_CHECKSUM, "la somme fausse n'est pas notée");
    CHECK(s.cells[0x11].status == BUS_CELL_NO_REPLY, "le silence n'est pas noté");
    CHECK(s.cells[0xA9].status == BUS_CELL_OK && s.cells[0xA9].value == (0xA9 ^ 0x5A), "valeur perdue");

    s.started_unix = 1797000000; s.started_uptime_ms = 1234; s.duration_ms = 91000;
    char *j = bus_scan_json(&s);
    CHECK(j != NULL, "pas de JSON");
    if (j) {
        CHECK(strncmp(j, "{\"space\":\"eeprom\",\"read_loc\":32,", 32) == 0, "en-tête du JSON");
        CHECK(strstr(j, "\"started_unix\":1797000000,\"started_uptime_ms\":1234,\"duration_ms\":91000") != NULL,
              "horodatage ou durée absents");
        CHECK(strstr(j, "\"complete\":true,\"aborted\":false,\"ok\":254,\"no_reply\":1,\"bad_checksum\":1,\"not_read\":0") != NULL,
              "décompte des cases");
        CHECK(strstr(j, "{\"addr\":0,\"status\":\"ok\",\"value\":90}") != NULL, "case lue");
        char want[96];
        snprintf(want, sizeof want, "{\"addr\":16,\"status\":\"bad_checksum\",\"value\":%u,\"checksum\":%u}",
                 0x10 ^ 0x5A, (unsigned)(uint8_t)(bus_reply_checksum(0x20, 0x10, 0x10 ^ 0x5A) ^ 0xFF));
        CHECK(strstr(j, want) != NULL, "case à la somme fausse");
        CHECK(strstr(j, "{\"addr\":17,\"status\":\"no_reply\"}") != NULL, "case muette");
        CHECK(strstr(j, "{\"addr\":255,\"status\":\"ok\",\"value\":165}]}") != NULL, "fin du JSON");
        free(j);
    }

    /* Poêle muet : arrêt après BUS_SCAN_ABORT_STREAK silences, reste non lu. */
    bus_scan_reset(&s, BUS_SCAN_RAM);
    calls = 0;
    while (!bus_scan_step(&s, silent_reader)) {}
    CHECK(calls == BUS_SCAN_ABORT_STREAK && s.aborted, "un poêle muet n'arrête pas le balayage");
    j = bus_scan_json(&s);
    CHECK(j && strstr(j, "\"space\":\"ram\",\"read_loc\":0,") != NULL, "en-tête RAM");
    CHECK(j && strstr(j, "\"complete\":false,\"aborted\":true,\"ok\":0,\"no_reply\":16,\"bad_checksum\":0,\"not_read\":240") != NULL,
          "décompte d'un balayage arrêté");
    free(j);

    /* Un seul balayage à la fois : le second est refusé (HTTP 409). */
    CHECK(bus_scan_claim(), "le premier balayage est refusé");
    CHECK(!bus_scan_claim(), "un second balayage simultané est accepté");
    bus_scan_release();
    CHECK(bus_scan_claim(), "le balayage reste refusé après la fin du précédent");
    bus_scan_release();

    if (failures) return 1;
    printf("bus_scan : lecture seule, 256 adresses dans l'ordre, JSON, un seul balayage à la fois\n");
    return 0;
}
