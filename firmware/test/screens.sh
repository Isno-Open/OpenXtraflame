#!/bin/sh
# Les écrans (screens/), engendrés comme à la construction, puis les témoins : chaque erreur doit se voir.
# Demande le sous-module click/ et PyYAML.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
"${PYTHON:-python3}" -B "$root/click/tools/gen_screen.py" c "$out/gen.c" "$root/entities.yaml" "$root/boards/isno-super.json" "$root"/screens/*.yaml
screens() {
    ${CC:-cc} -std=gnu17 -Wall -Wextra -Werror -I"$here/stubs" -I"$root/firmware/main" -I"$root/click/openisnoclick/include" -I"$root/click/plugin" \
        "$here/test_screens.c" "$1" "$out/gen.c" -o "$out/test_screens" || return 99
    "$out/test_screens"
}
source="$root/firmware/main/screens.c"
screens "$source"
count=0
witness() {  # <ce que l'essai doit voir> <expression sed>
    sed "$2" "$source" > "$out/bad.c"
    if cmp -s "$source" "$out/bad.c"; then echo "TÉMOIN NON APPLIQUÉ : $1"; exit 1; fi
    code=0; screens "$out/bad.c" > /dev/null 2>&1 || code=$?
    case "$code" in 0) echo "SURVIT : $1"; exit 1 ;; 99) echo "NE COMPILE PAS : $1"; exit 1 ;; esac
    count=$((count + 1))
}
witness "une donnée d'un écran oubliée" '/{ "stove.smoke_temp"/d'
witness "de vieilles valeurs hors liaison" 's/v->online && i < sizeof numbers/i < sizeof numbers/'
witness "une dalle jamais éteinte" 's/|| !asleep(v) ? DIM : 0/|| asleep(v) ? DIM : 0/'
witness "une dalle éteinte poêle en marche" 's/|| !asleep(v) ? DIM : 0/|| (asleep(v), false) ? DIM : 0/'
witness "une alarme qui s'éteint" 's/if (v->online && alarm_on(v)) /if (false) /'
witness "l'adresse jamais montrée" 's/now_ms - m->address_ms < ADDRESS_MS/false/'
witness "un nom d'écran faux" 's/SCREEN_STOVE   "stove"/SCREEN_STOVE   "stov"/'
# L'appel, pas seulement la règle.
for call in 'screens_value(&s_state, entity, out)' 'screens_pick(&s_state, &s_memory,' '.display = &DISPLAY,'; do
    grep -Fq -- "$call" "$root/firmware/main/click.c" || { echo "ÉCHEC : click.c n'appelle plus $call"; exit 1; }
done
echo "écrans : $count témoins"
