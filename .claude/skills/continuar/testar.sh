#!/bin/bash
# Testes no computador. Sem nomes: todos os que o CI corre.
R=$(cd "$(dirname "$0")/../../.." && pwd); O=${TMPDIR:-/tmp}/studio_testes; mkdir -p "$O"; cd "$R/app/src/main/cpp" || exit 1
if [ "$1" = gpu ]; then
  g++ -std=c++17 -O1 -pthread -I. -Itests tests/studio_gpu_test.cpp -lEGL -lGLESv2 -o "$O/gpu" && EGL_PLATFORM=surfaceless "$O/gpu" | tail -3; exit
fi
um() { n=$1; if g++ -std=c++17 -O1 -Wall -Wextra -pthread -I. -Itests "tests/$n.cpp" -o "$O/$n" >"$O/$n.log" 2>&1 && timeout 200 "$O/$n" >>"$O/$n.log" 2>&1; then echo "OK $n"; else echo "FALHA $n: $(tail -3 "$O/$n.log")"; fi; }
export -f um; export O
if [ $# -gt 0 ]; then printf 'studio_%s_test\n' "$@"; else grep -oE 'studio_[a-z0-9]+_test' "$R/app/build.gradle.kts" | sort -u; fi | xargs -P4 -I{} bash -c 'um {}'
