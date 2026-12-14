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
exit "$fail"
