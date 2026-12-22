#pragma once
/* La carte Click du mikroBUS : tout est dans OpenIsnoClick (sous-module click/, oic_service.h). Ici, ce que ce
 * firmware lui prête : la connexion MQTT, les noms du poêle, et l'endroit où le réglage est gardé. */
#include <stdbool.h>

#include "config_nvs.h"
#include "oic_service.h"

/* La carte a un mikroBUS où une Click peut marcher. */
bool click_available(void);
/* Au démarrage : lit le réglage (NVS, OIC_AUTO par défaut) et cherche la Click. Pas appelée en safe mode : rien ne
 * tourne alors, même si le réglage change. `cfg` est lue tant que le boîtier tourne : un écran montre le nom du poêle. */
void click_start(const app_config_t *cfg);
/* Enregistre le réglage et le met en service (en safe mode : au prochain démarrage normal). Faux : ce n'est pas un choix possible, ou NVS en panne. */
bool click_choose(const char *choice);
/* Reset usine : le réglage revient à OIC_AUTO au redémarrage. La liste de ce que Home Assistant connaît reste, pour
 * pouvoir l'effacer un jour. */
void click_forget_choice(void);
/* À chaque connexion au broker : redit tout à Home Assistant. Ne bloque pas. */
void click_announce_soon(void);
