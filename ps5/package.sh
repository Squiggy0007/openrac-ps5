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
# The games' pictures, from OpenRAC's own launcher (its THIRD_PARTY_NOTICES.md: the art is Sony's and the studios'). As OpenRAC does for
# stores, a build made with OPENRAC_STORE=1 has none, and the launcher draws its own.
if [[ -z "${OPENRAC_STORE:-}" ]]; then python3 - "$O/launcher" "$APP/launcher/art" <<'PY'
import glob, os, sys
from PIL import Image
src, out = sys.argv[1] + "/public/img", sys.argv[2]
os.makedirs(out)
for game, name in {"rac1": "rac1", "rac2": "gc", "rac3": "uya", "rac4": "deadlocked", "rac5": "size-matters", "rac6": "sac"}.items():
    Image.open(f"{src}/{name}-bg.webp").convert("RGB").save(f"{out}/{game}.png")
for f in glob.glob(src + "/discs/*.webp"):
    if not f.endswith("-list.webp"):
        Image.open(f).convert("RGBA").resize((256, 256), Image.LANCZOS).save(f"{out}/{os.path.basename(f)[:-5]}.png")
PY
cp "$O/launcher/THIRD_PARTY_NOTICES.md" "$APP/launcher/art/"; fi
cp "$O/"{COPYING,LICENSE.md,THIRD_PARTY_NOTICES.md,CREDITS.md} "$APP/"
if find "$APP" \( -iname '*.iso' -o -iname '*.elf' -o -iname '*.wad' -o -iname 'SC[UE]S*' \) | grep .; then echo "game data in the app" >&2; exit 1; fi
Z="$OUT/OpenRAC-PS5-build$V.zip"; rm -f "$Z"; (cd "$OUT" && zip -qrX "$(basename "$Z")" "$ID"); ls -la "$Z"; du -sh "$APP"
