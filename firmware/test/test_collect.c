/* Essais de la collecte (collect.c), sans ESP-IDF : rangement d'un balayage,
 * relecture d'un blob, JSON du paquet. Que le paquet ne porte que des valeurs
 * de registres est vérifié ici sur le texte produit. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "collect.h"

static int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { printf("ÉCHEC : %s\n", msg); failures++; } } while (0)

/* Faux balayage : valeur = adresse ^ 0x5A ; 0x10 somme fausse, 0x11 sans réponse. */
static void fake_scan(bus_scan_t *s, bus_scan_space_t space, int upto)
{
    bus_scan_reset(s, space);
    for (int a = 0; a < upto; a++) {
        const uint8_t loc = bus_scan_read_loc(space);
        const uint8_t v = (uint8_t)(a ^ 0x5A);
        uint8_t rx[2] = { bus_reply_checksum(loc, (uint8_t)a, v), v };
        if (a == 0x10) rx[0] ^= 0xFF;
        s->cells[a] = bus_scan_decode(loc, (uint8_t)a, rx, a != 0x11);
    }
    s->next = (uint16_t)upto;
    s->duration_ms = 91234;
}

static int count_of(const char *hay, const char *needle)
{
    int n = 0;
    for (const char *p = hay; (p = strstr(p, needle)) != NULL; p += strlen(needle)) n++;
    return n;
}

