#!/bin/bash
# publish.sh build    dist/ joins the release "latest", the channel of every build
# publish.sh stable   build $V becomes a release of its own, v0.$V, and what "stable" points to          SPDX-License-Identifier: GPL-3.0-or-later
# Stores list the newest release of a repository, test builds too, so only the played builds get one (ProsperoStore's docs/automation.md).
set -euo pipefail
page() { gh release view "$1" > /dev/null 2>&1 || gh release create "$1" --prerelease --title "Channel: $1" --notes "-"; }
case "$1" in
build)
  page latest
  if gh release view latest --json assets -q '.assets[].name' | grep -qx "update-$V.json"; then echo "build $V is published already: a new one needs a new number in ps5/VERSION"; exit 0; fi
  gh release upload latest dist/*.zip --clobber
  cp dist/update.json "update-$V.json"; gh release upload latest "update-$V.json" --clobber
  gh release upload latest dist/update.json --clobber        # last: from here on launchers see it
  { echo "Every build, for testing. This one: build $V, OpenRAC $C."; echo; sed -n 's/^- /- /p' ps5/NOTES; } > notes.md
  gh release edit latest --prerelease --title "Latest: build $V" --notes-file notes.md
  # the last five builds stay
  gh release view latest --json assets -q '.assets[].name' | sed -n 's/^update-\(.*\)\.json$/\1/p' | sort -V | head -n -5 | while read -r old; do
    gh release delete-asset latest "update-$old.json" -y || true; gh release delete-asset latest "OpenRAC-PS5-build$old.zip" -y || true; done ;;
stable)
  [[ "$V" =~ ^[0-9]+$ ]] || { echo "only a build of the pinned OpenRAC can be the stable one: pin that OpenRAC (pins.sh), raise ps5/VERSION and use that build"; exit 1; }
  mkdir -p now; gh release download latest -p "update-$V.json" -p "OpenRAC-PS5-build$V.zip" -D now
  mv "now/OpenRAC-PS5-build$V.zip" now/OpenRAC-PS5.zip; mv "now/update-$V.json" now/update.json
  python3 - now/update.json "$V" > now/source <<'PY'
import hashlib, json, sys
path, v = sys.argv[1:]
i = json.load(open(path))
if hashlib.sha256(open("now/OpenRAC-PS5.zip", "rb").read()).hexdigest() != i["sha256"]: sys.exit("the build is not the one its update.json describes")
i["url"] = f"https://github.com/Squiggy0007/openrac-ps5/releases/download/v0.{v}/OpenRAC-PS5.zip"
json.dump(i, open(path, "w"), indent=1)
open("notes.md", "w").write("".join(f"- {n}\n" for n in i["notes"]) + f"\nOpenRAC {i['openrac']}. No game is included: every game is set up on the PS5 from your own disc.\n")
print(i.get("source", ""))
PY
  gh release view "v0.$V" > /dev/null 2>&1 || gh release create "v0.$V" now/OpenRAC-PS5.zip --target "$(cat now/source)" --latest --title "OpenRAC for PS5 0.$V" --notes-file notes.md
  page stable; gh release upload stable now/update.json --clobber
  gh release edit stable --prerelease --title "Stable: build $V" --notes "Launchers that get the played builds read which one it is here: build $V." ;;
esac
