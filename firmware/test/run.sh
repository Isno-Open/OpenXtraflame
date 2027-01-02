#!/bin/sh
# Essais du firmware qui tournent sur l'ordinateur (code sans ESP-IDF).
# Usage : sh firmware/test/run.sh   (depuis la racine du dépôt ; gcc ou cc requis)
set -eu
here=$(cd "$(dirname "$0")" && pwd)
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
# La mise à jour ne propose que l'image de la carte déclarée (voir ota_target.sh).
sh "$here/ota_target.sh"
# La LED d'état : ce que la carte déclare, le code couleur commun, et l'appel par le
# Wi-Fi, avec ses témoins de mutation (voir led_status.sh).
sh "$here/led_status.sh"
# La valeur des entités, qu'un écran sur le mikroBUS demande (voir entities.sh).
sh "$here/entities.sh"
# La mise en réseau Bluetooth d'un module préparé par ISNO (voir onboarding.sh).
sh "$here/onboarding.sh"
# L'allumage déclaré par type : de stoves/<id>.json à l'écriture, l'appel par
# micronova.c, et ses témoins de mutation (voir stove_switching.sh).
sh "$here/stove_switching.sh"
${CC:-cc} -std=c11 -Wall -Wextra -Werror -I"$here/../main" \
    "$here/test_stove_command.c" "$here/../main/stove_command.c" -o "$out/test_stove_command"
"$out/test_stove_command"
${CC:-cc} -std=c11 -Wall -Wextra -Werror -I"$here/../main" \
    "$here/test_mdns_name.c" "$here/../main/mdns_name.c" -o "$out/test_mdns_name"
${CC:-cc} -std=c11 -Wall -Wextra -Werror -I"$here/../main" \
    "$here/test_bus_scan.c" "$here/../main/bus_scan.c" -o "$out/test_bus_scan"
"$out/test_bus_scan"
"$out/test_mdns_name"
${CC:-cc} -std=gnu11 -Wall -Wextra -Werror -I"$here/../main" \
    "$here/test_card_code.c" "$here/../main/card_code.c" -o "$out/test_card_code"
"$out/test_card_code"
${CC:-cc} -std=c11 -Wall -Wextra -Werror -I"$here/../main" \
    "$here/test_alarm_log.c" "$here/../main/alarm_log.c" -o "$out/test_alarm_log"
"$out/test_alarm_log"
${CC:-cc} -std=c11 -Wall -Wextra -Werror -I"$here/../main" \
    "$here/test_read_only.c" "$here/../main/read_only.c" -o "$out/test_read_only"
"$out/test_read_only"
${CC:-cc} -std=c11 -Wall -Wextra -Werror -I"$here/../main" \
    "$here/test_collect.c" "$here/../main/collect.c" "$here/../main/bus_scan.c" -o "$out/test_collect"
"$out/test_collect"
${CC:-cc} -std=c11 -Wall -Wextra -Werror -I"$here/../main" \
    "$here/test_duct.c" "$here/../main/duct.c" -o "$out/test_duct"
"$out/test_duct"
${CC:-cc} -std=c11 -Wall -Wextra -Werror -I"$here/../main" \
    "$here/test_ha_text.c" "$here/../main/ha_text.c" -o "$out/test_ha_text"
"$out/test_ha_text"

# L'APPEL, pas seulement la règle : la décision ne protège rien si le firmware
# ne la consulte pas, ou la consulte avec un état faux. Chaque garde du
# firmware est une ligne attendue ; la retirer fait échouer ces essais.
main="$here/../main"
mc="$main/micronova.c"
fail=0
need() { grep -Fq -- "$1" "$mc" || { echo "ÉCHEC : $2"; fail=1; }; }
# La mise à jour depuis une adresse suit la redirection de GitHub vers son
# stockage, à une adresse d'un millier de caractères : des tampons HTTP de 2048
# octets (512 par défaut : ESP_FAIL avant le premier octet, ISNO Link 2026-12-30).
ota_pull=$(awk 'index($0, "esp_err_t ota_pull_from_url(const char *url)") == 1 {p=1} p{print} p&&/^}/{exit}' "$main/ota.c")
grep -Fq "#define OTA_HTTP_BUFFER 2048" "$main/ota.c" \
    && printf '%s\n' "$ota_pull" | grep -Fq ".buffer_size = OTA_HTTP_BUFFER," \
    && printf '%s\n' "$ota_pull" | grep -Fq ".buffer_size_tx = OTA_HTTP_BUFFER," \
    || { echo "ÉCHEC : la mise à jour depuis une adresse garde les tampons HTTP par défaut (redirection de GitHub)"; fail=1; }

for f in mn_turn_on mn_turn_off mn_clear_alarm; do
    grep -Eq "^esp_err_t $f\(void\) *\{ *return mn_run_request\(" "$mc" \
        || { echo "ÉCHEC : $f ne passe pas par mn_run_request"; fail=1; }
