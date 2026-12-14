#!/bin/bash
# Compile OpenXtraflame pour CHAQUE carte declaree dans boards/*.json et produit les
# fichiers d'une release, dans le conteneur ESP-IDF officiel. Reproductible : rien ne
# depend du poste.
#
#   bash scripts/release.sh                  toutes les cartes de boards/
#   bash scripts/release.sh external-opto    une carte (la CI construit ainsi carte par carte)
#   -> dist/openxtraflame-<carte>-ota.bin              image seule, pour l'onglet OTA (Pull)
#   -> dist/openxtraflame-<carte>-full.bin             image complete, a ecrire a 0x0 (carte vierge,
#                                                      installation par le navigateur)
#   -> dist/openxtraflame-<carte>-<version>.tar.gz     bootloader + partitions + ota_data + image + flash.sh
#   -> dist/<ancien nom>                               copie de l'image OTA sous les noms que
#                                                      cherchent les firmwares jusqu'a v0.1.0-rc6
#
# <carte> est l'id de boards/<carte>.json. Les cartes ne sont pas listees ici : ajouter une
# carte, c'est ajouter un fichier. Les noms de fichier viennent de tools/gen_board.py
# (--asset), le meme endroit qui les donne au firmware : une image publiee sous un nom que
# le firmware ne cherche pas, ou l'inverse, ne peut pas arriver.
# La version vient de PROJECT_VER dans firmware/CMakeLists.txt, seule declaration.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
# La version d'ESP-IDF est declaree dans Dockerfile.esp-idf, seule source.
IMAGE="${IDF_IMAGE:-$(sed -n 's/^FROM //p' "$ROOT/Dockerfile.esp-idf")}"
[ -n "$IMAGE" ] || { echo "image ESP-IDF introuvable dans Dockerfile.esp-idf"; exit 1; }
# L'interface web (ui/) est construite d'abord : le firmware embarque ui/dist (firmware/main/CMakeLists.txt).
"$ROOT/tools/build_ui.sh"
cd "$ROOT/firmware"
VER=$(sed -n 's/^set(PROJECT_VER "\(.*\)")/\1/p' CMakeLists.txt)
[ -n "$VER" ] || { echo "PROJECT_VER introuvable"; exit 1; }
mkdir -p "$ROOT/dist"
# On monte la racine du depot : le brochage vient de boards/<carte>.json.
run() { docker run --rm -u "$(id -u):$(id -g)" -e HOME=/tmp -v "$ROOT":/w -w /w/firmware "$IMAGE" bash -c "$*"; }
asset() { python3 "$ROOT/tools/gen_board.py" --asset "$1" "$ROOT/boards/$2.json"; }

if [ "$#" -gt 0 ]; then
  boards=("$@")
else
  boards=()
  for f in "$ROOT"/boards/*.json; do boards+=("$(basename "$f" .json)"); done
fi

for board in "${boards[@]}"; do
  json="$ROOT/boards/$board.json"
  [ -f "$json" ] || { echo "carte inconnue : $json n'existe pas"; exit 1; }
  mcu="$(python3 -c "import json,sys; print(json.load(open(sys.argv[1]))['mcu'])" "$json")"
  ota="$(asset ota "$board")"
  full="$(asset full "$board")"
  B="build-$board"
  echo "== $board ($mcu, $VER, $IMAGE)"
  run "idf.py -B $B -DSDKCONFIG=$B/sdkconfig -DIDF_TARGET=$mcu -DBOARD=$board build" | tail -n 3
  [ "$(python3 -c "import json,sys; print(json.load(open(sys.argv[1]))['project_version'])" "$B/project_description.json")" = "$VER" ] || { echo "version compilee != $VER"; exit 1; }
  cp "$B/openextraflame.bin" "$ROOT/dist/$ota"
  # Copies sous les anciens noms (ota_legacy_assets de la carte) : les modules en service
  # les cherchent dans la DERNIERE release. Pas de copie de l'image complete, qui ne sert
  # qu'au flash par cable.
  while IFS= read -r legacy; do
    [ -n "$legacy" ] && cp "$B/openextraflame.bin" "$ROOT/dist/$legacy"
  done < <(asset legacy "$board")
  # Image complete : les memes fichiers aux memes adresses (flash_args), fusionnes par ESP-IDF. C'est
  # elle que la page d'installation par le navigateur ecrit, d'ou son nom en <carte>-full.bin.
  run "idf.py -B $B merge-bin -o $full" | tail -n 1
  cp "$B/$full" "$ROOT/dist/"
  P="$ROOT/dist/pkg-$board"; rm -rf "$P"; mkdir -p "$P"
  cp "$B/bootloader/bootloader.bin" "$B/partition_table/partition-table.bin" "$B/ota_data_initial.bin" "$B/openextraflame.bin" "$P/"
  # Offsets : ceux de partitions.csv et du bootloader de la puce, repris de flash_args.
  {
    echo '#!/bin/bash'
    echo "# OpenXtraflame $VER, carte $board : flash complet d'une carte (esptool, pip install esptool)."
    echo '# Usage : bash flash.sh /dev/ttyUSB0'
    echo 'PORT="${1:-/dev/ttyUSB0}"'
    echo "esptool.py --chip $mcu -p \"\$PORT\" --baud 460800 write_flash $(sed -n '1p' "$B/flash_args") \\"
    sed -n '2,$p' "$B/flash_args" | awk '{printf "  %s %s", $1, $2; sub(/^.*\//, "", $2)} END {print ""}' | sed 's#bootloader/bootloader.bin#bootloader.bin#; s#partition_table/partition-table.bin#partition-table.bin#'
  } > "$P/flash.sh"
  chmod +x "$P/flash.sh"
  tar -C "$P" -czf "$ROOT/dist/openxtraflame-$board-$VER.tar.gz" .
  rm -rf "$P"
done
ls -la "$ROOT/dist"
