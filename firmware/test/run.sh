#!/bin/sh
# Essais du firmware qui tournent sur l'ordinateur (code sans ESP-IDF).
# Usage : sh firmware/test/run.sh   (depuis la racine du dépôt ; gcc ou cc requis)
set -eu
here=$(cd "$(dirname "$0")" && pwd)
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
${CC:-cc} -std=c11 -Wall -Wextra -Werror -I"$here/../main" \
    "$here/test_stove_command.c" "$here/../main/stove_command.c" -o "$out/test_stove_command"
"$out/test_stove_command"

# L'APPEL, pas seulement la règle : la décision ne protège rien si le firmware
# ne la consulte pas. Les trois commandes passent par mn_run_request (qui
# appelle stove_plan), et aucun fichier n'écrit le registre d'état en direct.
main="$here/../main"
fail=0
for f in mn_turn_on mn_turn_off mn_clear_alarm; do
    grep -Eq "^esp_err_t $f\(void\) *\{ *return mn_run_request\(" "$main/micronova.c" \
        || { echo "ÉCHEC : $f ne passe pas par mn_run_request"; fail=1; }
done
grep -q "stove_plan(request" "$main/micronova.c" || { echo "ÉCHEC : mn_run_request n'appelle pas stove_plan"; fail=1; }
if grep -rnE "mn_write_register\((MN_RAM_STOVE_STATE|MN_RAM_STOVE_STATUS|0x21)\b" "$main"; then
    echo "ÉCHEC : écriture directe du registre d'état 0x21 (passer par stove_command.c)"; fail=1
fi
# Après une écriture de 0x21 (acquittement), l'état doit redevenir inconnu.
grep -q "if (plan.writes\[i\].reg == STOVE_REG_STATE) mn_state_read = false;" "$main/micronova.c" \
    || { echo "ÉCHEC : l'écriture de 0x21 ne rend pas l'état inconnu"; fail=1; }
[ "$fail" -eq 0 ] && echo "appels : les commandes passent par stove_command"
exit "$fail"
