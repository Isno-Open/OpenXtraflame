#!/bin/sh
# Essais du firmware qui tournent sur l'ordinateur (code sans ESP-IDF).
# Usage : sh firmware/test/run.sh   (depuis la racine du dépôt ; gcc ou cc requis)
set -eu
here=$(cd "$(dirname "$0")" && pwd)
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
${CC:-cc} -std=c11 -Wall -Wextra -Werror -I"$here/../main" \
    "$here/test_stove_command.c" "$here/../main/stove_command.c" -o "$out/test_stove_command"
"$out/test_stove_command"
