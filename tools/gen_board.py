#!/usr/bin/env python3
"""Engendre board_pins.h depuis une declaration de carte.

    python3 tools/gen_board.py boards/isno-super.json build/board/board_pins.h
    python3 tools/gen_board.py --asset ota|full|legacy boards/isno-super.json

Meme format de declaration que isno-launcher : le brochage vit par carte dans
boards/<carte>.json, le firmware LE LIT, il n'en connait aucun. Appele par CMake
a la configuration ; rien d'engendre n'est commis.

openextraflame ne pilote pas de radio : il parle au poele en UART (bus Micronova)
et allume des LEDs. Les noms de macros sont ceux QUE LE CODE lit deja
(STOVE_UART_*, STATUS_LED_*, LED_*_PIN, CONFIG_BUTTON_*), pas ceux d'un firmware
radio : chaque firmware garde son vocabulaire, seul le format est partage.

Les jetons GPIO_NUM_x / UART_* viennent de driver/gpio.h et driver/uart.h, que
hardware_config.h inclut avant cet en-tete.
"""
import json
import os
import re
import sys

# Pas de __pycache__ dans tools/ : rien d'engendre ne vit dans le depot.
sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import check_board_reference  # noqa: E402  (voisin de ce fichier)

# Les fichiers d'une version se nomment <prefixe>-<carte>-ota.bin (image seule, pour
# la mise a jour) et <prefixe>-<carte>-full.bin (image complete, a 0x0), <carte> etant
# l'id de boards/<carte>.json : la meme regle qu'OpenProfalux (openprofalux-<carte>-ota.bin).
# Ces noms sont dits ICI seulement : l'en-tete les donne au firmware, et
# scripts/release.sh les demande avec --asset.
ASSET_PREFIX = "openxtraflame"
# L'id finit dans un nom de fichier et dans une adresse : rien d'autre que ces caracteres.
_ID = re.compile(r"^[a-z0-9][a-z0-9-]*$")

_DATA = {5: "UART_DATA_5_BITS", 6: "UART_DATA_6_BITS", 7: "UART_DATA_7_BITS", 8: "UART_DATA_8_BITS"}
_PARITY = {"none": "UART_PARITY_DISABLE", "even": "UART_PARITY_EVEN", "odd": "UART_PARITY_ODD"}
_STOP = {1: "UART_STOP_BITS_1", 15: "UART_STOP_BITS_1_5", 2: "UART_STOP_BITS_2"}


def _gpio(pin):
    """GPIO_NUM_x pour une vraie broche, (-1) pour absente."""
    return "GPIO_NUM_%d" % pin if isinstance(pin, int) and pin >= 0 else "(-1)"


def ota_asset(d):
    """L'image OTA de CETTE carte, et d'aucune autre."""
    return "%s-%s-ota.bin" % (ASSET_PREFIX, d["id"])


def full_asset(d):
    """L'image complete de la carte, a ecrire a 0x0."""
    return "%s-%s-full.bin" % (ASSET_PREFIX, d["id"])


def legacy_ota_assets(d):
    """Les noms sous lesquels d'anciens firmwares cherchent encore l'image de la carte."""
    names = d.get("ota_legacy_assets", [])
    if not isinstance(names, list) or not all(
            isinstance(n, str) and n.endswith(".bin") and "/" not in n for n in names):
        raise SystemExit("ota_legacy_assets invalide dans %s : une liste de noms en .bin" % d["id"])
    return names


def load(path):
    """Lit une carte et verifie que son id est celui du fichier : la publication nomme
    l'image d'apres le fichier, le firmware d'apres l'id, les deux doivent dire la meme chose."""
    d = json.load(open(path, encoding="utf-8"))
    stem = os.path.splitext(os.path.basename(path))[0]
    if d.get("id") != stem:
        raise SystemExit("%s declare l'id %r : il doit etre %r, le nom du fichier" % (path, d.get("id"), stem))
    if not _ID.match(stem):
        raise SystemExit("id de carte %r : minuscules, chiffres et tirets seulement" % stem)
    # Une copie de la declaration d'un autre depot (boards/reference/) ne compile pas si
    # elle en diverge : le controle est ICI, donc a chaque construction, pas a cote.
    errs = check_board_reference.check(path)
    if errs:
        raise SystemExit("\n".join(errs))
    return d


