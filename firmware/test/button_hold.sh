#!/bin/sh
# L'appui long qui ramene au launcher : la decision, et l'APPEL.
#
# Verifie, pour la racine donnee (le depot par defaut) :
#  1. la decision (test_button_hold.c) : 3 s, une fois, annulee au relachement,
#     jamais pour un bouton deja enfonce au depart ;
#  2. l'appel : main.c lance la surveillance, qui lit le bouton DECLARE, passe par la
#     decision, montre l'appui sur la LED, trouve la note du launcher par son
#     sous-type (jamais par une adresse), l'efface et redemarre ; sans note, rien.
# Puis les TEMOINS : chaque mutation doit faire echouer ces controles.
#
# Usage : sh firmware/test/button_hold.sh   (cc requis)
set -eu
here=$(cd "$(dirname "$0")" && pwd)
root=${1:-$(cd "$here/../.." && pwd)}
main="$root/firmware/main"
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
fail=0
ko() { echo "ÉCHEC : $1"; fail=1; }
body() { awk -v h="$2" 'index($0, h) == 1 {p=1} p{print} p&&/^}/{exit}' "$1"; }
need() { printf '%s\n' "$1" | grep -Fq -- "$2" || ko "$3"; }

# ── 1. La decision ──
${CC:-cc} -std=c11 -Wall -Wextra -Werror -I"$main" \
    "$root/firmware/test/test_button_hold.c" "$main/button_hold.c" -o "$out/t" || ko "les essais du bouton ne compilent pas"
[ -x "$out/t" ] && { "$out/t" || ko "la decision de l'appui long est fausse"; }

# ── 2. L'appel ──
lr="$main/launcher_return.c"
grep -Fq "launcher_return_start();" "$main/main.c" || ko "main.c ne lance plus la surveillance du bouton"
start=$(body "$lr" "void launcher_return_start(void)")
need "$start" "esp_partition_find_first(ESP_PARTITION_TYPE_DATA, LAUNCHER_NOTE_SUBTYPE, NULL);" \
    "la note du launcher n'est plus cherchee par son sous-type"
need "$start" "if (s_note == NULL) {" "l'absence de launcher n'arrete plus la surveillance"
need "$start" ".pin_bit_mask = 1ULL << CONFIG_BUTTON_PIN," "le bouton lu n'est plus celui de la declaration"
grep -Fq "#define LAUNCHER_NOTE_SUBTYPE ((esp_partition_subtype_t)0x42)" "$lr" \
    || ko "le sous-type de la note n'est plus 0x42 (contrat du launcher)"
grep -Fq "#if CONFIG_BUTTON_ENABLED" "$lr" || ko "une carte sans bouton surveille quand meme un bouton"
need "$(body "$lr" "static bool button_pressed(void)")" "gpio_get_level(CONFIG_BUTTON_PIN)" "le bouton lu n'est plus celui de la declaration"
need "$(body "$lr" "static bool button_pressed(void)")" "CONFIG_BUTTON_ACTIVE_LOW" "la polarite declaree du bouton est ignoree"
task=$(body "$lr" "static void button_task(void *arg)")
need "$task" "button_hold_step(&hold, button_pressed(), now_ms);" "le bouton ne passe plus par la decision"
need "$task" "leds_set_button_held(held);" "l'appui ne se voit plus sur la LED"
need "$task" "if (ev == BUTTON_FIRE) {" "la decision de retour n'est plus suivie"
need "$task" "return_to_launcher();" "la decision de retour n'est plus suivie"
ret=$(body "$lr" "static void return_to_launcher(void)")
need "$ret" "esp_partition_erase_range(s_note, 0, s_note->size);" "la note du launcher n'est plus effacee"
need "$ret" "esp_restart();" "pas de redemarrage apres l'effacement"
# Effacer, PUIS redemarrer, et seulement si l'effacement a reussi.
printf '%s\n' "$ret" | awk '/esp_partition_erase_range/{e=NR} /return;/{r=NR} /esp_restart/{s=NR} END{exit !(e && r && s && e<r && r<s)}' \
    || ko "le redemarrage n'attend plus un effacement reussi"
# Jamais par une adresse : aucune adresse de partition ecrite, aucun acces direct a la flash.
if grep -nE "esp_flash_erase|spi_flash_erase|0x7e[0-9a-f]{4}|esp_partition_find_first\(ESP_PARTITION_TYPE_DATA, [^L]" "$lr"; then
    ko "la note du launcher est touchee par une adresse"
fi
[ "$(grep -rl "button_hold_step\|esp_partition_erase_range(s_note" "$main" | grep -v "/button_hold\.[ch]$" | wc -l)" -eq 1 ] \
    || ko "la decision du bouton ou l'effacement de la note est appele hors de launcher_return.c"
lc="$main/leds.c"
need "$(body "$lc" "static void led_task(void *arg)")" "led_status_derive(s_link, s_held)" "la LED RGB ne montre plus l'appui long"

[ "$fail" -eq 0 ] && [ -n "${BUTTON_MUTANT:-}" ] && exit 0
[ "$fail" -eq 0 ] || exit 1
echo "bouton : la surveillance est lancee, lit le bouton declare et efface la note du launcher par son sous-type"

# ── Temoins ──
mutate() {
    m="$out/m"; rm -rf "$m"; mkdir -p "$m/firmware"
    cp -R "$root/firmware/main" "$root/firmware/test" "$m/firmware/"
    file="$m/$1"; shift
    before=$(cksum < "$file")
    sed -i "$1" "$file"
    [ "$(cksum < "$file")" != "$before" ] || { echo "ÉCHEC : temoin « $2 » sans effet"; return 1; }
    if BUTTON_MUTANT=1 sh "$m/firmware/test/button_hold.sh" "$m" >/dev/null 2>&1; then
        echo "ÉCHEC : temoin « $2 » accepte"; return 1
    fi
}
tfail=0
mutate firmware/main/button_hold.h 's/#define BUTTON_HOLD_MS 3000u/#define BUTTON_HOLD_MS 300u/' "duree trop courte" || tfail=1
mutate firmware/main/button_hold.c 's/        h->armed = true;/        h->armed = h->armed;/' "jamais arme" || tfail=1
mutate firmware/main/button_hold.c 's/    h->armed = false;/    h->armed = true;/' "bouton enfonce au depart accepte" || tfail=1
mutate firmware/main/button_hold.c 's/    if (h->fired) {/    if (0) {/' "retour repete" || tfail=1
mutate firmware/main/button_hold.c 's/        h->pressed = false;/        (void)0;/' "le relachement n'annule pas" || tfail=1
mutate firmware/main/main.c '/launcher_return_start();/d' "surveillance jamais lancee" || tfail=1
mutate firmware/main/launcher_return.c '/leds_set_button_held(held);/d' "appui invisible sur la LED" || tfail=1
mutate firmware/main/launcher_return.c 's/esp_partition_erase_range(s_note, 0, s_note->size);/ESP_OK;/' "note jamais effacee" || tfail=1
mutate firmware/main/launcher_return.c 's/(esp_partition_subtype_t)0x42)/(esp_partition_subtype_t)0x40)/' "mauvais sous-type" || tfail=1
[ "$tfail" -eq 0 ] && echo "bouton : chaque temoin (duree, armement, repetition, appel, effacement) est refuse"
exit "$tfail"
