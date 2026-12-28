#!/bin/bash
# Builds Embree for the PS5, with the options OpenRAC's tools/build_port.py uses. SPDX-License-Identifier: GPL-3.0-or-later
# usage: embree.sh OPENRAC_DIR OUT_DIR      (OUT_DIR/install/... is the embree_DIR it prints last)
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"; O="$(cd "$1" && pwd)"; mkdir -p "$2"; OUT="$(cd "$2" && pwd)"; . "$HERE/../ps5/env.sh"
read -r VERSION URL SHA < <(cd "$O/tools" && python3 -c "import build_port as b; print(b.EMBREE_VERSION, b.EMBREE_URL, b.EMBREE_SHA256)")
if [[ ! -f "$OUT/src/CMakeLists.txt" ]]; then
  curl -fsSL -o "$OUT/embree.tar.gz" "$URL"; echo "$SHA  $OUT/embree.tar.gz" | sha256sum -c - >&2
  mkdir -p "$OUT/src"; tar xzf "$OUT/embree.tar.gz" -C "$OUT/src" --strip-components=1; patch -s -p1 -d "$OUT/src" < "$HERE/embree.patch"
fi
mapfile -t OPT < <(cd "$O/tools" && python3 -c "import build_port as b; print('\n'.join(f'-D{k}={v}' for k, v in b.embree_options('x86_64', windows=False).items()))")
cmake -S "$OUT/src" -B "$OUT/build" -G Ninja -DCMAKE_TOOLCHAIN_FILE="$HERE/../ps5/toolchain.cmake" -DCMAKE_INSTALL_PREFIX="$OUT/install" "${OPT[@]}" >&2
ninja -C "$OUT/build" ${JOBS:+-j "$JOBS"} install >&2
dirname "$(find "$OUT/install" -name embree-config.cmake)"
