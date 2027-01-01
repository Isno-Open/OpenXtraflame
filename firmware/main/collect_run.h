/**
 * Collecte de données d'un poêle non documenté, sur le module (discussion
 * #64) : les trois balayages en lecture seule à la suite, dans une tâche à
 * part, puis l'enregistrement en NVS (un blob par collecte, collect.h).
 *
 * La NVS n'est écrite qu'à la fin d'une collecte et quand l'utilisateur en
 * efface une : jamais depuis la boucle d'interrogation.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "collect.h"

/* Démarre une collecte sous label. client_unix : l'heure du navigateur (0 si
 * inconnue), retenue quand le module n'a pas l'heure (point d'accès, pas
 * d'Internet). ESP_ERR_INVALID_ARG : étiquette refusée ; ESP_ERR_INVALID_STATE :
 * une collecte ou un balayage tourne déjà ; ESP_ERR_NVS_NOT_ENOUGH_SPACE :
 * COLLECT_MAX collectes déjà gardées, rien n'est remplacé ; toute autre
 * erreur (emplacements illisibles, mémoire) : rien ne démarre. */
esp_err_t collect_start(const char *label, int64_t client_unix);

/* L'état pour la page : collecte en cours (espace, adresses lues), dernier
 * échec, et le résumé des collectes gardées. JSON alloué, NULL si la mémoire manque. */
char *collect_status_json(void);

/* Les collectes gardées, une à une pour le paquet : *out reçoit le JSON
 * complet de l'emplacement slot (alloué), ou NULL s'il est vide (ESP_OK).
 * Une erreur (emplacement illisible, mémoire) laisse *out à NULL : le paquet
 * doit alors échouer, pas sortir sans cette collecte. */
esp_err_t collect_slot_json(int slot, char **out);

/* Efface une collecte. ESP_ERR_INVALID_STATE pendant une collecte. */
esp_err_t collect_delete(int slot);
