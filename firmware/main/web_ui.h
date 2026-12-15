/**
 * openextraflame - Embedded HTTP server for config UI
 */

#pragma once

#include <stdint.h>
#include "esp_err.h"
#include "config_nvs.h"

esp_err_t web_ui_start(app_config_t *cfg);

/* Port TCP de la page web. Seule definition : web_ui_start ecoute sur ce port, et
 * l'annonce mDNS _http._tcp (wifi_bridge.c) le publie. */
uint16_t web_ui_port(void);
