#!/bin/bash
# Compile les deux cibles d'OpenXtraflame et produit les fichiers d'une release, dans le
# conteneur ESP-IDF officiel. Reproductible : rien ne depend du poste.
#
#   bash scripts/release.sh
#   -> dist/openextraflame-<cible>.bin                 image seule, pour l'onglet OTA (Pull)
#   -> dist/openxtraflame-<cible>-full.bin             image complete, a ecrire a 0x0 (carte vierge,
#                                                      installation par le navigateur)
#   -> dist/openxtraflame-<cible>-<version>.tar.gz     bootloader + partitions + ota_data + image + flash.sh
#
# Cibles : blacklabel (module Extraflame d'origine, reflash) et external (ESP32 spare, M5Stack).
# La version vient de PROJECT_VER dans firmware/CMakeLists.txt, seule declaration.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
# La version d'ESP-IDF est declaree dans Dockerfile.esp-idf, seule source.
IMAGE="${IDF_IMAGE:-$(sed -n 's/^FROM //p' "$ROOT/Dockerfile.esp-idf")}"
[ -n "$IMAGE" ] || { echo "image ESP-IDF introuvable dans Dockerfile.esp-idf"; exit 1; }
cd "$ROOT/firmware"
VER=$(sed -n 's/^set(PROJECT_VER "\(.*\)")/\1/p' CMakeLists.txt)
[ -n "$VER" ] || { echo "PROJECT_VER introuvable"; exit 1; }
mkdir -p "$ROOT/dist"
# On monte la racine du depot : le brochage vient de boards/<carte>.json.
run() { docker run --rm -u "$(id -u):$(id -g)" -e HOME=/tmp -v "$ROOT":/w -w /w/firmware "$IMAGE" bash -c "$*"; }
for target in blacklabel external; do
  B="build-$target"
  echo "== $target ($VER, $IMAGE)"
  run "idf.py -B $B -DSDKCONFIG=$B/sdkconfig -DIDF_TARGET=esp32 -DBOARD=$target build" | tail -n 3
  [ "$(python3 -c "import json,sys; print(json.load(open(sys.argv[1]))['project_version'])" "$B/project_description.json")" = "$VER" ] || { echo "version compilee != $VER"; exit 1; }
  cp "$B/openextraflame.bin" "$ROOT/dist/openextraflame-$target.bin"
  # Image complete : les memes fichiers aux memes adresses (flash_args), fusionnes par ESP-IDF. C'est
  # elle que la page d'installation par le navigateur ecrit, d'ou son nom en <cible>-full.bin.
  run "idf.py -B $B merge-bin -o openxtraflame-$target-full.bin" | tail -n 1
  cp "$B/openxtraflame-$target-full.bin" "$ROOT/dist/"
  P="$ROOT/dist/pkg-$target"; rm -rf "$P"; mkdir -p "$P"
  cp "$B/bootloader/bootloader.bin" "$B/partition_table/partition-table.bin" "$B/ota_data_initial.bin" "$B/openextraflame.bin" "$P/"
  # Offsets : ceux de partitions.csv et du bootloader ESP32 (0x1000), repris de flash_args.
  {
    echo '#!/bin/bash'
    echo "# OpenXtraflame $VER, cible $target : flash complet d'une carte (esptool, pip install esptool)."
    echo '# Usage : bash flash.sh /dev/ttyUSB0'
    echo 'PORT="${1:-/dev/ttyUSB0}"'
    echo "esptool.py --chip esp32 -p \"\$PORT\" --baud 460800 write_flash $(sed -n '1p' "$B/flash_args") \\"
    sed -n '2,$p' "$B/flash_args" | awk '{printf "  %s %s", $1, $2; sub(/^.*\//, "", $2)} END {print ""}' | sed 's#bootloader/bootloader.bin#bootloader.bin#; s#partition_table/partition-table.bin#partition-table.bin#'
  } > "$P/flash.sh"
  chmod +x "$P/flash.sh"
  tar -C "$P" -czf "$ROOT/dist/openxtraflame-$target-$VER.tar.gz" .
  rm -rf "$P"
done
ls -la "$ROOT/dist"
