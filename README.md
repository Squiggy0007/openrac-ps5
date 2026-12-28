# OpenRAC for PS5 (unofficial)

[OpenRAC](https://github.com/OpenRAC/OpenRAC), the native port of the PlayStation 2 Ratchet & Clank games, built as a PS5 homebrew app.
OpenRAC's own code is used as it is, with [a few lines](patches/openrac.patch) for the console.

**No game files are included or downloaded.** You need your own discs.

**Early test builds.** Not affiliated with OpenRAC, Sony Interactive Entertainment or Insomniac Games.

## What is here

- `ps5/`: start-up code, link and packaging for the console
- `patches/openrac.patch`: the console's cases in OpenRAC (memory, system information, sound output)
- `patches/sdl.patch`: display, sound and controllers for SDL 3
- `build.sh`: builds everything from the sources at the commits in `pins.sh`

## Icon

The icon is OpenRAC's own app icon.

## Built on

- [OpenRAC](https://github.com/OpenRAC/OpenRAC) and its decompilation projects
- [PS5_Vulkan](https://github.com/mihawk-99/PS5_Vulkan), PS5_Mesa and PS5_PayloadSDK by Mihawk-99, on [ps5-payload-dev](https://github.com/ps5-payload-dev/sdk)'s SDK and Mesa's RADV
- [RUFFLE5](https://github.com/TheUnwelcomed/RUFFLE5): the native app start-up, link and signing steps
- [SDL](https://github.com/libsdl-org/SDL)

Licence: GPL-3.0-or-later ([COPYING](COPYING)). Files with a notice of their own keep that licence.
