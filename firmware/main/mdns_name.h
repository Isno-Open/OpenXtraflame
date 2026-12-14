#pragma once
/* mdns_name : nom d'hote mDNS du module (<nom>.local).
 *
 * Deux modules sur un meme reseau ne doivent pas se disputer le meme nom. Regle,
 * reprise TELLE QUELLE d'OpenProfalux (firmware/main/mdns_name.c, mdns_name_default)
 * et du launcher ISNO, pour qu'une carte porte le meme suffixe partout :
 *
 *     <produit en minuscules>-xxxx
 *
 * xxxx = octets 4 et 5 de la MAC du point d'acces (ESP_MAC_WIFI_SOFTAP), en hexa
 * minuscule. Exemple : la carte que le launcher annonce isno-59e1.local et
 * qu'OpenProfalux annonce openprofalux-59e1.local s'annonce ici
 * openxtraflame-59e1.local.
 *
 * Le nom du produit n'est pas ecrit ici : l'appelant passe PRODUCT_NAME (engendre
 * par tools/gen_board.py), le meme qui fait le SSID OpenXtraflame_XXXXXXXXXXXX.
 *
 * Unite PURE (aucune dependance ESP-IDF) : essayee sur l'ordinateur,
 * cf firmware/test/run.sh. */
#include <stddef.h>
#include <stdint.h>

/* Longueur max d'une etiquette DNS, sans le NUL. */
#define MDNS_NAME_MAX 63

/* Ecrit "<product en minuscules>-xxxx" (mac[4], mac[5] en hexa minuscule) dans out.
 * mac est la MAC ESP_MAC_WIFI_SOFTAP. Rend la longueur ecrite, 0 si out ne suffit pas
 * (out vaut alors la chaine vide). */
size_t mdns_name_default(const char *product, const uint8_t mac[6], char *out, size_t cap);