done
need "const stove_plan_t plan = stove_plan(request, &mn_stove_map()->switching, known, state, mn_pending);" "mn_run_request n'appelle pas stove_plan avec l'état connu et la façon du type"
need "const bool known = snap.online && mn_state_read;" "l'état connu n'exige plus une vraie lecture de 0x21"
need "if (state_reg && cksum_ok) mn_state_read = true;" "une lecture de 0x21 à la somme fausse rend l'état connu"
need "if (reg_addr < MN_RAM_MAX && !(state_reg && !cksum_ok)) {" "une lecture de 0x21 à la somme fausse entre en mémoire"
need "if (plan.writes[i].reg == STOVE_REG_STATE) mn_state_read = false;" "l'écriture de 0x21 ne rend pas l'état inconnu"
need "mn_pending = request == STOVE_REQUEST_ON ? STOVE_PENDING_ON" "la commande en attente n'est plus retenue"
need "const esp_err_t r = mn_run_request_locked(request);" "mn_run_request n'est plus sérialisé"
need "return ESP_ERR_NO_MEM;   /* jamais un succès pour une écriture perdue */" "une écriture jetée par la file passe pour un succès"
need "mn_ram_known_flag[addr] = 0;" "une valeur seulement mise en file passe pour lue"
need "superseded = mn_write_pending[reg_addr] != 0;" "une lecture croisant une écriture en file n'est plus écartée"
need "mn_ram_known_flag[reg_addr] = (!is_write && cksum_ok && !superseded && stored) ? 1 : 0;" "une lecture périmée, ou pas mise en mémoire, rend la valeur connue"
need "stored = mn_set_ram((mn_ram_addr_t)reg_addr, is_write ? value_to_write : value) == ESP_OK;" "une lecture que la mémoire n'a pas prise passe pour lue"
need "stable = hist_last_ok && memcmp(cur, hist_last, HIST_N) == 0;" "un tour de l'historique du poêle est publié sans être comparé au précédent"
need "hist_pub_due = stable && !mn_hist_pending;" "un tour de l'historique du poêle qui diffère du précédent est publié"
need "if (!mn_snapshot.online) mn_hist_pending = true;" "l'historique du poêle n'est pas relu quand le poêle répond de nouveau après une coupure"
# Chrono des canaux : une relecture compte les adresses qui ont répondu PENDANT
# elle (pas celles connues d'avant : revue PR #62), les manquantes sont relues
# seules (le bus perd une lecture sur 40 : exiger un tour sans faute laissait la
# page en chargement), chaque canal a son âge, et rien n'est écrit.
need "if (!duct_tour_fill) for (int i = lo; i < duct_hi; i++) duct_got[i] = 0;" "une relecture du chrono des canaux compte les réponses d'une relecture précédente"
need "duct_got[duct_idx] = mn_do_transaction(0x00, da, 0) && mn_ram_known_flag[da];" "une adresse du chrono des canaux qui ne répond pas compte comme relue"
need "for (int i = duct_seg[c]; i < duct_seg[c + 1] && all; i++) all = duct_got[i] != 0;" "un canal passe pour relu avant que chacune de ses adresses ait répondu"
need "while (duct_tour_fill && duct_idx < duct_hi && duct_got[duct_idx]) duct_idx++;" "un complément du chrono des canaux relit tout, ou relit ce qui a répondu"
need "(xTaskGetTickCount() - duct_read_at[c])" "l'âge du chrono d'un canal n'est pas le sien"
need "duct_read_at[c] = now;" "relire un canal rajeunit l'autre"
need "if ((ask & (1u << c)) && duct_loaded[c] && !(duct_fill & (1u << c))" "une relecture de routine annule le complément d'un canal"
need "if (!duct_attach(o, \"programs\", progs)) { progs = NULL; ok = false; }" "le tableau des programmes d'un canal fuit quand la mémoire manque"
need "cJSON_Delete(item);" "un élément du chrono d'un canal que cJSON n'a pas pris fuit"
duct_json=$(awk 'index($0, "char *mn_duct_chrono_json(int duct, bool refresh)") == 1 {p=1} p{print} p&&/^}/{exit}' "$mc")
[ -n "$duct_json" ] && ! printf '%s\n' "$duct_json" | grep -Eq "mn_write|mn_enqueue|mn_set_ram|mn_do_transaction" \
    || { echo "ÉCHEC : la lecture du chrono des canaux écrit ou touche le bus"; fail=1; }
printf '%s\n' "$duct_json" | tr -d '\r' | grep -B1 -F 'cJSON *days = cJSON_CreateArray();' | head -n 1 | grep -Fq 'if (!ok) break;' \
    || { echo "ÉCHEC : le tableau des jours d'un programme de canal est créé même après un échec, et fuit"; fail=1; }
grep -Fq 'return httpd_resp_send_err(req, HTTPD_405_METHOD_NOT_ALLOWED, "duct chrono is read-only");' "$main/web_ui.c" \
    || { echo "ÉCHEC : le chrono des canaux s'écrit par POST /api/chrono"; fail=1; }
# La confirmation se décide sous le verrou de la file, avec un dernier contrôle des écritures en file.
grep -B2 -A3 -F "if (!is_write && mn_write_pending[reg_addr] != 0) { superseded = true; state_reg = false; }" "$mc" \
    | grep -q "taskENTER_CRITICAL(&write_q_lock);" \
    && grep -A3 -F "if (!is_write && mn_write_pending[reg_addr] != 0) { superseded = true; state_reg = false; }" "$mc" \
    | grep -q "taskEXIT_CRITICAL(&write_q_lock);" \
    || { echo "ÉCHEC : la confirmation d'une lecture n'est plus décidée sous le verrou de la file"; fail=1; }
