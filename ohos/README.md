# HarmonyOS sideload

This is the HarmonyOS sideload build of neogeocomp: one HAP with all 156 games' facts and a small launcher. Metal Slug
(`mslug`) is built in; for another game the launcher asks for the player's own MAME ROM set. No game files are included.

## What it does

- The launcher lists every game under `games/` and starts one with the board's interpreters (no translated code).
- **Choose ROM (.zip)** opens the system file picker. The chosen set is copied into the app's own folder, so the app
  needs no storage permission and does not keep a grant on the original file.
- **Start game** writes the choice to `launch.txt`; the native side reads it and picks the game.
- The picture is drawn by `port/ohos_gl.cpp` (GLES3). SDL 3.5.2's OpenHarmony GLES2 renderer does not present textured
  draws, so do not switch the presenter back to `SDL_Renderer`.
- Touch controls: stick, the game's buttons, Coin, Start and the menu. The screen stays on while a game runs.
- Background/resume, save/load, the menu and a clean Quit are wired as on Android. Quit takes two taps: the first
  focuses the row, the second confirms.

Tested on a Mate 70 Pro 优享版 (PLR-AL50, HarmonyOS 7.0.0.130, API 26, arm64-v8a): `mslug` at 59.2fps and `mslug2`
loaded from the picker at 59.2fps (60 seconds: 3.4 ms median, 3.7 ms p95, 0/3553 frames over the 16.9 ms budget).
Audio was not listened to. The remaining games need a ROM set and a run.

## Requirements

- DevEco Studio 6.1 or later and HarmonyOS SDK (`compatibleSdkVersion` 6.1.0(23), `targetSdkVersion` 26.0.0).
  Tested on the 6.1.1 emulator and the 7.0.0 phone above; older versions are not checked.
- SDL 3.5 preview source (`preview-3.5.2` or a tested commit) beside the repository: `../SDL`. Override with
  `-DNEOGECOMP_SDL_ROOT=...` if it is elsewhere.
- libogg, libvorbis, faac and libchdr are fetched by CMake. On a machine without network access, pass
  `-DFETCHCONTENT_SOURCE_DIR_*` in `ohos/entry/build-profile.json5` for a local build; do not commit machine paths.
- Your own MAME ROM sets: `mslug.zip` and the standard `neogeo.zip` BIOS for the built-in game, and the set of any
  other game you want to try. Put the two built-in sets in `ohos/roms/`; the launcher imports the others.

## Build and run

```powershell
# Copy mslug and neogeo into the HAP's rawfile (the HAP is for your own device; do not share it)
.\ohos\prepare-roms.ps1

# Open ohos/ in DevEco Studio and generate a signing config:
#   File > Project Structure > Signing Configs > Automatically generate signature
# ohos/build-profile.json5 deliberately holds no certificate, key or password.

.\ohos\build.ps1 -Run -Device <device serial>
```

Or:

```powershell
devecocli build
devecocli run --skip-build --device <device serial>
```

The HAP is `ohos/entry/build/default/outputs/default/entry-default-signed.hap`.

## The launcher's files

The app keeps its data in its own sandbox:

```
<app files>/neogeocomp-mslug/
  launch.txt                 id=<game> and rom=<rom set>.zip
  rom/<rom set>.zip          the built-in sets and the sets chosen in the picker
  saves/ logs/
```

`GameCatalog.ets` is the launcher's list of games, made from `games/*/game.cfg` (`id`, `name`, `rom_set`). Keep it in
step when a game is added or renamed; the native side builds every game under `games/` when
`-DNEOGECOMP_MULTI_GAME=ON` (the HarmonyOS app sets it).

## Limits

- There is no gamepad backend in SDL's OpenHarmony port yet; use the touch controls.
- Online play, replays, training, cheats and shaders are not validated on HarmonyOS. Online play is disabled in this
  build (no curl program; a later NAPI bridge can use the system HTTP API).
- The HAP is a personal sideload build. It carries `mslug` and `neogeo` in its rawfile; the player imports every other
  set. Never distribute a HAP with game files.
- The project is GPL-3.0-only; a modified binary must follow the same licence.
