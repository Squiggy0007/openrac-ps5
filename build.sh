#!/bin/bash
# OpenRAC for PS5, from its sources. SPDX-License-Identifier: GPL-3.0-or-later
#   ./build.sh kit                the PS5 kit: SDK and graphics driver (once)
#   ./build.sh sources            OpenRAC at its pinned commit, with the PS5 patches
#   ./build.sh tools              OpenRAC's shader compiler, for this computer
#   ./build.sh python             Python for the console, which OpenRAC's set-up scripts run in
#   ./build.sh games ID...        the games: rac1-ntsc rac2-ntsc rac2-ntsc2 rac3-ntsc ...
#   ./build.sh app ID...          the launcher, and the app with it and those games: work/dist
# Everything goes to work/. Ubuntu 24.04 with the packages of .github/workflows/build.yml.
set -euo pipefail
R="$(cd "$(dirname "$0")" && pwd)"; . "$R/pins.sh"; . "$R/ps5/env.sh"; mkdir -p "$WORK"; J="${JOBS:-$(nproc)}"
at() { [[ -d "$2/.git" ]] || git clone -q --filter=blob:none --no-checkout "$1" "$2"; git -C "$2" checkout -q "$3" 2>/dev/null || { git -C "$2" fetch -q origin "$3"; git -C "$2" checkout -q FETCH_HEAD; }; }
case "${1:?kit, sources, tools, python, games or app}" in
kit)
  at https://github.com/mihawk-99/PS5_Vulkan.git "$WORK/PS5_Vulkan" "$PS5_VULKAN_COMMIT"; at https://github.com/TheUnwelcomed/RUFFLE5 "$WORK/RUFFLE5" "$RUFFLE5_COMMIT"
  if [[ ! -f "$WORK/PS5_Vulkan/.deps/native/radv-release/lib/libvulkan_radeon.ps5.a" ]]; then
    for n in PS5_PayloadSDK PS5_Mesa; do [[ -d "$WORK/$n" ]] || git clone -q --filter=blob:none --no-checkout "https://github.com/mihawk-99/$n.git" "$WORK/$n"; done
    (cd "$WORK/PS5_Vulkan" && bash tools/setup-native-dependencies.sh && bash tools/build-radv.sh release)
  fi ;;
sources)
  git config --global url."https://github.com/OpenRAC/".insteadOf "https://git.openrac.dev/OpenRAC/"
  O="$WORK/openrac"; [[ -d "$O/.git" ]] && git -C "$O" reset -q --hard
  at https://github.com/OpenRAC/OpenRAC.git "$O" "$OPENRAC_COMMIT" || { git config --global --unset url."https://github.com/OpenRAC/".insteadOf; git -C "$O" remote set-url origin https://git.openrac.dev/OpenRAC/OpenRAC.git; git -C "$O" fetch -q origin "$OPENRAC_COMMIT"; git -C "$O" checkout -q FETCH_HEAD; }    # OpenRAC's own server, should GitHub's copy fall behind
  [[ -e "$O/games/rac5/decomp/.git" ]] && git -C "$O/games/rac5/decomp" checkout -q -- . ; (cd "$O" && python3 tools/sources.py init); git -C "$O" apply "$R/patches/openrac.patch"
  git -C "$O/games/rac5/decomp" apply "$R/patches/size-matters.patch"     # five functions that hand on what they were called with
  S="$WORK/SDL"; [[ -d "$S/.git" ]] || git clone -q --depth 1 -b "$SDL_TAG" https://github.com/libsdl-org/SDL.git "$S"
  git -C "$S" reset -q --hard; git -C "$S" clean -qfd; git -C "$S" apply "$R/patches/sdl.patch" ;;
tools)
  cmake -S "$WORK/openrac/port" -B "$WORK/host" -G Ninja -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_BUILD_TYPE=Release \
    -DOPENRAC_SHADER_PACKAGE=OFF -DOPENRAC_PORT_GAMES=OFF -DSDL_UNIX_CONSOLE_BUILD=ON ${EXTRA_HOST:-}
  ninja -C "$WORK/host" -j "$J" openrac-shader-compiler ;;
python)
  C="$WORK/cpython"; [[ -d "$C/.git" ]] || git clone -q --depth 1 -b "$CPYTHON_TAG" https://github.com/python/cpython.git "$C"
  H="$WORK/python-host"; [[ -x "$H/bin/python3.14" ]] || { mkdir -p "$WORK/python-host-build"; (cd "$WORK/python-host-build" && "$C/configure" -q --prefix="$H" --without-ensurepip > /dev/null && make -s -j "$J" > make.log 2>&1 && make -s install > install.log 2>&1); }
  JOBS="$J" bash "$R/python/build-python.sh" "$C" "$H/bin/python3.14" "$WORK/python-ps5" ;;
games)
  shift; bash "$R/ps5/configure.sh" "$WORK/openrac" "$WORK/ps5"
  for g in "$@"; do ninja -C "$WORK/ps5" -j "$J" "openrac-$g"; done ;;
app)
  shift; cc="$PS5_PAYLOAD_SDK/bin/prospero-clang"; B="$WORK/launcher-parts"; mkdir -p "$B"
  E="$(bash "$R/baker/embree.sh" "$WORK/openrac" "$WORK/embree" | tail -1)"
  EXTRA="${EXTRA:-} -DOPENRAC_PROBE_BAKER=ON -Dembree_DIR=$E -DCMAKE_FIND_ROOT_PATH_MODE_PACKAGE=BOTH" bash "$R/ps5/configure.sh" "$WORK/openrac" "$WORK/baker"
  mkdir -p "$WORK/baker/generated/shader_package"; cp "$WORK/ps5/generated/shader_package/"shader* "$WORK/baker/generated/shader_package/" 2>/dev/null || true
  JOBS="$J" bash "$R/baker/collect.sh" "$WORK/baker" "$WORK/ps5" > "$B/baker.list"
  "$cc" -O2 -Wall -c "$R/ps5/shell/host_ps5.c" -o "$B/host.o"; "$cc" -O2 -c "$R/baker/ps5_hooks.c" -o "$B/hooks.o"; "$cc++" -std=c++20 -O2 -c "$R/baker/baker_call.cpp" -o "$B/baker_call.o"
  export LAUNCHER_EXTRA="$B/host.o $B/hooks.o $B/baker_call.o $(tr '\n' ' ' < "$B/baker.list") $WORK/python-ps5/libps5python.a"
  cmake -S "$R/launcher" -B "$WORK/launcher" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE="$R/ps5/toolchain.cmake"; ninja -C "$WORK/launcher" -j "$J" openrac-launcher
  bash "$R/python/bundle-tools.sh" "$WORK/openrac" "$WORK/cpython" "$WORK/python-host/bin/python3.14" "$WORK/tools"
  mkdir -p "$WORK/tools/licenses"; for f in LICENSE.txt third-party-programs.txt; do x="$(find "$WORK/embree" -name "$f" | head -1)"; [[ -z "$x" ]] || cp "$x" "$WORK/tools/licenses/Embree-$f"; done
  G=(); for g in "$@"; do G+=("$WORK/ps5/openrac-$g"); done; mkdir -p "$WORK/dist"
  bash "$R/ps5/package.sh" "$WORK/openrac" "$WORK/dist" "$WORK/launcher/openrac-launcher" "$WORK/tools" "${G[@]}" ;;
esac
