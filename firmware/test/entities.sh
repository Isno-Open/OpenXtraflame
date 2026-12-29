#!/bin/sh
# La valeur des entités (entities.yaml), puis les témoins : chaque erreur doit se voir.
# Demande le sous-module click/ et PyYAML.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
"${PYTHON:-python3}" -B "$root/click/tools/gen_click.py" c "$root/entities.yaml" "$root/boards/isno-super.json" "$out/oic.h"
# stove_types.h (inclus par config_nvs.h), engendré depuis stoves/*.json comme à la construction du firmware.
"${PYTHON:-python3}" -B "$root/tools/gen_stoves.py" --c "$out"
entities() {
    ${CC:-cc} -std=gnu17 -Wall -Wextra -Werror -Wno-unused-const-variable -I"$out" -I"$here/stubs" -I"$root/firmware/main" -I"$root/click/plugin" \
        "$here/test_entities.c" "$1" -o "$out/test_entities" || return 99
    "$out/test_entities"
}
source="$root/firmware/main/entities.c"
entities "$source"
count=0
witness() {  # <ce que l'essai doit voir> <expression sed>
    sed "$2" "$source" > "$out/bad.c"
    if cmp -s "$source" "$out/bad.c"; then echo "TÉMOIN NON APPLIQUÉ : $1"; exit 1; fi
    code=0; entities "$out/bad.c" > /dev/null 2>&1 || code=$?
    case "$code" in 0) echo "SURVIT : $1"; exit 1 ;; 99) echo "NE COMPILE PAS : $1"; exit 1 ;; esac
    count=$((count + 1))
}
witness "une entité oubliée" '/{ "stove.smoke_temp"/d'
witness "de vieilles valeurs hors liaison" 's/v->online && i < sizeof numbers/i < sizeof numbers/'
witness "deux alarmes interverties" 's/v->alarm_hot_fumi/v->alarm_no_fiamma/'
witness "un code d'alarme ignoré" 's/ || s->alarm_code != 0//'
witness "une adresse vide donnée" 's/return out->text\[0\] != 0/return true/'
# L'appel, pas seulement la règle.
for call in 'entities_value(&state, entity, out)' '.value = value,'; do
    grep -Fq -- "$call" "$root/firmware/main/click.c" || { echo "ÉCHEC : click.c n'appelle plus $call"; exit 1; }
done
echo "entités : $count témoins"
