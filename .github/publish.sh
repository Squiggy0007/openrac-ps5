#!/bin/bash
# publish.sh build    dist/ becomes the release build-$V, and what "latest" points to
# publish.sh stable   build $V becomes what "stable" points to          SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
point() {   # CHANNEL update.json WORDS: a release that only says which build is meant
  gh release view "$1" > /dev/null 2>&1 || gh release create "$1" --prerelease --title "Channel: $1" --notes "-"
  gh release upload "$1" "$2" --clobber
  gh release edit "$1" --prerelease --notes "$3"
}
case "$1" in
build)
  if gh release view "build-$V" > /dev/null 2>&1; then echo "build $V is published already: a new one needs a new number in ps5/VERSION"; exit 0; fi
  { sed -n 's/^- /- /p' ps5/NOTES; echo; echo "OpenRAC $C. No game is included: every game is set up on the PS5 from your own disc."; } > notes.md
  gh release create "build-$V" dist/*.zip dist/update.json --prerelease --title "Build $V" --notes-file notes.md
  point latest dist/update.json "Launchers that get every new build read which one it is here: build $V, OpenRAC $C." ;;
stable)
  mkdir -p now; gh release download "build-$V" -p update.json -D now
  point stable now/update.json "Launchers that get the played builds read which one it is here: build $V."
  gh release edit "build-$V" --prerelease=false --latest ;;
esac
