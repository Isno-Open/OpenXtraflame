/**
 * Textes de la découverte Home Assistant (mqtt_bridge.c), en français, italien
 * et anglais, et l'identité des entités.
 *
 * Avec la découverte MQTT, Home Assistant ne traduit pas les noms : ils partent
 * dans la langue choisie dans Réseau › MQTT (réglage "ha_lang"). Depuis
 * Home Assistant 2026.4, object_id n'existe plus : default_entity_id donne
 * l'entity_id d'une entité neuve, en anglais, quelle que soit la langue.
 *
 * Sans ESP-IDF : essayé sur l'ordinateur (firmware/test/test_ha_text.c).
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Réglage enregistré (config_nvs, clé "ha_lang"). */
typedef enum {
    HA_LANG_FR = 0,
    HA_LANG_IT = 1,
    HA_LANG_EN = 2,
    HA_LANG_COUNT,
} ha_lang_t;

/* La langue d'un module qui n'a pas encore la clé : un module déjà en service
 * garde ses noms français, un module neuf part en anglais. */
ha_lang_t ha_lang_missing(bool provisioned);

/* Le nom du poêle d'un module qui n'a pas la clé : déjà en service, "poele"
 * (ses topics ne changent pas) ; neuf, "stove". */
const char *ha_stove_name_missing(bool provisioned);

/* Les textes : X(identifiant, français, italien, anglais). Un texte entre
 * apostrophes dans un gabarit Jinja (états, mot « actif ») n'en contient
 * aucune : test_ha_text le vérifie. */
