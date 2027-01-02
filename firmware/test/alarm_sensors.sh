#!/bin/sh
# Les huit alarmes publiées une à une (binary_sensor Home Assistant, entités
# d'un écran) : le code 0x33 lu avec la table du type en service
# (stove_map_alarm_flags, test_alarm_flags.c), l'appel par micronova.c, puis
# les témoins : chaque mutation ci-dessous doit faire échouer ces contrôles.
#
# Usage : sh firmware/test/alarm_sensors.sh   (python3 et cc requis)
set -eu
here=$(cd "$(dirname "$0")" && pwd)
root=${1:-$(cd "$here/../.." && pwd)}
main="$root/firmware/main"
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
fail=0
ko() { echo "ÉCHEC : $1"; fail=1; }

"${PYTHON:-python3}" -B "$root/tools/gen_stoves.py" --c "$out/gen"
flags() {  # <stove_map.c>
    ${CC:-cc} -std=c11 -Wall -Wextra -Werror -I"$main" -I"$out/gen" "$here/test_alarm_flags.c" \
        "$1" "$main/stove_command.c" -o "$out/t" 2> "$out/cc" || { cat "$out/cc"; return 99; }
    "$out/t"
}
flags "$main/stove_map.c" || ko "les alarmes publiées ne suivent pas la table du type"

# L'appel : micronova.c remplit les huit alarmes depuis stove_map_alarm_flags
# avec le type en service, jamais en lisant des bits du code.
call() {  # <micronova.c>
    grep -Fq 'stove_map_alarm_flags(mn_detected_stove_type(), mn_snapshot.alarm_code)' "$1" || return 1
    ! grep -Eq 'alarm_[a-z_]+ *= *!!\(a *& *0x' "$1"
}
call "$main/micronova.c" || ko "micronova.c ne remplit pas les alarmes depuis stove_map_alarm_flags du type en service"

count=0
witness() {  # <ce que l'essai doit voir> <fichier> <expression sed>
    sed "$3" "$2" > "$out/bad.c"
    if cmp -s "$2" "$out/bad.c"; then echo "TÉMOIN NON APPLIQUÉ : $1"; exit 1; fi
    code=0
    case "$2" in
        */stove_map.c) flags "$out/bad.c" > /dev/null 2>&1 || code=$? ;;
        *) call "$out/bad.c" || code=1 ;;
    esac
    case "$code" in 0) echo "SURVIT : $1"; exit 1 ;; 99) echo "NE COMPILE PAS : $1"; exit 1 ;; esac
    count=$((count + 1))
}
witness "deux alarmes interverties" "$main/stove_map.c" 's/a == STOVE_ALARM_MANCATA_ACCENSIONE/a == STOVE_ALARM_ASPIRATORE_GUASTO/'
witness "la vis sans fin d'un seul type" "$main/stove_map.c" 's/a == STOVE_ALARM_COMANDO_COCLEA/code == 0x82/'
witness "une alarme jamais vraie" "$main/stove_map.c" 's/a == STOVE_ALARM_ALL_DEPR/false/'
witness "une alarme sans clé" "$main/stove_map.c" '/\[STOVE_ALARM_PORTA_APERTA\] *= "porta_aperta",/d'
witness "une alarme propre mal nommée" "$main/stove_map.c" 's/{ m->al_porta_aperta,   STOVE_ALARM_PORTA_APERTA }/{ m->al_porta_aperta,   STOVE_ALARM_GUASTO_BOTOLA }/'
witness "le type ignoré" "$main/micronova.c" 's/stove_map_alarm_flags(mn_detected_stove_type(),/stove_map_alarm_flags(STOVE_TYPE_I_VENT,/'
witness "les bits de retour" "$main/micronova.c" 's/= f\.no_fiamma;/= !!(a \& 0x20);/'
[ "$fail" -eq 0 ] && echo "Alarmes publiées : $count témoins vus"
exit "$fail"