grep -A1 "mn_snapshot.online = false;" "$mc" | grep -q "mn_state_read = false;" \
    || { echo "ÉCHEC : le poêle muet ne rend pas l'état inconnu"; fail=1; }

# Aucun autre écrivain des registres de commande : ni littéral, ni nom, ni
# conversion, dans aucun fichier du firmware.
regs='(\(mn_ram_addr_t\) *)?(0x21|0xE8|0xe8|MN_RAM_STOVE_STATE|MN_RAM_STOVE_STATUS|STOVE_REG_STATE|switching\.reg)\b'
if grep -rnE "(mn_write_register|mn_write_bounded|mn_enqueue_write|mn_set_ram) *\( *$regs" "$main"; then
    echo "ÉCHEC : écriture directe de 0x21 ou 0xE8 (passer par stove_command.c)"; fail=1
fi
[ "$fail" -eq 0 ] && echo "appels : les commandes passent par stove_command, avec un état vraiment lu"

# Le nom mDNS : la règle essayée plus haut ne sert que si le firmware l'appelle,
# avec la MAC du point d'accès et le nom du produit déclaré, dès l'adresse IP
# obtenue, et si la recherche du broker réutilise la même pile.
wb="$main/wifi_bridge.c"
mfail=0
# Les lignes attendues se cherchent dans le CORPS de mdns_ensure_started, pas
# dans tout le fichier : le SSID lit aussi la MAC du point d'accès ailleurs.
start=$(awk '/^static bool mdns_ensure_started\(void\)/{p=1} p{print} p&&/^}/{exit}' "$wb")
mneed() { printf '%s\n' "$start" | grep -Fq -- "$1" || { echo "ÉCHEC : $2"; mfail=1; }; }
mneed "esp_read_mac(mac, ESP_MAC_WIFI_SOFTAP);" "le nom mDNS ne lit plus la MAC du point d'accès"
mneed "mdns_name_default(PRODUCT_NAME, mac, mdns_host, sizeof(mdns_host))" "le nom mDNS ne passe plus par mdns_name_default"
mneed "mdns_hostname_set(mdns_host);" "le nom calculé n'est plus annoncé"
mneed "mdns_service_add(NULL, \"_http\", \"_tcp\", port, NULL, 0)" "le service _http._tcp n'est plus annoncé"
mneed "const uint16_t port = web_ui_port();" "le port annoncé n'est plus celui de la page web"
grep -A10 "id == IP_EVENT_STA_GOT_IP" "$wb" | grep -q "mdns_ensure_started();" \
    || { echo "ÉCHEC : l'annonce mDNS n'est plus faite à l'obtention de l'adresse IP"; mfail=1; }
grep -A6 "^void wifi_bridge_mdns_query_mqtt" "$wb" | grep -q "if (!mdns_ensure_started()) return;" \
    || { echo "ÉCHEC : la recherche du broker ne réutilise plus la pile mDNS"; mfail=1; }
[ "$(grep -rc "mdns_init()" "$main" | awk -F: '{s+=$2} END {print s}')" -eq 1 ] \
    || { echo "ÉCHEC : mdns_init appelé ailleurs que dans mdns_ensure_started"; mfail=1; }
grep -Fq "hd.server_port         = web_ui_port();" "$main/web_ui.c" \
    || { echo "ÉCHEC : le serveur web n'écoute plus sur web_ui_port()"; mfail=1; }
[ "$mfail" -eq 0 ] && echo "appels : le nom mDNS est calculé par mdns_name et annoncé dès l'adresse IP"
[ "$mfail" -eq 0 ] || fail=1

# Le balayage /api/{eeprom,ram}/scan est en LECTURE SEULE par construction :
# bus_scan.c ne voit que le lecteur qu'on lui passe, et le seul lecteur du
# firmware, mn_scan_read, n'émet que [code de lecture, adresse]. Son corps est
# vérifié ligne à ligne : remplacer l'échange par une écriture fait échouer.
sfail=0
body() { awk -v h="$2" 'index($0, h) == 1 {p=1} p{print} p&&/^}/{exit}' "$1"; }
scan_read=$(body "$mc" "static bus_scan_cell_t mn_scan_read(bus_scan_space_t space, uint8_t addr)")
expected='static bus_scan_cell_t mn_scan_read(bus_scan_space_t space, uint8_t addr)
{
    const uint8_t loc = bus_scan_read_loc(space);
    const uint8_t tx[2] = { loc, addr };
    uint8_t rx[2] = {0};
    const bool got = mn_bus_exchange(tx, sizeof tx, addr, rx);
    return bus_scan_decode(loc, addr, rx, got);
}'
[ "$scan_read" = "$expected" ] \
    || { echo "ÉCHEC : mn_scan_read n'est plus la seule trame de lecture [loc, addr]"; sfail=1; }
# mn_scan_read n'est appelé qu'à un endroit, par le pas du balayage.
[ "$(grep -c "mn_scan_read" "$mc")" -eq 2 ] && grep -Fq "if (bus_scan_step(&mn_scan, mn_scan_read)) {" "$mc" \
    || { echo "ÉCHEC : le balayage passe par un autre lecteur que mn_scan_read"; sfail=1; }
