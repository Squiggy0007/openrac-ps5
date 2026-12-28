#!/bin/bash
# Makes the app folder and its zip. SPDX-License-Identifier: GPL-3.0-or-later
#   package.sh OPENRAC_DIR OUT_DIR LAUNCHER_PROGRAM TOOLS_DIR GAME_PROGRAM...      each program as link.sh made it
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"; O="$1"; OUT="$2"; L="$3"; T="$4"; shift 4
ID="$(python3 -c 'import json,sys;print(json.load(open(sys.argv[1]))["titleId"])' "$HERE/sce_sys/param.json")"; V="$(cat "$HERE/VERSION")"
APP="$OUT/$ID"; rm -rf "$APP"; mkdir -p "$APP/sce_sys" "$APP/sce_module"
cp "$L" "$APP/eboot.bin"; cp "$L.ps5/libc.prx" "$APP/sce_module/"; cp "$HERE/sce_sys/"{param.json,icon0.png} "$APP/sce_sys/"
for g in "$@"; do cp "$g" "$APP/$(basename "$g").bin"; done
cp -r "$T" "$APP/tools"; mkdir -p "$APP/launcher"; cp -r "$HERE/../launcher/assets/." "$APP/launcher/"
cp "$O/"{COPYING,LICENSE.md,THIRD_PARTY_NOTICES.md,CREDITS.md} "$APP/"
if find "$APP" \( -iname '*.iso' -o -iname '*.elf' -o -iname '*.wad' -o -iname 'SC[UE]S*' \) | grep .; then echo "game data in the app" >&2; exit 1; fi
Z="$OUT/OpenRAC-PS5-build$V.zip"; rm -f "$Z"; (cd "$OUT" && zip -qrX "$(basename "$Z")" "$ID"); ls -la "$Z"; du -sh "$APP"
