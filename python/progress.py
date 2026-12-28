"""How far each game's code is rebuilt, as OpenRAC's launcher shows it: from openrac.dev, over the older figures in its source.
progress.py TOOLS_DIR      SPDX-License-Identifier: GPL-3.0-or-later
The rules are launcher/core/src/catalog.rs's (update_progress_from_site). Without the site, progress.json here: the site's figures of
2026-12-27."""
import json
import pathlib
import sys
import urllib.request

FEED = "https://openrac.dev/progress.json"
tools = pathlib.Path(sys.argv[1])
try:
    with urllib.request.urlopen(FEED, timeout=15) as answer:
        feed = json.load(answer)
    where = "openrac.dev"
except (OSError, ValueError) as e:
    feed = json.loads(pathlib.Path(__file__).with_name("progress.json").read_text())
    where = f"the figures kept here ({e})"
projects = {}
for p in feed.get("projects", []):
    address = p["repository"].rstrip("/").removesuffix(".git")
    projects["/".join(address.split("/")[-2:]).lower()] = p.get("progress") or {}
summary = tools / "progress/summary.json"
rows = json.loads(summary.read_text())
for path in sorted((tools / "games").glob("*/game.json")):
    game = json.loads(path.read_text())
    for name, version in game["versions"].items():
        found = projects.get((version.get("bytematch") or "").lower()) or {}
        code, functions = found.get("code") or {}, found.get("functions") or {}
        if code.get("total", 0) > 0:
            row = rows.setdefault(f"{game['id']}/{name}", {})
            row["progress"] = {"matched_code": code["done"], "total_code": code["total"], "matched_functions": functions.get("done"),
                               "total_functions": functions.get("total"), "percent": code["done"] * 100 / code["total"]}
            row["source"] = FEED
summary.write_text(json.dumps(rows, indent=1) + "\n")
print(f"progress from {where}: " + ", ".join(f"{k} {v['progress']['percent']:.2f}" for k, v in sorted(rows.items())))