# Le pas du balayage est le seul usage de mn_scan dans la boucle maître.
grep -n "bus_scan_step" "$mc" | grep -vq "mn_scan_read" \
    && { echo "ÉCHEC : bus_scan_step appelé avec un autre lecteur"; sfail=1; }
# L'entrée publique ne touche pas le bus elle-même, ni la mémoire des registres.
scan_entry=$(body "$mc" "char *mn_bus_scan(bus_scan_space_t space)")
[ -n "$scan_entry" ] || { echo "ÉCHEC : mn_bus_scan introuvable"; sfail=1; }
if printf '%s\n' "$scan_entry" | grep -Eq "mn_do_transaction|mn_bus_exchange|mn_set_ram|mn_write|mn_enqueue|uart_|mn_snapshot|mn_ram_shadow|config_nvs|nvs_"; then
    echo "ÉCHEC : mn_bus_scan touche le bus, la mémoire des registres ou la NVS"; sfail=1
fi
# bus_scan.c n'a aucun accès au bus ni à l'écriture.
if grep -Eq "micronova\.h|uart|mn_do_transaction|mn_bus_exchange|mn_write|mn_enqueue|mn_set_ram|nvs" "$main/bus_scan.c"; then
    echo "ÉCHEC : bus_scan.c accède au bus, à une écriture ou à la NVS"; sfail=1
fi
[ "$sfail" -eq 0 ] && echo "appels : le balayage ne lit le poêle que par mn_scan_read, trame de lecture seule"
[ "$sfail" -eq 0 ] || fail=1

