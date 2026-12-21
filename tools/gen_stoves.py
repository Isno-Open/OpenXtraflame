#!/usr/bin/env python3
"""Engendre la table des types de poele depuis stoves/*.json.

    python3 tools/gen_stoves.py --c <dossier>   en-tetes C du firmware (appele par CMake)
    python3 tools/gen_stoves.py --doc           recrit les tableaux engendres de docs/REGISTRES.md
    python3 tools/gen_stoves.py --check         valide chaque type contre le schema, et refuse
                                                une documentation qui ne correspond plus aux types

Un type de poele se declare dans stoves/<id>.json, valide par stoves/stove.schema.json, comme
une carte dans boards/<carte>.json. Le firmware ne lit pas de JSON : la table C est engendree a
la configuration, dans le dossier de construction, et rien d'engendre n'est commis. Les tableaux
de docs/REGISTRES.md sont engendres aussi, entre deux marqueurs, et commis : --check echoue des
qu'ils different de ce que les fichiers declarent.

Le schema est aussi le vocabulaire : l'ordre des registres de black_label est celui de la table
Addrs_dyn du module Black Label, `description` donne le sens d'une constante, `x-field` le champ
de stove_map_t qui recoit la valeur, `x-bounds` les deux champs qui recoivent les bornes. Ni ce
fichier ni le C ne recopient cette liste.
"""
import json
import os
import re
import sys

sys.dont_write_bytecode = True

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
STOVES = os.path.join(ROOT, "stoves")
SCHEMA = os.path.join(STOVES, "stove.schema.json")
DOC = os.path.join(ROOT, "docs", "REGISTRES.md")

# Plage RAM que le firmware lit et ecrit (mn_ram_addr_t) ; au-dela, un registre de la table
# doit etre declare `firmware.unread`, il n'est pas ecarte en silence.
RAM_LAST = 0xFF
# Adresses EEPROM Extraflame : banque 0 jusqu'a 0xFF, banque 1 de 0x100 a 0x1FF.
EEPROM_LAST = 0x1FF


def fail(msg):
    raise SystemExit("gen_stoves.py : " + msg)


def hexval(s):
    return int(s, 16)


def load_schema():
    return json.load(open(SCHEMA, encoding="utf-8"))


def vocabulary(schema):
    """Les registres et constantes de black_label, dans l'ordre de la table, et les champs C."""
    bl = schema["properties"]["black_label"]["properties"]
    voc = {k: bl[k]["properties"] for k in ("eeprom", "ram", "constants")}
    fw = schema["properties"]["firmware"]["properties"]
    # Un champ C par registre dans une section ; entre sections (black_label et firmware), un type
    # ne peut pas renseigner deux fois le meme champ, ce que c_entry refuse.
    for part, props in list(voc.items()) + [("firmware", fw)]:
        seen = {}
        for name, p in props.items():
            for f in [p.get("x-field")] + list(p.get("x-bounds", [])):
                if f is None:
                    continue
                if f in seen:
                    fail("le schema donne le champ %s a %s et a %s" % (f, seen[f], name))
                seen[f] = name
    return voc, fw


def statuses(schema):
    """Les statuts d'un type, dans l'ordre du schema : l'enum C en suit l'ordre."""
    return [o["const"] for o in schema["properties"]["status"]["oneOf"]]


def switching_methods(schema):
    return [o["properties"]["method"]["const"] for o in schema["properties"]["switching"]["oneOf"]]


def c_enum(prefix, value):
    return prefix + value.upper()


def validate(schema, d, path):
    """Validation par le schema (jsonschema). Exigee par --check ; a la construction, le Python
    d'ESP-IDF n'a pas jsonschema, la CI valide donc avant chaque construction."""
    try:
        import jsonschema  # noqa: E402  (absent du Python d'ESP-IDF : seulement ici)
    except ImportError:
        fail("la validation par le schema exige jsonschema (pip install jsonschema)")
    errs = sorted(jsonschema.Draft202012Validator(schema).iter_errors(d), key=lambda e: list(e.absolute_path))
    if errs:
        fail("%s ne suit pas le schema :\n%s" % (path, "\n".join(
            "  %s : %s" % ("/".join(str(x) for x in e.absolute_path) or "(racine)", e.message) for e in errs)))


