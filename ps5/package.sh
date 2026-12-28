#!/bin/bash
# Makes the app folder and its zip. SPDX-License-Identifier: GPL-3.0-or-later
#   package.sh OPENRAC_DIR OUT_DIR LAUNCHER_PROGRAM TOOLS_DIR GAME_PROGRAM...      each program as link.sh made it
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"; O="$1"; OUT="$2"; L="$3"; T="$4"; shift 4
ID="$(python3 -c 'import json,sys;print(json.load(open(sys.argv[1]))["titleId"])' "$HERE/sce_sys/param.json")"; V="$(cat "$HERE/VERSION")"
APP="$OUT/$ID"; rm -rf "$APP"; mkdir -p "$APP/sce_sys" "$APP/sce_module"
cp "$L" "$APP/eboot.bin"; cp "$L.ps5/libc.prx" "$APP/sce_module/"; cp "$HERE/sce_sys/"{param.json,icon0.png} "$APP/sce_sys/"
# 26 is 01.026.000, 26.151 is 01.026.151: consoles and stores see by it that a copy is older.
python3 - "$APP/sce_sys/param.json" "$V" <<'PY'
import re, sys
path, build = sys.argv[1:]
n, _, m = build.partition(".")
text = open(path).read()
new = re.sub(r'("contentVersion": )"[^"]*"', lambda k: f'{k[1]}"01.{int(n):03}.{int(m or 0) % 1000:03}"', text)
assert new.count('"contentVersion"') == 1
open(path, "w").write(new)
PY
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
if [[ -n "${OPENRAC_STORE:-}" && -e "$APP/launcher/art" ]]; then echo "the games' pictures in a public app" >&2; exit 1; fi
if find "$APP" \( -iname '*.iso' -o -iname '*.elf' -o -iname '*.wad' -o -iname 'SC[UE]S*' \) | grep .; then echo "game data in the app" >&2; exit 1; fi
# What this version is, for its own launcher and, beside the zip, for the older ones that look for it (launcher/src/update.cpp).
python3 - "$APP" "$V" "$O" "$HERE/NOTES" <<'PY'
import json, os, re, subprocess, sys, time
app, build, o, notes = sys.argv[1:]
version = json.load(open(o + "/launcher/package.json"))["version"]
commit = os.environ.get("OPENRAC_COMMIT") or re.search(r'OPENRAC_COMMIT:-(\w+)', open(os.path.dirname(notes) + "/../pins.sh").read())[1]
info = {"format": 1, "build": build, "openrac": f"{version} ({commit[:8]})", "date": time.strftime("%Y-%m-%d", time.gmtime()), "notes": [l[2:].strip() for l in open(notes) if l.startswith("- ")]}
json.dump(info, open(app + "/launcher/build.json", "w"), indent=1)
files = sorted(os.path.relpath(os.path.join(d, f), app) for d, _, fs in os.walk(app) for f in fs)
json.dump(files + ["launcher/files.json"], open(app + "/launcher/files.json", "w"), indent=0)
PY
Z="$OUT/OpenRAC-PS5-build$V.zip"; rm -f "$Z"; (cd "$OUT" && zip -qrX "$(basename "$Z")" "$ID"); ls -la "$Z"; du -sh "$APP"
python3 - "$APP/launcher/build.json" "$Z" "$OUT/update.json" <<'PY'
import hashlib, json, os, sys
info = json.load(open(sys.argv[1])); z = sys.argv[2]; h = hashlib.sha256()
with open(z, "rb") as f:
    while part := f.read(1 << 22): h.update(part)
info |= {"source": os.environ.get("GITHUB_SHA", ""), "url": f"https://github.com/Squiggy0007/openrac-ps5/releases/download/latest/{os.path.basename(z)}", "size": os.path.getsize(z), "sha256": h.hexdigest()}
json.dump(info, open(sys.argv[3], "w"), indent=1)
PY