# Lecture seule (discussion #64) : la règle (read_only.c) ne protège rien si
# l'écriture ne la consulte pas. Le dernier rempart est mn_do_transaction, par
# où passe toute écriture ; mn_uart_send ne laisse partir que les trames de
# lecture connues (routes de débogage comprises) ; les entrées refusent plus tôt.
rfail=0
rneed() { printf '%s\n' "$1" | grep -Fq -- "$2" || { echo "ÉCHEC : $3"; rfail=1; }; }
tx=$(body "$mc" "static bool mn_do_transaction(uint8_t cmd, uint16_t reg_addr, uint8_t value_to_write)")
rneed "$tx" "if (is_write && mn_read_only()) {" "mn_do_transaction envoie une écriture en lecture seule"
# Le refus vient avant toute émission.
[ -n "$tx" ] && [ "$(printf '%s\n' "$tx" | grep -nF "if (is_write && mn_read_only()) {" | cut -d: -f1)" -lt \
                  "$(printf '%s\n' "$tx" | grep -nF "mn_bus_exchange(" | cut -d: -f1)" ] \
    || { echo "ÉCHEC : mn_do_transaction émet avant le refus de lecture seule"; rfail=1; }
send=$(body "$mc" "static bool mn_uart_send(const uint8_t *buf, size_t len, TickType_t wait)")
rneed "$send" "if (mn_read_only() && !read_only_frame_allowed(buf, len)) {" "mn_uart_send émet une trame autre qu'une lecture en lecture seule"
rneed "$(body "$mc" "static bool mn_bus_exchange(const uint8_t *tx, size_t tx_len, uint16_t reg_addr, uint8_t rx[2])")" \
      "if (!mn_uart_send(tx, tx_len, pdMS_TO_TICKS(50))) return false;" "une trame refusée attend quand même sa réponse"
rneed "$(body "$mc" "esp_err_t mn_write_register(mn_ram_addr_t addr, uint8_t value)")" \
      "if (mn_read_only()) return ESP_ERR_NOT_ALLOWED;" "mn_write_register met une écriture en file en lecture seule"
rneed "$(body "$mc" "static esp_err_t mn_run_request(stove_request_t request)")" \
      "if (mn_read_only()) {" "une commande passe en lecture seule"
rneed "$(body "$mc" "bool mn_command_would_write(stove_request_t request)")" \
      "if (mn_read_only()) return false;" "la page offre des commandes en lecture seule"
# Le seul uart_write_bytes hors de mn_uart_send (rafale de débogage) refuse d'abord.
rneed "$(body "$mc" "char *mn_tx_self_check(void)" | sed -n 3p)" "if (mn_read_only()) return strdup(" "la rafale de débogage part en lecture seule"
# La page web dit pourquoi, au lieu d'un échec muet.
wu="$main/web_ui.c"
rneed "$(body "$wu" "static esp_err_t handle_stove_cmd(httpd_req_t *req)")" \
      "if (r == ESP_ERR_NOT_ALLOWED) return send_read_only(req);" "une commande refusée en lecture seule n'est pas expliquée"
rneed "$(body "$wu" "static esp_err_t handle_chrono(httpd_req_t *req)")" \
      "if (mn_read_only()) return send_read_only(req);" "le chrono s'enregistre en lecture seule"
# La collecte ne touche le bus que par les balayages en lecture seule, et la
# NVS seulement à la fin d'une collecte ou sur effacement demandé.
cr="$main/collect_run.c"
if grep -Eq "uart|mn_do_transaction|mn_bus_exchange|mn_write|mn_enqueue|mn_set_ram|mn_raw_tx|mn_addr_scan" "$cr"; then
    echo "ÉCHEC : la collecte touche le bus autrement que par mn_bus_scan_run"; rfail=1
fi
[ "$(grep -c "nvs_set_blob" "$cr")" -eq 1 ] && body "$cr" "static void collect_task(void *arg)" | grep -Fq "nvs_set_blob(" \
    || { echo "ÉCHEC : la collecte écrit en NVS ailleurs qu'à la fin de sa tâche"; rfail=1; }
grep -Eq "collect_run\.h|collect_(start|task|delete)|nvs_set" "$mc" && { echo "ÉCHEC : la boucle maître connaît la collecte (NVS dans la boucle d'interrogation ?)"; rfail=1; }
# Un réglage de lecture seule illisible ne la lève pas : seule une clé absente
# suit la règle de mise à jour (read_only_mode_load, essayé dans test_read_only).
cn="$(tr -d '\r' < "$main/config_nvs.c")"
rneed "$cn" "ro_err == ESP_ERR_NVS_NOT_FOUND ? READ_ONLY_STORED_MISSING : READ_ONLY_STORED_UNREADABLE;" "une clé de lecture seule illisible passe pour absente"
rneed "$cn" "cfg->read_only_mode = (uint8_t)read_only_mode_load(ro_stored, ro, cfg->provisioned);" "le réglage de lecture seule n'est pas relu par read_only_mode_load"
# Ni des réglages qu'on ne peut pas ouvrir : avant de rendre l'erreur de
# nvs_open, la lecture seule passe par la règle d'une clé illisible (ON).
ld=$(body "$main/config_nvs.c" "esp_err_t config_nvs_load(app_config_t *cfg)" | tr -d '\r' \
     | awk '/if \(err != ESP_OK\) \{/ {p=1} p{print} p&&/return err;/{exit}')
rneed "$ld" "cfg->read_only_mode = (uint8_t)read_only_mode_load(READ_ONLY_STORED_UNREADABLE, 0, cfg->provisioned);" \
      "des réglages NVS qu'on ne peut pas ouvrir lèvent la lecture seule enregistrée"
# Son enregistrement raté n'est jamais un succès, ni pour config_nvs_save ni pour la page.
sv=$(body "$main/config_nvs.c" "esp_err_t config_nvs_save(const app_config_t *cfg)" | tr -d '\r')
rneed "$sv" "const esp_err_t ro_err = nvs_set_u8(h, KEY_READ_ONLY, cfg->read_only_mode);" "l'écriture de la lecture seule n'est pas vérifiée"
rneed "$sv" "if (ro_err != ESP_OK) {" "un échec d'écriture de la lecture seule est rendu comme un succès"
printf '%s\n' "$sv" | grep -Eq "^[[:space:]]*nvs_set_u8 ?\(h, KEY_READ_ONLY" && { echo "ÉCHEC : la lecture seule est écrite sans en garder le résultat"; rfail=1; }
# Ses macros ont des lignes « } while(0) » : le corps va jusqu'à la « } » seule sur sa ligne.
cp=$(tr -d '\r' < "$wu" | awk -v h="static esp_err_t handle_config_post(httpd_req_t *req)" 'index($0, h) == 1 {p=1} p{print} p&&/^}$/{exit}')
rneed "$cp" "const esp_err_t saved = config_nvs_save(g_cfg);" "la page n'apprend pas l'échec d'enregistrement de la configuration"
rneed "$cp" "if (saved != ESP_OK) {" "un enregistrement raté de la configuration est annoncé réussi"
# Un échec de lecture NVS n'est jamais un emplacement libre (collect_pick_slot,
# essayé dans test_collect) : seul ESP_ERR_NVS_NOT_FOUND dit « aucune collecte ».
rneed "$(body "$cr" "static ns_state_t ns_open(nvs_handle_t *h)")" "if (err == ESP_ERR_NVS_NOT_FOUND) return NS_ABSENT;" "un échec d'ouverture NVS passe pour un magasin vide"
fs=$(body "$cr" "static int free_slot(void)")
rneed "$fs" "return collect_pick_slot(states);" "l'emplacement libre n'est pas choisi par collect_pick_slot"
printf '%s\n' "$fs" | grep -Eq "return 0;" && { echo "ÉCHEC : free_slot rend l'emplacement 0 sans l'avoir lu"; rfail=1; }
rneed "$(body "$cr" "static collect_slot_t slot_load(nvs_handle_t h, int slot, collect_record_t *out)")" \
      ": err == ESP_ERR_NVS_NOT_FOUND ? COLLECT_READ_ABSENT" "un échec de lecture d'emplacement passe pour un emplacement vide"
# Le paquet échoue plutôt que de taire une collecte : toutes relues avant le premier octet.
pk=$(body "$wu" "static esp_err_t handle_collect_package(httpd_req_t *req)")
rneed "$pk" "for (int i = 0; i < COLLECT_MAX && err == ESP_OK; i++) err = collect_slot_json(i, &parts[i]);" "le paquet ne relit pas chaque collecte avant d'envoyer"
[ -n "$pk" ] && [ "$(printf '%s\n' "$pk" | grep -nF "collect_slot_json(" | head -n 1 | cut -d: -f1)" -lt \
                  "$(printf '%s\n' "$pk" | grep -nF "httpd_resp_send_chunk(" | head -n 1 | cut -d: -f1)" ] \
    || { echo "ÉCHEC : le paquet commence à partir avant d'avoir relu les collectes"; rfail=1; }
printf '%s\n' "$pk" | grep -Fq "continue;" && { echo "ÉCHEC : le paquet saute une collecte qu'il n'a pas pu relire"; rfail=1; }
# « Plein » (507) seulement quand les COLLECT_MAX sont pris, pas sur un manque de mémoire.
rneed "$(body "$wu" "static esp_err_t handle_collect(httpd_req_t *req)")" "if (r == ESP_ERR_NVS_NOT_ENOUGH_SPACE) {" "un échec de démarrage est annoncé comme module plein"
[ "$rfail" -eq 0 ] && echo "appels : lecture seule consultée avant toute écriture, la collecte n'écrit qu'en fin de tâche"
[ "$rfail" -eq 0 ] || fail=1

# Ventilations et canalisations (duct.c, essayé dans test_duct) : le firmware
# s'en sert avant d'écrire, et n'écrit que par mn_write_setting : lecture seule
# refusée, et une valeur déjà lue sur le poêle n'est pas réécrite (EEPROM).
dfail=0
dneed() { printf '%s\n' "$1" | tr -d '\r' | grep -Fq -- "$2" || { echo "ÉCHEC : $3"; dfail=1; }; }
fm=$(body "$mc" "esp_err_t mn_set_fan_mode(duct_fan_t fan, int mode)")
dneed "$fm" "if (!duct_fan_mode_allowed(fan, mode)) return ESP_ERR_INVALID_ARG;" "un mode de ventilation est écrit sans duct_fan_mode_allowed"
dneed "$fm" "if (!m->fan_modes) return ESP_ERR_NOT_SUPPORTED;" "un mode de ventilation est écrit sur un type sans modes"
[ -n "$fm" ] && [ "$(printf '%s\n' "$fm" | grep -nF "duct_fan_mode_allowed(" | cut -d: -f1)" -lt \
                  "$(printf '%s\n' "$fm" | grep -nF "mn_write_setting(" | cut -d: -f1)" ] \
    || { echo "ÉCHEC : le mode de ventilation part avant d'être vérifié"; dfail=1; }
ds=$(body "$mc" "esp_err_t mn_set_duct_setpoint(int duct, int celsius)")
dneed "$ds" "if (!mn_duct_probe_present(duct)) return ESP_ERR_INVALID_STATE;" "une consigne de canalisation est écrite sans sonde lue"
dneed "$ds" "if (celsius < m->duct_temp_min || celsius > m->duct_temp_max) {" "une consigne de canalisation est écrite hors des bornes du type"
dneed "$ds" "return mn_write_setting((mn_ram_addr_t)addr, (uint8_t)celsius);" "une consigne de canalisation inchangée est réécrite"
dneed "$fm" "return mn_write_setting((mn_ram_addr_t)addr, (uint8_t)mode);" "un mode de ventilation inchangé est réécrit"
printf '%s\n%s\n' "$fm" "$ds" | tr -d '\r' | grep -Eq "mn_write_(register|bounded)\(" \
    && { echo "ÉCHEC : une ventilation ou une consigne de canalisation écrit sans passer par mn_write_setting"; dfail=1; }
ws=$(body "$mc" "static esp_err_t mn_write_setting(mn_ram_addr_t addr, uint8_t value)")
dneed "$ws" "if (mn_read_only()) return ESP_ERR_NOT_ALLOWED;" "un réglage de ventilation passe en lecture seule"
dneed "$ws" "if (!duct_write_needed(mn_ram_known(addr), mn_get_ram(addr), value)) return ESP_OK;" "un réglage déjà lu sur le poêle est réécrit"
# Ce que la page règle n'est rendu que lu ou écrit : jamais le zéro du démarrage.
for k in fan_amb fan_can1 fan_can2 set_can1 set_can2; do
    tr -d '\r' < "$mc" | grep -Eq "X_VALUED\(\"$k\"," || { echo "ÉCHEC : $k est rendu avant d'être lu"; dfail=1; }
    tr -d '\r' < "$mc" | grep -Eq "X_RAW *\(\"$k\"," && { echo "ÉCHEC : $k est rendu avant d'être lu"; dfail=1; }
done
dneed "$(tr -d '\r' < "$mc")" "if (a_ != SM_NA && mn_ram_has_value(a_)) cJSON_AddNumberToObject(x, key, mn_ram_shadow[a_]); } while (0)" "X_VALUED rend une valeur jamais lue"
dneed "$(tr -d '\r' < "$mc")" "if (mn_ram_known_flag[reg_addr]) mn_ram_mark_valued(reg_addr);" "une lecture confirmée ne marque plus la valeur"
dneed "$(body "$mc" "bool mn_duct_probe_present(int duct)")" "return duct_probe_present(mn_get_ram((mn_ram_addr_t)addr));" "la sonde de la consigne n'est plus jugée par duct_probe_present"
dneed "$(body "$mc" "bool mn_duct_probe_present(int duct)")" "!mn_ram_known((mn_ram_addr_t)addr)" "une sonde jamais lue passe pour présente"
# L'état ne montre une température de canalisation que lue et dans l'échelle.
dneed "$(tr -d '\r' < "$mc")" "if (a_ != SM_NA && a_ < MN_RAM_MAX && mn_ram_known_flag[a_] && duct_probe_present(mn_ram_shadow[a_])) \\" "une entrée pontée ou non lue est montrée comme une température"
dneed "$(body "$main/web_ui.c" "static esp_err_t handle_stove_cmd(httpd_req_t *req)")" "if (!duct_cmd_parse(cmd, &dc)) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST" "une commande de ventilation mal formée est lue quand même"
[ "$dfail" -eq 0 ] && echo "appels : ventilations et consignes de canalisation vérifiées avant l'écriture, sonde dans l'échelle"
[ "$dfail" -eq 0 ] || fail=1

# L'historique d'alarmes du module passe par la règle des alarmes brèves
# (alarm_log.c), appelée à chaque lecture du code d'alarme.
hfail=0
hist=$(body "$main/alarm_history.c" "void alarm_history_on_code_change(uint8_t new_code, uint32_t now_epoch)")
printf '%s\n' "$hist" | grep -Fq "if (alarm_log_update(&s_log, new_code, now_epoch, mono_s)) persist();" \
    || { echo "ÉCHEC : l'historique du module ne passe plus par alarm_log_update"; hfail=1; }
# La durée se mesure sur l'horloge monotone du module, pas sur l'heure SNTP.
printf '%s\n' "$hist" | grep -Fq "const uint32_t mono_s = (uint32_t)(esp_timer_get_time() / 1000000);" \
    || { echo "ÉCHEC : la durée d'une alarme ne se mesure plus sur l'horloge monotone"; hfail=1; }
grep -Fq "alarm_history_on_code_change(mn_snapshot.alarm_code, valid_epoch);" "$mc" \
    || { echo "ÉCHEC : micronova.c ne donne plus le code d'alarme lu à l'historique"; hfail=1; }
# Le code est donné à chaque lecture, heure valide ou non (0) : sa durée se mesure dès la première.
grep -B3 -F "alarm_history_on_code_change(mn_snapshot.alarm_code, valid_epoch);" "$mc" | grep -q "if (now_epoch > 1700000000)" \
    && { echo "ÉCHEC : l'historique n'est plus appelé avant l'heure valide"; hfail=1; }
[ "$(grep -c "persist()" "$main/alarm_history.c")" -eq 1 ] \
    || { echo "ÉCHEC : l'historique écrit en NVS ailleurs qu'après un vrai changement"; hfail=1; }
[ "$hfail" -eq 0 ] && echo "appels : l'historique du module écarte les alarmes brèves, NVS seulement au changement"
[ "$hfail" -eq 0 ] || fail=1

# Toute route vient de la table routes[] de web_ui.c : max_uri_handlers en est
# la taille, et ESP-IDF abandonne en silence une route au-delà. Un seul appel
# d'enregistrement, dans la boucle sur la table.
rfail=0
wu="$main/web_ui.c"
[ "$(grep -rn "httpd_register_uri_handler" "$main" | wc -l)" -eq 1 ] \
    && grep -Fq "esp_err_t reg = httpd_register_uri_handler(server, &routes[i]);" "$wu" \
    || { echo "ÉCHEC : une route est enregistrée hors de la table routes[]"; rfail=1; }
grep -Fq "hd.max_uri_handlers   = route_count;" "$wu" \
    || { echo "ÉCHEC : max_uri_handlers n'est plus la taille de la table"; rfail=1; }
table=$(awk '/static const httpd_uri_t routes\[\] = \{/{p=1} p{print} p&&/^    \};/{exit}' "$wu")
for r in /api/eeprom/scan /api/ram/scan; do
    printf '%s\n' "$table" | grep -Fq "\"$r\"" || { echo "ÉCHEC : $r absent de la table routes[]"; rfail=1; }
done
[ "$rfail" -eq 0 ] && echo "appels : toutes les routes viennent de la table routes[]"
[ "$rfail" -eq 0 ] || fail=1

# Un fichier de l'interface garde son type MIME jusque dans le 304 : le
# navigateur reprend les en-têtes du 304, et un text/html par défaut sur
# /app.js ferait refuser le module (page blanche à la revisite, revue Codex).
asset=$(body "$wu" "static esp_err_t send_asset(")
type_at=$(printf '%s\n' "$asset" | grep -nF "httpd_resp_set_type(req, type);" | head -1 | cut -d: -f1)
nm_at=$(printf '%s\n' "$asset" | grep -nF '"304 Not Modified"' | head -1 | cut -d: -f1)
if [ -n "$type_at" ] && [ -n "$nm_at" ] && [ "$type_at" -lt "$nm_at" ]; then
    echo "appels : le type d'un fichier de l'interface est posé avant le 304"
else
    echo "ÉCHEC : send_asset répond 304 sans le type MIME du fichier"; fail=1
fi

# Les outils lancés à la configuration passent par le Python d'ESP-IDF
# (TOOLS_PY) : « python3 » n'existe pas sous Windows (revue Codex).
if grep -nE "COMMAND +\"?python3?\b" "$main/CMakeLists.txt"; then
    echo "ÉCHEC : un outil de configuration est lancé par python3 en dur, pas par TOOLS_PY"; fail=1
else
    echo "appels : les outils de configuration passent par le Python d'ESP-IDF"
fi

# L'interrupteur marche/arrêt de Home Assistant publie "1" et "0" sur /cmd/on :
# la commande suit stove_request_from_cmd_on (essayée dans test_stove_command),
# sinon l'arrêt depuis Home Assistant rallume le poêle.
hc=$(body "$main/mqtt_bridge.c" "static void handle_command(const char *topic, size_t tlen," | tr -d '\r')
if printf '%s\n' "$hc" | grep -Fq "if (stove_request_from_cmd_on(data, dlen) == STOVE_REQUEST_OFF) mn_turn_off();" \
   && ! printf '%s\n' "$hc" | grep -Eq 'strstr\(topic, "/cmd/on"\)\) *\{ *mn_turn_on\(\)'; then
    echo "appels : /cmd/on éteint sur \"0\" (interrupteur de Home Assistant)"
else
    echo "ÉCHEC : /cmd/on allume quel que soit le contenu : l'arrêt depuis Home Assistant rallume le poêle"; fail=1
fi

# Découverte Home Assistant (ha_text.h) : Home Assistant 2026.4 ne lit plus
# object_id, l'entity_id d'une entité neuve vient de default_entity_id ; le
# unique_id porte l'id du module (deux poêles, un seul Home Assistant) ; les
# noms viennent de ha_text, dans la langue choisie, jamais écrits en dur.
hfail=0
hneed() { printf '%s\n' "$1" | grep -Fq -- "$2" || { echo "ÉCHEC : $3"; hfail=1; }; }
mb="$main/mqtt_bridge.c"
mbt="$(tr -d '\r' < "$mb")"
pd=$(body "$mb" "static void publish_disco(const char *component, const char *obj_id, cJSON *payload)" | tr -d '\r')
hneed "$pd" 'snprintf(uid, sizeof(uid), "%s_%s", device_id, obj_id);' "le unique_id n'a pas l'id du module"
hneed "$pd" 'cJSON_AddStringToObject(payload, "unique_id",          uid);' "le unique_id publié n'est pas celui du module"
hneed "$pd" 'cJSON_AddStringToObject(payload, "default_entity_id",  eid);' "la découverte ne donne pas default_entity_id"
hneed "$pd" 'snprintf(eid, sizeof(eid), "%s.%s_%s", component, entity_slug, obj_id);' "default_entity_id n'est pas <composant>.<poêle>_<clé>"
# L'ancienne adresse est vidée avant la publication à la nouvelle.
old_at=$(printf '%s\n' "$pd" | grep -nF "disco_topic(topic, sizeof(topic), component, obj_id, true);" | head -1 | cut -d: -f1)
clr_at=$(printf '%s\n' "$pd" | grep -nF 'esp_mqtt_client_publish(client, topic, "", 0, 1, 1);' | head -1 | cut -d: -f1)
new_at=$(printf '%s\n' "$pd" | grep -nF "disco_topic(topic, sizeof(topic), component, obj_id, false);" | head -1 | cut -d: -f1)
pub_at=$(printf '%s\n' "$pd" | grep -nF "esp_mqtt_client_publish(client, topic, json," | head -1 | cut -d: -f1)
[ -n "$old_at" ] && [ -n "$clr_at" ] && [ -n "$new_at" ] && [ -n "$pub_at" ] \
    && [ "$old_at" -lt "$clr_at" ] && [ "$clr_at" -lt "$new_at" ] && [ "$new_at" -lt "$pub_at" ] \
    || { echo "ÉCHEC : l'ancienne adresse de découverte n'est pas vidée avant la nouvelle"; hfail=1; }
hneed "$(body "$mb" "static void disco_topic(char *out, size_t cap, const char *component, const char *obj_id, bool legacy)" | tr -d '\r')" \
      'else        snprintf(out, cap, "homeassistant/%s/%s/%s_%s/config", component, device_id, device_id, obj_id);' "la nouvelle adresse de découverte ne porte pas le unique_id"
printf '%s\n' "$mbt" | grep -Fq '"object_id"' && { echo "ÉCHEC : la découverte publie encore object_id"; hfail=1; }
# Aucun nom en dur : chaque "name" vient de ha_text (TXT), d'un tampon composé avec lui, ou est nul.
if printf '%s\n' "$mbt" | grep -nE '"name", *"|sensor\("'; then echo "ÉCHEC : un nom d'entité est écrit en dur, pas pris dans ha_text"; hfail=1; fi
printf '%s\n' "$mbt" | grep -Fq "mn_state_label(" && { echo "ÉCHEC : l'état publié à Home Assistant reste en français (mn_state_label)"; hfail=1; }
hneed "$mbt" "ha_state_text(i, local_cfg.ha_lang)" "les états publiés ne suivent pas la langue choisie"
# Chargement : sans clé, un module en service garde le français et "poele".
cnt="$(tr -d '\r' < "$main/config_nvs.c")"
hneed "$cnt" "strlcpy(cfg->stove_name, ha_stove_name_missing(cfg->provisioned), sizeof(cfg->stove_name));" "un module en service sans nom enregistré change de topics"
hneed "$cnt" "? hl : (uint8_t)ha_lang_missing(cfg->provisioned);" "la langue Home Assistant d'un module sans clé ne suit pas ha_lang_missing"
hneed "$cnt" "nvs_set_u8(h, KEY_HA_LANG, cfg->ha_lang);" "la langue Home Assistant n'est pas enregistrée"
[ "$hfail" -eq 0 ] && echo "appels : découverte HA avec default_entity_id, unique_id du module, noms de ha_text"
[ "$hfail" -eq 0 ] || fail=1
exit "$fail"
