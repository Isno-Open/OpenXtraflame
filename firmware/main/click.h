#pragma once
/* La carte Click du mikroBUS : tout est dans OpenIsnoClick (sous-module click/, oic_service.h). Ici, ce que ce
 * firmware lui prête : la connexion MQTT, les noms du poêle, et l'endroit où le réglage est gardé. */
#include <stdbool.h>

#include "oic_service.h"

/* La carte a un mikroBUS où une Click peut marcher. */
bool click_available(void);
/* Au démarrage : lit le réglage (NVS, OIC_AUTO par défaut) et cherche la Click. */
void click_start(void);
/* Enregistre le réglage et le met en service tout de suite. Faux : ce n'est pas un choix possible, ou NVS en panne. */
bool click_choose(const char *choice);
/* À chaque connexion au broker : redit tout à Home Assistant. Ne bloque pas. */
void click_announce_soon(void);