#define HA_TEXTS(X) \
    X(T_AMBIENT,          "Température ambiante",          "Temperatura ambiente",              "Room temperature") \
    X(T_SMOKE,            "Température fumées",            "Temperatura fumi",                  "Flue gas temperature") \
    X(T_WATER,            "Température eau",               "Temperatura acqua",                 "Water temperature") \
    X(POWER,              "Puissance",                     "Potenza",                           "Power") \
    X(POWER_REAL,         "Puissance réelle",              "Potenza reale",                     "Actual power") \
    X(ALARM_CODE,         "Code alarme",                   "Codice allarme",                    "Alarm code") \
    X(HOURS_TOTAL,        "Heures totales",                "Ore totali",                        "Total hours") \
    X(STARTS_TOTAL,       "Nombre démarrages",             "Numero accensioni",                 "Number of starts") \
    X(HOURS_AT,           "Heures",                        "Ore",                               "Hours") \
    X(PELLETS_TOTAL,      "Pellets consommés",             "Pellet consumato",                  "Pellets burned") \
    X(PELLETS_COST,       "Coût pellets cumulé",           "Costo pellet cumulato",             "Cumulative pellet cost") \
    X(PELLETS_LEFT,       "Pellets restants",              "Pellet rimanente",                  "Pellets left") \
    X(PELLETS_PER_DAY,    "Pellets conso journalière",     "Consumo pellet giornaliero",        "Daily pellet use") \
    X(PELLETS_DAYS_LEFT,  "Pellets jours restants",        "Giorni di pellet rimanenti",        "Pellet days left") \
    X(PELLETS_EMPTY_AT,   "Trémie vide prévue",            "Serbatoio vuoto previsto",          "Hopper empty at") \
    X(CHRONO_SUMMARY,     "résumé",                        "riepilogo",                         "summary") \
    X(CHRONO_POWER,       "puissance",                     "potenza",                           "power") \
    X(CHRONO_ENABLED,     "actif",                         "attivo",                            "enabled") \
    X(CHRONO_SETPOINT,    "consigne",                      "temperatura",                       "setpoint") \
    X(CHRONO_START,       "début",                         "accensione",                        "start") \
    X(CHRONO_STOP,        "fin",                           "spegnimento",                       "stop") \
    X(CHRONO_ON_WORD,     "actif",                         "attivo",                            "on") \
    X(STATE,              "État poêle",                    "Stato stufa",                       "Stove state") \
    X(SAFE_MODE_NEXT,     "Safe mode prochain boot",       "Safe mode al prossimo avvio",       "Safe mode on next boot") \
    X(UPTIME,             "Uptime",                        "Uptime",                            "Uptime") \
    X(LAST_BOOT,          "Dernier démarrage",             "Ultimo avvio",                      "Last boot") \
    X(ONLINE,             "Online",                        "Online",                            "Online") \
    X(ALARM_SMOKE_PROBE,  "Sonde fumées défectueuse",      "Sonda fumi guasta",                 "Flue gas probe faulty") \
    X(ALARM_SMOKE_HOT,    "Température fumées trop élevée", "Temperatura fumi troppo alta",     "Flue gas temperature too high") \
    X(ALARM_SMOKE_SHORT,  "Sonde fumées court-circuit",    "Sonda fumi in cortocircuito",       "Flue gas probe short-circuited") \
    X(ALARM_EXTRACTOR,    "Aspirateur défectueux",         "Aspiratore guasto",                 "Exhaust fan faulty") \
    X(ALARM_NO_IGNITION,  "Échec allumage",                "Mancata accensione",                "Ignition failure") \
    X(ALARM_NO_FLAME,     "Perte de flamme",               "Mancata fiamma",                    "Flame loss") \
    X(ALARM_DEPRESSION,   "Dépression insuffisante",       "Depressione insufficiente",         "Insufficient draught") \
    X(ALARM_AUGER,        "Alarme commande vis sans fin",  "Allarme comando coclea",            "Auger control alarm") \
    X(HOURS_BEFORE_SVC,   "Heures avant service",          "Ore alla prossima manutenzione",    "Hours before service") \
    X(HOURS_SINCE_SVC,    "Heures depuis service",         "Ore dall'ultima manutenzione",      "Hours since service") \
    X(STARTS_BEFORE_CLN,  "Allumages avant nettoyage",     "Accensioni alla prossima pulizia",  "Starts before cleaning") \
    X(STARTS_SINCE_CLN,   "Allumages depuis nettoyage",    "Accensioni dall'ultima pulizia",    "Starts since cleaning") \
    X(ALARM_HISTORY,      "Historique alarmes",            "Storico allarmi",                   "Alarm history") \
    X(PARAMS_TECH,        "Params tech divergents",        "Parametri tecnici diversi",         "Diverging technical parameters") \
    X(COMBUSTION_DIAG,    "Diagnostic combustion",         "Diagnostica combustione",           "Combustion diagnostic") \
    X(MODULATION,         "Modulation",                    "Modulazione",                       "Modulation") \
    X(RESET_SERVICE,      "Reset compteur service",        "Reset contatore manutenzione",      "Reset service counter") \
    X(RESET_CLEANING,     "Reset compteur nettoyage",      "Reset contatore pulizia",           "Reset cleaning counter") \
    X(ROLLBACK,           "Rollback firmware",             "Rollback firmware",                 "Firmware rollback") \
    X(CLOUD,              "Cloud Extraflame",              "Cloud Extraflame",                  "Extraflame cloud") \
    X(CLOUD_CONNECTED,    "Cloud Extraflame connecté",     "Cloud Extraflame connesso",         "Extraflame cloud connected") \
    X(RESET_ALARM,        "Reset alarme",                  "Reset allarme",                     "Reset alarm") \
    X(SETPOINT,           "Consigne température",          "Temperatura impostata",             "Temperature setpoint") \
    X(POWER_CMD,          "Niveau puissance",              "Livello potenza",                   "Power level") \
    X(STATE_OFF,          "Off",                           "Spenta",                            "Off") \
    X(STATE_STARTUP,      "Allumage",                      "Avvio",                             "Start-up") \
    X(STATE_LOADING,      "Chargement pellets",            "Carico pellet",                     "Pellet loading") \
    X(STATE_IGNITION,     "Ignition",                      "Accensione",                        "Ignition") \
    X(STATE_RUNNING,      "En marche",                     "In funzione",                       "Running") \
    X(STATE_BRAZIER,      "Nettoyage brasier",             "Pulizia braciere",                  "Brazier cleaning") \
    X(STATE_FINAL,        "Nettoyage final",               "Pulizia finale",                    "Final cleaning") \
    X(STATE_STANDBY,      "Standby",                       "Standby",                           "Standby") \
    X(STATE_ALARM,        "Alarme",                        "Allarme",                           "Alarm") \
    X(STATE_ALARM_WAIT,   "Alarme, en attente de reset",   "Allarme, in attesa di reset",       "Alarm, waiting for reset") \
    X(STATE_UNKNOWN,      "Inconnu",                       "Sconosciuto",                       "Unknown")

typedef enum {
#define HA_TEXT_ID(id, fr, it, en) HA_T_##id,
    HA_TEXTS(HA_TEXT_ID)
#undef HA_TEXT_ID
    HA_T_COUNT,
} ha_text_t;

/* Le texte dans la langue donnée ; une langue inconnue donne le français,
 * un identifiant inconnu une chaîne vide. */
const char *ha_text(ha_text_t id, uint8_t lang);

/* Nombre d'états du poêle nommés (micronova.h, MN_STATE_COUNT). */
#define HA_STATE_COUNT 10

/* Le nom d'un état 0..HA_STATE_COUNT-1 ; tout autre état est « inconnu ». */
const char *ha_state_text(int state, uint8_t lang);

/* Le début de l'entity_id des entités, tiré du nom du poêle : minuscules
 * a-z et chiffres, lettres accentuées sans accent, le reste devient « _ »
 * (jamais deux de suite, ni au début ni à la fin). Faux si rien ne reste ou
 * si out est trop court : l'appelant prend alors l'id du module. */
bool ha_slug(const char *name, char *out, size_t cap);
