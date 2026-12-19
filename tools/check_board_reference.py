#!/usr/bin/env python3
"""Refuse qu'une copie de declaration de carte diverge de son original fige.

    python3 tools/check_board_reference.py                 toutes les cartes qui ont un original
    python3 tools/check_board_reference.py boards/x.json   une carte (gen_board.py l'appelle ainsi)
    python3 tools/check_board_reference.py --upstream      compare aussi l'original fige au
                                                           proprietaire d'aujourd'hui (gh)

Une configuration n'existe qu'a un seul endroit. Celle de la Super appartient au
launcher, dont le depot est prive : la CI d'ici ne peut pas la lire. Elle vit donc en
deux exemplaires, et ce controle est ce qui empeche les deux de diverger :

  boards/reference/<carte>.json         l'original, fige, octet pour octet ;
  boards/reference/<carte>.source.json  son depot, son chemin, son commit, son empreinte,
                                        et les cles propres a ce firmware (local_keys) ;
  boards/<carte>.json                   la copie que le firmware lit.

Verifie : l'empreinte de l'original (il ne se retouche pas a la main), puis chaque cle
de l'original, a toute profondeur, egale dans la copie (les cles `_...`, des
commentaires, exceptees), et aucune cle de plus dans la copie hors local_keys.
"""
import hashlib
import json
import os
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
REF_DIR = os.path.join(ROOT, "boards", "reference")


def _leaves(node, prefix=""):
    """Chemin pointe vers valeur de chaque feuille, commentaires `_...` exceptes. Une
    liste est une feuille : son ordre compte (les plages de bandes, les radios)."""
    out = {}
    if isinstance(node, dict):
        for k, v in node.items():
            if k.startswith("_"):
                continue
            out.update(_leaves(v, f"{prefix}{k}."))
        if not out and prefix:
            out[prefix[:-1]] = {}
        return out
    out[prefix[:-1]] = node
    return out


def manifest_for(board_id):
    path = os.path.join(REF_DIR, board_id + ".source.json")
    return (json.load(open(path, encoding="utf-8")), path) if os.path.exists(path) else (None, path)


def check(copy_path):
    """Liste des divergences de la copie, vide si elle dit la meme chose que l'original.
    Une carte sans original fige n'a rien a comparer : liste vide."""
    board_id = os.path.splitext(os.path.basename(copy_path))[0]
    man, man_path = manifest_for(board_id)
    if man is None:
        return []
    errs = []
    ref_path = os.path.join(REF_DIR, board_id + ".json")
    raw = open(ref_path, "rb").read()
    digest = hashlib.sha256(raw).hexdigest()
    if digest != man["sha256"]:
        errs.append(f"{os.path.relpath(ref_path, ROOT)} : empreinte {digest}, le manifeste dit "
                    f"{man['sha256']} (l'original fige a ete retouche)")
    ref = _leaves(json.loads(raw))
    copy = _leaves(json.load(open(copy_path, encoding="utf-8")))
    local = set(man.get("local_keys", []))
    for key, want in sorted(ref.items()):
        if key not in copy:
            errs.append(f"{key} : absent de la copie, l'original dit {json.dumps(want, ensure_ascii=False)}")
        elif copy[key] != want:
            errs.append(f"{key} : la copie dit {json.dumps(copy[key], ensure_ascii=False)}, "
                        f"l'original {json.dumps(want, ensure_ascii=False)}")
    for key in sorted(set(copy) - set(ref)):
        if key not in local:
            errs.append(f"{key} : absent de l'original, et pas dans local_keys de "
                        f"{os.path.relpath(man_path, ROOT)}")
    for key in sorted(local & set(ref)):
        errs.append(f"{key} : dans local_keys alors que l'original le declare")
    return [f"{os.path.relpath(copy_path, ROOT)} diverge de {man['repo']}@{man['commit'][:8]} : {e}"
            for e in errs]


def upstream(board_id):
    """L'original fige face au proprietaire d'aujourd'hui (branche par defaut)."""
    man, _ = manifest_for(board_id)
    blob = subprocess.run(["gh", "api", "-H", "Accept: application/vnd.github.raw",
                           f"repos/{man['repo']}/contents/{man['path']}"],
                          check=True, capture_output=True).stdout
    if hashlib.sha256(blob).hexdigest() == man["sha256"]:
        print(f"{board_id} : l'original fige est celui de {man['repo']} aujourd'hui")
        return True
    print(f"{board_id} : {man['repo']} a change {man['path']} depuis {man['commit'][:8]} ; "
          "recopier l'original, puis la copie")
    return False


if __name__ == "__main__":
    args = sys.argv[1:]
    up = "--upstream" in args
    args = [a for a in args if a != "--upstream"]
    if not args:
        args = [os.path.join(ROOT, "boards", f[:-len(".source.json")] + ".json")
                for f in sorted(os.listdir(REF_DIR)) if f.endswith(".source.json")]
        if not args:
            raise SystemExit("aucun original fige dans boards/reference/")
    errors = []
    for a in args:
        errors += check(a)
    for e in errors:
        print("ECHEC : " + e)
    ok = not errors
    if up:
        for a in args:
            ok = upstream(os.path.splitext(os.path.basename(a))[0]) and ok
    if not errors:
        print("copies de declaration : identiques a leur original fige (%d)" % len(args))
    sys.exit(0 if ok else 1)
