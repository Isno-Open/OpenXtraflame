#!/bin/sh
# L'allumage et l'extinction déclarés par type (`switching` de stoves/<id>.json) :
#  1. la table engendrée par tools/gen_stoves.py donne à stove_plan la façon de
#     chaque type (test_stove_switching.c) ;
#  2. l'APPEL : micronova.c passe à stove_plan la façon du type EN SERVICE, dans
#     les deux seuls appels du firmware ; et les programmes horaires ne
#     s'écrivent que sur un type qui les déclare (mn_chrono_supported) ;
# puis les TEMOINS : chaque mutation ci-dessous doit faire échouer ces contrôles.
#
# Usage : sh firmware/test/stove_switching.sh   (python3 et cc requis)
set -eu
here=$(cd "$(dirname "$0")" && pwd)
root=${1:-$(cd "$here/../.." && pwd)}
main="$root/firmware/main"
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
fail=0
ko() { echo "ÉCHEC : $1"; fail=1; }
body() { awk -v h="$2" '$0 == h {p=1} p{print} p&&/^}/{exit}' "$1"; }

# ── 1. De la déclaration à l'écriture ──
python3 "$root/tools/gen_stoves.py" --c "$out/gen"
if ${CC:-cc} -std=c11 -Wall -Wextra -Werror -I"$main" -I"$out/gen" "$here/test_stove_switching.c" \
        "$main/stove_map.c" "$main/stove_command.c" -o "$out/t" 2> "$out/cc"; then
    "$out/t" || fail=1
else
    cat "$out/cc"; ko "les essais de l'allumage déclaré ne compilent pas"
fi

# ── 2. L'appel ──
mc="$main/micronova.c"
call='stove_plan(request, &mn_stove_map()->switching,'
body "$mc" "static esp_err_t mn_run_request_locked(stove_request_t request)" | grep -Fq -- "$call" \
    || ko "mn_run_request_locked ne passe plus la façon du type en service à stove_plan"
body "$mc" "bool mn_command_would_write(stove_request_t request)" | grep -Fq -- "$call" \
    || ko "mn_command_would_write ne passe plus la façon du type en service à stove_plan"
