#pragma once
/* card_code : l'identite d'un module prepare par ISNO, sans element securise (kit ISNO Link).
 *
 * La page Materiel d'ISNO ecrit dans la NVS un code tire au hasard, imprime sur l'etiquette du module.
 * Ce code est la preuve de possession de la mise en reseau Bluetooth, et le mot de passe du point
 * d'acces. Le module porte alors le nom de sa carte, « <carte>-XXXX » (« ISNO-Link-59E1 »).
 *
 * SANS CODE, RIEN NE CHANGE : un module installe par son proprietaire n'a pas d'etiquette, il garde son
 * point d'acces ouvert et son nom d'avant. Un code tire ici l'enfermerait dehors.
 *
 * Unite PURE pour ce qui se decide sur du texte (essayee sur l'ordinateur, firmware/test/run.sh). */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Le code : douze caracteres d'un alphabet sans 0/O ni 1/I, comme celui du launcher ISNO. */
#define CARD_CODE_LEN 12
#define CARD_CODE_BUF (CARD_CODE_LEN + 1)
/* « <carte>-XXXX » : avec « PROV_ » devant, le nom doit tenir dans l'annonce Bluetooth (29 octets). */
#define CARD_NAME_MAX 24
#define CARD_NAME_BUF (CARD_NAME_MAX + 1)

/* Ou la page Materiel pose le code : des valeurs sur le fil, lues par isno-astro (src/lib/hotspot-board.ts).
 * Un espace a part : la remise a zero des reglages (config_nvs_reset) ne l'efface pas, l'etiquette reste juste. */
#define CARD_CODE_NVS_NS  "isno_card"
#define CARD_CODE_NVS_KEY "code"

bool card_code_valid(const char *code);

/* Ecrit « <board>-XXXX », XXXX = octets 4 et 5 de la MAC du point d'acces, en majuscules : le meme suffixe
 * que le nom mDNS. Rend false, et une chaine vide, si le nom ne tient pas. */
bool card_name_build(const char *board, const uint8_t mac[6], char *out, size_t cap);