# Les sortes de LED RGB que ce firmware sait piloter (`ui.led_rgb_kind`), et la macro
# qui la nomme. `discrete` : une broche par canal (`ui.led_rgb`). `addressable` : une SK6812 ou une
# WS2812, une seule broche de donnees (`ui.led_rgb_data`), sans polarite. Une autre sorte est refusee.
LED_RGB_ADDRESSABLE = "addressable"
LED_RGB_KINDS = {"discrete": "STATUS_LED_KIND_RGB_DISCRETE", LED_RGB_ADDRESSABLE: "STATUS_LED_KIND_RGB_ADDRESSABLE"}
LED_CHANNELS = ("red", "green", "blue")


def _led_brightness(d):
    bright = d["ui"].get("led_brightness_pct")
    if not isinstance(bright, dict) or sorted(bright) != sorted(LED_CHANNELS) or not all(
            isinstance(bright[c], int) and not isinstance(bright[c], bool) and 0 <= bright[c] <= 100
            for c in LED_CHANNELS):
        raise SystemExit("%s : ui.led_brightness_pct doit donner un entier de 0 a 100 par canal, pas %r"
                         % (d["id"], bright))
    return bright


def led_rgb_data(d):
    """La broche de donnees d'une LED adressable, verifiee, ou -1 si la carte n'en a pas."""
    ui = d.get("ui", {})
    if ui.get("led_rgb_kind") != LED_RGB_ADDRESSABLE:
        if "led_rgb_data" in ui:
            raise SystemExit("%s : ui.led_rgb_data ne vaut que pour une LED %s" % (d["id"], LED_RGB_ADDRESSABLE))
        return -1
    pin = ui.get("led_rgb_data")
    if not isinstance(pin, int) or isinstance(pin, bool) or pin < 0:
        raise SystemExit("%s : ui.led_rgb_data doit donner la broche de donnees, pas %r" % (d["id"], pin))
    for k in ("led_rgb", "led_active_high", "led"):
        if k in ui:
            raise SystemExit("%s : ui.%s n'a pas de sens pour une LED %s" % (d["id"], k, LED_RGB_ADDRESSABLE))
    return pin


def led_rgb(d):
    """La LED RGB declaree (`ui.led_rgb`), verifiee : (sorte, {canal: broche},
    {canal: luminosite %}, active_high), ou None si la carte n'en a pas."""
    ui = d.get("ui", {})
    if led_rgb_data(d) >= 0:
        return LED_RGB_KINDS[LED_RGB_ADDRESSABLE], {c: -1 for c in LED_CHANNELS}, _led_brightness(d), True
    rgb = ui.get("led_rgb")
    if rgb is None:
        for k in ("led_rgb_kind", "led_brightness_pct"):
            if k in ui:
                raise SystemExit("%s : ui.%s declare sans ui.led_rgb" % (d["id"], k))
        return None
    if not isinstance(rgb, dict) or sorted(rgb) != sorted(LED_CHANNELS) or not all(
            isinstance(rgb[c], int) and not isinstance(rgb[c], bool) and rgb[c] >= 0 for c in LED_CHANNELS):
        raise SystemExit("%s : ui.led_rgb doit donner une broche a red, green et blue, pas %r" % (d["id"], rgb))
    if len(set(rgb.values())) != len(LED_CHANNELS):
        raise SystemExit("%s : ui.led_rgb donne deux couleurs a la meme broche (%r)" % (d["id"], rgb))
    kind = ui.get("led_rgb_kind")
    if kind not in LED_RGB_KINDS or kind == LED_RGB_ADDRESSABLE:
        raise SystemExit("%s : ui.led_rgb_kind %r inconnu (attendu : %s)"
                         % (d["id"], kind, ", ".join(sorted(LED_RGB_KINDS))))
    bright = _led_brightness(d)
    if not isinstance(ui.get("led_active_high"), bool):
        raise SystemExit("%s : ui.led_active_high manque ou n'est pas un booleen" % d["id"])
    if "led" in ui and ui["led"] not in rgb.values():
        raise SystemExit("%s : ui.led (%r) n'est aucun des canaux de ui.led_rgb" % (d["id"], ui["led"]))
    return LED_RGB_KINDS[kind], rgb, bright, ui["led_active_high"]


