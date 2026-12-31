#!/bin/sh
# La LED d'etat RGB de la Super v1.1 : la regle, la declaration, et l'APPEL.
#
# Defaut corrige (2026-12-19, Super v1.1 carte 2, v0.1.0-rc9) : la copie de la
# declaration decrivait la v1.0, une LED simple sur GPIO26 active HAUTE. Sur la v1.1,
# D1 est RGB a anode commune, active BASSE (rouge 47, vert 48, bleu 26) : le bleu
# brillait a pleine puissance, sans PWM ni code couleur.
#
# Verifie, pour la racine donnee (le depot par defaut) :
#  1. la logique (test_status_led.c) : code couleur commun, polarite, luminosite ;
#  2. l'en-tete engendre de CHAQUE carte dit ce que sa declaration dit (broches,
#     polarite, luminosite), et une carte sans LED RGB n'en a pas ;
#  3. la copie de la declaration de la Super est celle du launcher (original fige) ;
#  4. l'APPEL : le Wi-Fi donne son lien a la LED a chaque changement, le pilote le
#     montre, et il est seul a tenir les broches.
# Puis les TEMOINS : chaque mutation ci-dessous doit faire echouer ces controles.
#
# Usage : sh firmware/test/led_status.sh   (python3 et cc requis)
set -eu
here=$(cd "$(dirname "$0")" && pwd)
root=${1:-$(cd "$here/../.." && pwd)}
main="$root/firmware/main"
gen="$root/tools/gen_board.py"
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
fail=0
ko() { echo "ÉCHEC : $1"; fail=1; }
body() { awk -v h="$2" 'index($0, h) == 1 {p=1} p{print} p&&/^}/{exit}' "$1"; }

# ── 1. La logique ──
${CC:-cc} -std=c11 -Wall -Wextra -Werror -I"$main" \
    "$root/firmware/test/test_status_led.c" "$main/status_led.c" -o "$out/t" || ko "les essais de la LED ne compilent pas"
[ -x "$out/t" ] && { "$out/t" || ko "la logique de la LED d'etat est fausse"; }

