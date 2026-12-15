#!/usr/bin/env python3
"""Refuse toute copie d'isno-ui (le sous-module ui/shared) dans ui/src, et tout chemin qui le contourne.

Les composants generiques (Op*.vue, IconSprite...), la charte (styles/) et la couche HTTP vivent dans isno-ui,
consomme en sous-module : l'interface les importe par les imports #isno-ui (champ imports de ui/package.json). Un
fichier de ui/src qui porte le nom d'un composant ou d'une feuille de style d'isno-ui en est une copie, qui
divergerait en silence. Un import relatif vers ui/shared (« ../shared/src/... ») contourne le champ imports : il
casse au premier deplacement d'isno-ui, et cache la dependance.

    tools/isno_ui_paths.py --check    n'ecrit rien, echoue s'il reste une copie ou un chemin relatif (CI)

La liste des noms n'est pas recopiee ici, elle se lit dans le sous-module : un composant ajoute a isno-ui est
couvert sans rien changer.
"""
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
UI_SRC = ROOT / "ui" / "src"
SHARED_SRC = ROOT / "ui" / "shared" / "src"

# Les dossiers d'isno-ui dont chaque fichier est la seule definition.
SHARED_DIRS = ["components", "styles"]
# Un import relatif qui entre dans ui/shared au lieu de passer par #isno-ui.
RELATIVE_SHARED = re.compile(r"""(['"])(?:\./|(?:\.\./)+)shared/""")


def shared_names() -> set[str]:
    names = set()
    for d in SHARED_DIRS:
        folder = SHARED_SRC / d
        if not folder.is_dir():
            # Sans le sous-module, la liste serait vide et le controle passerait sans rien regarder.
            raise SystemExit(f"isno_ui_paths.py : {folder.relative_to(ROOT)} absent. "
                             "Recuperer le sous-module : git submodule update --init ui/shared")
        names.update(p.name for p in folder.iterdir() if p.is_file())
    if not names:
        raise SystemExit("isno_ui_paths.py : isno-ui ne declare aucun composant, le controle ne regarderait rien")
    return names


def main() -> int:
    if sys.argv[1:] != ["--check"]:
        print(__doc__, file=sys.stderr)
        return 2
    names = shared_names()
    sources = sorted(p for p in UI_SRC.rglob("*") if p.is_file())
    copies = [p for p in sources if p.name in names]
    relative = [(p, n) for p in sources if p.suffix in (".ts", ".vue")
                for n, line in enumerate(p.read_text(encoding="utf-8").splitlines(), 1) if RELATIVE_SHARED.search(line)]
    for p in copies:
        print(f"copie d'isno-ui a supprimer : {p.relative_to(ROOT)}")
    for p, n in relative:
        print(f"chemin relatif vers ui/shared, passer par #isno-ui : {p.relative_to(ROOT)}:{n}")
    if copies or relative:
        print("isno_ui_paths.py : isno-ui se consomme par les imports #isno-ui, sans copie", file=sys.stderr)
        return 1
    print(f"aucune copie d'isno-ui dans ui/src ({len(sources)} fichiers, {len(names)} noms d'isno-ui)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
