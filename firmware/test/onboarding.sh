#!/bin/sh
# La mise en reseau Bluetooth d'un module prepare par ISNO : les APPELS, puis les temoins (chaque erreur doit se
# voir). La regle sur le code et le nom est essayee par test_card_code.c.
# Usage : sh firmware/test/onboarding.sh
set -eu
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
work=$(mktemp -d); trap 'rm -r "$work"' EXIT

check() {   # check <dossier main> <gen_board.py> <CMakeLists.txt du firmware>
  python3 - "$1" "$2" "$3" "$root/boards" <<'PY'
import importlib.util, json, pathlib, re, sys
main, gen, cmake, boards = map(pathlib.Path, sys.argv[1:])
errors = []
def strip(s): return re.sub(r"//[^\n]*|/\*.*?\*/", "", s, flags=re.S)
wb = strip((main / "wifi_bridge.c").read_text(encoding="utf-8"))
nvs = strip((main / "config_nvs.c").read_text(encoding="utf-8"))
def body(src, sig):
    i = src.find(sig)
    if i < 0: return ""
    i = src.index("{", i); d = 0
    for j in range(i, len(src)):
        d += {"{": 1, "}": -1}.get(src[j], 0)
        if d == 0: return src[i:j + 1]
def need(where, what, why):
    if what not in where: errors.append(why)

ident = body(wb, "static void ap_identity(wifi_ap_config_t *ap)")
need(ident, "if (config_nvs_card_code(code, sizeof code) && card_name_build(BOARD_CARD_NAME, mac, name, sizeof name)) {", "le point d'acces ne suit plus le code du module")
need(ident, "ap->authmode = WIFI_AUTH_WPA2_PSK;", "le point d'acces d'un module a code n'est plus protege")
need(ident, "ap->authmode = WIFI_AUTH_OPEN;", "un module sans code n'a plus son point d'acces ouvert : son proprietaire serait enferme dehors")
if wb.count("ap_identity(&") != 2 or wb.count("WIFI_AUTH_OPEN;") != 2:   # l'autre est le seuil de la station
    errors.append("un point d'acces se leve sans passer par ap_identity")
start = body(wb, "bool wifi_bridge_start_onboarding(app_config_t *cfg)")
guard = start.find("if (!config_nvs_card_code(code, sizeof code) ||")
if guard < 0 or guard > start.find("s_ble_onboarding = true;"): errors.append("un module sans code ouvre la mise en reseau Bluetooth")
need(start, 'printf("ISNO_LABEL {', "les donnees de l'etiquette ne sortent plus sur le port serie")
if re.search(r"ESP_LOG\w\([^;]*\bcode\b", wb): errors.append("le code du module part au journal, que la page web rejoue")
need(body(wb, "static void wifi_event_handler("), "if (s_ble_onboarding) return;", "le firmware dispute la station a la mise en reseau Bluetooth")
window = body(wb, "static void ble_window_task(void *arg)")
stop, closed, ap = window.find("ble_prov_stop();"), window.find("ble_prov_is_open()"), window.find("wifi_bridge_start_ap();")
if not 0 <= stop < closed < ap: errors.append("le point d'acces se leve avant que le Bluetooth ait rendu la pile")
if not 0 <= window.find("s_ble_onboarding = false;") < ap: errors.append("la station reste muette apres la fenetre Bluetooth")
need(body(wb, "static void on_ble_closed(void)"), "if (s_ble_saved) xTaskCreate(restart_soon", "le module redemarre sans avoir range le reseau")
mc = strip((main / "main.c").read_text(encoding="utf-8"))
if not re.search(r"if \(!wifi_bridge_start_onboarding\(&cfg\)\) \{\s+wifi_bridge_release_bluetooth\(\);\s+wifi_bridge_start_ap\(\);\s+\}", mc):
    errors.append("main.c n'essaie plus la mise en reseau Bluetooth, ou ne se replie plus sur le point d'acces, memoire rendue")
if not re.search(r"wifi_bridge_release_bluetooth\(\);\s+wifi_bridge_start_dual\(", mc): errors.append("un module deja en reseau garde la memoire du Bluetooth")
need(body(wb, "void wifi_bridge_release_bluetooth(void)"), "esp_bt_mem_release(ESP_BT_MODE_BTDM)", "la memoire du Bluetooth n'est plus rendue")
if not re.search(r"if \(boot_counts\(cfg\.provisioned, esp_reset_reason\(\)\)\) \{\s+nvs_set_u8\(hb, \"crash_cnt\", crash_count \+ 1\);", mc):
    errors.append("attendre le Wi-Fi compte comme un plantage : le module finirait en mode sans echec, sans poele")
need(body(mc, "static bool boot_counts("), "default: return provisioned;", "attendre le Wi-Fi compte comme un plantage")
need(body(mc, "static bool boot_counts("), "case ESP_RST_PANIC:", "un vrai plantage ne compte plus")
if not 0 <= start.find("ble_prov_start(") < start.find('printf("ISNO_LABEL'): errors.append("l'etiquette s'annonce avant que le Bluetooth soit ouvert")
need(body(nvs, "bool config_nvs_card_code("), "&& card_code_valid(out);", "un code mal forme est accepte")
need(body(nvs, "bool config_nvs_card_code("), "nvs_open(CARD_CODE_NVS_NS,", "le code n'est plus lu dans son espace a part")

spec = importlib.util.spec_from_file_location("gen_board", gen); g = importlib.util.module_from_spec(spec); spec.loader.exec_module(g)
atom = json.loads((boards / "isno-link-atom-lite.json").read_text(encoding="utf-8"))
if g.onboarding(atom) != "ISNO-Link": errors.append("l'ATOM du kit ISNO Link ne declare plus son nom de carte")
for f in boards.glob("*.json"):
    d = json.loads(f.read_text(encoding="utf-8"))
    if f.stem != "isno-link-atom-lite" and g.onboarding(d) is not None: errors.append(f.stem + " prend le Bluetooth sans avoir ete essayee")
for bad in ({}, {"transport": "wifi", "card_name": "A"}, {"transport": "bluetooth"}, {"transport": "bluetooth", "card_name": "X" * 20}, {"transport": "bluetooth", "card_name": 'a"b'}):
    try: g.onboarding({"id": "essai", "onboarding": bad})
    except SystemExit: continue
    errors.append("declaration fausse acceptee : %r" % bad)
cm = cmake.read_text(encoding="utf-8")
if not re.search(r'if\(OXF_ONBOARDING STREQUAL "bluetooth"\)\s+list\(APPEND SDKCONFIG_DEFAULTS "\$\{CMAKE_CURRENT_LIST_DIR\}/sdkconfig\.ble"\)', cm):
    errors.append("le Bluetooth n'est plus choisi par la declaration de la carte")
for e in errors: print("ECHEC : " + e)
sys.exit(bool(errors))
PY
}

