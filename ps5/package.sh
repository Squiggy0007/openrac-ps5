#!/bin/bash
# Makes the app folder and its zip. SPDX-License-Identifier: GPL-3.0-or-later   usage: package.sh OPENRAC_DIR LINKED_PROGRAM OUT_DIR
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"; ID="$(python3 -c 'import json,sys;print(json.load(open(sys.argv[1]))["titleId"])' "$HERE/sce_sys/param.json")"
OUT="$3"; APP="$OUT/$ID"; rm -rf "$APP"; mkdir -p "$APP/sce_sys" "$APP/sce_module"
cp "$2" "$APP/eboot.bin"; cp "$2.ps5/libc.prx" "$APP/sce_module/"; cp "$HERE/sce_sys/"{param.json,icon0.png} "$APP/sce_sys/"
cp "$1/"{COPYING,LICENSE.md,THIRD_PARTY_NOTICES.md,CREDITS.md} "$APP/"
rm -f "$OUT/OpenRAC-PS5-build$(cat "$HERE/VERSION").zip"; (cd "$OUT" && zip -qrX "OpenRAC-PS5-build$(cat "$HERE/VERSION").zip" "$ID"); ls -la "$OUT"/*.zip; unzip -l "$OUT"/*.zip | tail -12
