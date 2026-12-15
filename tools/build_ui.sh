#!/bin/sh
# Construit l'interface web du module (ui/, Vue 3 + Vite) dans ui/dist : index.html, app.js et style.css, que
# firmware/main/CMakeLists.txt compresse (tools/gzip_web.py) et embarque. A lancer avant idf.py, et apres chaque
# modification de ui/.
#
#   tools/build_ui.sh
#
# Prend npm s'il est installe (Node 22.22.2 ou plus recent ; la CI prend la meme version que l'image ci-dessous),
# sinon Docker avec l'image figee ci-dessous : rien a installer sur le poste. Les versions des paquets sont figees par ui/package-lock.json (npm ci).
set -e
NODE_IMAGE=node:26.15.0-alpine
cd "$(dirname "$0")/.."
# Les composants communs (isno-ui) sont un sous-module git : un clone sans --recurse-submodules ne les a pas.
if [ ! -f ui/shared/src/kinds.ts ]; then
  echo "build_ui.sh : ui/shared (isno-ui) est vide. Recuperer le sous-module : git submodule update --init ui/shared" >&2
  exit 1
fi
# Present ne suffit pas : un sous-module reste sur un ancien commit apres un git pull ou un changement de branche,
# et l'interface se construit alors sans erreur avec d'autres composants que ceux que le depot epingle.
# git submodule status ecrit un espace en tete quand le commit est le bon, + quand il differe, - quand il manque,
# U en cas de conflit : tout ce qui n'est pas l'espace est refuse. Hors d'un depot git (archive), rien a comparer.
if command -v git >/dev/null 2>&1 && git rev-parse --git-dir >/dev/null 2>&1; then
  shared_status="$(git submodule status ui/shared)"
  case "$shared_status" in
    " "*) ;;
    *)
      echo "build_ui.sh : ui/shared (isno-ui) n'est pas au commit que le depot epingle ($shared_status)." >&2
      echo "Le remettre au bon commit : git submodule update --init ui/shared" >&2
      exit 1
      ;;
  esac
fi
if command -v npm >/dev/null 2>&1; then
  (cd ui && npm ci --no-audit --no-fund && npm run build)
elif command -v docker >/dev/null 2>&1; then
  # Tout le depot est monte : ui/shared (isno-ui) est lu a cote de ui/src.
  docker run --rm -u "$(id -u):$(id -g)" -e HOME=/tmp -v "$PWD":/repo -w /repo/ui "$NODE_IMAGE" \
    sh -c "npm ci --no-audit --no-fund && npm run build"
else
  echo "build_ui.sh : ni npm ni Docker. Installe Node (https://nodejs.org) ou Docker, puis relance." >&2
  exit 1
fi
echo "Interface construite dans ui/dist :"
ls -l ui/dist
