#!/bin/bash
# The tools folder of the app: OpenRAC's own set-up scripts and lists, unchanged, and Python's standard library. SPDX-License-Identifier: GPL-3.0-or-later
#   bundle-tools.sh OPENRAC_DIR CPYTHON_SOURCE HOST_PYTHON OUT_DIR
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"; O="$1"; P="$2"; PY="$3"; T="$4"; rm -rf "$T"; mkdir -p "$T/python" "$T/launcher"
cp "$HERE/"{ps5_run,ps5_update}.py "$T/python/"
(cd "$O" && find extractor tools/openrac_common tools/extractor.py games/*/game.json port/game/*/differences.json progress/summary.json \
  \( -name '*.py' -o -name '*.json' -o -name '*.tsv' \) -not -name 'test_*' -not -path '*__pycache__*' -type f 2>/dev/null) | while read -r f; do mkdir -p "$T/$(dirname "$f")"; cp "$O/$f" "$T/$f"; done
mkdir -p "$T/port/polaris/enhanced/lighting"; for d in lighting water; do [[ -d "$O/port/polaris/enhanced/$d/profiles" ]] && mkdir -p "$T/port/polaris/enhanced/$d" && cp -r "$O/port/polaris/enhanced/$d/profiles" "$T/port/polaris/enhanced/$d/"; done   # the lighting baker's lists
python3 "$HERE/progress.py" "$T"; cp "$O/launcher/actions.json" "$T/launcher/"; cp "$O/extractor/LICENSE" "$T/extractor/" 2>/dev/null || true; echo "OpenRAC's bundled disc preparation tools. No game data." > "$T/STANDALONE"
L="$(mktemp -d)"; (cd "$P/Lib" && find . -name '*.py' -not -path './test/*' -not -path '*/test/*' -not -path '*/tests/*' -not -path './idlelib/*' -not -path './tkinter/*' -not -path './turtledemo/*' -not -path './ensurepip/*' \
  -not -path './lib2to3/*' -not -path './site-packages/*' -not -path './pydoc_data/*' -not -path './sqlite3/*' -not -path './ctypes/*' -not -path './curses/*' -not -path './_pyrepl/*' -not -path './venv/*' -not -name 'turtle.py' -print0 | tar -cf - --null -T -) | tar -xf - -C "$L"
"$PY" -m compileall -q -b -d "" --invalidation-mode unchecked-hash "$L" >/dev/null; find "$L" -name '*.py' -delete; cp "$P/LICENSE" "$T/python/LICENSE-Python.txt"
"$PY" - "$L" "$T/python314.zip" <<'Q'
import os, sys, zipfile
with zipfile.ZipFile(sys.argv[2], "w", zipfile.ZIP_STORED) as z:
    for d, _, fs in sorted(os.walk(sys.argv[1])):
        for f in sorted(fs): z.write(os.path.join(d, f), os.path.relpath(os.path.join(d, f), sys.argv[1]))
Q
mv "$L" "$T/lib"; chmod -R a+rX "$T/lib"; "$PY" -m compileall -q -s "$T" -p "" --invalidation-mode unchecked-hash "$T/extractor" "$T/tools" "$T/python" >/dev/null
if find "$T" -iname '*.iso' -o -iname '*.elf' -o -iname '*.wad' | grep .; then echo "game data in the tools folder" >&2; exit 1; fi
du -sh "$T"; find "$T" -type f | wc -l
