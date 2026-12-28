#!/usr/bin/env bash
# Folha de amostras: amostra.sh <app/src/main/cpp> <saida.png> <id> [id ...]
# COR=ff7a18 muda a cor. Precisa de libegl-dev, libgles-dev, libegl-mesa0 e libgl1-mesa-dri.
set -euo pipefail
[ $# -ge 3 ] || { echo "uso: amostra.sh <pasta cpp> <saida.png> <id> [id ...]"; exit 2; }
here=$(cd "$(dirname "$0")" && pwd); cpp=$1; out=$2; shift 2
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
g++ -std=c++17 -O1 -w -pthread -I"$cpp" "$here/amostra.cpp" -lEGL -lGLESv2 -o "$tmp/amostra"
EGL_PLATFORM=surfaceless "$tmp/amostra" "$tmp/a.ppm" "$@"
python3 -c 'import sys; from PIL import Image; Image.open(sys.argv[1]).save(sys.argv[2])' "$tmp/a.ppm" "$out" 2>/dev/null || convert "$tmp/a.ppm" "$out"
echo "$out"
