# OpenXtraflame

[![Release](https://img.shields.io/github/v/release/Isno-Open/OpenXtraflame?include_prereleases)](https://github.com/Isno-Open/OpenXtraflame/releases)
[![License](https://img.shields.io/github/license/Isno-Open/OpenXtraflame)](LICENSE)
[![Stars](https://img.shields.io/github/stars/Isno-Open/OpenXtraflame?style=social)](https://github.com/Isno-Open/OpenXtraflame)
[![Issues](https://img.shields.io/github/issues/Isno-Open/OpenXtraflame)](https://github.com/Isno-Open/OpenXtraflame/issues)
[![ESP-IDF](https://img.shields.io/badge/ESP--IDF-docker-red?logo=espressif)](https://github.com/espressif/esp-idf)
[![HA](https://img.shields.io/badge/Home%20Assistant-integrated-blue?logo=home-assistant)](https://home-assistant.io)

Custom firmware open-source pour les poêles à granulés Extraflame (et compatibles Micronova).

📖 **Le reverse complet, le dump du module Black Label et le protocole Micronova pas à pas** : [www.isno.fr/projets/openxtraflame](https://www.isno.fr/projets/openxtraflame)

**Statut** : release candidate, usage perso validé sur Extraflame Teodora Evo. Version courante : voir les [versions publiées](https://github.com/Isno-Open/OpenXtraflame/releases/latest).

🔌 **Installer sans rien compiler** (module Black Label, depuis Chrome ou Edge) : [www.isno.fr/installer#openxtraflame](https://www.isno.fr/installer#openxtraflame). La sauvegarde du firmware d'origine reste à faire avant.

## Objectif

Remplacer la dépendance cloud Omnyvore (`mqtt.extraflame.it:8883`) par un contrôle 100% local via MQTT vers Home Assistant / Mosquitto.

**Bonus** : mode cloud compatible avec l'app TotalControl 2 officielle (=BETA, TARGET_BLACKLABEL uniquement).

## Deux targets

### Target A : "External" (=recommandé, safe)

Firmware pour un ESP32 spare connecté en parallèle au bus série du poêle. Le module Extraflame Black Label reste INTACT.

- Matériel : ESP32-WROOM-32 spare + fils dupont
- Câblage : bus série poêle (=connecteur TA côté main board)
- Approche similaire à philibertc/micronova_controller
- Cloud non disponible (=nécessite matricola + secure_code du module d'origine)
- **Montage validé sur un vrai poêle** (ESP32 et interface à optocoupleurs, Terry Plus) : [docs/MONTAGE-ESP32-OPTO.md](docs/MONTAGE-ESP32-OPTO.md)

### Carte ISNO Link (adaptateur isolé, ATOM enfiché)

Le câble Wi-Fi d'origine du poêle se débranche du module et se verrouille sur la carte ISNO Link, qui le relie à un M5Stack ATOM par deux optocoupleurs : la masse de l'ESP32 n'est jamais reliée à celle du poêle, et la carte trouve seule la masse et l'alimentation du poêle. Elle se branche sur le port série de toute carte Micronova.

- **Validée le 18/12/2026 sur un poêle Extraflame à module Black Label**, en lecture et en commande (poêle allumé depuis l'interface).
- Réglage du DIP pour le câble Black Label : **2 et 6** (données sur la broche 2), interrupteur MASQUE sur ON.
- Images à flasher : `isno-link-atom-lite` (ATOM Lite, TX G21 / RX G25) ou `isno-link-atoms3-lite` (AtomS3 Lite, TX G39 / RX G38). Ne pas prendre `m5-atom-lite` : ses broches ne sont pas reliées sur la carte.
- Réglage, branchement et voyants : [www.isno.fr/projets/isno-link-micronova](https://www.isno.fr/projets/isno-link-micronova)

### Target B : "Black Label Replacement" (=avancé)

Firmware qui REMPLACE celui d'origine sur le module Extraflame Black Label. Nécessite dump du firmware original en backup.

- Matériel : module Black Label 289€ Extraflame
- Réutilise pinout SERIAL 4-pin natif
- Restauration possible via dump firmware original
- Cloud MQTT compatible TotalControl 2 (=BETA)

## Architecture

```
┌─────────────────┐         ┌─────────────────┐         ┌─────────────────┐
│                 │  UART   │                 │  Wi-Fi  │                 │
│  Poêle          │38400 8N1│  ESP32 avec     │  MQTT   │ Home Assistant  │
│  Extraflame     ├─────────┤  OpenXtraflame ├─────────┤ + Mosquitto     │
│  Teodora Evo    │Micronova│  firmware       │  local  │ (=local only)   │
│                 │  proto  │                 │         │                 │
└─────────────────┘         └─────────────────┘   │     └─────────────────┘
                                                  │
                                                  │ MQTTS (=optionnel, BL only)
                                                  │
                                                  ▼
                                          ┌──────────────┐
                                          │  Omnyvore    │  ← app TotalControl 2
                                          │  cloud       │
                                          └──────────────┘
```

## Nouveautés v0.1.0-rc2

**Onglet Maintenance complet** (=UI + MQTT HA Discovery) :
- Auto-diagnostic combustion data-driven (=règles simples sur t_fumées, ratio puissances, alarmes)
- Compteurs service (=heures + heures avant service) et nettoyage brasero (=démarrages) avec boutons reset
- Table **Pr01-Pr30 en lecture seule** sur EEPROM Micronova : l'écriture est désactivée tant que les adresses ne sont pas vérifiées sur un poêle
- Zones de sécurité (`SAFE` / `COMBUSTION` / `DANGER`) et double confirmation prévues pour l'édition des Pr, qui reste fermée pour l'instant
- Historique alarmes (=ring buffer 20 entrées NVS avec timestamps + durées + labels FR)
- Rollback firmware 1-clic (=bouton UI + button HA + cmd MQTT `rollback_firmware`)

**Registres reverse-engineered** (=Teodora Evo I_VENT via Addrs_dyn) :
- `SERBATORIO_VUOTO` (=trémie vide) exposé binary_sensor HA
- `MODULATION` (=% modulation actuelle) exposé sensor HA
- `CAUSA_STATO7` (=raison arrêt) exposé attribut
- Prédiction date recharge trémie (=EMA 7 jours, sensor timestamp HA)

**MQTT Discovery étendu** :
- `sensor.<stove>_params_tech` (=state = nb Pr divergents factory, attrs = table complète)
- `sensor.<stove>_combustion_diag` (=severity + liste diagnostics)
- `sensor.<stove>_history_alarms` (=count + events avec durées)
- `sensor.<stove>_pellets_kg_per_day` / `pellets_days_left` / `pellets_empty_ts`
- `sensor.<stove>_hours_since/before_service` / `starts_since/before_cleaning`
- `binary_sensor.<stove>_tremie_vide` (=alerte pellets épuisés, device_class problem)
- `button.<stove>_reset_service` / `reset_cleaning` / `rollback_firmware`

**Performance** :
- Hot polling registres critiques (=latence poêle→HA 9s → 1s validée en prod)

**Fiabilité** :
- La surveillance continue des paramètres techniques est désactivée depuis juillet 2026 : en développement, ses écritures trop fréquentes en mémoire et la saturation du bus UART avaient bloqué un module. Elle ne reviendra qu'avec un nombre d'écritures limité.

**Companion à venir** : service Docker `openxtraflame-brain` (=roadmap v0.2) pour learning historique long-terme + propositions actionnables 1-clic. Voir [docs/BRAIN.md](docs/BRAIN.md).

Voir [docs/MAINTENANCE.md](docs/MAINTENANCE.md) pour la documentation détaillée de l'onglet Maintenance.

## Fonctionnalités (v0.1.0-rc1)

**Local (=les 2 targets)** :
- ✅ Wi-Fi provisioning via SoftAP + web UI Vue-like
- ✅ mDNS : une fois le Wi-Fi rejoint, la page répond sur `http://openxtraflame-xxxx.local/` (xxxx = 2 derniers octets de la MAC du point d'accès, le même suffixe que le launcher ISNO `isno-xxxx` et OpenProfalux `openprofalux-xxxx`), service `_http._tcp` annoncé
- ✅ MQTT bridge vers HA (=state + commandes)
- ✅ HA Discovery : température, puissance, consigne, chrono, alarmes, compteurs
- ✅ Compteurs pellets (=kg total, coût lifetime, autonomie)
- ✅ 4 profils chrono éditables (=heures + jours + température + puissance)
- ✅ Auto-détection stove_type via Addrs_dyn (=I_VENT, I_CANAL, I_CALD, I_IDRO)
- ✅ OTA over-the-air via web UI + endpoint /ota/pull URL
- ✅ Sensors HA : uptime, dernier démarrage
- ✅ Safe mode (=bouton web UI ou 3 crashes auto → reboot minimal WiFi+OTA seulement)
- ✅ LED d'état RGB de la carte Super, au même code couleur que le launcher ISNO et OpenProfalux : magenta fixe, aucun Wi-Fi configuré (le point d'accès `OpenXtraflame_...` attend) ; bleu clignotant, connexion en cours ; bleu fixe, connecté. Le rouge seul est la carte sans logiciel, le firmware ne l'affiche jamais

**Cloud (=Black Label uniquement)** :
- ✅ Auth handshake reverse (=matricola + secure_code, MQTT 3.1.1)
- ✅ Cert CA Omnyvore embedded (=extrait du dump firmware original)
- ✅ Format topic complet : `omv/ex/{MAC}/{model} 1.8/{matricola}/{DIR}/{family}`
- ✅ Login REST `appapi.extraflame.it/auth` auto (=fetch stove_id + model)
- ✅ Publish OUT : temperature, status, settings, workingtimers
- ✅ Subscribe IN : settings (=cmd cloud → EEPROM Micronova)
- ✅ Reply MQTT avec correlationid pour ack
- ✅ Switch HA cloud on/off (=conditionnel si login TC2 configuré)

## Capteur sur le mikroBUS (carte ISNO Super)

Une carte Click de MikroElektronika branchée sur le mikroBUS se reconnaît toute seule : le module télécharge son pilote, vérifie sa signature, et ses mesures arrivent dans Home Assistant, dans un appareil à part rattaché au poêle. Réglage et état : **Système > Carte Click**. Première Click prise en charge : l'Ambient 6 (luminosité, MIKROE-3444), **pas encore essayée sur une vraie carte**. Une Click s'ajoute sans changer ce firmware, par un seul fichier dans [OpenIsnoClick](https://github.com/Isno-Open/OpenIsnoClick).

### Un écran sur la Super

Un écran **OLED C Click** (MIKROE-1585, 96 x 96 points) montre le poêle d'un coup d'œil : température de la pièce, consigne, fumées, puissance, état et alarme. L'adresse du module s'affiche pendant 15 secondes au démarrage. Il se choisit dans **Système > Carte Click**. **Pas encore essayé sur une vraie carte.**

![En marche, en alarme, au démarrage : trois écrans avec des valeurs d'exemple](docs/screenshots/click-screen.webp)

L'écran baisse après une minute sans changement, et s'éteint dix minutes après le poêle ; une alarme le garde allumé. **Ce qu'il montre arrive avec son pilote** : les vues du poêle sont dans [OpenIsnoClick](https://github.com/Isno-Open/OpenIsnoClick/tree/main/screens/openxtraflame), et en changer une ne demande pas de nouvelle version d'OpenXtraflame. Ici, `firmware/main/entities.c` donne seulement la valeur de chaque donnée de [entities.yaml](entities.yaml).

## Aperçu de l'interface

Interface web locale servie directement par le module, sans aucun cloud.

<p align="center">
  <img src="docs/screenshots/01-dashboard.webp" alt="Dashboard OpenXtraflame" width="620">
</p>

<table>
  <tr>
    <td><img src="docs/screenshots/mqtt.webp" alt="MQTT / Home Assistant" width="340"></td>
    <td><img src="docs/screenshots/debug.webp" alt="Bus Micronova en direct" width="340"></td>
  </tr>
  <tr>
    <td><img src="docs/screenshots/ota.webp" alt="OTA GitHub + rollback" width="340"></td>
    <td><img src="docs/screenshots/advanced.webp" alt="Options avancees + safe mode" width="340"></td>
  </tr>
  <tr>
    <td><img src="docs/screenshots/wifi.webp" alt="Configuration Wi-Fi" width="340"></td>
    <td><img src="docs/screenshots/about.webp" alt="A propos" width="340"></td>
  </tr>
</table>

### Onglet Poele : consommation, chrono, maintenance

Auto-diagnostic combustion (recommandations data-driven) + table des parametres techniciens
Pr01-Pr30 lue en direct depuis l'EEPROM et comparee aux valeurs factory de la carte.

<table>
  <tr>
    <td><img src="docs/screenshots/poele-consommation.webp" alt="Consommation pellets par niveau" width="340"></td>
    <td><img src="docs/screenshots/poele-chrono.webp" alt="Chrono programmateur hebdo" width="340"></td>
  </tr>
  <tr>
    <td><img src="docs/screenshots/poele-config.webp" alt="Configuration calcul consommation" width="340"></td>
    <td><img src="docs/screenshots/poele-maintenance.webp" alt="Auto-diagnostic combustion + parametres Pr01-Pr30" width="340"></td>
  </tr>
</table>


## Latence

- Poêle physique → snapshot firmware : ~1s pour registres critiques (=hot polling actif), ~15s pour cold registres (=table complète 100+ registres)
- Snapshot → HA (=MQTT publish local) : 2s (=publish_interval_ms)
- Snapshot → cloud Omnyvore : 30s (=cycle publish cloud)

## Reverse engineering

Le firmware original du module Extraflame Black Label a été dumpé et analysé pour reconstruire :

- Protocole Micronova UART (=1200 baud 8N2, ligne inversée, opcode read/write EEPROM)
- Format frame `[loc][addr][val][cks]` avec checksum additif
- Table `Addrs_dyn` : 102 registres (=82 EEPROM, 20 RAM) pour chacun des 12 types de poêle, avec les bornes des réglages et les codes d'alarme
- Format topic MQTT cloud + auth handshake
- Cert TLS CA Omnyvore

Voir :
- [docs/PROTOCOLE-MICRONOVA.md](docs/PROTOCOLE-MICRONOVA.md) - bus série + registres
- [docs/CLOUD_REVERSE_NOTES.md](docs/CLOUD_REVERSE_NOTES.md) - cloud MQTT + REST API
- [docs/REGISTRES.md](docs/REGISTRES.md) - carte des registres du Black Label : adresses, bornes et codes d'alarme pour les 12 types de poêle
- [docs/POELES.md](docs/POELES.md) - **registres par modèle de poêle** : les registres communs, puis ceux de chaque type avec ses modèles (Teodora, Amika, Giusy, Klaudia...)
- [docs/MODELES.md](docs/MODELES.md) - les 239 codes de modèle Extraflame et le type de poêle de chacun
- [docs/STOVE-TYPES.md](docs/STOVE-TYPES.md) - les 12 types de poêle et leur détection
- [docs/MONTAGE-ESP32-OPTO.md](docs/MONTAGE-ESP32-OPTO.md) : monter OpenXtraflame sur un ESP32 branché au poêle par une interface à optocoupleurs (montage DIY)
- [analysis/firmware-cartography.md](analysis/firmware-cartography.md) - dump analysis

## Build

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
├── README.md                    # ce fichier
├── LICENSE                       # MIT
├── firmware/
│   ├── CMakeLists.txt           # racine, PROJECT_VER + target detect
│   ├── sdkconfig.defaults
│   ├── partitions.csv           # layout compatible dump original
│   └── main/
│       ├── main.c               # orchestration tasks + safe boot detector
│       ├── config_nvs.c/h       # config NVS + safe_mode flag
│       ├── wifi_bridge.c/h      # STA + SoftAP + scan JSON + annonce mDNS
│       ├── mdns_name.c/h        # nom mDNS openxtraflame-xxxx (pur, essayé sur PC)
│       ├── mqtt_bridge.c/h      # publish state + discovery HA + cmd handler
│       ├── cloud_bridge.c/h     # MQTT cloud Extraflame (=blacklabel only)
│       ├── cloud_rest.c/h       # REST API appapi.extraflame.it (=fetch stove info)
│       ├── micronova.c/h        # protocole série poêle + shadow RAM + write queue
│       ├── web_ui.c/h           # HTTP config server + OTA endpoint + safe_mode
│       ├── log_ring.c/h         # 32KB ring buffer pour /debug/logs
│       ├── ota.c/h              # OTA subsystem + rollback safety
│       ├── leds.c/h             # status indicators
│       └── certs/
│           └── extraflame_ca.pem # CA Omnyvore (=extrait du dump firmware)
├── docs/
│   ├── STATUS.md
│   ├── BUILDING.md
│   ├── DUMPING_ORIGINAL.md      # procédure dump 8h
│   ├── HARDWARE_TARGET_EXTERNAL.md
│   ├── HARDWARE_TARGET_BLACKLABEL.md
│   ├── MQTT_PROTOCOL.md         # topics HA local
│   ├── CLOUD_REVERSE_NOTES.md   # reverse cloud Omnyvore/Extraflame
│   ├── PROTOCOLE-MICRONOVA.md   # bus série + registres RAM/EEPROM
│   ├── REGISTRES.md             # carte des registres : 12 types, adresses, bornes, alarmes
│   ├── STOVE-TYPES.md           # les 12 types de poêle (Addrs_dyn)
│   ├── OTA.md                   # procédure mise à jour
│   ├── RELATED_PROJECTS.md
│   └── IDEAS.md                 # backlog features
├── ui/                          # interface web (Vue 3 + TypeScript + Vite), embarquée compressée
│   ├── src/                     # écrans, couche API, dictionnaire (i18n/dict.ts)
│   ├── test/                    # essais Vitest contre un faux module
│   └── shared/                  # isno-ui (sous-module) : composants et charte communs ISNO
├── analysis/                    # reverse engineering notes brutes
├── ha-config/                   # exemples HA yaml
└── tools/                       # build_ui.sh, gen_board.py, gzip_web.py, contrôles, helpers reverse
```

## Roadmap

- [x] Dump firmware original Extraflame Black Label
- [x] Analyse partitions + protocoles
- [x] Cartographie complète firmware
- [x] Setup ESP-IDF v5.2.3 + toolchain docker
- [x] Skeleton code + build
- [x] Wi-Fi manager + SoftAP config
- [x] MQTT client vers Mosquitto local
- [x] UART Micronova protocole (=1200 8N2, ligne inversée)
- [x] Web UI configuration + OTA
- [x] Test sur Black Label (=Target B, avec backup)
- [x] Integration HA MQTT Discovery
- [x] Cloud Extraflame Omnyvore compatible (=BETA, TotalControl 2 fonctionne)
- [x] Safe mode + boot loop detector
- [x] Hot polling registres critiques (=<1s latence poêle→HA)
- [x] Recovery via rollback OTA slot précédent (=partition factory dédiée reportée v0.2)
- [x] Documentation www.isno.fr (=article publié)
- [x] Onglet Maintenance UI (=diag + Pr01-Pr30 en lecture seule + historique alarmes)
- [x] Prédiction date recharge trémie (=EMA 7j)
- [x] Test sur ESP32 externe (=Target A) : montage à optocoupleurs sur une Terry Plus, ISNO Link sur un poêle Extraflame
- [ ] Companion service `openxtraflame-brain` Docker (=learning + propositions actionnables)
- [ ] Surveillance continue des paramètres techniques, avec un nombre d'écritures limité (=throttle 5-10s + bounded NVS)
- [ ] Recovery firmware en partition factory dédiée (=v0.2)

## Licence

MIT (=voir LICENSE)

## Disclaimer

Ce projet est un travail de reverse engineering effectué sur du matériel personnel dans un but éducatif et pour usage personnel. Aucun code binaire dérivé d'Extraflame n'est distribué. Les cert CA embedded proviennent du dump firmware personnel de l'auteur (=usage privé).

L'utilisation de ce firmware sur votre matériel est à vos risques et périls. Extraflame ne fournit pas de support pour cette utilisation.

**Le mode cloud compatible TotalControl 2** nécessite un compte Extraflame officiel avec le poêle enregistré, et utilise les credentials (=matricola + secure_code) présents sur l'étiquette du poêle. Aucun bypass ni détournement de licence n'est effectué.
