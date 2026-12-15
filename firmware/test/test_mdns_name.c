/* Essais du nom mDNS (main/mdns_name.c), sur l'ordinateur, sans ESP-IDF :
 *
 *     sh firmware/test/run.sh
 *
 * La regle est celle d'OpenProfalux et du launcher ISNO : octets 4 et 5 de la MAC
 * du point d'acces, en hexa minuscule. Le cas de reference est le banc ATOM Lite,
 * annonce isno-59e1.local par le launcher et openprofalux-59e1.local par OpenProfalux. */
#include <stdio.h>
#include <string.h>
#include "mdns_name.h"

static int failures = 0;

#define CHECK(cond, msg, got) do { if (!(cond)) { printf("ÉCHEC : %s (obtenu « %s », ligne %d)\n", msg, got, __LINE__); failures++; } } while (0)

int main(void)
{
    char o[MDNS_NAME_MAX + 1];
    const uint8_t bench[6] = { 0x24, 0x0a, 0xc4, 0x12, 0x59, 0xe1 };

    mdns_name_default("OpenXtraflame", bench, o, sizeof(o));
    CHECK(!strcmp(o, "openxtraflame-59e1"), "banc ATOM : même suffixe que isno-59e1 et openprofalux-59e1", o);

    /* Octets 4 et 5, pas 3 et 4 ni 0 et 1 : un seul octet change, le nom suit. */
    const uint8_t other[6] = { 0xff, 0xee, 0xdd, 0xcc, 0x0a, 0xc1 };
    mdns_name_default("OpenXtraflame", other, o, sizeof(o));
    CHECK(!strcmp(o, "openxtraflame-0ac1"), "octets 4 et 5, deux chiffres chacun, zéro en tête gardé", o);

    /* Minuscules partout, produit comme suffixe (un nom d'hôte se compare sans casse,
     * mais l'adresse affichée doit être celle des autres firmwares). */
    const uint8_t upper[6] = { 0, 0, 0, 0, 0xAB, 0xCD };
    mdns_name_default("OpenXtraflame", upper, o, sizeof(o));
    CHECK(!strcmp(o, "openxtraflame-abcd"), "hexa en minuscules", o);

    /* Le nom du produit vient de l'appelant : rien d'écrit en dur dans l'unité. */
    mdns_name_default("OpenProfalux", bench, o, sizeof(o));
    CHECK(!strcmp(o, "openprofalux-59e1"), "même règle qu'OpenProfalux pour son propre nom", o);

    /* Tampon trop court : chaîne vide et 0, jamais un nom tronqué qui en imite un autre. */
    char small[10];
    size_t n = mdns_name_default("OpenXtraflame", bench, small, sizeof(small));
    CHECK(n == 0 && small[0] == '\0', "tampon trop court : nom vide", small);
    n = mdns_name_default("OpenXtraflame", bench, o, sizeof(o));
    CHECK(n == strlen("openxtraflame-59e1"), "longueur rendue", o);

    if (failures) return 1;
    printf("mdns_name : tous les essais passent\n");
    return 0;
}
