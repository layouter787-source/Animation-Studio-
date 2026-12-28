#!/bin/bash
# Espera pelo CI do commit atual e traz o APK assinado para a pasta dada.
D=${1:-.}; mkdir -p "$D"; H=$(git rev-parse HEAD)
for _ in $(seq 100); do
  r=$(gh run list -c "$H" --json databaseId,status,conclusion -q '.[0]|"\(.databaseId) \(.status) \(.conclusion)"' 2>/dev/null)
  case "$r" in *completed*) break;; esac; sleep 20
done
echo "$r"; id=${r%% *}
case "$r" in *success*) T=$(mktemp -d); gh run download "$id" -n animation-studio-release-apk-signed -D "$T" && cp "$(find "$T" -name '*.apk' | head -1)" "$D/AnimationStudio-${H:0:7}.apk" && ls "$D/AnimationStudio-${H:0:7}.apk";; esac
