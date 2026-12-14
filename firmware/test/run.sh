#!/bin/sh
# Essais du firmware qui tournent sur l'ordinateur (code sans ESP-IDF).
# Usage : sh firmware/test/run.sh   (depuis la racine du dépôt ; gcc ou cc requis)
set -eu
here=$(cd "$(dirname "$0")" && pwd)
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
# La mise à jour ne propose que l'image de la carte déclarée (voir ota_target.sh).
sh "$here/ota_target.sh"
${CC:-cc} -std=c11 -Wall -Wextra -Werror -I"$here/../main" \
    "$here/test_stove_command.c" "$here/../main/stove_command.c" -o "$out/test_stove_command"
"$out/test_stove_command"
${CC:-cc} -std=c11 -Wall -Wextra -Werror -I"$here/../main" \
    "$here/test_mdns_name.c" "$here/../main/mdns_name.c" -o "$out/test_mdns_name"
"$out/test_mdns_name"

# L'APPEL, pas seulement la règle : la décision ne protège rien si le firmware
# ne la consulte pas, ou la consulte avec un état faux. Chaque garde du
# firmware est une ligne attendue ; la retirer fait échouer ces essais.
main="$here/../main"
mc="$main/micronova.c"
fail=0
need() { grep -Fq -- "$1" "$mc" || { echo "ÉCHEC : $2"; fail=1; }; }

for f in mn_turn_on mn_turn_off mn_clear_alarm; do
    grep -Eq "^esp_err_t $f\(void\) *\{ *return mn_run_request\(" "$mc" \
        || { echo "ÉCHEC : $f ne passe pas par mn_run_request"; fail=1; }
done
need "const stove_plan_t plan = stove_plan(request, known, state, mn_pending);" "mn_run_request n'appelle pas stove_plan avec l'état connu"
need "const bool known = snap.online && mn_state_read;" "l'état connu n'exige plus une vraie lecture de 0x21"
need "if (state_reg && cksum_ok) mn_state_read = true;" "une lecture de 0x21 à la somme fausse rend l'état connu"
need "if (reg_addr < MN_RAM_MAX && !(state_reg && !cksum_ok)) {" "une lecture de 0x21 à la somme fausse entre en mémoire"
need "if (plan.writes[i].reg == STOVE_REG_STATE) mn_state_read = false;" "l'écriture de 0x21 ne rend pas l'état inconnu"
need "mn_pending = request == STOVE_REQUEST_ON ? STOVE_PENDING_ON" "la commande en attente n'est plus retenue"
need "const esp_err_t r = mn_run_request_locked(request);" "mn_run_request n'est plus sérialisé"
need "return ESP_ERR_NO_MEM;   /* jamais un succès pour une écriture perdue */" "une écriture jetée par la file passe pour un succès"
grep -A1 "mn_snapshot.online = false;" "$mc" | grep -q "mn_state_read = false;" \
    || { echo "ÉCHEC : le poêle muet ne rend pas l'état inconnu"; fail=1; }

# Aucun autre écrivain des registres de commande : ni littéral, ni nom, ni
# conversion, dans aucun fichier du firmware.
regs='(\(mn_ram_addr_t\) *)?(0x21|0xE8|0xe8|MN_RAM_STOVE_STATE|MN_RAM_STOVE_STATUS|STOVE_REG_STATE|STOVE_REG_MANAGED)\b'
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
exit "$fail"