# Comment un module prepare par ISNO recoit le Wi-Fi du client (champ `onboarding`, facultatif).
ONBOARDING_TRANSPORTS = {"bluetooth"}


def onboarding(d):
    """Le nom de carte du module, ou None quand la carte ne declare pas de mise en reseau Bluetooth."""
    o = d.get("onboarding")
    if o is None:
        return None
    if not isinstance(o, dict) or o.get("transport") not in ONBOARDING_TRANSPORTS:
        raise SystemExit("%s : onboarding.transport attendu parmi %s" % (d["id"], ", ".join(sorted(ONBOARDING_TRANSPORTS))))
    name = o.get("card_name")
    # « PROV_ » + nom + « -XXXX » dans les 29 octets de l'annonce Bluetooth (card_code.h, CARD_NAME_MAX).
    if not isinstance(name, str) or not re.fullmatch(r"[A-Za-z0-9-]{1,19}", name):
        raise SystemExit("%s : onboarding.card_name doit faire 1 a 19 lettres, chiffres ou tirets, pas %r" % (d["id"], name))
    return name


def header(d):
    u = d.get("uart", {})
    ui = d.get("ui", {})
    leds = d.get("leds", {})
    if "tx" not in u or "rx" not in u:
        raise SystemExit("la carte %s ne declare pas d'UART (tx/rx) pour le poele" % d["id"])
    stop = _STOP.get(int(u.get("stop_bits", 2)))
    data = _DATA.get(int(u.get("data_bits", 8)))
    parity = _PARITY.get(str(u.get("parity", "none")).lower())
    if not (stop and data and parity):
        raise SystemExit("UART invalide dans %s (data/parity/stop)" % d["id"])
    led = ui.get("led", -1)
    rgb = led_rgb(d)
    if rgb is not None:
        # La LED simple de `ui.led` est l'un des canaux de la LED RGB : un seul pilote
        # possede ces broches, celui de la LED RGB. Elle n'est donc pas pilotee a part.
        led = -1
    L = [
        "/* ENGENDRE par tools/gen_board.py depuis boards/%s.json. Ne pas modifier. */" % d["id"],
        "#ifndef OPENXFLAME_BOARD_PINS_H",
        "#define OPENXFLAME_BOARD_PINS_H",
        "",
        '#define BOARD_NAME                  "%s"' % d.get("name", d["id"]),
        "/* Nom du produit, dit une fois : il fait le SSID du point d'acces et, en",
        " * minuscules, le nom mDNS <produit>-xxxx.local (main/mdns_name.h). */",
        '#define PRODUCT_NAME                "OpenXtraflame"',
        '#define AP_SSID_PREFIX              PRODUCT_NAME "_"',
        "/* Nom d'un module prepare par ISNO (main/card_code.h), vide sans mise en reseau Bluetooth. */",
        '#define BOARD_CARD_NAME             "%s"' % (onboarding(d) or ""),
        "",
        "/* UART vers le poele (bus Micronova). */",
        "#define STOVE_UART_NUM              UART_NUM_%d" % int(u.get("num", 1)),
        "#define STOVE_UART_TX_PIN           %s" % _gpio(u["tx"]),
        "#define STOVE_UART_RX_PIN           %s" % _gpio(u["rx"]),
        "#define STOVE_UART_BAUD             %d" % int(u.get("baud", 1200)),
        "#define STOVE_UART_DATA_BITS        %s" % data,
        "#define STOVE_UART_PARITY           %s" % parity,
        "#define STOVE_UART_STOP_BITS        %s" % stop,
        "",
        "/* Inversion RXD|TXD (montage d'origine : true). Absente = true, comme avant. */",
        "#define STOVE_UART_INVERT           %d" % (1 if u.get("invert", True) else 0),
        "/* Broche HAUTE pendant chaque emission (bloque la reception, facon ESPHome",
        " * micronova enable_rx_pin), BASSE sinon. -1 = absente. */",
        "#define STOVE_RX_ENABLE_PIN         %s" % _gpio(u.get("rx_enable_pin", -1)),
        "",
        "/* Broche tenue HAUTE au boot (GPIO22 de la carte d'origine). Absente = 22,",
        " * comme avant ; -1 = ne rien piloter. */",
        "#define STOVE_BUS_ENABLE_PIN        %s" % _gpio(u.get("bus_enable_pin", 22)),
        "",
        "/* LED d'etat unique (carte d'appoint). Une carte a LED RGB la laisse a -1 : son",
        " * canal est pilote par la LED RGB, et un seul pilote possede une broche. */",
        "#define STATUS_LED_ENABLED          %d" % (1 if isinstance(led, int) and led >= 0 else 0),
        "#define STATUS_LED_PIN              %s" % _gpio(led),
        "#define STATUS_LED_INVERTED         %d" % (0 if ui.get("led_active_high", True) else 1),
        "",
        "/* LED d'etat RGB (`ui.led_rgb`, Super v1.1), STATUS_LED_KIND_NONE quand absente.",
        " * La polarite vaut pour chaque canal ; la luminosite est un rapport cyclique, par",
        " * canal, en pourcentage. */",
        "#define STATUS_LED_KIND_NONE          0",
        "#define STATUS_LED_KIND_RGB_DISCRETE  1",
        "#define STATUS_LED_KIND_RGB_ADDRESSABLE 2",
        "#define STATUS_LED_PIN_DATA           %s" % _gpio(led_rgb_data(d)),
        "#define STATUS_LED_RGB_KIND           %s" % (rgb[0] if rgb else "STATUS_LED_KIND_NONE"),
    ]
    for c in LED_CHANNELS:
        L.append("#define %-29s %s" % ("STATUS_LED_PIN_" + c.upper(), _gpio(rgb[1][c] if rgb else -1)))
    for c in LED_CHANNELS:
        L.append("#define %-29s %d" % ("STATUS_LED_BRIGHTNESS_%s_PCT" % c.upper(), rgb[2][c] if rgb else 0))
    L += [
        "#define STATUS_LED_RGB_ACTIVE_HIGH    %d" % (1 if rgb and rgb[3] else 0),
        "",
        "/* Bouton de configuration. */",
        "#define CONFIG_BUTTON_ENABLED       %d" % (1 if isinstance(ui.get("button", -1), int) and ui.get("button", -1) >= 0 else 0),
        "#define CONFIG_BUTTON_PIN           %s" % _gpio(ui.get("button", -1)),
        "#define CONFIG_BUTTON_ACTIVE_LOW    %d" % (1 if ui.get("button_active_low", True) else 0),
        "",
        "/* LEDs par etat (carte Black Label d'origine), -1 quand absentes. */",
        "#define LED_POWER_PIN               %s" % _gpio(leds.get("power", -1)),
        "#define LED_BLE_PIN                 %s" % _gpio(leds.get("ble", -1)),
        "#define LED_WIFI_PIN                %s" % _gpio(leds.get("wifi", -1)),
        "#define LED_SERVER_PIN              %s" % _gpio(leds.get("server", -1)),
        "#define LED_ACTIVE_HIGH             %d" % (1 if leds.get("active_high", True) else 0),
        "",
        "/* Identite de la carte pour la mise a jour : l'id de boards/<carte>.json, et",
        " * l'image publiee pour ELLE. Rien ne la deduit d'un profil : une carte d'appoint",
        " * a un autre brochage que sa voisine, l'image de l'une ne parle pas au poele de",
        " * l'autre. */",
        '#define TARGET_NAME                 "%s"' % d["id"],
        '#define OTA_ASSET_NAME              "%s"' % ota_asset(d),
        "",
        "#endif",
    ]
    return "\n".join(L) + "\n"


_ASSETS = {
    "ota": lambda d: [ota_asset(d)],
    "full": lambda d: [full_asset(d)],
    "legacy": legacy_ota_assets,
}

if __name__ == "__main__":
    # --asset ota|full|legacy boards/<carte>.json : le ou les noms de fichier de la
    # carte dans une version, un par ligne (scripts/release.sh).
    if len(sys.argv) == 4 and sys.argv[1] == "--asset" and sys.argv[2] in _ASSETS:
        for name in _ASSETS[sys.argv[2]](load(sys.argv[3])):
            print(name)
        sys.exit(0)
    if len(sys.argv) != 3:
        raise SystemExit(__doc__)
    d = load(sys.argv[1])
    text = header(d)
    try:
        if open(sys.argv[2], encoding="utf-8").read() == text:
            sys.exit(0)  # inchange : ne pas toucher au fichier, sinon tout recompile
    except FileNotFoundError:
        pass
    open(sys.argv[2], "w", encoding="utf-8").write(text)
