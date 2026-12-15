#!/usr/bin/env python3
"""Refuse toute boite du navigateur (alert, confirm, prompt) dans l'interface du module.

Pourquoi : ces boites sortent du style de l'interface, et certains navigateurs integres les bloquent sans un mot
(confirm rend alors false : le bouton ne fait plus rien). L'interface confirme dans la page (ask et OpConfirm,
d'isno-ui), et informe par toast().

Usage : check_web_dialogs.py [dossier...]   (par defaut ui/src et ui/shared/src)

ui/shared est isno-ui, le sous-module des composants communs : le module le sert comme le reste. Un dossier absent
(sous-module non recupere) est une erreur : le controle ne doit pas passer sans avoir rien lu.
"""
import pathlib
import re
import sys

DIALOG_CALL = re.compile(r"\b(?:window\.)?(alert|confirm|prompt)\s*\(")
SUFFIXES = {".js", ".ts", ".vue", ".html"}

roots = [pathlib.Path(a) for a in sys.argv[1:]] or [pathlib.Path(d) for d in ("ui/src", "ui/shared/src")]
missing = [str(r) for r in roots if not r.is_dir()]
if missing:
    print(f"check_web_dialogs.py : dossier absent, {', '.join(missing)} (sous-module ui/shared non recupere ?)")
    sys.exit(1)
found, seen = [], 0
for root in roots:
    for f in sorted(p for p in root.rglob("*") if p.suffix in SUFFIXES and "node_modules" not in p.parts):
        seen += 1
        for n, line in enumerate(f.read_text(encoding="utf-8").splitlines(), 1):
            if DIALOG_CALL.search(line):
                found.append(f"{f}:{n}: {line.strip()}")
if found:
    print("Boite du navigateur interdite, confirmer dans la page (ask) ou toast() :")
    print("\n".join(found))
    sys.exit(1)
if seen == 0:
    print(f"check_web_dialogs.py : aucun fichier lu dans {' et '.join(map(str, roots))}")
    sys.exit(1)
print(f"aucune boite du navigateur dans {' et '.join(map(str, roots))} ({seen} fichiers)")
