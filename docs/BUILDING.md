# Build OpenXtraflame

## Prérequis

- Docker + Docker Compose OU installation manuelle d'ESP-IDF, à la version déclarée dans `Dockerfile.esp-idf`
- USB-UART adaptateur (=CH340G, CP2102, FT232) 3.3V logic
- ESP32 dev board OU module Extraflame Black Label

## Interface web (à construire d'abord)

L'interface du module vit dans `ui/` (Vue 3, TypeScript, Vite). Le firmware
embarque `ui/dist`, compressé à la configuration (`tools/gzip_web.py`) : sans
lui, CMake s'arrête et le dit.

```bash
git submodule update --init ui/shared   # isno-ui, les composants communs ISNO
git submodule update --init click       # OpenIsnoClick, les cartes Click du mikroBUS
tools/build_ui.sh                       # npm s'il est installé, sinon Docker
```

`build_ui.sh` refuse un `ui/shared` qui n'est pas au commit que le dépôt
épingle. Pour travailler la page contre un vrai module, sans reflasher :

```bash
cd ui && npm ci && BOX=192.168.1.50 npm run dev
```

Les essais de l'interface tournent contre un faux module :
`cd ui && npm test`.

## Build via Docker (=recommandé)

Le container `Dockerfile.esp-idf` contient déjà tout l'environnement Espressif.

### 1. Setup

```bash
cd ~/projects/OpenXtraflame
docker compose build
```

### 2. Configurer la cible ESP32

```bash
docker compose run --rm esp-idf idf.py set-target esp32
```

### 3. Compiler pour Target External (=ESP32 spare)

```bash
docker compose run --rm esp-idf idf.py -DBOARD=external build
```

Le firmware est produit dans `firmware/build/OpenXtraflame.bin`.

### 4. Compiler pour Target Black Label (=reflash original)

```bash
docker compose run --rm esp-idf idf.py -DBOARD=blacklabel build
```

⚠️ **Ne flashe PAS avant d'avoir un backup du firmware original !**

### 5. Flasher

Configuration du device USB dans `docker-compose.yml` (défaut : /dev/ttyUSB0).

```bash
docker compose run --rm esp-idf idf.py -p /dev/ttyUSB0 flash monitor
```

### 6. Monitor série uniquement

```bash
docker compose run --rm esp-idf idf.py -p /dev/ttyUSB0 monitor
```

Ctrl+] pour sortir.

## Build sans Docker (=install ESP-IDF native)

Voir doc officielle Espressif : https://docs.espressif.com/projects/esp-idf/en/latest/esp32/get-started/

```bash
cd ~/esp/esp-idf
. ./export.sh
cd ~/projects/OpenXtraflame/firmware
idf.py -DBOARD=external build
```

## Structure des artefacts build

```
firmware/build/
├── bootloader/bootloader.bin       # 0x1000
├── partition_table/partition-table.bin  # 0x8000
└── OpenXtraflame.bin              # 0x10000 (=ota_0)
```

## Flash offsets (=référence)

| Fichier                           | Offset      | Notes                    |
|-----------------------------------|-------------|--------------------------|
| bootloader.bin                    | 0x1000      | ESP-IDF 2nd stage        |
| partition-table.bin               | 0x8000      | Table 4KB                |
| OpenXtraflame.bin                | 0x10000     | ota_0                    |

## Flash rapide via esptool (=manuel)

```bash
esptool.py --port /dev/ttyUSB0 --baud 460800 write_flash \
    0x1000 bootloader.bin \
    0x8000 partition-table.bin \
    0x10000 OpenXtraflame.bin
```

## Restauration firmware Extraflame original (=si nécessaire)

Si tu as un dump du firmware original :

```bash
esptool.py --port /dev/ttyUSB0 --baud 460800 write_flash \
    0x0 /path/to/extraflame_dump.bin
```

Le dump est un flash complet 4MB, il restaure TOUT dans son état d'origine.
