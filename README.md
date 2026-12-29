# OpenRAC for PS5 (unofficial)

> **A personal, unofficial build.** It is not made, endorsed or supported by the OpenRAC project. Please do not take problems with it to them.

[OpenRAC](https://github.com/OpenRAC/OpenRAC), the native port of the PlayStation 2 Ratchet & Clank games, built as a PS5 homebrew app.
OpenRAC's own code is used as it is, with [a few lines](patches/openrac.patch) for the console.

## Use

Put the `.iso` images of your own discs in `/data/openrac/iso`, open the app and choose Setup.

Playable: Ratchet & Clank, Going Commando, Up Your Arsenal, Deadlocked, and an early port of Size Matters (US discs). Secret Agent Clank can be set up already, for when OpenRAC can play it.
Size Matters is locked, as in OpenRAC: press Triangle five times quickly in the launcher.

## Updates

The launcher looks for a newer version when it starts and installs it from Settings, Updates. *Stable* gets the builds that were played and found good, *Latest* every build.
Each finished build of `main` joins the release *latest* (`.github/publish.sh`); the workflow *Stable* makes a played one a release of its own, such as v0.28. The first version is installed by hand, from there.

## Artwork

The app holds none of the games' pictures. Each player's launcher fetches them after the installation, by itself: the backgrounds from [SteamGridDB](https://www.steamgriddb.com), the discs from the [LaunchBox Games Database](https://gamesdb.launchbox-app.com), the ones OpenRAC's own launcher shows. The art is Sony Interactive Entertainment's, Insomniac Games' and High Impact Games'. Settings, Artwork turns it off; your own PNGs can be put in `/data/openrac/launcher/art`.

**No game files are included or downloaded.** You need your own discs.

**Early test builds.** Not affiliated with OpenRAC, Sony Interactive Entertainment or Insomniac Games.

## What is here

- `launcher/`: the launcher: choose a game, install it from your own disc image, mods and settings, play
- `python/`: runs OpenRAC's own set-up scripts, unchanged, on the console (CPython 3.14)
- `baker/`: OpenRAC's lighting baker on the console (with Embree)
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
- [SDL](https://github.com/libsdl-org/SDL), [CPython](https://github.com/python/cpython), [Embree](https://github.com/RenderKit/embree), the Inter and Audiowide typefaces

Licence: GPL-3.0-or-later ([COPYING](COPYING)). Files with a notice of their own keep that licence.