[ "$(grep -rn "stove_plan(" "$main" | grep -v "^$main/stove_command\.[ch]:" | wc -l)" -eq 2 ] \
    || ko "stove_plan est appelé ailleurs que dans mn_run_request_locked et mn_command_would_write"
[ "$(grep -rnF -- "$call" "$main" | wc -l)" -eq 2 ] \
    || ko "un appel de stove_plan ne passe pas la façon du type en service"

# Les programmes horaires : rien ne s'y écrit sur un type qui ne les déclare
# pas (MCZ_MICRONOVA), ni par la page, ni par MQTT, ni la consigne.
wu="$main/web_ui.c"; mq="$main/mqtt_bridge.c"
body "$wu" "static esp_err_t handle_chrono(httpd_req_t *req)" | grep -Fq "if (!mn_chrono_supported()) return httpd_resp_send_err(" \
    || ko "POST /api/chrono écrit sans vérifier que le type déclare ses programmes"
grep -A3 -F 'const char *cp = strstr(topic, "/cmd/chrono_prog");' "$mq" | grep -Fq "if (!mn_chrono_supported())" \
    || ko "les commandes MQTT des programmes s'appliquent sans vérifier que le type les déclare"
grep -Fq "if (!mn_chrono_supported() || m->chrono_max == 0) return ESP_ERR_NOT_SUPPORTED;" "$mc" \
    || ko "mn_set_chrono_setpoint écrit sans vérifier que le type déclare ses programmes"
grep -Fq "return mn_stove_map()->chrono_en[0] != SM_NA;" "$mc" \
    || ko "mn_chrono_supported ne lit plus la déclaration du type"

[ "$fail" -eq 0 ] && [ -n "${SWITCHING_MUTANT:-}" ] && exit 0
[ "$fail" -eq 0 ] || exit 1
echo "appels : stove_plan reçoit la façon d'allumer du type en service"

# ── Témoins : chaque mutation doit faire échouer les contrôles ci-dessus ──
mutate() {
    m="$out/m"; rm -rf "$m"; mkdir -p "$m/firmware"
    cp -R "$root/firmware/main" "$root/firmware/test" "$m/firmware/"
    cp -R "$root/tools" "$root/stoves" "$m/"
    file="$m/$1"; shift
    before=$(cksum < "$file")
    sed -i "$1" "$file"
    [ "$(cksum < "$file")" != "$before" ] || { echo "ÉCHEC : témoin « $2 » sans effet"; return 1; }
    if SWITCHING_MUTANT=1 sh "$m/firmware/test/stove_switching.sh" "$m" > "$out/why" 2>&1; then
        echo "ÉCHEC : témoin « $2 » accepté"; return 1
    fi
    # Refusé pour la bonne raison : une mutation qui ne compile plus ne prouve rien.
    if grep -q "ne compilent pas" "$out/why"; then
        echo "ÉCHEC : témoin « $2 » refusé seulement parce qu'il ne compile pas"; return 1
    fi
}
tfail=0
mutate firmware/main/micronova.c 's/const stove_plan_t plan = stove_plan(request, \&mn_stove_map()->switching,/const stove_plan_t plan = stove_plan(request, \&stove_map_get(STOVE_TYPE_I_VENT)->switching,/' \
    "l'exécution ne passe plus la façon du type en service" || tfail=1
mutate firmware/main/micronova.c 's/stove_plan(request, \&mn_stove_map()->switching, v.known/stove_plan(request, \&stove_map_get(STOVE_TYPE_I_VENT)->switching, v.known/' \
    "la page ne passe plus la façon du type en service" || tfail=1
mutate firmware/main/stove_command.c 's/push(\&p, sw->reg, sw->on);/push(\&p, 0xE8, 0x55);/' \
    "stove_plan allume toujours par 0xE8" || tfail=1
mutate tools/gen_stoves.py 's/reg, on, off = "STOVE_REG_STATE", sw\["on"\], sw\["off"\]/reg, on, off = "0xE8", "0x55", "0xAA"/' \
    "le générateur ignore la façon déclarée" || tfail=1
# Les gardes par état des types Extraflame (oracle de main, test_stove_switching.c).
mutate firmware/main/stove_command.c 's/if (is_alarm(state)) return plan_of(STOVE_PLAN_REFUSED, "poêle en alarme : l.acquitter avant d.allumer");/if (0) return plan_of(STOVE_PLAN_REFUSED, "");/' \
    "allumage permis en alarme" || tfail=1
mutate firmware/main/stove_command.c 's/if (!managed \&\& is_alarm(state)) {/if (is_alarm(state)) {/' \
    "extinction Extraflame refusée en alarme" || tfail=1
mutate firmware/main/stove_command.c 's/push(\&p, STOVE_REG_STATE, STOVE_STATE_CLEARED);/push(\&p, STOVE_REG_STATE, 1);/' \
    "acquittement de l'état 9 qui écrit 1 dans 0x21" || tfail=1
mutate firmware/main/stove_command.c 's/if (state == STOVE_STATE_IGNITION_ALARM) {/if (is_alarm(state)) {/' \
    "acquittement de l'état 8 qui écrit 0x21" || tfail=1
mutate stoves/mcz-micronova.json 's/"on": "0x01"/"on": "0x02"/' "valeur d'allumage MCZ changée" || tfail=1
mutate stoves/eva-calor-n100.json 's/"on": "0x01"/"on": "0x02"/' "valeur d'allumage Eva Calòr changée" || tfail=1
mutate stoves/eva-calor-n100.json 's/"tamb": "0x01"/"tamb": "0x01", "t_fumes": "0x3E"/' "fumées Eva Calòr à l'adresse de MCZ" || tfail=1
mutate stoves/mcz-micronova.json 's/"status": "reported"/"status": "verified", "verified_on": "témoin"/' "MCZ marqué vérifié" || tfail=1
mutate firmware/main/web_ui.c 's/if (!mn_chrono_supported()) return httpd_resp_send_err(/if (0) return httpd_resp_send_err(/' \
    "la page écrit les programmes d'un type qui ne les déclare pas" || tfail=1
mutate firmware/main/mqtt_bridge.c 's/if (!mn_chrono_supported()) { ESP_LOGW/if (0) { ESP_LOGW/' \
    "MQTT écrit les programmes d'un type qui ne les déclare pas" || tfail=1
[ "$tfail" -eq 0 ] && echo "allumage : chaque témoin (appel, décision, gardes Extraflame, générateur, déclaration, statut, programmes) est refusé"
exit "$tfail"