# ── 2. L'en-tete de chaque carte, face a sa declaration ──
for json in "$root"/boards/*.json; do
    python3 "$gen" "$json" "$out/h" || { ko "$(basename "$json") : gen_board.py refuse la carte"; continue; }
    python3 - "$json" "$out/h" <<'PY' || fail=1
import json, re, sys
d = json.load(open(sys.argv[1]))
h = dict(re.findall(r"^#define (\w+)\s+(.*)$", open(sys.argv[2]).read(), re.M))
ui, name = d.get("ui", {}), d["id"]
rgb = ui.get("led_rgb")
kind = ui.get("led_rgb_kind")
def want(k, v):
    if h.get(k) != v:
        print(f"ÉCHEC : {name} : {k} = {h.get(k)}, la declaration dit {v}")
        return False
    return True
ok = True
if kind == "addressable":
    ok &= want("STATUS_LED_RGB_KIND", "STATUS_LED_KIND_RGB_ADDRESSABLE")
    ok &= want("STATUS_LED_PIN_DATA", f"GPIO_NUM_{ui['led_rgb_data']}")
    for c in ("red", "green", "blue"):
        ok &= want(f"STATUS_LED_BRIGHTNESS_{c.upper()}_PCT", str(ui["led_brightness_pct"][c]))
    ok &= want("STATUS_LED_ENABLED", "0")
elif rgb:
    ok &= want("STATUS_LED_PIN_DATA", "(-1)")
    ok &= want("STATUS_LED_RGB_KIND", "STATUS_LED_KIND_RGB_DISCRETE")
    for c in ("red", "green", "blue"):
        ok &= want(f"STATUS_LED_PIN_{c.upper()}", f"GPIO_NUM_{rgb[c]}")
        ok &= want(f"STATUS_LED_BRIGHTNESS_{c.upper()}_PCT", str(ui["led_brightness_pct"][c]))
    ok &= want("STATUS_LED_RGB_ACTIVE_HIGH", "1" if ui["led_active_high"] else "0")
    # Un seul pilote par broche : la LED simple n'est pas pilotee a cote de la RGB.
    ok &= want("STATUS_LED_ENABLED", "0")
else:
    ok &= want("STATUS_LED_RGB_KIND", "STATUS_LED_KIND_NONE")
    for c in ("RED", "GREEN", "BLUE"):
        ok &= want(f"STATUS_LED_PIN_{c}", "(-1)")
    led = ui.get("led", -1)
    ok &= want("STATUS_LED_ENABLED", "1" if isinstance(led, int) and led >= 0 else "0")
sys.exit(0 if ok else 1)
PY
done

# ── 3. La copie de la declaration, face a l'original fige du launcher ──
python3 "$root/tools/check_board_reference.py" >/dev/null || ko "une copie de declaration diverge de son original fige"
# Le controle est APPELE par gen_board.py, donc par chaque construction : une copie
# divergente ne doit pas engendrer d'en-tete.
for ref in "$root"/boards/reference/*.source.json; do
    [ -e "$ref" ] || continue
    id=$(basename "$ref" .source.json)
    sed 's/"led_active_high": false/"led_active_high": true/' "$root/boards/$id.json" > "$out/$id.json"
    cmp -s "$out/$id.json" "$root/boards/$id.json" && ko "$id : temoin sans effet (led_active_high introuvable)"
    mkdir -p "$out/b/boards/reference" "$out/b/tools"
    cp "$root"/boards/reference/* "$out/b/boards/reference/"
    cp "$out/$id.json" "$out/b/boards/$id.json"
    cp "$root"/tools/gen_board.py "$root"/tools/check_board_reference.py "$out/b/tools/"
    if python3 "$out/b/tools/gen_board.py" "$out/b/boards/$id.json" "$out/h2" 2>/dev/null; then
        ko "$id : gen_board.py engendre l'en-tete d'une copie qui diverge de l'original"
    fi
done

# ── 4. L'appel ──
wb="$main/wifi_bridge.c"
need() { printf '%s\n' "$1" | grep -Fq -- "$2" || ko "$3"; }
need "$(body "$wb" "static void led_follow(bool sta_has_ip)")" \
    "leds_set_wifi(wifi_link_from(sta_configured, sta_has_ip));" "le Wi-Fi ne donne plus son lien a la LED"
need "$(grep -A4 "case WIFI_EVENT_STA_DISCONNECTED" "$wb")" "led_follow(false);" "un lien perdu ne change plus la LED"
grep -A6 "id == IP_EVENT_STA_GOT_IP" "$wb" | grep -Fq "led_follow(true);" || ko "l'adresse obtenue ne change plus la LED"
ap=$(body "$wb" "esp_err_t wifi_bridge_start_ap(void)")
need "$ap" "sta_configured = false;" "le point d'acces seul ne dit plus « aucun reseau enregistre »"
need "$ap" "led_follow(false);" "le point d'acces seul ne change plus la LED"
dual=$(body "$wb" "esp_err_t wifi_bridge_start_dual(const char *ssid, const char *password)")
need "$dual" "sta_configured = true;" "le reseau enregistre n'est plus dit a la LED"
need "$dual" "led_follow(false);" "le depart vers le reseau enregistre ne change plus la LED"
[ "$(grep -c "led_follow(" "$wb")" -eq 6 ] || ko "led_follow appele ailleurs qu'aux six endroits attendus"
grep -rn "leds_set_wifi(" "$main" | grep -v "^$main/leds\.[ch]:" | grep -vq "^$wb:" \
    && ko "le lien Wi-Fi est donne a la LED par un autre que wifi_bridge.c"
grep -Fq "leds_init();" "$main/main.c" || ko "main.c n'initialise plus les LEDs"

lc="$main/leds.c"
need "$(body "$lc" "void leds_set_wifi(wifi_link_t link)")" "s_link = link;" "le pilote RGB ne retient plus le lien"
need "$(body "$lc" "static void led_task(void *arg)")" "led_status_derive(s_link)" "le pilote RGB ne montre plus le lien"
need "$(body "$lc" "static void led_task(void *arg)")" "led_color_at(led_status_look(status), now_ms)" "le pilote RGB ne suit plus la table ni le rythme"
need "$(body "$lc" "static void show(led_color_t color)")" "STATUS_LED_RGB_ACTIVE_HIGH != 0" "le pilote RGB ignore la polarite declaree"
need "$(body "$lc" "void leds_init(void)")" "if (!output_init()) return;" "le pilote ne prepare plus sa sortie"
need "$(body "$lc" "static bool output_init(void)")" "STATUS_LED_RGB_ACTIVE_HIGH != 0" "les canaux ne partent pas eteints selon la polarite declaree"
table=$(awk '/^static const gpio_num_t PIN\[LED_CH_COUNT\] = \{/{p=1} p{print} p&&/^\};/{exit}' "$lc")
for c in RED GREEN BLUE; do
    need "$table" "[LED_CH_$c]" "le canal $c manque a la table des broches du pilote"
    need "$table" "= STATUS_LED_PIN_$c," "la broche $c n'est plus celle de la declaration"
done
# La LED adressable (ATOM Lite) : sa broche declaree, et la couleur de la table.
pixel=$(awk '/STATUS_LED_KIND_RGB_ADDRESSABLE \*\//{p=1} p{print} p&&/^#endif/{exit}' "$lc")
need "$pixel" "led_pixel(color, BRIGHTNESS_PCT, pixel);" "la LED adressable ne montre plus la couleur de la table"
need "$pixel" ".gpio_num          = STATUS_LED_PIN_DATA," "la LED adressable n'est plus sur la broche declaree"
# Un seul pilote tient ces broches (le launcher l'a appris : « gpio: conflict found »).
if grep -rln "STATUS_LED_PIN_\(RED\|GREEN\|BLUE\|DATA\)\|driver/ledc.h\|ledc_\|driver/rmt\|rmt_" "$main" | grep -v "^$lc\$"; then
    ko "les broches de la LED RGB ou LEDC sont touchees hors de leds.c"
fi

[ "$fail" -eq 0 ] && [ -n "${LED_MUTANT:-}" ] && exit 0
[ "$fail" -eq 0 ] || exit 1
echo "led : chaque carte pilote la LED qu'elle declare, et le Wi-Fi la tient a jour"

# ── Temoins : chaque mutation doit faire echouer les controles ci-dessus ──
mutate() {
    m="$out/m"; rm -rf "$m"; mkdir -p "$m/firmware"
    cp -R "$root/firmware/main" "$root/firmware/test" "$m/firmware/"
    cp -R "$root/tools" "$root/boards" "$m/"
    file="$m/$1"; shift
    before=$(cksum < "$file")
    sed -i "$1" "$file"
    [ "$(cksum < "$file")" != "$before" ] || { echo "ÉCHEC : temoin « $2 » sans effet"; return 1; }
    if LED_MUTANT=1 sh "$m/firmware/test/led_status.sh" "$m" > "$out/why" 2>&1; then
        echo "ÉCHEC : temoin « $2 » accepte"; return 1
    fi
    # Refuse pour la bonne raison : une mutation qui ne compile plus ne prouve rien.
    if grep -q "ne compilent pas" "$out/why"; then
        echo "ÉCHEC : temoin « $2 » refuse seulement parce qu'il ne compile pas"; return 1
    fi
}
tfail=0
mutate firmware/main/status_led.c 's/return active_high ? on : duty_full - on;/return active_high ? duty_full - on : on;/' "polarite inversee" || tfail=1
mutate firmware/main/status_led.c 's/return sta_has_ip ? WIFI_LINK_CONNECTED : WIFI_LINK_CONNECTING;/return (void)sta_has_ip, WIFI_LINK_CONNECTING;/' "etat fige (jamais connecte)" || tfail=1
mutate firmware/main/status_led.c 's/look.rhythm == LED_BLINK \&\& /0 \&\& /' "etat fige (le clignotement ne s'eteint jamais)" || tfail=1
mutate firmware/main/leds.c '/\[LED_CH_GREEN\] = STATUS_LED_PIN_GREEN,/d' "broche oubliee dans le pilote" || tfail=1
mutate tools/gen_board.py 's/for c in LED_CHANNELS:/for c in ("red", "blue"):/' "broche oubliee dans l'en-tete" || tfail=1
mutate firmware/main/wifi_bridge.c '/led_follow(true);/d' "le Wi-Fi n'appelle plus la LED a la connexion" || tfail=1
mutate firmware/main/wifi_bridge.c 's/    sta_configured = true;/    sta_configured = false;/' "reseau enregistre oublie" || tfail=1
mutate tools/gen_board.py 's/errs = check_board_reference.check(path)/errs = []/' "gen_board.py n'appelle plus le controle de la copie" || tfail=1
mutate firmware/main/status_led.c 's/{ LED_CH_GREEN, LED_CH_RED, LED_CH_BLUE };/{ LED_CH_RED, LED_CH_GREEN, LED_CH_BLUE };/' "octets de la LED adressable dans le mauvais ordre" || tfail=1
mutate firmware/main/leds.c 's/    led_pixel(color, BRIGHTNESS_PCT, pixel);/    led_pixel(LED_COLOR_OFF, BRIGHTNESS_PCT, pixel);/' "LED adressable toujours eteinte" || tfail=1
mutate tools/gen_board.py 's/_gpio(led_rgb_data(d)),/_gpio(-1),/' "broche de la LED adressable oubliee dans l'en-tete" || tfail=1
mutate boards/reference/isno-super.json 's/"led": 26/"led": 47/' "original fige retouche" || tfail=1
[ "$tfail" -eq 0 ] && echo "led : chaque temoin (polarite, etat fige, broche oubliee, appel) est refuse"
exit "$tfail"
