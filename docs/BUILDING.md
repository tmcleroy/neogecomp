# Building

Neogecomp builds from this repository alone with CMake, Ninja, a C++20 compiler, zlib and SDL 3. What it cannot hold
is the games: each game's program is built with that game's code (its cartridge's 68000 program, the board's BIOS and
the Z80 sound programs) translated to C++, which is made from your own ROM sets. Without it a game's program still
builds and plays on the board's interpreters (what CI builds), which are fast enough for the Neo Geo.

## What you need

| System | Packages |
| --- | --- |
| macOS 13 or later | Xcode's command line tools; `brew install cmake ninja sdl3` |
| Linux | `cmake ninja-build g++ zlib1g-dev` and SDL 3 (built from its source where the system has none: the commands are in `.github/workflows/ci.yml`; the X11, Wayland and sound headers listed there too) |
| Windows | MSYS2's MINGW64: `pacman -S make mingw-w64-x86_64-{gcc,cmake,ninja,python,sdl3,zlib}` |
| Android (built on a Mac) | `brew install cmake ninja openjdk@17 android-commandlinetools rustup`, then `sdkmanager "platforms;android-34" "build-tools;34.0.0" "ndk;27.2.12479018"` |

Python 3 runs the translators. The Graphics page's shaders need librashader (`tools/librashader.sh`, which builds it
with Rust's cargo; without it the game runs without shaders).

## Without a game (what CI builds)

```sh
make games       # every game's program, build/<id>/<id> (or: make GAME=kof97)
make launcher    # the collection's launcher, build/collection/build/neogecomp-launcher
make check       # the audit, the copy of recomp-common, and both started with no game and no window
```

## With your ROM sets

Put each game's MAME set and the `neogeo` set in one folder (zips, 7zs or folders of their files). Translate a game
once into `work/<id>/gen` (kept out of git), then build it as above:

```sh
GAME=kof97 tools/translate68k.sh path/to/roms 3   # the cartridge's 68000 program and the BIOS (3 rounds of runs)
GAME=kof97 tools/translatez80.sh path/to/roms     # the Z80's sound programs
make GAME=kof97
```

`tools/check68k.sh` and `tools/checkz80.sh` prove a translation against the interpreters (CONTRIBUTING.md). The
collection (every game and the launcher in `build/collection/`) is `make collection`; the macOS app made from it is
`make app`.

## Release builds

A release is built on the machine of someone with every game's set, never by CI (docs/RELEASING.md). The scripts:

- `tools/release/macos.sh`: `Neogecomp-macOS.zip`, one app for Apple silicon and Intel, SDL 3 built in, signed ad hoc
  (Gatekeeper warns the first time it is opened).
- `tools/release/linux.sh`: `Neogecomp-linux-x86_64.tar.gz` or `-arm64`, in the container of `tools/release/Dockerfile`
  (on Apple silicon, `tools/release/x86_64/Dockerfile` cross-compiles x86_64 at native speed).
- `tools/release/windows.sh`: `Neogecomp-windows-x64.zip`, cross-compiled with llvm-mingw in the same container.
- `tools/release/android.sh` (`make android`): `Neogecomp-android.apk`, one app for 64-bit ARM (Android 9 and later).
  Each game is its own library (`lib<id>.so`), loaded only when that game is played, in a process of its own; the
  launcher is a library too, and SDL 3 and librashader are built from source for it. Signed with the Android debug key
  unless a key is given (the script's first lines; `RELEASE=1` refuses the debug key). `GAMES="kof97 mslug"` builds some
  of the games; `ROM_SETS=<folder>` packs your own sets and the `neogeo` BIOS in, for your own phone or the emulator
  only (never share that APK).
- `tools/release/all.sh`: all of them on a Mac with Docker, and `SHA256SUMS.txt`.

Each script's first lines say what it needs. `NO_GAME_CODE=1` builds any of them without translated code;
`HEADLESS=1` builds each game's `neogecomp-headless` too, for the hash checks below (never in an archive).

## HarmonyOS

The sideload app in `ohos/` builds SDL and this repository as one HarmonyOS app; see [`ohos/README.md`](../ohos/README.md).
It sets `-DNEOGECOMP_GAME_ONLY=ON -DNEOGECOMP_MULTI_GAME=ON`: one HAP holds every game's facts and picks one at run
time. A normal desktop or Android build leaves both off and builds only `GAME`, as before.

## Checking a build on another system

The same input on another system must give the same frames. Run a game's `neogecomp-headless` with made-up play and
compare its hash log with the Mac's:

```sh
neogecomp-headless --roms path/to/roms --frames 6000 --auto 1 --hash-log kof97.txt --state-log kof97-state.txt
```

In the Linux container, mount the ROM folder read only (`-v path/to/roms:/roms:ro`). The Windows program's logs have
CR LF line ends: compare with `tr -d '\r'`.
