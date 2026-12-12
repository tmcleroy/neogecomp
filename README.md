# Neogecomp

**[Join me on Discord](https://discord.gg/cyVJBEgvbE)**

[![CI](https://github.com/tmcleroy/neogecomp/actions/workflows/ci.yml/badge.svg)](https://github.com/tmcleroy/neogecomp/actions/workflows/ci.yml)
[![Release](https://img.shields.io/github/v/release/tmcleroy/neogecomp?include_prereleases)](https://github.com/tmcleroy/neogecomp/releases)
[![License: GPL-3.0](https://img.shields.io/badge/license-GPL--3.0-blue)](LICENSE)

**Unofficial native PC ports of Neo Geo MVS games, fighting games first, for macOS, Linux (Steam Deck and Steam Machine included)
and Windows, in one download with one launcher.** Each game's own 68000 and Z80 code is translated ahead of time into
C++ and runs on a Neo Geo board written for this project, not an emulator.

- **Online play with rollback netcode** in every game, with a lobby, spectators and first-to sets.
- **A comprehensive training mode** in every fighting game: hit boxes, frame data, a frame meter, input history and a dummy that
  records and replays.
- **Match replays** in every fighting game: every match you play is kept, to watch again with the training displays on and to
  take over from any moment.
- **Custom soundtracks** in every game: play your own `.ogg`, `.flac`, `.mp3` or `.wav` music in place of the board's
  music, as a playlist or song by song, while keeping the board's sound effects and voices ([how](docs/SOUNDTRACK.md)).
- **Arcade accurate by default**, checked frame by frame against the MiSTer NeoGeo core ([how](docs/ACCURACY.md)).

More of the advanced features of its sister project, [CPS-2 Recomp](https://github.com/tmcleroy/cps2recomp), will come
to these games: widescreen, stage select, alternative modes, the colour editor and model viewer, and
more.

**[Get started →](#getting-started)**

**No game files are included.** You need your own MAME ROM sets of the games and the `neogeo` BIOS set
([what you need](#what-you-need)). This project cannot help you get them.

![The title screens of the fifteen games, and many more coming](docs/screenshots/titles.png)

> **Status: early beta.** All fifteen games boot and play with sound and online play, the fighting games each with the
> training mode and replays, beat-'em-ups with stage select, cheats and score attack, shoot-'em-ups with hit boxes,
> stage select (straight to the boss included) and cheats, run-and-guns with hit boxes, stage select, cheats and score
> attack, and arcade sports with court select, hit boxes, practice aids and match replays. There will be bugs, I'm very
> responsive to fixing them so please report.

## The games

| Game | Year | Made by | ROM set |
| --- | --- | --- | --- |
| **The King of Fighters '97** | 1997 | SNK | `kof97` |
| **The King of Fighters '98: The Slugfest** | 1998 | SNK | `kof98` |
| **The King of Fighters 2002** | 2002 | Eolith, Playmore | `kof2002` |
| **The Last Blade 2** | 1998 | SNK | `lastbld2` |
| **Garou: Mark of the Wolves** | 1999 | SNK | `garou` |
| **Waku Waku 7** | 1996 | Sunsoft | `wakuwak7` |
| **Breakers Revenge** | 1998 | Visco | `breakrev` |
| **Power Instinct Matrimelee** | 2003 | Noise Factory, Atlus | `matrim` |
| **Samurai Shodown II** | 1994 | SNK | `samsho2` |
| **Neo Turf Masters** | 1996 | Nazca, SNK | `turfmast` |
| **Neo Drift Out: New Technology** | 1996 | Visco | `neodrift` |
| **Sengoku 3** | 2001 | Noise Factory, SNK | `sengoku3` |
| **Strikers 1945 Plus** | 1999 | Psikyo | `s1945p` |
| **Shock Troopers** | 1997 | Saurus | `shocktro` |
| **Windjammers** | 1994 | Data East | `wjammers` |
| **MANY MORE TO COME** | 19XX | SNK | `xxxxxx` |

Obviously very fighting game heavy at the moment. Neo Turf Masters and Neo Drift Out have no training mode yet, and Neo
Drift Out is for one player (online, the other watches). More games are on the way, I'm taking requests in [my discord](https://discord.gg/cyVJBEgvbE).

| Training mode demo | Replay mode demo |
| --- | --- |
| ![Training mode in Garou: hit boxes, frame data, the frame meter and the damage readout](docs/videos/training.webp) | ![A KOF 2002 match replay: the bar of controls, stepping frame by frame with the hit boxes on](docs/videos/replay.webp) |

## Training mode

Every fighting game has a full training mode. **Start in: Training** (the launcher or the in-game menu) opens a game at a
training session's select screen: endless rounds, the clock stopped, life and power refilled. Both players' picks
work as in the game, the team order, the fighting style and the like included.

- **Hit boxes**: hurt, attack, guard, push and throw boxes, and projectiles', read as each game's own collision test
  reads them (Last Blade 2, Garou, Waku Waku 7, Breakers Revenge, Matrimelee and Samurai Shodown II have no throw boxes: they
  test distances). They stay on the fighters as Last Blade 2's, Waku Waku 7's and Samurai Shodown II's cameras zoom.
- **Frame data** (startup, active, recovery, advantage) with a **frame meter**, **input history**, an **input display**
  and a **combo and damage readout**.
- **A dummy** that stands, crouches or jumps, guards (always, after the first hit, at random, the first hit only),
  **records and replays** what you show it (3 slots, from the menu or with Coin), and answers with a recording after
  guarding or being hit.
- Health and power refills, the clock stopped or running, **rewind**, a **practice point** to go back to, frame
  advance, slow motion and fast forward.

## Match replays

Every match you play, offline or online, is kept as a file of its own (the latest 60; the in-game menu's **Replays**
tab lists them). Watch one again from a bar of controls on the screen: stop, a frame on or back, rewind, fast forward,
slow motion, the round before or after, and a loop over one moment, with the training mode's hit boxes, input display
and frame data on. **Take over either player** from any frame and play on against what the other did.

## Online play

Two players on two machines with **rollback** netcode. Any mix of macOS, Linux, the Steam Deck and Windows can play
each other.

- **Host** a match from the launcher's **Online** page, or from the game you're playing (its menu's **Online** tab: you
  play on until someone joins), and give the other player its **code**. With a name set, the match is listed in the
  **lobby** too, where anyone can **Join** it.
- The **waiting room** lists the players whose Online page is open: **Invite** one to a match in any game, and they
  **Accept** from their launcher.
- **Watch** a running match whose host allows spectators.
- **Sets**: Casual, or first to 3, 5 or 10, with the score and a win streak on the screen.
- **Training together online**: the host starts a training session for both players (Esc, then T): each picks their
  own fighter, the clock stops, life and power refill, and the host's training displays (frame data, the frame meter,
  combo damage, input history) show on both screens. T again goes back to versus.
- **Your own input delay**, as on Fightcade, a **ping** readout, **network stats** (ping, jitter, each player's delay
  and rollbacks, at the top right) and **chat** during a match.
- It connects as Fightcade does: hole punching, the home router's port forward made by the game, and a relay as the
  last resort. Nothing needs setting up on either router. A dropped connection waits for the other player to come back.

**[More about online play →](docs/ONLINE.md)**

## Arcade accuracy

The MVS as it is, by default: its 68000 and Z80 at the board's clocks, the cartridge's wait states, the video chip's
line timing and raster interrupts, the YM2610, the watchdog, the board's colour circuit, at the board's 59.19 Hz. It is
checked against the MiSTer NeoGeo core simulated cycle by cycle: in every game the work RAM is the core's frame for
frame from power-on through character select and a scripted fight, apart from a few bytes that differ for a frame,
and the pictures are the same pixels.

**[How the games are checked, and the results →](docs/ACCURACY.md)**

## Everything else

- **A launcher** with your games as a grid of covers (downloaded for you from
  [libretro-thumbnails](https://github.com/libretro-thumbnails) and kept on your machine, or your own pictures), Play,
  the features and the controls of each game; LB/RB through its tabs, and **Add to Steam** on Linux.
- **An in-game menu** (Esc, F1, or Start and Select together): save states, reset and quit in its top row, every
  option under the same tabs in every game, for a keyboard, a gamepad or the mouse.
- **Controls**: keyboard, gamepad or arcade stick, every button changeable per player and per game, **Set up buttons**
  on a picture of an AES control panel, and autofire.
- **The picture your way**: sharp or smooth scaling, 4:3 or square pixels, and RetroArch shaders (CRT, scanlines and
  more, or your own preset).
- **Arcade monitors and CRT TVs**: CRT output puts the game full screen on a 15 kHz CRT at the board's own rate.
- **Low input lag**: run-ahead (Auto, or 1 to 4 frames) takes frames of the board's own lag away. Off by default.
- **Scene export**: any moment saved as its layers, each a see-through PNG, to open as 3D cut-outs in the diorama
  viewer.
- **Video recording**: what you play and hear saved as an MP4 (Alt+F12), and **instant replay**, the last 30 seconds
  saved after they happen (Alt+Shift+F12); the launcher's Tools tab exports a kept match as a video too.
- **Free play**, and straight to the title at start-up.
- **English, Brazilian Portuguese or Spanish** in the launcher and every game's menu.

**[Every feature, and the smaller ones →](docs/FEATURES.md)**

## Getting started

1. Download the build for your system from the [releases page](https://github.com/tmcleroy/neogecomp/releases) and
   unpack it.
2. Open the launcher (`Neogecomp.app`, `neogecomp-launcher`, `neogecomp-launcher.exe`), pick a game and point it at
   your ROM sets. Your files are only ever read.
3. Press **Play**.

While playing, Esc or `F1` opens the in-game menu (on a gamepad: Start and Select together).

- **macOS:** the app isn't notarized: the first time, right-click it and choose Open.
- **Windows:** the programs aren't signed: if Windows says it protected your PC, press More info, then Run anyway.
- **Steam Deck and Steam Machine:** in Desktop Mode, unpack the Linux download somewhere it can stay, open
  `neogecomp-launcher`, choose your ROM sets, and press **Add to Steam**.

## What you need

- Each game's MAME ROM set (the names above), as a zip, a 7z or a folder of its files, and MAME's **`neogeo`** set
  beside it: the MVS board's own ROMs (its BIOS `sp-s2.sp1`, `sfix.sfix`, `sm1.sm1` and `000-lo.lo`), which every game
  runs on, as the real board does. Dump them from your own cartridges and board. The launcher checks every file and
  says which is missing or different.
- Some cartridges are encrypted or protected (Garou, KOF '98, KOF 2002, Matrimelee); the program undoes that as the
  set loads, from the set itself.
- macOS 13 or later (Apple silicon or Intel), Linux x86_64 (SteamOS included) or Windows 10 or 11, 64-bit.
- A gamepad or stick is recommended (four buttons).

No box art is shipped: the launcher downloads each game's cover from
[libretro-thumbnails](https://github.com/libretro-thumbnails) for you and keeps it on your machine, or shows your own
(Filter & Sort > Pictures chooses covers, title screens or each game's last screen).

## How it works

The games' 68000 code and the BIOS, and the Z80 sound programs, are translated ahead of time into C++ from your own
ROM sets and compiled in; what the translation did not reach runs in an interpreter, and both give the same board
state every frame. The board (the memory map, the video chip, the cartridges' chips, the calendar) is code written
for this project; the YM2610 is Aaron Giles's [ymfm](https://github.com/aaronsgiles/ymfm).

## Building from source

```sh
make app        # build/collection/Neogecomp.app (macOS)
```

CMake, Ninja, SDL 3 and a C++20 compiler; the Linux and Windows downloads are built in Docker
([docs/BUILDING.md](docs/BUILDING.md)). Without translated code (`tools/translate68k.sh` and `tools/translatez80.sh`
make it from your own sets) the games run on the interpreters, still faster than the board.

## Related projects

| Project | What |
| --- | --- |
| [CPS-2 Recomp](https://github.com/tmcleroy/cps2recomp) | The same kind of port for Capcom's CPS-2 and CPS-1 games, where most of these features began |
| [Spelunkomp](https://github.com/tmcleroy/spelunkomp) | Native ports of Cave's arcade shooting games (CV1000, Cave 68000, IGS PGM) |
| [sf3comp](https://github.com/tmcleroy/sf3comp) | Street Fighter III: New Generation, 2nd Impact and 3rd Strike, native ports of the CPS-3 games |
| [recomp-common](https://github.com/tmcleroy/recomp-common) | The in-game menu, settings and launcher the ports share |

## Feedback and contributing

Issues and pull requests are welcome; [CONTRIBUTING.md](CONTRIBUTING.md) has the rules (nothing from a game, ever).
Security reports go by [SECURITY.md](SECURITY.md).

## License and credits

[GPL-3.0-only](LICENSE). [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) has the notices in full.

- vornoff's [Neo Geo Launcher](https://github.com/vornoff/neogeo-launcher) (MIT): the sets' layouts and the
  cartridges' decryption, which follow MAME's (BSD-3-Clause).
- [ymfm](https://github.com/aaronsgiles/ymfm) (BSD-3-Clause) for the YM2610, tuned to jotego's jt10 and jt49.
- The MiSTer NeoGeo core, the reference the board is checked against.
- Dammit's and peon2's work on KOF '97's memory, for the training mode.
- The launcher's look comes from [wiiparty-recomp](https://github.com/arelkair/wiiparty-recomp) by arelkair
  (GPL-3.0-or-later), through [recomp-common](https://github.com/tmcleroy/recomp-common).
- SDL 3 (zlib), Dear ImGui (MIT), the Inter font (SIL OFL 1.1) and librashader (MPL-2.0 or GPL-3.0); the release
  archives carry their licenses.

The repository holds no game data and nothing derived from it.

This project is not affiliated with, endorsed by, or sponsored by SNK or any of the games' makers (Visco, Sunsoft,
Noise Factory, Atlus, Eolith, Playmore). "Neo Geo" and the games' names are their owners' trademarks, used here only to
say what the program works with.