def load(schema, with_schema):
    """Les types declares, ranges par numero, et controles sur ce que le schema ne dit pas."""
    types = []
    for f in sorted(os.listdir(STOVES)):
        if not f.endswith(".json") or f == os.path.basename(SCHEMA):
            continue
        path = os.path.join(STOVES, f)
        d = json.load(open(path, encoding="utf-8"))
        if with_schema:
            validate(schema, d, path)
        if d.get("id") != f[:-5]:
            fail("%s declare l'id %r : il doit etre %r, le nom du fichier" % (path, d.get("id"), f[:-5]))
        types.append(d)
    if not types:
        fail("aucun type de poele dans stoves/")
    types.sort(key=lambda d: d["number"])
    for key in ("number", "name"):
        vals = [d[key] for d in types]
        dup = sorted({v for v in vals if vals.count(v) > 1}, key=str)
        if dup:
            fail("%s en double dans stoves/ : %s" % (key, dup))
    # Le firmware teste un type par sa plage (stove_map_type_valid) : les numeros se suivent.
    nums = [d["number"] for d in types]
    if nums != list(range(1, len(nums) + 1)):
        fail("les numeros des types doivent se suivre depuis 1, sans trou : %s" % nums)
    voc, _ = vocabulary(schema)
    for d in types:
        check_type(d, voc)
    return types


def managed_switching(d, voc):
    """Registre, valeur d'allumage et d'extinction du bloc Black Label, nommes par x-switching."""
    roles = {p["x-switching"]: name for name, p in voc["ram"].items() if "x-switching" in p}
    ram = d["black_label"]["ram"]
    missing = [roles[r] for r in ("register", "on", "off") if roles[r] not in ram]
    if missing:
        fail("%s : allumage managed_register sans %s dans black_label.ram" % (d["id"], ", ".join(missing)))
    return {r: ram[roles[r]] for r in ("register", "on", "off")}


def check_type(d, voc):
    sw = d["switching"]
    if sw["method"] == "managed_register":
        if not d.get("black_label"):
            fail("%s : allumage managed_register sans bloc black_label" % d["id"])
        if hexval(managed_switching(d, voc)["register"]) > RAM_LAST:
            fail("%s : registre de commande hors de la plage RAM" % d["id"])
    elif sw["on"] == sw["off"]:
        fail("%s : allumer et eteindre ecrivent la meme valeur" % d["id"])
    bl = d.get("black_label")
    unread = d.get("firmware", {}).get("unread", {})
    for name in unread:
        if not bl or name not in bl["ram"]:
            fail("%s : firmware.unread nomme %s, absent de black_label.ram" % (d["id"], name))
        if hexval(bl["ram"][name]) <= RAM_LAST:
            fail("%s : %s est lisible (%s), firmware.unread ne s'applique qu'au-dela de 0x%02X"
                 % (d["id"], name, bl["ram"][name], RAM_LAST))
    if not bl:
        return
    for name, addr in bl["ram"].items():
        if hexval(addr) > RAM_LAST and "x-field" in voc["ram"][name] and name not in unread:
            fail("%s : %s = %s est hors de la plage RAM lue (0x00 a 0x%02X) : le declarer dans firmware.unread"
                 % (d["id"], name, addr, RAM_LAST))
    for name, reg in bl["eeprom"].items():
        if hexval(reg["addr"]) > EEPROM_LAST:
            fail("%s : %s = %s hors des deux banques EEPROM" % (d["id"], name, reg["addr"]))
        if "min" in reg and reg["min"] > reg["max"]:
            fail("%s : %s a une borne minimale au-dessus de la maximale" % (d["id"], name))


# --- En-tetes C ---------------------------------------------------------------------------

def c_string(s):
    return '"%s"' % s.replace("\\", "\\\\").replace('"', '\\"')


