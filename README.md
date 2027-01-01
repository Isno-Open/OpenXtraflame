# OpenXtraflame

[![Release](https://img.shields.io/github/v/release/Isno-Open/OpenXtraflame?include_prereleases)](https://github.com/Isno-Open/OpenXtraflame/releases)
[![License](https://img.shields.io/github/license/Isno-Open/OpenXtraflame)](LICENSE)
[![Stars](https://img.shields.io/github/stars/Isno-Open/OpenXtraflame?style=social)](https://github.com/Isno-Open/OpenXtraflame)
[![Issues](https://img.shields.io/github/issues/Isno-Open/OpenXtraflame)](https://github.com/Isno-Open/OpenXtraflame/issues)
[![ESP-IDF](https://img.shields.io/badge/ESP--IDF-docker-red?logo=espressif)](https://github.com/espressif/esp-idf)
[![HA](https://img.shields.io/badge/Home%20Assistant-integrated-blue?logo=home-assistant)](https://home-assistant.io)

<p align="center"><b>Français</b> · <a href="README.en.md">English</a></p>

**Piloter son poêle à granulés Extraflame depuis Home Assistant, en local, sans le cloud du fabricant.**

OpenXtraflame est un firmware libre pour ESP32. Il parle au poêle par son bus série Micronova et à la maison par
MQTT : allumer, éteindre, régler la température et la puissance, programmer la semaine, suivre les pellets et les
alarmes. Il fait aussi thermostat : le poêle tient la consigne choisie, d'après sa propre sonde.

🔌 **Installer sans rien compiler**, depuis Chrome ou Edge : [www.isno.fr/installer](https://www.isno.fr/installer#openxtraflame)

📖 **Présentation, installation et récit complet du reverse** : [www.isno.fr/projets/openxtraflame](https://www.isno.fr/projets/openxtraflame)

**Statut** : release candidate, utilisée tous les jours sur un poêle réel. Ce qui change d'une version à l'autre, et ce
qui a été essayé, est dans les [notes de version](https://github.com/Isno-Open/OpenXtraflame/releases).

<p align="center">
  <img src="docs/screenshots/tableau-de-bord-fr.webp" alt="Le tableau de bord d'OpenXtraflame : état, consigne, puissance, températures et compteurs (valeurs d'exemple)" width="720">
</p>

## Trois façons de l'installer

| Solution | Module d'origine | Vérifiée sur |
|---|---|---|
| **[Carte ISNO Link](https://www.isno.fr/projets/isno-link-micronova)** et un M5Stack ATOM | intact, on déplace son câble | un poêle Extraflame à module Black Label |
| **Module Black Label reprogrammé** | son firmware est remplacé (sauvegarde d'abord) | une Teodora Evo |
| **[Montage à optocoupleurs](docs/MONTAGE-ESP32-OPTO.md)** sur un ESP32 | intact | une Terry Plus, par [@Zippos92](https://github.com/Zippos92) |

### Carte ISNO Link (adaptateur isolé, ATOM enfiché)

Le câble Wi-Fi d'origine du poêle se débranche du module et se verrouille sur la carte, qui le relie à un M5Stack ATOM
par deux optocoupleurs. La masse de l'ESP32 n'est jamais reliée à celle du poêle, et la carte trouve seule la masse et
l'alimentation du poêle. Elle est faite pour le port série basse tension des cartes Micronova.

- Validée le 18/12/2026 sur un poêle Extraflame à module Black Label, en lecture et en commande.
- Réglage du DIP pour le câble Black Label : **2 et 6** (données sur la broche 2), interrupteur MASQUE sur ON.
- Un kit préparé par ISNO se met en réseau par Bluetooth, avec le code de son étiquette.
- Réglage, branchement et voyants : [www.isno.fr/projets/isno-link-micronova](https://www.isno.fr/projets/isno-link-micronova)

### Module Black Label reprogrammé

OpenXtraflame remplace le firmware d'origine sur le module Wi-Fi d'Extraflame, avec son connecteur série d'origine à
4 broches. **Sauvegarder d'abord le firmware d'origine** : c'est ce qui permet de revenir en arrière
([procédure](docs/DUMPING_ORIGINAL.md)). C'est la seule cible qui peut aussi garder l'application TotalControl 2
([détails](docs/HARDWARE_TARGET_BLACKLABEL.md)).

### ESP32 externe

Un ESP32 branché sur le bus série du poêle, le module d'origine restant intact, dans l'esprit de
[philibertc/micronova_controller](https://github.com/philibertc/micronova_controller). Le bus du poêle est en 5 V : il
faut une interface, par exemple à optocoupleurs. Voir [le montage](docs/MONTAGE-ESP32-OPTO.md) et
[les cibles externes](docs/HARDWARE_TARGET_EXTERNAL.md). Le cloud n'y est pas disponible : il demande la matricola et le
secure_code du module d'origine.

### Quelle image prendre

Chaque carte a la sienne, à ne pas mélanger. `-full.bin` pour une première installation par USB, `-ota.bin` pour une mise
à jour.

| Carte | Image |
|---|---|
| ISNO Link et ATOM Lite (TX G21 / RX G25) | `openxtraflame-isno-link-atom-lite` |
| ISNO Link et AtomS3 Lite (TX G39 / RX G38) | `openxtraflame-isno-link-atoms3-lite` |
| Module Black Label | `openxtraflame-blacklabel` |
| ESP32 et interface à optocoupleurs | `openxtraflame-external-opto` |
| ESP32 externe | `openxtraflame-external` |
| M5Stack ATOM Lite seul (**pas** pour l'ISNO Link : ses broches n'y sont pas reliées) | `openxtraflame-m5-atom-lite` |
| Carte ISNO Super | `openxtraflame-isno-super` |

## Poêles

Le firmware connaît les registres des **12 types de poêle** du module Black Label. **Connus ne veut pas dire essayés** :
seules la Teodora Evo et la Terry Plus ont été vérifiées sur un vrai poêle.

- [docs/POELES.md](docs/POELES.md) : les registres par modèle (Teodora, Amika, Giusy, Klaudia...)
- [docs/MODELES.md](docs/MODELES.md) : les 239 codes de modèle Extraflame et leur type
- [docs/STOVE-TYPES.md](docs/STOVE-TYPES.md) : les 12 types et leur détection

Le type est détecté tout seul sur le module Black Label. Ailleurs, il se choisit dans **Poêle > Configuration**.

Une autre marque à carte Micronova ? Le protocole est le même, mais les adresses changent. Dans **Système > Bus
Micronova**, mettez le module en **lecture seule** (il n'écrit alors rien dans le poêle), puis lancez une **collecte de
données** poêle éteint et une poêle en marche : les trois mémoires sont lues en entier, gardées dans le module, et le
paquet se télécharge ([mode d'emploi](docs/MAINTENANCE.md)). Envoyez-le, avec une photo de l'afficheur, dans une
[issue](https://github.com/Isno-Open/OpenXtraflame/issues).

## Fonctionnalités

### Au quotidien

- Allumer, éteindre, régler la consigne et la puissance, acquitter une alarme. Un poêle en alarme n'est pas allumé.
- **4 programmes hebdomadaires** écrits dans le poêle, chacun avec ses jours, ses heures, sa température et sa puissance :
  ils tournent même si Home Assistant est arrêté.
- **Pellets** : kilos consommés, coût, autonomie, consommation par niveau de puissance, date estimée de la prochaine recharge
  (moyenne glissante sur 7 jours).
- Interface en **français, anglais et italien**, servie par le module.

<table>
  <tr>
    <td><img src="docs/screenshots/programmations-fr.webp" alt="La programmation de la semaine, sur un cadran de 24 heures (valeurs d'exemple)" width="400"></td>
    <td><img src="docs/screenshots/consommation-fr.webp" alt="La consommation de pellets par niveau de puissance (valeurs d'exemple)" width="400"></td>
  </tr>
</table>

### Home Assistant

Les entités apparaissent seules, par MQTT Discovery :

- températures, puissance, consigne, état, alarmes, compteurs, programmes, durée de marche et dernier démarrage ;
- `sensor.<stove>_pellets_kg_per_day`, `pellets_days_left`, `pellets_empty_ts` ;
- `sensor.<stove>_hours_since_service`, `hours_before_service`, `starts_since_cleaning`, `starts_before_cleaning` ;
- `sensor.<stove>_history_alarms` (nombre, et les évènements avec leur durée) ;
- `sensor.<stove>_combustion_diag` (gravité et liste des diagnostics) ;
- `sensor.<stove>_params_tech` (nombre de Pr différents des valeurs d'usine, et la table complète) ;
- `binary_sensor.<stove>_tremie_vide` (plus de pellets) ;
- `button.<stove>_reset_service`, `reset_cleaning`, `rollback_firmware`.

Le module trouve le broker sur le réseau par mDNS. Topics et commandes : [docs/MQTT_PROTOCOL.md](docs/MQTT_PROTOCOL.md).

### Maintenance

- Diagnostic de combustion d'après les températures de fumées, les puissances et les alarmes.
- Heures avant le service et démarrages avant le nettoyage du brasero, avec remise à zéro.
- Historique des 20 dernières alarmes du module, et les 5 dernières gardées par le poêle.
- Paramètres technicien **Pr01 à Pr30 en lecture seule**, comparés aux valeurs d'usine, sur les poêles dont la table est
  vérifiée. L'écriture reste fermée tant que les adresses ne sont pas vérifiées : une erreur touche la combustion. Les zones
  `SAFE` / `COMBUSTION` / `DANGER` et la double confirmation sont prévues pour ce jour-là.

Détails : [docs/MAINTENANCE.md](docs/MAINTENANCE.md).

### Réseau et mises à jour

- Première mise en réseau par le point d'accès `OpenXtraflame_...`, puis page du module sur
  `http://openxtraflame-xxxx.local/` (xxxx : les 2 derniers octets de la MAC du point d'accès).
- Mise à jour depuis l'onglet **OTA**, qui propose l'image de sa propre carte, avec retour à la version précédente en un
  clic. Procédure : [docs/OTA.md](docs/OTA.md).
- **Mode sans échec** : après trois plantages au démarrage, le module ne lance que le Wi-Fi, la page web et la mise à jour. Le
  déclenchement à la main n'était pas fiable dans la rc1 ([docs/STATUS.md](docs/STATUS.md)).
- La surveillance continue des paramètres techniques est désactivée depuis juillet 2026 : en développement, ses écritures
  trop fréquentes en mémoire et la saturation du bus avaient bloqué un module. Elle ne reviendra qu'avec un nombre
  d'écritures limité.

<p align="center">
  <img src="docs/screenshots/ota-fr.webp" alt="L'onglet OTA : envoi d'un fichier, retour à la version précédente, mise à jour depuis GitHub" width="620">
</p>

### Cloud d'origine, en option (module Black Label, bêta)

Le module peut continuer à parler au cloud Omnyvore d'Extraflame, pour garder l'application TotalControl 2 à côté du
contrôle local. Un interrupteur le coupe ou l'allume, dans la page et dans Home Assistant.

- Authentification reconstituée (matricola et secure_code, MQTT 3.1.1), certificat CA Omnyvore extrait du firmware d'origine.
- Topics : `omv/ex/{MAC}/{model} 1.8/{matricola}/{DIR}/{family}`.
- Connexion REST `appapi.extraflame.it/auth`, qui rend l'identifiant et le modèle du poêle.
- Publication des températures, de l'état, des réglages et des programmes ; réception des réglages, écrits dans l'EEPROM du
  poêle, avec accusé de réception par `correlationid`.

### Sur une carte ISNO Super : cartes Click

Une carte Click de MikroElektronika branchée sur le mikroBUS se reconnaît toute seule : le module télécharge son pilote,
vérifie sa signature, et ses mesures arrivent dans Home Assistant, dans un appareil à part rattaché au poêle. Réglage et
état : **Système > Carte Click**. Une Click s'ajoute sans changer ce firmware, par un seul fichier dans
[OpenIsnoClick](https://github.com/Isno-Open/OpenIsnoClick).

Un écran **OLED C Click** (MIKROE-1585, 96 x 96 points) peut montrer la température de la pièce, la consigne, les fumées, la
puissance, l'état et l'alarme. L'adresse du module s'affiche 15 secondes au démarrage. Il baisse après une minute sans
changement et s'éteint dix minutes après le poêle ; une alarme le garde allumé.

![En marche, en alarme, au démarrage : trois écrans avec des valeurs d'exemple](docs/screenshots/click-screen.webp)

**L'écran et les relais n'ont pas encore été essayés avec OpenXtraflame sur une vraie carte.** Les vues du poêle arrivent
avec le pilote, depuis [OpenIsnoClick](https://github.com/Isno-Open/OpenIsnoClick/tree/main/screens/openxtraflame) ; ici,
`firmware/main/entities.c` donne seulement la valeur de chaque donnée de [entities.yaml](entities.yaml).

La LED de la Super et celle de l'ATOM Lite du kit ISNO Link suivent le même code que le launcher ISNO et OpenProfalux : magenta fixe, aucun Wi-Fi configuré ; bleu
clignotant, connexion en cours ; bleu fixe, connecté. Le rouge seul est la carte sans logiciel.

## Architecture

```
┌─────────────────┐          ┌─────────────────┐         ┌─────────────────┐
│                 │   UART   │                 │  Wi-Fi  │                 │
│  Poêle          │ 1200 8N2 │  ESP32 avec     │  MQTT   │ Home Assistant  │
│  Extraflame     ├──────────┤  OpenXtraflame  ├─────────┤ + Mosquitto     │
│                 │ Micronova│                 │  local  │                 │
└─────────────────┘          └────────┬────────┘         └─────────────────┘
                                      │
                                      │ MQTTS (en option, Black Label seulement)
                                      ▼
                             ┌─────────────────┐
                             │  Omnyvore cloud │  ← application TotalControl 2
                             └─────────────────┘
```

**Délais** : environ 1 s du poêle au module pour les registres suivis de près, 15 s pour la table complète (plus de 100
registres), 2 s entre deux publications vers Home Assistant, 30 s vers le cloud.

## Reverse engineering

Le firmware d'origine du module Black Label a été lu et analysé pour reconstituer :

- le protocole série Micronova (1200 bauds 8N2, ligne inversée côté module, lecture et écriture RAM et EEPROM) ;
- le format des trames `[loc][addr][val][cks]`, à somme de contrôle additive ;
- la table `Addrs_dyn` : 102 registres (82 en EEPROM, 20 en RAM) pour chacun des 12 types de poêle, avec les bornes des
  réglages et les codes d'alarme. Exemples : `SERBATORIO_VUOTO` (trémie vide), `MODULATION`, `CAUSA_STATO7` (raison de l'arrêt) ;
- les topics et l'authentification du cloud, et son certificat.

| Document | Contenu |
|---|---|
| [PROTOCOLE-MICRONOVA.md](docs/PROTOCOLE-MICRONOVA.md) | bus série et registres |
| [REGISTRES.md](docs/REGISTRES.md) | carte des registres des 12 types : adresses, bornes, alarmes |
| [CLOUD_REVERSE_NOTES.md](docs/CLOUD_REVERSE_NOTES.md) | cloud MQTT et API REST |
| [DUMPING_ORIGINAL.md](docs/DUMPING_ORIGINAL.md) | lire et sauvegarder le firmware d'origine |
| [firmware-cartography.md](analysis/firmware-cartography.md) | analyse du firmware d'origine |
| [RELATED_PROJECTS.md](docs/RELATED_PROJECTS.md) | les projets voisins |

## Compiler

```bash
# Toutes les cartes de boards/, interface web comprise, dans le conteneur ESP-IDF du projet
# (version : Dockerfile.esp-idf)
bash scripts/release.sh

# Ou une seule carte, à la main : l'interface web (ui/) d'abord, le firmware l'embarque
git submodule update --init ui/shared click
tools/build_ui.sh
docker compose build
docker compose run --rm esp-idf idf.py -B build-blacklabel -DBOARD=blacklabel build
docker compose run --rm esp-idf idf.py -B build-external -DBOARD=external build
```

Voir [docs/BUILDING.md](docs/BUILDING.md).

## Structure du projet

```
OpenXtraflame/
├── boards/                      # une déclaration par carte : broches, bus, LED
├── firmware/
│   ├── partitions.csv           # disposition compatible avec le firmware d'origine
│   └── main/
│       ├── main.c               # démarrage, tâches, détection des plantages
│       ├── config_nvs.c/h       # configuration gardée en mémoire
│       ├── wifi_bridge.c/h      # Wi-Fi, point d'accès, mDNS
│       ├── ble_prov.c/h         # mise en réseau par Bluetooth
│       ├── mqtt_bridge.c/h      # état, Discovery et commandes Home Assistant
│       ├── cloud_bridge.c/h     # cloud Extraflame (Black Label seulement)
│       ├── cloud_rest.c/h       # API REST d'Extraflame
│       ├── micronova.c/h        # protocole série du poêle
│       ├── stove_map.c/h        # les registres des types de poêle (table engendrée depuis stoves/)
│       ├── stove_command.c/h    # allumage, extinction, acquittement
│       ├── bus_scan.c/h         # balayage en lecture seule
│       ├── alarm_*.c/h          # historiques des alarmes
│       ├── pellet_forecast.c/h  # prévision de recharge
│       ├── click.c/h            # cartes Click du mikroBUS
│       ├── web_ui.c/h           # serveur web et API
│       ├── ota.c/h              # mises à jour et retour en arrière
│       └── certs/               # certificat CA Omnyvore
├── stoves/                      # un fichier par type de poêle (adresses, bornes, alarmes), et son schéma
├── ui/                          # interface web (Vue 3, TypeScript, Vite), embarquée compressée
│   └── shared/                  # isno-ui (sous-module) : composants communs ISNO
├── click/                       # OpenIsnoClick (sous-module)
├── docs/                        # documentation
├── analysis/                    # notes brutes du reverse
├── ha-config/                   # exemples pour Home Assistant
└── tools/                       # construction, contrôles, aides au reverse
```

## La suite

- [ ] Vérifier d'autres modèles de poêle sur le terrain
- [ ] Version 0.1.0 finale
- [ ] Surveillance continue des paramètres techniques, avec un nombre d'écritures limité
- [ ] Mode Guardian : archiver en local les mises à jour officielles d'Extraflame ([idée](docs/GUARDIAN_MODE_IDEA.md))
- [ ] Service `openxtraflame-brain` (Docker) : historique long et propositions ([docs/BRAIN.md](docs/BRAIN.md))
- [ ] Firmware de secours dans une partition dédiée

Le détail de ce qui est fait est dans les [notes de version](https://github.com/Isno-Open/OpenXtraflame/releases), les idées
dans [docs/IDEAS.md](docs/IDEAS.md).

## Contribuer

Le plus utile est un essai sur un modèle de poêle qui n'a pas encore été vérifié. Les bugs vont dans les
[issues](https://github.com/Isno-Open/OpenXtraflame/issues), les idées et les questions dans les
[discussions](https://github.com/Isno-Open/OpenXtraflame/discussions).

Merci à [@Zippos92](https://github.com/Zippos92) pour une grande part de l'interface, le montage à optocoupleurs et les relevés
de la Terry Plus. Mainteneur du projet avec moi : vous pouvez [soutenir son travail sur Ko-fi](https://ko-fi.com/zippos92).

## Licence

MIT (voir [LICENSE](LICENSE)).

## Avertissement

Ce projet est un travail de reverse engineering effectué sur du matériel personnel, dans un but éducatif et pour un usage
personnel. Aucun code binaire dérivé d'Extraflame n'est distribué. Le certificat CA embarqué provient de la lecture du firmware
du module de l'auteur.

L'utilisation de ce firmware sur votre matériel est à vos risques et périls. Extraflame ne fournit pas de support pour cette
utilisation. N'automatisez pas un allumage que vous ne pouvez pas surveiller.

**Le mode cloud compatible TotalControl 2** nécessite un compte Extraflame officiel avec le poêle enregistré, et utilise les
identifiants (matricola et secure_code) présents sur l'étiquette du poêle. Aucun contournement de licence n'est effectué.
