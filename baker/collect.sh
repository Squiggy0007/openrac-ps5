#!/bin/bash
# Prints what OpenRAC's enhanced baker is linked from, one absolute path a line, its main() renamed to openrac_baker_main.
# SPDX-License-Identifier: GPL-3.0-or-later       usage: collect.sh BUILD_DIR [GAME_BUILD_DIR]
# First builds what is missing (JOBS: how many at once). GAME_BUILD_DIR: a build of the same sources and flags; its libraries are taken where it has them,
# but for the two that are built differently with the baker on.
set -euo pipefail
B="$(cd "$1" && pwd)"; G="${2:-}"; cd "$B"; TARGET=openrac-enhanced-baker
mapfile -t IN < <(ninja -t commands "$TARGET" | tail -1 | tr ' ' '\n' | grep -E '\.(o|a)$')
[[ ${#IN[@]} -gt 0 ]] || { echo "no link line for $TARGET: configure with -DOPENRAC_PROBE_BAKER=ON" >&2; exit 1; }
OWN=(); for i in "${!IN[@]}"; do f="${IN[$i]}"; [[ "$f" == /* ]] && continue; if [[ -n "$G" && "$f" == *.a && "$f" != *astc_codec.a && "$f" != *openrac_lighting.a && -f "$G/$f" ]]; then IN[$i]="$G/$f"; else OWN+=("$f"); fi; done
ninja ${JOBS:+-j "$JOBS"} "${OWN[@]}" >&2
declare -A SEEN; mkdir -p "$B/$TARGET.ps5"
for f in "${IN[@]}"; do
  [[ -z "${SEEN[$f]:-}" ]] || continue; SEEN[$f]=1
  case "$f" in
    */tools/baker/main.cpp.o) "${LLVM_OBJCOPY:-llvm-objcopy}" --redefine-sym main=openrac_baker_main "$f" "$TARGET.ps5/main.o"; echo "$B/$TARGET.ps5/main.o" ;;
    /*) echo "$f" ;;
    *) echo "$B/$f" ;;
  esac
done
