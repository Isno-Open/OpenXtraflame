#!/bin/sh
# La mise à jour d'une carte ne propose que l'image de CETTE carte.
#
# Défaut corrigé : web_ui.c annonçait « external » pour toute carte autre que
# blacklabel ; une carte external-opto (autre brochage, autres lignes) se voyait
# proposer openextraflame-external.bin, et une fois installé le module ne parlait
# plus au poêle. Ces essais vérifient la règle (la cible est l'id de la carte
# déclarée, l'image porte cet id) ET son appel (le firmware, la page et la
# publication s'en servent, sans déduction ni liste recopiée).
#
# Usage : sh firmware/test/ota_target.sh   (python3, cc et node requis)
set -eu
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
gen="$root/tools/gen_board.py"
main="$root/firmware/main"
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
fail=0
ko() { echo "ÉCHEC : $1"; fail=1; }

# ── La règle : pour chaque carte déclarée, ce que le firmware compile ──
: > "$out/ota_names"
: > "$out/legacy_names"
for json in "$root"/boards/*.json; do
    board=$(basename "$json" .json)
    python3 "$gen" "$json" "$out/board_pins.h"
    ${CC:-cc} -std=c11 -Wall -Wextra -Werror -I"$out" "$here/test_board_target.c" -o "$out/t"
    set -- $("$out/t")
    target=$1 compiled_asset=$2
    published_asset=$(python3 "$gen" --asset ota "$json")
    [ "$target" = "$board" ] || ko "$board : le firmware annonce la cible « $target »"
    [ "$compiled_asset" = "$published_asset" ] \
        || ko "$board : le firmware cherche $compiled_asset, la publication produit $published_asset"
    case "$compiled_asset" in
        *"-$board-ota.bin") ;;
        *) ko "$board : l'image $compiled_asset ne porte pas l'id de la carte" ;;
    esac
    echo "$compiled_asset" >> "$out/ota_names"
    python3 "$gen" --asset legacy "$json" | sed "s|\$| $board|" >> "$out/legacy_names"
done
# Deux cartes ne partagent jamais une image, ni sous son nom ni sous un ancien nom.
dup=$( { cat "$out/ota_names"; cut -d' ' -f1 "$out/legacy_names"; } | sort | uniq -d)
[ -z "$dup" ] || ko "image partagée par deux cartes : $dup"

# Compatibilité : les modules en service jusqu'à v0.1.0-rc6 cherchent
# openextraflame-<cible>.bin dans la dernière version (noms relevés par
# `gh release view v0.1.0-rc6`). Chaque carte garde le SIEN, aucune autre ne le prend.
for pair in blacklabel:openextraflame-blacklabel.bin external:openextraflame-external.bin; do
    grep -qx "${pair#*:} ${pair%%:*}" "$out/legacy_names" \
        || ko "${pair%%:*} ne publie plus ${pair#*:}, que ses modules en service cherchent"
done

# L'id d'une carte est le nom de son fichier : sinon la publication (nom du
# fichier) et le firmware (id) nommeraient l'image différemment.
sed 's/"id": "external-opto"/"id": "external"/' "$root/boards/external-opto.json" > "$out/external-opto.json"
if python3 "$gen" --asset ota "$out/external-opto.json" >/dev/null 2>&1; then
    ko "gen_board.py accepte une carte dont l'id n'est pas le nom du fichier"
fi

# ── La page : l'image exacte, ou rien ──
# otaAssetUrl est importée de ui/src/ota.ts telle quelle (module sans dépendance, types effacés par node) et
# essayée sous node.
ui="$root/ui/src"
[ -f "$ui/ota.ts" ] || ko "ui/src/ota.ts n'existe plus"
cat > "$out/pick.mjs" <<JS
import { backFromLauncher, otaAssetUrl } from '$ui/ota.ts';
const a = n => ({ name: n, browser_download_url: 'https://x/' + n });
const rel = [a('openxtraflame-external-ota.bin'), a('openextraflame-external.bin'), a('openxtraflame-blacklabel-ota.bin')];
const eq = (got, want, msg) => { if (got !== want) { console.log('ÉCHEC : ' + msg + ' (' + got + ')'); process.exitCode = 1; } };
eq(otaAssetUrl(rel, 'openxtraflame-external-ota.bin'), 'https://x/openxtraflame-external-ota.bin', 'la carte ne trouve pas son image');
eq(otaAssetUrl(rel, 'openxtraflame-external-opto-ota.bin'), null, 'external-opto se voit proposer une autre image');
eq(otaAssetUrl([a('xopenxtraflame-external-ota.bin')], 'openxtraflame-external-ota.bin'), null, 'un nom qui finit pareil passe pour le bon');
eq(otaAssetUrl(rel, null), null, 'une carte inconnue se voit proposer une image');
eq(otaAssetUrl(undefined, 'openxtraflame-external-ota.bin'), null, 'une version sans fichiers propose une image');
eq(backFromLauncher(false, 'v1', 'v1'), false, 'la carte pas encore partie passe pour revenue');
eq(backFromLauncher(true, 'v1', 'v1'), true, 'le retour sur la meme version ne se voit pas');
eq(backFromLauncher(false, 'v1', 'v2'), true, 'telephone verrouille : la nouvelle version ne se voit pas');
eq(backFromLauncher(false, '', 'v2'), false, 'version de depart inconnue : ce n est pas un changement');
JS
node --disable-warning=ExperimentalWarning "$out/pick.mjs" || fail=1

# ── L'APPEL : le firmware, la page et la publication passent par la règle ──
need() { grep -Fq -- "$2" "$1" || ko "$3"; }
need "$main/web_ui.c" 'cJSON_AddStringToObject(o, "target", TARGET_NAME);' "web_ui.c n'annonce plus la carte déclarée (TARGET_NAME)"
need "$main/web_ui.c" 'cJSON_AddStringToObject(o, "ota_asset", OTA_ASSET_NAME);' "web_ui.c ne donne plus le nom de l'image de la carte"
need "$main/web_ui.c" '#include "hardware_config.h"' "web_ui.c n'inclut plus la déclaration de la carte"
# Carte installée par ISNO Launcher (un seul emplacement) : le refus est appelé, et la page le sait.
need "$main/web_ui.c" 'cJSON_AddBoolToObject(o, "ota_by_launcher", ota_by_launcher());' "la page ne sait plus que les mises à jour viennent du launcher"
[ "$(grep -cF 'if (ota_by_launcher()) return ESP_ERR_NOT_SUPPORTED;' "$main/ota.c")" = 2 ] || ko "ota.c : une entrée de mise à jour ne vérifie plus ota_by_launcher"
[ "$(grep -cF 'if (ota_by_launcher()) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, OTA_LAUNCHER_REFUSAL);' "$main/web_ui.c")" = 2 ] || ko "web_ui.c : une route de mise à jour ne dit plus pourquoi elle refuse"
need "$ui/views/OtaView.vue" '<div v-if="byLauncher && !launcherUpdates" class="ota">' "la page OTA ne renvoie plus au launcher"
# Un launcher qui sait mettre à jour sur demande : le bouton, la route, la demande et l'ordre des gestes.
need "$ui/views/OtaView.vue" 'if (byLauncher.value) { await installByLauncher(); return; }' "la page OTA ne propose plus la mise à jour par le launcher"
need "$main/web_ui.c" 'cJSON_AddBoolToObject(o, "launcher_update", launcher_update_offered());' "la page ne sait plus si le launcher met à jour sur demande"
need "$main/web_ui.c" 'if (!ota_ask_launcher()) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, OTA_LAUNCHER_REFUSAL);' "la route /ota/launcher ne demande plus rien"
need "$main/ota.c" 'if (!ota_by_launcher() || atomic_exchange(&s_asked, true)) return false;' "une carte sans launcher pourrait être envoyée dessus"
need "$main/launcher_update.c" 'if (note == NULL || !launcher_update_offered()) return ESP_ERR_NOT_SUPPORTED;' "la demande part vers un launcher qui ne sait pas la servir"
need "$main/launcher_update.c" 'if (err == ESP_OK) err = esp_partition_erase_range(note, 0, note->erase_size);' "la note de démarrage est effacée même sans demande"
# Aucune cible écrite à la main, nulle part dans le firmware.
if grep -rnE '"target" *, *"' "$main" --include=*.c; then
    ko "une cible écrite à la main dans le firmware (déduction au lieu de la carte déclarée)"
fi
ota_view="$ui/views/OtaView.vue"
need "$ota_view" "const want = state.config?.ota_asset || null;" "la page ne prend plus le nom de l'image donné par le firmware"
need "$ota_view" "const url = otaAssetUrl(release.assets, want);" "la vérification ne passe plus par otaAssetUrl"
need "$ota_view" "pullUrl.value = url || '';" "une image absente laisse une adresse proposée"
# Les commentaires ne fabriquent rien : seules les lignes de code comptent (un commentaire
# qui cite le nom mDNS openxtraflame-xxxx faisait échouer le contrôle). Les commentaires de
# ui/src s'ouvrent par /* ou // en début de ligne, et leur suite est indentée sans code.
if grep -rnE "openextraflame-|openxtraflame-|[Tt]arget[^;]*'\.bin'" "$ui" \
     | grep -vE '^[^:]+:[0-9]+:[[:space:]]*(/\*|\*|//|<!--)'; then
    ko "ui/src fabrique un nom d'image au lieu de recevoir celui de la carte"
fi
rel="$root/scripts/release.sh"
need "$rel" 'for f in "$ROOT"/boards/*.json; do' "release.sh ne construit plus toutes les cartes de boards/"
need "$rel" 'ota="$(asset ota "$board")"' "release.sh ne nomme plus l'image OTA par gen_board.py"
need "$rel" '< <(asset legacy "$board")' "release.sh ne publie plus les anciens noms des cartes"
if grep -nE '^ *for [a-z_]+ in [a-z]' "$rel"; then
    ko "release.sh construit une liste de cartes recopiée"
fi

[ "$fail" -eq 0 ] && echo "ota : chaque carte annonce son id et ne se voit proposer que son image"
exit "$fail"
