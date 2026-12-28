#!/bin/bash
# OpenRAC for PS5, from its sources. SPDX-License-Identifier: GPL-3.0-or-later
#   ./build.sh kit                the PS5 kit: SDK and graphics driver (once)
#   ./build.sh sources            OpenRAC at its pinned commit, with the PS5 patches
#   ./build.sh tools              OpenRAC's shader compiler, for this computer
#   ./build.sh games ID...        the games: rac1-ntsc rac2-ntsc rac2-ntsc2 rac3-ntsc ...
# Everything goes to work/. Ubuntu 24.04 with the packages of .github/workflows/build.yml.
set -euo pipefail
R="$(cd "$(dirname "$0")" && pwd)"; . "$R/pins.sh"; . "$R/ps5/env.sh"; mkdir -p "$WORK"; J="${JOBS:-$(nproc)}"
at() { [[ -d "$2/.git" ]] || git clone -q --filter=blob:none --no-checkout "$1" "$2"; git -C "$2" checkout -q "$3" 2>/dev/null || { git -C "$2" fetch -q origin "$3"; git -C "$2" checkout -q FETCH_HEAD; }; }
case "${1:?kit, sources, tools or games}" in
kit)
  at https://github.com/mihawk-99/PS5_Vulkan.git "$WORK/PS5_Vulkan" "$PS5_VULKAN_COMMIT"; at https://github.com/TheUnwelcomed/RUFFLE5 "$WORK/RUFFLE5" "$RUFFLE5_COMMIT"
  if [[ ! -f "$WORK/PS5_Vulkan/.deps/native/radv-release/lib/libvulkan_radeon.ps5.a" ]]; then
    for n in PS5_PayloadSDK PS5_Mesa; do [[ -d "$WORK/$n" ]] || git clone -q --filter=blob:none --no-checkout "https://github.com/mihawk-99/$n.git" "$WORK/$n"; done
    (cd "$WORK/PS5_Vulkan" && bash tools/setup-native-dependencies.sh && bash tools/build-radv.sh release)
  fi ;;
sources)
  git config --global url."https://github.com/OpenRAC/".insteadOf "https://git.openrac.dev/OpenRAC/"
  O="$WORK/openrac"; [[ -d "$O/.git" ]] && git -C "$O" reset -q --hard
  at https://github.com/OpenRAC/OpenRAC.git "$O" "$OPENRAC_COMMIT"; (cd "$O" && python3 tools/sources.py init); git -C "$O" apply "$R/patches/openrac.patch"
  S="$WORK/SDL"; [[ -d "$S/.git" ]] || git clone -q --depth 1 -b "$SDL_TAG" https://github.com/libsdl-org/SDL.git "$S"
  git -C "$S" reset -q --hard; git -C "$S" clean -qfd; git -C "$S" apply "$R/patches/sdl.patch" ;;
tools)
  cmake -S "$WORK/openrac/port" -B "$WORK/host" -G Ninja -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_BUILD_TYPE=Release \
    -DOPENRAC_SHADER_PACKAGE=OFF -DOPENRAC_PORT_GAMES=OFF -DSDL_UNIX_CONSOLE_BUILD=ON ${EXTRA_HOST:-}
  ninja -C "$WORK/host" -j "$J" openrac-shader-compiler ;;
games)
  shift; bash "$R/ps5/configure.sh" "$WORK/openrac" "$WORK/ps5"
  for g in "$@"; do ninja -C "$WORK/ps5" -j "$J" "openrac-$g"; bash "$R/ps5/package.sh" "$WORK/openrac" "$WORK/ps5/openrac-$g" "$WORK/dist/$g"; done ;;
esac