def c_entry(d, voc, fw_voc):
    """Les initialiseurs d'un type : seulement les champs renseignes, le reste vaut 0 (SM_NA)."""
    fields = [("name", c_string(d["name"]))]
    models = d["models"]
    fields.append(("models", "MODELS(%s)" % ", ".join(c_string(m) for m in models) if models else "NO_MODELS"))
    fields.append(("status", c_enum("STOVE_STATUS_", d["status"])))
    if d["status"] == "verified":
        fields.append(("verified", "true"))
    sw = d["switching"]
    if sw["method"] == "managed_register":
        m = managed_switching(d, voc)
        reg, on, off = m["register"], m["on"], m["off"]
    else:
        # Le registre d'etat est celui que le firmware lit (STOVE_REG_STATE) : pas d'autre adresse.
        reg, on, off = "STOVE_REG_STATE", sw["on"], sw["off"]
    fields.append(("switching", "{ .method = %s, .reg = %s, .on = %s, .off = %s }"
                   % (c_enum("STOVE_SWITCH_", sw["method"]), reg, on, off)))
    bl = d.get("black_label")
    unread = d.get("firmware", {}).get("unread", {})
    if bl:
        for name, reg in bl["eeprom"].items():
            p = voc["eeprom"][name]
            if "x-field" in p:
                fields.append((p["x-field"], "E(%s)" % reg["addr"]))
            if "x-bounds" in p and "min" in reg:
                fields.append((p["x-bounds"][0], str(reg["min"])))
                fields.append((p["x-bounds"][1], str(reg["max"])))
        for name, addr in bl["ram"].items():
            p = voc["ram"][name]
            if "x-field" in p and name not in unread:
                fields.append((p["x-field"], addr))
        for name, val in bl["constants"].items():
            p = voc["constants"][name]
            if "x-field" in p and hexval(val) != 0:
                fields.append((p["x-field"], val))
    for name, val in d.get("firmware", {}).items():
        p = fw_voc[name]
        if "x-field" not in p:
            continue
        if isinstance(val, bool):
            if val:
                fields.append((p["x-field"], "true"))
        elif p.get("x-kind") == "eeprom":
            fields.append((p["x-field"], "E(%s)" % val))
        else:
            fields.append((p["x-field"], str(val)))
    names = [f for f, _ in fields]
    dup = sorted({f for f in names if names.count(f) > 1})
    if dup:
        fail("%s renseigne deux fois %s (black_label et firmware)" % (d["id"], ", ".join(dup)))
    lines = ["    [STOVE_TYPE_%s] = {" % d["name"]]
    lines += ["        .%s = %s," % kv for kv in fields]
    lines.append("    },")
    return lines


def c_headers(types, schema):
    voc, fw_voc = vocabulary(schema)
    banner = "/* ENGENDRE par tools/gen_stoves.py depuis stoves/<id>.json. Ne pas modifier. */"
    t = [banner, "#pragma once", "",
         "/* Types de poele, numerotes comme dans stoves/<id>.json (`number`) : ce numero est",
         " * enregistre dans la configuration et rendu par l'API, il ne change jamais. */",
         "typedef enum {",
         "    STOVE_TYPE_UNKNOWN = 0,"]
    t += ["    STOVE_TYPE_%s = %d, /* %s, stoves/%s.json */" % (d["name"], d["number"], d["brand"], d["id"]) for d in types]
    t += ["} stove_type_t;", "",
          "/* Ce qui fonde les adresses d'un type (`status` de stove.schema.json, meme ordre). */",
          "typedef enum {"]
    t += ["    %s = %d," % (c_enum("STOVE_STATUS_", v), i) for i, v in enumerate(statuses(schema))]
    t += ["} stove_status_t;", "",
          "#define STOVE_STATUS_COUNT %d" % len(statuses(schema)), "",
          "#define STOVE_TYPE_FIRST      STOVE_TYPE_%s" % types[0]["name"],
          "#define STOVE_TYPE_LAST       STOVE_TYPE_%s" % types[-1]["name"],
          "#define STOVE_TYPE_TABLE_SIZE %d" % (types[-1]["number"] + 1), ""]
    m = [banner,
         "/* Inclus par stove_map.c seulement, apres E(), MODELS(), NO_MODELS et stove_command.h. */",
         "/* Le statut tel que l'API le rend : la valeur du schema, pas un nom recopie. */",
         "static const char *const STATUS_NAMES[STOVE_STATUS_COUNT] = {"]
    m += ["    [%s] = %s," % (c_enum("STOVE_STATUS_", v), c_string(v)) for v in statuses(schema)]
    m += ["};", "",
         "static const stove_map_t MAPS[STOVE_TYPE_TABLE_SIZE] = {"]
    for d in types:
        m += c_entry(d, voc, fw_voc)
    m += ["};", ""]
    return {"stove_types.h": "\n".join(t), "stove_table.h": "\n".join(m)}


# --- Documentation ----------------------------------------------------------------------

