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
- **Experimental widescreen** in every fighting game, the Metal Slug games, and brawlers and action games such as
  Sengoku, King of the Monsters, Magician Lord and Robo Army. Fight farther apart in 16:9 or turn on
  Invisible walls to keep the original boundaries. Some backgrounds repeat at the edges. Off by default
  and disabled online.
- **Stages from other games** in every fighting game: fight on a stage of any of the others, with its music, from your own
  copy of that game
  ([how](docs/FEATURES.md#stages-from-other-games)).
- **Match replays** in every fighting game: every match you play is kept, to watch again with the training displays on and to
  take over from any moment.
- **Custom soundtracks** in every game: play your own `.ogg`, `.flac`, `.mp3` or `.wav` music in place of the board's
  music, as a playlist or song by song, while keeping the board's sound effects and voices ([how](docs/SOUNDTRACK.md)).
  Twenty-two games can also play the **arranged soundtrack of their Neo Geo CD or PlayStation 2 version**, made from your own
  disc by the launcher.
- **A model viewer** in the fighting games: any character alone, any animation a frame at a time, on any stage or a plain
  colour, saved as pictures, a sprite sheet or a GIF ([how](docs/FEATURES.md#model-viewer)).
- **Arcade accurate by default**, checked frame by frame against the MiSTer NeoGeo core ([how](docs/ACCURACY.md)).

More of the advanced features of its sister project, [CPS-2 Recomp](https://github.com/tmcleroy/cps2recomp), will come
to these games: stage select, alternative modes, the colour editor (in 42 fighting games so far:
[how](docs/FEATURES.md#colour-editor)) and more.

**[Get started →](#getting-started)**

**No game files are included.** You need your own MAME ROM sets of the games and the `neogeo` BIOS set
([what you need](#what-you-need)). This project cannot help you get them.
[`dat/neogecomp.dat`](dat/neogecomp.dat) (also included in every release download) lists every set and the files each
game reads, with their sizes and checksums: use a ROM manager (**clrmamepro**, **ROMVault**) to check your sets or
rebuild them from what you have. See [MAME's guide to ROM sets](https://docs.mamedev.org/usingmame/aboutromsets.html)
for how split, merged and non-merged sets work and why files may be missing.

![The title screens of the 172 games](docs/screenshots/titles.png)

> **Status: 1.0.** All 172 games boot and play with sound and online play, the fighting games each with the
> training mode and replays, beat-'em-ups with stage select, cheats and score attack, shoot-'em-ups with hit boxes,
> stage select (straight to the boss included) and cheats, run-and-guns with hit boxes, stage select (checkpoints and
> bosses in the Metal Slugs), cheats and score attack, and arcade sports with court select, hit boxes, practice aids and
> match replays. Puzzle, racing, quiz, mahjong, board and medal games have practice aids, most with a choice of where to
> start, and those for two players have match replays.
> There will be bugs, I'm very responsive to fixing them so please report.

## The games

| Game | Year | Made by | ROM set |
| --- | --- | --- | --- |
| **The King of Fighters '94** | 1994 | SNK | `kof94` |
| **The King of Fighters '94: Team Edit Edition** (a hack by Matt Greer) | 2024 | SNK, Matt Greer | `kof94te` |
| **The King of Fighters '95** | 1995 | SNK | `kof95` |
| **The King of Fighters '96** | 1996 | SNK | `kof96` |
| **The King of Fighters '97** | 1997 | SNK | `kof97` |
| **King of Gladiator** (a bootleg) | 1997 | SNK | `kog` |
| **The King of Fighters '98: The Slugfest** | 1998 | SNK | `kof98` |
| **The King of Fighters '99: Millennium Battle** | 1999 | SNK | `kof99` |
| **The King of Fighters 2000** | 2000 | SNK | `kof2000` |
| **The King of Fighters 2000 Plus** (a hack) | 2018 | SNK | `kof2kpls` |
| **The King of Fighters 2001** | 2001 | Eolith, SNK | `kof2001` |
| **The King of Fighters 2001 Plus** (a bootleg) | 2002 | Eolith, SNK | `kf2k1pls` |
| **The King of Fighters 2002** | 2002 | Eolith, Playmore | `kof2002` |
| **The King of Fighters 2002 Magic Plus II** (a bootleg) | 2002 | Eolith, Playmore | `kf2k2mp2` |
| **The King of Fighters 2003** | 2003 | SNK Playmore | `kof2003` |
| **The King of Fighters 2004 Ultra Plus** (a bootleg) | 2003 | SNK Playmore | `kf2k3upl` |
| **SNK vs. Capcom: SVC Chaos** | 2003 | Playmore, Capcom | `svc` |
| **SNK vs. Capcom: SVC Chaos Plus** (a bootleg) | 2003 | Playmore, Capcom | `svcplus` |
| **SNK vs. Capcom: SVC Chaos Super Plus** (a bootleg) | 2003 | Playmore, Capcom | `svcsplus` |
| **Rage of the Dragons** | 2002 | Evoga, Noise Factory, Playmore | `rotd` |
| **The Last Blade** | 1997 | SNK | `lastblad` |
| **The Last Blade 2** | 1998 | SNK | `lastbld2` |
| **Fatal Fury: King of Fighters** | 1991 | SNK | `fatfury1` |
| **Fatal Fury 2** | 1992 | SNK | `fatfury2` |
| **Fatal Fury Special** | 1993 | SNK | `fatfursp` |
| **Fatal Fury 3: Road to the Final Victory** | 1995 | SNK | `fatfury3` |
| **Real Bout Fatal Fury** | 1995 | SNK | `rbff1` |
| **Real Bout Fatal Fury Special** | 1997 | SNK | `rbffspec` |
| **Real Bout Fatal Fury 2: The Newcomers** | 1998 | SNK | `rbff2` |
| **Garou: Mark of the Wolves** | 1999 | SNK | `garou` |
| **World Heroes** | 1992 | ADK, SNK | `wh1` |
| **World Heroes 2** | 1993 | ADK, SNK | `wh2` |
| **World Heroes 2 Jet** | 1994 | ADK, SNK | `wh2j` |
| **World Heroes Perfect** | 1995 | ADK, SNK | `whp` |
| **Waku Waku 7** | 1996 | Sunsoft | `wakuwak7` |
| **Breakers** | 1996 | Visco | `breakers` |
| **Breakers Revenge** | 1998 | Visco | `breakrev` |
| **Power Instinct Matrimelee** | 2003 | Noise Factory, Atlus | `matrim` |
| **Samurai Shodown** | 1993 | SNK | `samsho` |
| **Samurai Shodown II** | 1994 | SNK | `samsho2` |
| **Shin Samurai Spirits 2 X** (a hack by nasprich) | 2026 | SNK, nasprich | `samsho2x` |
| **Samurai Shodown III: Blades of Blood** | 1995 | SNK | `samsho3` |
| **Samurai Shodown IV: Amakusa's Revenge** | 1996 | SNK | `samsho4` |
| **Samurai Shodown V** | 2003 | Yuki Enterprise, SNK Playmore | `samsho5` |
| **Samurai Shodown V (X)** (a hack) | 2013 | Yuki Enterprise, SNK Playmore | `samsho5x` |
| **Samurai Shodown V Special** | 2004 | Yuki Enterprise, SNK Playmore | `samsh5sp` |
| **Samurai Shodown V Perfect** (a hack) | 2020 | Yuki Enterprise, SNK Playmore | `samsh5pf` |
| **Karnov's Revenge** | 1994 | Data East | `karnovr` |
| **Art of Fighting 2** | 1994 | SNK | `aof2` |
| **Aggressors of Dark Kombat** | 1994 | ADK, SNK | `aodk` |
| **Art of Fighting** | 1992 | SNK | `aof` |
| **Far East of Eden: Kabuki Klash** | 1995 | Hudson Soft, SNK | `kabukikl` |
| **Savage Reign** | 1995 | SNK | `savagere` |
| **Double Dragon** | 1995 | Technos, SNK | `doubledr` |
| **Galaxy Fight: Universal Warriors** | 1995 | Sunsoft, SNK | `galaxyfg` |
| **Art of Fighting 3: The Path of the Warrior** | 1996 | SNK | `aof3` |
| **Ninja Master's** | 1996 | ADK, SNK | `ninjamas` |
| **Kizuna Encounter: Super Tag Battle** | 1996 | SNK | `kizuna` |
| **Ragnagard** | 1996 | Saurus, SNK | `ragnagrd` |
| **Voltage Fighter Gowcaizer** | 1995 | Technos Japan | `gowcaizr` |
| **Fight Fever** | 1994 | Viccom | `fightfev` |
| **3 Count Bout** | 1993 | SNK | `3countb` |
| **Legend of Success Joe** | 1991 | Wave | `legendos` |
| **Baseball Stars 2** | 1992 | SNK | `bstars2` |
| **Baseball Stars Professional** | 1990 | SNK | `bstars` |
| **2020 Super Baseball** | 1991 | SNK | `2020bb` |
| **Football Frenzy** | 1992 | SNK | `fbfrenzy` |
| **Soccer Brawl** | 1991 | SNK | `socbrawl` |
| **Neo Turf Masters** | 1996 | Nazca, SNK | `turfmast` |
| **Neo Turf Masters Plus** (a hack by TheEnemy) | 2026 | Nazca, SNK, TheEnemy | `turfmastplus` |
| **Top Player's Golf** | 1990 | SNK | `tpgolf` |
| **League Bowling** | 1990 | SNK | `lbowling` |
| **Neo Drift Out: New Technology** | 1996 | Visco | `neodrift` |
| **Over Top** | 1996 | ADK, SNK | `overtop` |
| **Riding Hero** | 1990 | SNK | `ridhero` |
| **Thrash Rally** | 1991 | ADK, SNK | `trally` |
| **Stakes Winner** | 1995 | Saurus | `stakwin` |
| **Stakes Winner 2** | 1996 | Saurus | `stakwin2` |
| **Sengoku** | 1991 | SNK | `sengoku` |
| **Sengoku 2** | 1993 | SNK | `sengoku2` |
| **Sengoku 2: Let There Be Blood** (a hack by Boomchil) | 2026 | SNK, Boomchil | `sengoku2ltbb` |
| **Sengoku 3** | 2001 | Noise Factory, SNK | `sengoku3` |
| **Golden Axe Neo Geo** (homebrew, after Sega's game) | 2025 | h0ffman | `goldnaxeng` |
| **Robo Army** | 1991 | SNK | `roboarmy` |
| **Mutation Nation** | 1992 | SNK | `mutnat` |
| **Burning Fight** | 1991 | SNK | `burningf` |
| **King of the Monsters** | 1991 | SNK | `kotm` |
| **King of the Monsters 2** | 1992 | SNK | `kotm2` |
| **The Super Spy** | 1990 | SNK | `superspy` |
| **Eight Man** | 1991 | Pallas, SNK | `eightman` |
| **Ninja Combat** | 1990 | ADK, SNK | `ncombat` |
| **Crossed Swords** | 1991 | ADK, SNK | `crsword` |
| **Crossed Swords II** | 1995 | ADK, SNK | `crswd2bl` |
| **Strikers 1945 Plus** | 1999 | Psikyo | `s1945p` |
| **Aero Fighters 2** | 1994 | Video System | `sonicwi2` |
| **Aero Fighters 3** | 1995 | Video System | `sonicwi3` |
| **Blazing Star** | 1998 | Yumekobo | `blazstar` |
| **Andro Dunos** | 1992 | Visco | `androdun` |
| **Last Resort** | 1992 | SNK | `lresort` |
| **Prehistoric Isle 2** | 1999 | Yumekobo | `preisle2` |
| **Pulstar** | 1995 | Aicom | `pulstar` |
| **Pulstar Aegis** (a hack by Boomchil) | 2026 | Aicom, SNK, Boomchil | `pulstarae` |
| **Viewpoint** | 1992 | Sammy, Aicom | `viewpoin` |
| **Zed Blade** | 1994 | NMK | `zedblade` |
| **Alpha Mission II** | 1991 | SNK | `alpham2` |
| **Ghost Pilots** | 1991 | SNK | `gpilots` |
| **Ironclad** | 1996 | Saurus | `ironclad` |
| **Ninja Commando** | 1992 | ADK, SNK | `ncommand` |
| **Shock Troopers** | 1997 | Saurus | `shocktro` |
| **Shock Troopers: 2nd Squad** | 1998 | Saurus | `shocktr2` |
| **Top Hunter: Roddy & Cathy** | 1994 | SNK | `tophuntr` |
| **Magician Lord** | 1990 | ADK, SNK | `maglord` |
| **Magician Lord: Again Changes from Hell** (a hack by Boomchil) | 2025 | ADK, SNK, Boomchil | `maglordacfh` |
| **Ganryu** | 1999 | Visco, SNK | `ganryu` |
| **Spin Master** | 1993 | Data East, SNK | `spinmast` |
| **NAM-1975** | 1990 | SNK | `nam1975` |
| **Cyber-Lip** | 1990 | SNK | `cyberlip` |
| **Blue's Journey** | 1990 | ADK, SNK | `bjourney` |
| **Bang Bang Busters** | 2000 | Visco | `b2b` |
| **Zupapa!** | 2001 | SNK | `zupapa` |
| **Nightmare in the Dark** | 2000 | Eleven, Gavaking | `nitd` |
| **Digger Man** | 2000 | Kyle Hodgetts | `diggerma` |
| **The Irritating Maze** | 1997 | SNK, Saurus | `irrmaze` |
| **Metal Slug** | 1996 | Nazca, SNK | `mslug` |
| **Metal Slug 2** | 1998 | SNK | `mslug2` |
| **Metal Slug X** | 1999 | SNK | `mslugx` |
| **Metal Slug 3** | 2000 | SNK | `mslug3` |
| **Metal Slug 4** | 2002 | Mega, Noise Factory, Playmore | `mslug4` |
| **Metal Slug 5** | 2003 | SNK Playmore | `mslug5` |
| **Windjammers** | 1994 | Data East | `wjammers` |
| **Windjammers: Endless Breeze** (a hack by Boomchil) | 2026 | Data East, Boomchil | `wjammeb` |
| **Street Hoop** | 1994 | Data East | `strhoop` |
| **Super Dodge Ball** | 1996 | Technos Japan | `sdodgeb` |
| **Magical Drop III** | 1997 | Data East | `magdrop3` |
| **Magical Drop II** | 1996 | Data East | `magdrop2` |
| **Puzzle Bobble** | 1994 | Taito | `pbobblen` |
| **Puzzle Bobble 2** | 1999 | Taito | `pbobbl2n` |
| **Puzzle De Pon!** | 1995 | Visco | `puzzledp` |
| **Pop 'n Bounce** | 1997 | Video System | `popbounc` |
| **Battle Flip Shot** | 1998 | Visco | `flipshot` |
| **Money Puzzle Exchanger** | 1997 | Face | `miexchng` |
| **Puzzled** | 1990 | SNK | `joyjoy` |
| **Panic Bomber** | 1994 | Eighting | `panicbom` |
| **Gururin** | 1994 | Face | `gururin` |
| **Treasure of the Caribbean** | 1994 | Face, NCI | `totc` |
| **Ghostlop** | 1996 | Data East | `ghostlop` |
| **Zintrick** | 1996 | ADK | `zintrckb` |
| **Pochi and Nyaa** | 2003 | Aiky, Taito | `pnyaa` |
| **Bang Bead** | 2000 | Visco | `bangbead` |
| **Neo Mr. Do!** | 1996 | Visco | `neomrdo` |
| **Neo Bomberman** | 1997 | Hudson Soft, SNK | `neobombe` |
| **Twinkle Star Sprites** | 1996 | ADK, SNK | `twinspri` |
| **Super Sidekicks** | 1992 | SNK | `ssideki` |
| **Super Sidekicks 2** | 1994 | SNK | `ssideki2` |
| **Super Sidekicks 3** | 1995 | SNK | `ssideki3` |
| **The Ultimate 11** | 1996 | SNK | `ssideki4` |
| **Neo-Geo Cup '98: The Road to the Victory** | 1998 | SNK | `neocup98` |
| **Goal! Goal! Goal!** | 1995 | Visco | `goalx3` |
| **Pleasure Goal: 5 on 5 Mini Soccer** | 1996 | Saurus | `pgoal` |
| **Power Spikes II** | 1994 | Video System | `pspikes2` |
| **Quiz Daisousa Sen: The Last Count Down** | 1991 | SNK | `quizdais` |
| **Quiz Meitantei Neo & Geo: Quiz Daisousa Sen Part 2** | 1992 | SNK | `quizdai2` |
| **Quiz King of Fighters** | 1995 | Saurus | `quizkof` |
| **Chibi Maruko-chan: Maruko Deluxe Quiz** | 1995 | Takara | `marukodq` |
| **Mahjong Kyo Retsuden** | 1990 | SNK | `mahretsu` |
| **Minna-san no Okagesama Desu! Dai Sugoroku Taikai** | 1990 | Monolith | `minasan` |
| **Bakatonosama Mahjong Manyuuki** | 1991 | Monolith | `bakatono` |
| **Janshin Densetsu: Quest of Jongmaster** | 1994 | Yubis, Aicom | `janshin` |
| **Idol Mahjong Final Romance 2** | 1995 | Video System | `froman2b` |
| **Shougi no Tatsujin: Master of Shougi** | 1995 | ADK, SNK | `moshougi` |
| **V-Liner** | 2001 | Dyna, BrezzaSoft | `vliner` |
| **Jockey Grand Prix** | 2001 | Sun Amusement, BrezzaSoft | `jockeygp` |

That's nearly every Neo Geo arcade game. Neo Drift Out and The Irritating Maze are for one player (online, the other watches). I'm taking requests in [my discord](https://discord.gg/cyVJBEgvbE).

| Training mode demo | Replay mode demo |
| --- | --- |
| ![Training mode in Garou: hit boxes, frame data, the frame meter and the damage readout](docs/videos/training.webp) | ![A KOF 2002 match replay: the bar of controls, stepping frame by frame with the hit boxes on](docs/videos/replay.webp) |

## Training mode

Every fighting game has a full training mode. **Start in: Training** (the launcher or the in-game menu) opens a game at a
training session's select screen: endless rounds, the clock stopped, life and power refilled. Both players' picks
work as in the game, the team order, the fighting style and the like included.

- **Hit boxes**: hurt, attack, guard, push and throw boxes, and projectiles', read as each game's own collision test
  reads them (KOF '94 and '95, the Last Blades, Garou, Waku Waku 7, Breakers, Breakers Revenge, Matrimelee, the Samurai Shodowns and
  Kizuna Encounter have no throw boxes: they test distances, or a reach that is always out). They stay on the fighters
  as a game's camera zooms.
- **Frame data** (startup, active, recovery, advantage) with a **frame meter**, **input history**, an **input display**
  and a **combo and damage readout**.
- **A dummy** that stands, crouches or jumps, guards (always, after the first hit, at random, the first hit only),
  **records and replays** what you show it (3 slots, from the menu or with Coin), and answers with a recording after
  guarding or being hit.
- Health and power refills (Kizuna Encounter and Karnov's Revenge have no power gauge), the clock stopped or running, **rewind**, a **practice
  point** to go back to, frame advance, slow motion and fast forward.

## Match replays

Every match you play, offline or online, is kept as a file of its own (the latest 60; the in-game menu's **Replays**
tab lists them). Watch one again from a bar of controls on the screen: stop, a frame on or back, rewind, fast forward,
slow motion, the round before or after, and a loop over one moment, with the training mode's hit boxes, input display
and frame data on. **Take over either player** from any frame and play on against what the other did.

## Cheats

Use the cheat files you have for **FinalBurn Neo** and **MAME**: put a game's file in the `cheats` folder and its cheats
are on the in-game menu's **Cheats** tab, to switch on and off as you play. Never in online matches.
**[How →](docs/CHEATS.md)**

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
  and rollbacks, at the bottom) and **chat** during a match.
- It connects as Fightcade does: hole punching, the home router's port forward made by the game, and a relay as the
  last resort. Nothing needs setting up on either router. A dropped connection waits for the other player to come back.

**[More about online play →](docs/ONLINE.md)**

## Arcade accuracy

The MVS as it is, by default: its 68000 and Z80 at the board's clocks, the cartridge's wait states, the video chip's
line timing and raster interrupts, the YM2610, the watchdog, the board's colour circuit, at the board's 59.19 Hz. It is
checked against the MiSTer NeoGeo core simulated cycle by cycle: in every game compared so far the work RAM is the core's frame for
frame from power-on through character select and a scripted fight, apart from a few bytes that differ for a frame,
and the pictures are the same pixels.

**[How the games are checked, and the results →](docs/ACCURACY.md)**

## Everything else

- **A launcher** with your games as a grid of covers (downloaded for you from
  [libretro-thumbnails](https://github.com/libretro-thumbnails) and kept on your machine, or your own pictures), Play,
  the features and the controls of each game; LB/RB through its tabs, and **Add to Steam** on Linux.
- **An in-game menu** (Esc, F1, or Start and Select together): save states (on a gamepad button too, each slot says what it holds), reset and quit in its top row, every
  option under the same tabs in every game, for a keyboard, a gamepad or the mouse. Its colours are yours to change, by theme or one by one.
- **Controls**: keyboard, gamepad or arcade stick, every button changeable per player and per game, **Set up buttons**
  on a picture of an AES control panel, and autofire.
- **The picture your way**: sharp or smooth scaling, 4:3 or square pixels, and RetroArch shaders (CRT, scanlines and
  more, or your own preset).
- **Arcade monitors and CRT TVs**: CRT output puts the game full screen on a 15 kHz CRT at the board's own rate.
- **Low input lag**: run-ahead (Auto, or 1 to 4 frames) takes frames of the board's own lag away. Off by default.
- **Scene export**: any moment saved as its layers, each a see-through PNG, to open as 3D cut-outs in the diorama
  viewer. **View in 3D** shows it so in the game's own window, and **Play in 3D** plays the game that way.
- **Video recording**: what you play and hear saved as an MP4 (Alt+F12), and **instant replay**, the last 30 seconds
  saved after they happen (Alt+Shift+F12); the launcher's Tools tab exports a kept match as a video too.
- **Free play**, and straight to the title at start-up.
- **On a cabinet**: each game starts by itself from a command or a frontend, or the launcher opens with the computer,
  full screen, worked from the stick ([more](docs/CABINET.md)).
- **English, Brazilian Portuguese, Spanish or Korean** in the launcher and every game's menu.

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
  says which is missing or different. [`dat/neogecomp.dat`](dat/neogecomp.dat) (also included in every release download)
  lists every set and its files' sizes and checksums for a ROM manager (**clrmamepro**, **ROMVault**) to check or
  rebuild your sets; see [MAME's guide to ROM sets](https://docs.mamedev.org/usingmame/aboutromsets.html) for how
  split, merged and non-merged sets work and why files may be missing.
- Some cartridges are encrypted or protected (Garou, KOF '98, KOF '99, KOF 2000, KOF 2001, KOF 2002, KOF 2003, SVC Chaos, Matrimelee, Rage of the Dragons, Samurai Shodown V and V Special); the program undoes that as the
  set loads, from the set itself.
- Sixteen of the games are hacks or bootlegs of another here (marked in the table), each played from its own set, by FBNeo's
  name, beside the set of the game it is made from: KOF '94: Team Edit Edition is the version 1.4.2 (the one with KOF '95
  style portraits), Neo Turf Masters Plus the version 3. Boomchil's four and Shin Samurai Spirits 2 X are not in FBNeo: apply
  the patches on their authors' pages to your own set, and put what they make in a folder of the name in the table.
- Golden Axe Neo Geo is a homebrew game, played from FBNeo's `goldnaxeng` set. None of these is shipped here.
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

CMake, Ninja, SDL 3 and a C++20 compiler; the Linux and Windows downloads are built in Docker, and `make android`
builds an app for 64-bit ARM Android phones and tablets (new: in the downloads from the next release)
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
- SDL 3 (zlib), Dear ImGui (MIT), the Inter, Gowun Dodum and Galmuri fonts (SIL OFL 1.1) and librashader (MPL-2.0 or GPL-3.0); the release
  archives carry their licenses.

The repository holds no game data and nothing derived from it.

This project is not affiliated with, endorsed by, or sponsored by SNK or any of the games' makers (Visco, Sunsoft,
Noise Factory, Atlus, Eolith, Playmore, Yuki Enterprise, Data East, Video System). "Neo Geo" and the games' names are their owners' trademarks, used here only to
say what the program works with.
