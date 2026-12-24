/**
 * openextraflame - Wi-Fi manager
 * Provides SoftAP (=provisioning) and STA (=production) modes.
 */

#pragma once

#include "esp_err.h"
#include "config_nvs.h"
#include "esp_wifi.h"

/* Start in SoftAP mode for provisioning. SSID = AP_SSID_PREFIX + MAC. */
esp_err_t wifi_bridge_start_ap(void);

/* Module prepare par ISNO, sans reseau encore (card_code.h) : ecrit les donnees de son etiquette sur le
 * port serie et ouvre la mise en reseau Bluetooth, puis le point d'acces si rien n'est venu. `cfg` recoit
 * le reseau, et le module redemarre. Rend false si ce module n'a pas de code ou pas de Bluetooth. */
bool wifi_bridge_start_onboarding(app_config_t *cfg);

/* Rend au systeme la memoire reservee au Bluetooth (46 Ko sur l'ESP32), quand ce demarrage ne s'en sert
 * pas. Sans effet sur une image sans Bluetooth. La mise en reseau, elle, la rend a sa fin. */
void wifi_bridge_release_bluetooth(void);

/* Start in STA mode with given credentials. Auto-reconnect on disconnect.
 * Kept for source compat; internally forwards to wifi_bridge_start_dual. */
esp_err_t wifi_bridge_start_sta(const char *ssid, const char *password);

/* Start in dual APSTA mode: STA connects to configured Wi-Fi, SoftAP stays
 * up permanently as a fallback (=never brick access to the module). */
esp_err_t wifi_bridge_start_dual(const char *ssid, const char *password);

/* Trigger scan and return AP list as JSON (=for /ap.json endpoint) */
char *wifi_bridge_scan_json(void);

/* Get current status as JSON (=for /status.json endpoint) */
char *wifi_bridge_status_json(void);

/* L'adresse sur le réseau du client, vide si le boîtier n'y est pas. */
void wifi_bridge_address(char *out, size_t size);

/* Recherche du broker par mDNS (_mqtt._tcp puis homeassistant.local). Ecrit
 * "IP:port" dans `out`, chaine vide si rien n'est trouve (~4,5 s au plus).
 * Reutilise la pile mDNS demarree a l'obtention de l'adresse IP, qui annonce
 * deja <produit>-xxxx.local et _http._tcp ; ne la demarre que si elle ne
 * tourne pas encore. */
void wifi_bridge_mdns_query_mqtt(char *out, size_t out_size);