check "$root/firmware/main" "$root/tools/gen_board.py" "$root/firmware/CMakeLists.txt"
count=0
mutate() {   # mutate <fichier> <expression sed> <ce qui doit se voir>
  rm -rf "$work/m"; mkdir "$work/m"; cp "$root"/firmware/main/*.c "$root/tools/gen_board.py" "$root/tools/check_board_reference.py" "$root/firmware/CMakeLists.txt" "$work/m/"
  cp "$work/m/$1" "$work/before"; sed -i "$2" "$work/m/$1"
  if cmp -s "$work/before" "$work/m/$1"; then echo "MUTATION NON APPLIQUEE : $3"; exit 1; fi
  if check "$work/m" "$work/m/gen_board.py" "$work/m/CMakeLists.txt" >/dev/null 2>&1; then echo "SURVIT : $3"; exit 1; fi
  count=$((count + 1))
}
mutate wifi_bridge.c 's/ap->authmode = WIFI_AUTH_WPA2_PSK;/ap->authmode = WIFI_AUTH_OPEN;/' "un module a code laisse ouvert"
mutate wifi_bridge.c 's/    if (s_ble_onboarding) return;/    \/\/ if (s_ble_onboarding) return;/' "deux maitres pour la station"
mutate wifi_bridge.c 's/        ble_prov_stop();/        ;/' "un Bluetooth jamais ferme"
mutate wifi_bridge.c 's/    if (s_ble_saved) xTaskCreate(/    xTaskCreate(/' "un redemarrage sans reseau range"
mutate wifi_bridge.c 's/    printf("ISNO_LABEL/    ESP_LOGI(TAG, "%s", code); printf("ISNO_LABEL/' "le code au journal"
mutate main.c 's/if (!wifi_bridge_start_onboarding(&cfg)) {/{/' "une mise en reseau jamais appelee"
mutate main.c '0,/        wifi_bridge_release_bluetooth();/s///' "46 Ko perdus sur un module deja en reseau"
mutate main.c 's/default: return provisioned;/default: return true;/' "un module qu'on rebranche en mode sans echec"
mutate main.c 's/if (boot_counts(cfg.provisioned, esp_reset_reason())) {/{/' "la regle des plantages jamais consultee"
mutate config_nvs.c 's/ && card_code_valid(out);/;/' "un code mal forme"
mutate gen_board.py 's/{1,19}/+/' "un nom trop long pour l'annonce Bluetooth"
mutate CMakeLists.txt 's/STREQUAL "bluetooth"/STREQUAL "wifi"/' "une image sans Bluetooth"
echo "mise en reseau Bluetooth : $count mutations"