def doc_tables(types, schema):
    """Les quatre tableaux de docs/REGISTRES.md, pour les types qui ont un bloc Black Label."""
    voc, _ = vocabulary(schema)
    bl_types = [d for d in types if d.get("black_label")]
    # Les colonnes portent le nom du type sans le prefixe commun (STOVE_TYPE_I_* d'Extraflame).
    prefix = os.path.commonprefix([d["name"] for d in bl_types])
    prefix = prefix[:prefix.rfind("_") + 1]
    cols = [d["name"][len(prefix):] for d in bl_types]

    def row(cells):
        return "| " + " | ".join(cells) + " |"

    def sep(n):
        return "|" + "---|" * n

    def short(name):
        s = name[len("EEPROM_"):] if name.startswith("EEPROM_") else name
        return s[:-len("_ADDR")] if s.endswith("_ADDR") else s

    def bound(d, name):
        reg = d["black_label"]["eeprom"].get(name)
        return "%d à %d" % (reg["min"], reg["max"]) if reg and "min" in reg else ""

    out = {}
    lines = [row(["Registre"] + cols), sep(len(cols) + 1)]
    for name in voc["eeprom"]:
        cells = [bound(d, name) for d in bl_types]
        if any(cells):
            lines.append(row(["`%s`" % short(name)] + cells))
    out["bounds"] = lines

    lines = [row(["Constante", "Sens"] + cols), sep(len(cols) + 2)]
    for name, p in voc["constants"].items():
        lines.append(row(["`%s`" % name, p["description"]] + [d["black_label"]["constants"][name][2:] for d in bl_types]))
    out["constants"] = lines

    lines = [row(["#", "Nom Extraflame"] + cols), sep(len(cols) + 2)]
    for i, name in enumerate(voc["eeprom"]):
        lines.append(row([str(i), "`%s`" % name] + [d["black_label"]["eeprom"].get(name, {}).get("addr", "") for d in bl_types]))
    out["eeprom"] = lines

    lines = [row(["#", "Nom Extraflame"] + cols), sep(len(cols) + 2)]
    for i, name in enumerate(voc["ram"], start=len(voc["eeprom"])):
        lines.append(row([str(i), "`%s`" % name] + [d["black_label"]["ram"].get(name, "") for d in bl_types]))
    out["ram"] = lines
    return out


def begin_marker(key):
    return "<!-- gen_stoves %s : tableau engendré par tools/gen_stoves.py depuis stoves/*.json, ne pas le modifier à la main -->" % key


def end_marker(key):
    return "<!-- /gen_stoves %s -->" % key


def render_doc(text, tables):
    for key, lines in tables.items():
        b, e = begin_marker(key), end_marker(key)
        if text.count(b) != 1 or text.count(e) != 1:
            fail("docs/REGISTRES.md doit porter une fois chacun les marqueurs du tableau %r" % key)
        head, rest = text.split(b, 1)
        _, tail = rest.split(e, 1)
        text = head + b + "\n" + "\n".join(lines) + "\n" + e + tail
    return text


def write_if_changed(path, text):
    try:
        if open(path, encoding="utf-8").read() == text:
            return  # inchange : ne pas toucher au fichier, sinon tout recompile
    except FileNotFoundError:
        pass
    open(path, "w", encoding="utf-8").write(text)


def main(argv):
    schema = load_schema()
    if len(argv) == 2 and argv[0] == "--c":
        types = load(schema, with_schema=False)
        os.makedirs(argv[1], exist_ok=True)
        for name, text in c_headers(types, schema).items():
            write_if_changed(os.path.join(argv[1], name), text)
        return
    if argv == ["--doc"]:
        types = load(schema, with_schema=True)
        write_if_changed(DOC, render_doc(open(DOC, encoding="utf-8").read(), doc_tables(types, schema)))
        return
    if argv == ["--check"]:
        types = load(schema, with_schema=True)
        c_headers(types, schema)
        current = open(DOC, encoding="utf-8").read()
        if render_doc(current, doc_tables(types, schema)) != current:
            fail("docs/REGISTRES.md ne correspond plus a stoves/*.json : lancer python3 tools/gen_stoves.py --doc")
        print("gen_stoves.py : %d types valides, docs/REGISTRES.md a jour" % len(types))
        return
    raise SystemExit(__doc__)


if __name__ == "__main__":
    main(sys.argv[1:])