int main(void)
{
    /* Étiquettes. */
    CHECK(collect_label_valid("poêle éteint"), "étiquette accentuée refusée");
    CHECK(!collect_label_valid(""), "étiquette vide acceptée");
    CHECK(!collect_label_valid("   "), "étiquette d'espaces acceptée");
    CHECK(!collect_label_valid("a\nb"), "étiquette avec un saut de ligne acceptée");
    CHECK(!collect_label_valid(NULL), "étiquette absente acceptée");
    char lng[COLLECT_LABEL_MAX + 1];
    memset(lng, 'x', COLLECT_LABEL_MAX); lng[COLLECT_LABEL_MAX] = '\0';
    CHECK(!collect_label_valid(lng), "étiquette trop longue acceptée");
    lng[COLLECT_LABEL_MAX - 1] = '\0';
    CHECK(collect_label_valid(lng), "étiquette de 31 octets refusée");

    /* Un enregistrement reste petit : 4 en NVS (16 à 20 Ko partagés). */
    CHECK(sizeof(collect_record_t) <= 1100, "enregistrement de collecte trop gros pour la NVS");

    /* Un emplacement : un échec de lecture n'est jamais un emplacement libre. */
    CHECK(collect_slot_classify(COLLECT_READ_OK, true) == COLLECT_SLOT_KEPT, "collecte lue non gardée");
    CHECK(collect_slot_classify(COLLECT_READ_OK, false) == COLLECT_SLOT_EMPTY, "blob d'une autre version compté comme collecte");
    CHECK(collect_slot_classify(COLLECT_READ_ABSENT, false) == COLLECT_SLOT_EMPTY, "emplacement absent non libre");
    CHECK(collect_slot_classify(COLLECT_READ_FOREIGN, false) == COLLECT_SLOT_EMPTY, "blob d'une autre taille non libre");
    CHECK(collect_slot_classify(COLLECT_READ_FAILED, false) == COLLECT_SLOT_UNREADABLE, "échec de lecture pris pour un emplacement libre");
    {
        const collect_slot_t none[COLLECT_MAX] = { COLLECT_SLOT_EMPTY, COLLECT_SLOT_EMPTY, COLLECT_SLOT_EMPTY, COLLECT_SLOT_EMPTY };
        const collect_slot_t gap[COLLECT_MAX] = { COLLECT_SLOT_KEPT, COLLECT_SLOT_EMPTY, COLLECT_SLOT_KEPT, COLLECT_SLOT_EMPTY };
        const collect_slot_t full[COLLECT_MAX] = { COLLECT_SLOT_KEPT, COLLECT_SLOT_KEPT, COLLECT_SLOT_KEPT, COLLECT_SLOT_KEPT };
        const collect_slot_t bad[COLLECT_MAX] = { COLLECT_SLOT_UNREADABLE, COLLECT_SLOT_UNREADABLE, COLLECT_SLOT_UNREADABLE, COLLECT_SLOT_UNREADABLE };
        const collect_slot_t late[COLLECT_MAX] = { COLLECT_SLOT_EMPTY, COLLECT_SLOT_KEPT, COLLECT_SLOT_KEPT, COLLECT_SLOT_UNREADABLE };
        CHECK(collect_pick_slot(none) == 0, "premier emplacement libre manqué");
        CHECK(collect_pick_slot(gap) == 1, "emplacement libre entre deux collectes manqué");
        CHECK(collect_pick_slot(full) == COLLECT_PICK_FULL, "quatre collectes : un emplacement choisi");
        CHECK(collect_pick_slot(bad) == COLLECT_PICK_FAILED, "collectes illisibles : l'emplacement 0 serait écrasé");
        CHECK(collect_pick_slot(late) == COLLECT_PICK_FAILED, "un emplacement illisible passé sous silence");
    }

    static collect_record_t r;
    collect_record_init(&r, "spenta \"A\"", "v0.1.0-rc12", 3, true, 1798640021, 875);
    CHECK(collect_cell_status(&r, BUS_SCAN_RAM, 0) == BUS_CELL_NOT_READ, "case lue avant tout balayage");

    static bus_scan_t s;
    fake_scan(&s, BUS_SCAN_RAM, BUS_SCAN_ADDR_COUNT);
    collect_record_space(&r, &s);
    fake_scan(&s, BUS_SCAN_EEPROM, BUS_SCAN_ADDR_COUNT);
    collect_record_space(&r, &s);
    fake_scan(&s, BUS_SCAN_EEPROM_BANK1, 100);   /* arrêté en route */
    s.aborted = true;
    collect_record_space(&r, &s);

    CHECK(collect_cell_status(&r, BUS_SCAN_RAM, 0x20) == BUS_CELL_OK, "réponse juste mal rangée");
    CHECK(collect_cell_status(&r, BUS_SCAN_RAM, 0x10) == BUS_CELL_BAD_CHECKSUM, "somme fausse mal rangée");
    CHECK(collect_cell_status(&r, BUS_SCAN_RAM, 0x11) == BUS_CELL_NO_REPLY, "silence mal rangé");
    CHECK(collect_cell_status(&r, BUS_SCAN_EEPROM_BANK1, 99) == BUS_CELL_OK, "dernière adresse lue mal rangée");
    CHECK(collect_cell_status(&r, BUS_SCAN_EEPROM_BANK1, 100) == BUS_CELL_NOT_READ, "adresse jamais lue comptée lue");
    CHECK(r.space[BUS_SCAN_RAM].value[0x20] == (0x20 ^ 0x5A), "valeur mal rangée");
    int counts[BUS_CELL_STATUS_COUNT];
    collect_space_counts(&r, BUS_SCAN_EEPROM_BANK1, counts);
    CHECK(counts[BUS_CELL_OK] == 98 && counts[BUS_CELL_NOT_READ] == 156, "comptes d'un balayage arrêté faux");

    /* Le blob relu : même taille, même version, textes terminés. */
    CHECK(collect_record_valid(&r, sizeof(r)), "enregistrement valide refusé");
    CHECK(!collect_record_valid(&r, sizeof(r) - 1), "blob tronqué accepté");
    static collect_record_t bad;
    bad = r; bad.version = COLLECT_RECORD_VERSION + 1;
    CHECK(!collect_record_valid(&bad, sizeof(bad)), "blob d'une autre version accepté");
    bad = r; memset(bad.label, 'x', sizeof(bad.label));
    CHECK(!collect_record_valid(&bad, sizeof(bad)), "blob à l'étiquette non terminée accepté");

    /* Le JSON complet. */
    char *js = collect_record_json(&r, 2, "I_CANAL_2", true);
    CHECK(js != NULL, "JSON de collecte non produit");
    if (js) {
        CHECK(strstr(js, "\"id\":2,") != NULL, "id absent");
        CHECK(strstr(js, "\"label\":\"spenta \\\"A\\\"\"") != NULL, "étiquette mal échappée");
        CHECK(strstr(js, "\"started_unix\":1798640021") != NULL, "heure absente");
        CHECK(strstr(js, "\"stove_type\":\"I_CANAL_2\"") != NULL, "type absent");
        CHECK(strstr(js, "\"read_only\":true") != NULL, "lecture seule absente");
        CHECK(count_of(js, "\"values\":[") == 3, "il faut les valeurs des trois espaces");
        CHECK(strstr(js, "\"space\":\"eeprom_bank1\",\"read_loc\":33,\"complete\":false,\"aborted\":true") != NULL,
              "balayage arrêté non signalé");
        CHECK(strstr(js, "{\"addr\":16,\"value\":74}") != NULL, "somme fausse absente des valeurs douteuses");
        /* RAM : valeur de 0x0F (= 0x55), puis null (somme fausse), null (silence), valeur de 0x12. */
        CHECK(strstr(js, ",85,null,null,72,") != NULL, "valeurs mal placées autour des adresses douteuses");
        /* Que des registres : ni réseau ni journal. */
        CHECK(strstr(js, "ssid") == NULL && strstr(js, "\"ip\"") == NULL && strstr(js, "mac") == NULL,
              "le paquet porte des données du réseau");
        free(js);
    }
    /* Le résumé, sans valeurs. */
    js = collect_record_json(&r, 0, "I_CANAL_2", false);
    CHECK(js != NULL && strstr(js, "\"values\"") == NULL && strstr(js, "\"ok\":254") != NULL, "résumé faux");
    free(js);

    /* Tête et fin du paquet. */
    char head[256], tail[8];
    const int hn = collect_package_head(head, sizeof(head), "isno-link-atom-lite", "v0.1.0-rc12");
    CHECK(hn > 0 && strcmp(head, "{\"format\":\"openxtraflame-collect\",\"format_version\":1,"
                                 "\"board\":\"isno-link-atom-lite\",\"firmware\":\"v0.1.0-rc12\",\"collections\":[") == 0,
          "tête du paquet fausse");
    CHECK(collect_package_head(head, 20, "isno-link-atom-lite", "v0.1.0-rc12") < 0, "tête tronquée rendue");
    CHECK(collect_package_tail(tail, sizeof(tail)) == 2 && strcmp(tail, "]}") == 0, "fin du paquet fausse");

    if (failures) return 1;
    printf("collect : enregistrement compact, blob vérifié, paquet JSON sans données du réseau\n");
    return 0;
}
