/*
 * ble_prov : mise sur le reseau par Bluetooth (onboarding).
 *
 * Le telephone envoie le WiFi a la carte en Bluetooth, par le protocole standard d'ESP-IDF
 * (network_provisioning, transport BLE). Deux clients parlent ce protocole : l'application
 * Espressif « ESP BLE Provisioning » (Android et iPhone) et, a venir, la page Web Bluetooth
 * d'app.isno.fr (Android et ordinateur : Safari sur iPhone n'a pas Web Bluetooth).
 *
 * Securite 1 de protocomm (echange de clefs X25519, puis AES-CTR) : l'echange est chiffre, et
 * seul qui connait la preuve de possession de la carte ouvre une session. L'appairage Bluetooth
 * n'y sert pas. Deux choix ecartes, et pourquoi :
 *   - Improv Wi-Fi en Bluetooth : il envoie le WiFi en clair ;
 *   - la securite 2 (SRP6a), pourtant recommandee par ESP-IDF. Lu dans la source de
 *     l'application (ManualProvBaseActivity.kt) : en choisissant la carte dans la liste, elle
 *     envoie le nom d'utilisateur de SES reglages (« wifiprov » par defaut), pas le notre, et
 *     ce chemin a ete corrige en novembre 2026 seulement. Essaye le 2026-12-10 avec notre nom
 *     d'utilisateur : « Failed to validate user proof ». La securite 1 ne demande que la preuve
 *     de possession, que toutes les versions de l'application savent saisir.
 *
 * Ce module ne sait rien du launcher : il se compile aussi dans le firmware d'essai
 * embedded/test/ble-prov, pour une carte sans launcher (un ESP32 classique).
 */
#ifndef ISNO_BLE_PROV_H
#define ISNO_BLE_PROV_H

#include <stdbool.h>

/*
 * Prefixe du nom Bluetooth annonce. L'application Espressif ne LISTE que les cartes dont le
 * nom commence par lui (constate le 2026-12-10 sur l'application du Play Store : une carte
 * nommee « ISNO-59E1 » n'apparaissait pas, il fallait un QR code pour la designer). Olivier
 * veut que la carte se choisisse dans la liste, sans QR code : le nom annonce est donc ce
 * prefixe suivi du nom de la carte.
 */
#define BLE_PROV_NAME_PREFIX "PROV_"
/*
 * Le contenu du QR code que l'application lit (README d'esp-idf-provisioning-android). Le champ
 * `security` y est ECRIT : absent, l'application suppose la securite 2 et la session echoue.
 * Deux %s : le nom annonce, puis la preuve de possession.
 */
#define BLE_PROV_QR_FORMAT "{\"ver\":\"v1\",\"name\":\"%s\",\"pop\":\"%s\",\"transport\":\"ble\",\"security\":1}"

/* Taille d'un tampon pour le nom annonce d'une carte dont le nom fait au plus 32 octets. */
#define BLE_PROV_NAME_BUFSZ (sizeof(BLE_PROV_NAME_PREFIX) + 32)

/*
 * Appelee UNE fois, quand la carte a rejoint le reseau recu par Bluetooth. Les chaines ne
 * vivent que le temps de l'appel : les copier. C'est a l'appelant de les ranger.
 */
typedef void (*ble_prov_joined_cb_t)(const char *ssid, const char *pass);
/*
 * Appelee UNE fois, apres `joined`, quand le telephone n'a plus besoin de la carte : il a
 * lu le succes et s'est deconnecte, ou la bibliotheque a ferme le service a l'echeance de
 * CONFIG_NETWORK_PROV_AUTOSTOP_TIMEOUT. C'est LE moment ou la carte peut redemarrer.
 *
 * Redemarrer plus tot, sur un delai devine, coupait le Bluetooth avant que l'application
 * ait interroge l'etat : elle affichait « device disconnected » sur un onboarding REUSSI
 * (releve au banc le 2026-12-14, 2,5 s apres « reseau rejoint »).
 */
typedef void (*ble_prov_closed_cb_t)(void);

/*
 * Ouvre l'onboarding Bluetooth de la carte nommee `card_name`, protege par `pop` (preuve de
 * possession, 8 caracteres au moins). Le nom ANNONCE est BLE_PROV_NAME_PREFIX suivi de
 * `card_name` ; il est rendu dans `announced` (BLE_PROV_NAME_BUFSZ octets, ou NULL si
 * l'appelant n'en veut pas), pour l'afficher a qui doit le chercher dans la liste.
 *
 * Prealable, a la charge de l'appelant : la pile WiFi initialisee et DEMARREE en mode
 * STATION, sans reseau configure. La bibliotheque s'en sert pour lister les reseaux a la
 * demande du telephone, puis pour rejoindre celui qu'il envoie.
 *
 * Un reseau refuse (mauvaise clef) ne ferme pas l'onboarding : le telephone peut renvoyer.
 * Rend false si rien n'a pu etre ouvert.
 */
bool ble_prov_start(const char *card_name, const char *pop, ble_prov_joined_cb_t on_joined,
                    ble_prov_closed_cb_t on_closed, char *announced);

/*
 * Vrai tant que la bibliotheque n'a pas rendu la pile (jusqu'a NETWORK_PROV_DEINIT). La
 * fermeture demandee par ble_prov_stop n'est PAS immediate : la bibliotheque arme une
 * echeance, puis repasse le WiFi en mode station. Qui leve un point d'acces doit donc
 * attendre que ceci rende false, sinon son point d'acces est defait dans la seconde.
 */
bool ble_prov_is_open(void);

/*
 * Vrai si quelqu'un est EN TRAIN de se servir de l'onboarding : un telephone est
 * connecte, ou un reseau recu est en cours de jonction. La fenetre ne se ferme pas
 * sous les doigts de celui qui tape sa clef.
 */
bool ble_prov_in_use(void);

/* Ferme l'onboarding et libere la pile Bluetooth. Sans effet s'il n'est pas ouvert. */
void ble_prov_stop(void);

#endif /* ISNO_BLE_PROV_H */
