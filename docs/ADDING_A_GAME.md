# Adding a game

How to add a Neo Geo game to Neogecomp with everything the other games have. Written to be followed step by step, by
a person or an agent. The best examples are the games already here: `games/kof2002` (a KOF '97 engine game with an
encrypted cartridge), `games/matrim` (an encrypted cartridge, its own engine), `games/lastbld2` and `games/wakuwak7`
(cameras that zoom), `games/kof97` (a plain cartridge). `git log --stat -- games/<id>` shows each game's commits in
order: read the first one of the game nearest yours before you start.

Read [CONTRIBUTING.md](../CONTRIBUTING.md) first. Its rules hold here without exception: nothing from a game goes into
the repository (no ROM data, keys, dumps, translated code, recordings), no emulator code beyond what
`THIRD_PARTY_NOTICES.md` lists, and no game's addresses in the toolkit (everything outside `games/`).

## What a finished game has

What a game needs is in two parts: what every game has whatever its genre,
and the feature set every fighting game has in common. A game is done when all that applies to it works, as it does in
the games here. Each is checked, not assumed (the checks are in step 8).

### Every game

| Feature | Where it comes from |
| --- | --- |
| Boots from the player's own set (zip, 7z or folder; split, merged or non-merged) | `game.cfg` and the set's layout table |
| A catalog entry (developer, genre, players …) | `game.toml` (`make check-catalog`) |
| Its cartridge's chips undone at load (encryption, banking, protection), nothing stored | `machine/neogeo_cart.cpp`, `cart =` |
| The same frames as the MiSTer NeoGeo core (accuracy is the first priority) | the board, `port_wait`, step 7 |
| Translated 68000 and Z80 code, proven equal to the interpreters | `tools/translate68k.sh`, `tools/translatez80.sh` |
| Free play, Start: straight to the title | toolkit; `title_frame` |
| Practice point, rewind, run-ahead, save states, replays all exact | toolkit; checked per game |
| Online play and spectating | toolkit; checked per game |
| Cover and title screen pictures in the launcher; its title in the README's picture | `cover`, `title_screen`, `tools/make_titles.sh` |
| Its row in the README's table of games | step 9 |
| README, CHANGELOG, notices | step 9 |

### Every fighting game: the common feature set

A fighting game is not done without all of these. Players move between the games and expect the same training
mode in each: the same menus, the same tools, the same controls. They come from `runtime/fight.h`'s facts (step 5),
and a fact left out drops its tool from the menu, so a missing fact is a missing feature. Where the game truly lacks
a thing (no throw boxes, no power gauge), say so in a comment and in the README's list of such gaps.

| Feature | Where it comes from |
| --- | --- |
| Training mode: a session (Start training, Start in: Training), the clock held, life and power refilled, Start over | `games/<id>/src/game.cpp` facts |
| Player 1's controls choosing for player 2 at every select step (team, order, mode, style, groove) | `chosen`, `laterBegun`, `laterChosen` |
| Hit boxes as the game's own collision test reads them, on the fighters at every zoom | `boxes`, `boxKinds`, `start` hook, `zoom` |
| Frame data, frame meter, combo readout, input history, the Dummy page (Record and Replay proved by `make check-dummy`, step 8) | `act` (the rest is the toolkit's) |
| Match replays: one file a match, cut where the game ends the match; Coin takes over the computer's side | `round`, `roundIsMatch`, `match`, `givenToPerson` |
| Model viewer: one character alone, any animation a frame at a time, saved as pictures | `model`: a `model::Description` (`runtime/model.h`; `games/garou/src/model_facts.cpp`), `tools/check_model_viewer.sh` |

A feature added to one fighting game later (a new training tool, a new replay control) is added to all of them, in
the toolkit, with each game's facts.

**Stages for the other games** (`Facts::stages`, `guest::Stages` in `runtime/guest.h`): which sprites are the stage's, the
panel's and the fighters' (by palette, as widescreen has them), the camera and the ends it goes between, how the fighters
are stood to bring it to a place, the line their feet are on, and the fights' tunes. The same facts make the game a host
(its fighters on the others' stages) and a guest (its stages in the others); the build finds the games that have them.
It needs the model viewer's facts (its stages, and the way to a match on one). A game that shares an engine has most of it in
the engine's header (`fight::KofStages`, `breakers::TheStages`, `lastblade::TheStages`). Check it both ways with
`tools/check_guest_stages.sh`, and look at its pictures: every stage of the game as a guest, and each of its own stages with
another's shown (nothing of its own left, nothing of the fighters', sparks' or supers' gone).

### Every beat-'em-up: the common feature set

A beat-'em-up gives `runtime/beat.h`'s `Facts` and returns `beat::MakeGame(Facts())` from `ThisGame()` (as
`games/sengoku3/src/game.cpp` does). Every beat-'em-up has the same feature set:

| Feature | Where it comes from |
| --- | --- |
| Start at stage (`Game` / `Training mode` page) and **Begin at the stage** (runs unseen to that stage's beginning) | `stages`, `start` hook (reading `beat::TargetStage`), `stage`, `unseenTo` |
| Cheats page: Infinite health, Infinite lives, Infinite time (disabled automatically during Score attack) | `infiniteHealth`, `infiniteLives`, `infiniteTime` |
| Score attack (`Alternative modes → Start score attack`): one player, one credit, no continues, no cheats, from the first stage; best score saved in `score_attack.txt` | `canStart`, `inGame`, `score`, `unseenTo` |

**Widescreen** (`Facts::scenery`, for the brawlers and the run-and-guns; `arcade::Widescreen`) is the picture only: the
work RAM must be the same, frame by frame, with it on and off (`--state-log`). Look at every part of every stage: scenery
past the board's edges that the game has not written yet comes from its maps (`NeoVideo::placed`, as in Ganryu; for planes
of 32 sprites side by side `runtime/ring.h`, as in Burning Fight and Sengoku;
for ADK's planes of screens `runtime/screens.h`, as in Magician Lord), and a
place drawn for one screen only (often a boss's) returns false and keeps the board's picture (as in Robo Army).

### Every shoot-'em-up: the common feature set

A shoot-'em-up gives `runtime/shmup.h`'s `Facts` and returns `shmup::MakeGame(Facts())` from `ThisGame()` (as
`games/s1945p/src/game.cpp` does). Every shoot-'em-up has the same feature set:

| Feature | Where it comes from |
| --- | --- |
| Hit boxes with customizable colours (`Training mode → Hit boxes`): Player, Enemy bullets, Enemies, Player shots, and Ground enemies (where applicable) | `boxes`, `boxKinds` (`runtime/hit_boxes.h`) |
| Start at stage, **Straight to the boss**, and **Begin at the stage** (runs unseen with the ship out of harm to the stage's start or its boss) | `stages`, `start` hook (reading `shmup::TargetStage`), `stage`, `inStage`, `bossOn`, `unseenTo` |
| Cheats page: Invincibility, Infinite ships, Infinite bombs (where the game has bombs), Max power, and Full charge (where a shot is charged) | `invincible`, `infiniteShips`, `infiniteBombs`, `maxPower`, `fullCharge` and a hook reading `shmup::FullCharge` |

### Run-and-guns (`runtime/runngun.h`)

A run-and-gun returns `runngun::MakeGame(facts)` from `games/<id>/src/game.cpp`, filling `runngun::Facts` (`games/shocktro` is the first example; `games/mslug` is Nazca's engine, the other Metal Slugs' starting point):

| Feature | Facts to fill |
| --- | --- |
| Start at stage, **Straight to the boss**, and **Begin at the stage** (runs unseen with the player out of harm to the stage's start or its boss) | `stages`, `start` hook (reading `runngun::TargetStage`), `stage`, `inStage`, `bossOn`, `unseenTo` |
| Start in the stage at (checkpoints and the boss, instead of Straight to the boss; `games/mslug` runs the stage's own script on to the place) | `points`, `atPoint`, and hooks reading `runngun::SkippingTo` and `PointAhead` |
| Cheats page: First weapon, Infinite ammo, Call the (vehicle) | `weapons` and a hook reading `runngun::StartWeapon`, `infiniteAmmo`, `vehicle`, `vehicleButton`, `asks`, `callVehicle` |
| Hit boxes with customisable colours (`Training mode → Hit boxes`): Player, Enemy bullets, Enemies, Player shots, Ground enemies, Touch boxes, Pickups and Trigger zones (where applicable; every test the game makes, as `games/mslug`) | `boxes`, `boxKinds` (`runtime/hit_boxes.h`) |
| Cheats page: Invincibility / Infinite health, Infinite lives, Infinite bombs, and Infinite time | `invincible`, `infiniteHealth`, `infiniteLives`, `infiniteBombs`, `infiniteTime` |
| Score attack (`Alternative modes → Start score attack`): one player, one credit, no continues, no cheats, saved best score (`score_attack.txt`) with HUD readout | `inGame`, `score`, `unseenTo` (`stage == -1`) |

### Arcade sports (`runtime/sports.h`)

An arcade sports / 1v1 versus game returns `sports::MakeGame(facts)` from `games/<id>/src/game.cpp`, filling `sports::Facts` (`games/wjammers` is the first example).
A puzzle game played against an opponent uses it too (`games/magdrop3` is the first): the match facts, Start at opponent as its `stages` (`stageLabel`, `stageHelp`) and practice aids of its own (`aids`).
So does a shooter for two sides (`games/twinspri`), with the shoot-'em-ups' kinds of hit box as its `boxes`:

| Feature | Facts to fill |
| --- | --- |
| Court / stage select (`Start at court` + **Begin at the stage**) | `stages`, `start` hook (reading `sports::TargetStage`), `stage`, `unseenTo` |
| Match replays (`Keep my matches`, frame-by-frame playback, take over either player) and online first-to sets | `playing`, `lives`, `round`, `match`, `givenToPerson` |
| Practice aids (`Training mode`: **Infinite time**, **Endless set**) | `infiniteTime`, `endlessSet` |
| Other practice aids, the game's own (**Endless quota**, **Lines wait**, **Super shots always ready**) | `aids` |
| Hit boxes with customisable colours (`Training mode → Hit boxes`) | `boxes`, `boxKinds` (`runtime/hit_boxes.h`), `boxNames` (the kinds in the sport's own words) |
| Free play of the game's own, where it takes no notice of the board's (a medal game: Start puts coins in) | `freePlay`, `freePlayHelp` |

The same facts serve four more genres. What a game of each has, besides "Every game":

| Genre | Its features | The games to follow |
| --- | --- | --- |
| Racing | Start at a race or round, Infinite time where a clock ends the race, an aid for what runs out (turbos, a horse's stamina) | `ridhero`, `trally`, `stakwin` |
| Quiz | Start at a scene, board or round, Infinite lives, Infinite time to answer, Any answer is right | `quizdais`, `quizkof` |
| Mahjong and board games | Start at an opponent or square, Infinite points (or health), Take your time, and where it is played to nothing, Opponent nearly broke | `mahretsu`, `moshougi` |
| Medal and fruit machines | Infinite credits, Take your time where bets are against a clock, free play of its own, a hopper that pays out | `vliner`, `jockeygp` |

A one-player game of these has no match replays and no online sets. Two people playing at once have them only where one of
the two wins (`lives`, `round`).

`givenToPerson` must leave the fighter obeying the pad, not only stop the computer: some games also aim a computer
fighter's controls at a block of their own (Rage of the Dragons). `check_match_replay.sh` does not cover it: save a state
in a one-player fight (`neogecomp-headless --save-state`), load it with `--give-person FRAME:1` and see player 2's
`--press` move the fighter, and nothing pressed leave it standing.

### Other genres

A game can come in before its genre's feature set is decided: its `games/<id>/src/game.cpp` returns
`arcade::PlainGame()` (`runtime/arcade.h`: the board's free play, and everything the toolkit gives every game), as
`games/turfmast` and `games/neodrift` do. "Every game" above still applies to it.

Other genres (shooters, platformers, sports, racing) follow the same pattern as fighting games and beat-'em-ups:

- Decide with the maintainer what that genre's common feature set is (for a shooter, say: hit boxes, a stage select,
  invincibility, a scoring readout) before writing the first game's code.
- Put what the genre shares in the toolkit as a facts struct of its own beside `runtime/fight.h` (a
  `runtime/<genre>.h` and `.cpp` that make a `Game` from the facts), with no game's addresses in it. The game gives
  only its facts from `games/<id>/src`. `runtime/game.h`'s `Game` already has general hooks (`stage`, `readouts`,
  `commands`, `hitBoxes`, `playing`, `lives`) that a genre's facts can fill.
- Write the genre's feature set into this guide as a table like the fighting games', so the next game of the genre
  has it to follow.
- Everything in "Every game" above still applies.

Anything the toolkit already does for every game (the launcher, menus, shaders, CRT output, online, lag, rewind)
needs nothing from you beyond the checks. If your game needs something the toolkit cannot do yet, add it to the
toolkit for every game (no game names or addresses there) and say so in the PR.

## 1. Choose the set and get it

- The set is MAME's name for the parent version (`kof98`, not `kof98h`) unless there is a reason (say it in
  `game.cfg`). The parent of every set is `neogeo` (the BIOS set).
- ROM sets live in `../neogeo-roms/<set>` beside this repository (the folder the scripts use by default), the
  `neogeo` set with them. Never commit them, never write where to get them.
- The set must be in `third_party/neogeo-launcher/cart_layouts.inc` (where each file of a set loads, from vornoff's
  Neo Geo Launcher): `grep '"<set>"' third_party/neogeo-launcher/cart_layouts.inc`. Every MVS set MAME had then is.
  Without it the program says "this build does not know how the set loads".
- Find out what the cartridge carries: look the set up in MAME's `src/mame/neogeo/neogeo.cpp` (its machine config:
  `neobase_state` is plain; `cmc42`/`cmc50`/`sma`/`pcm2`/`pvc`/a `prot_*` device is not) and in the MiSTer core's
  `releases/romsets.xml` (`cmc`, `pcm`, `p_wait`, `rom_wait`). Write down which. Read them to learn the hardware; do
  not copy their code.

## 1a. A mod of a game: a hack's set

A hack of a game (`games/kof94te`, Matt Greer's Team Edit Edition of KOF '94, is the first) is a game of its own here, with its
own `games/<id>/` folder, program and `mod_of = <the game>` in game.cfg (the launcher keeps it with that game, and adds
`mod_author` and `mod_url`). It is played from the set FBNeo has for it, which the player has: a split set of the files the hack
changed, beside the set of the game it is made from. FBNeo's `d_neogeo.cpp` gives the files and their checksums. game.cfg:

```
rom_set = kof94te               the hack's set, by FBNeo's name
rom_parent = kof94 neogeo       the game it is made from, then the BIOS
rom_base = kof94                the set it loads as (cart_layouts.inc knows MAME's sets only)
rom_changed = <file>:<crc>=<file>:<crc> ...   each of the base set's files the hack has its own of = the hack's file
fix = <file>:<crc>              the hack's fix tiles, if it changed them
set_version = 1.4.2             the hack's version, kept in save states and replays: change it with the set
rom_how = ...                   which version it is: what the launcher tells the player about the set
```

A set that is laid out unlike its parent's (a bootleg cartridge's: `games/kog`, `games/svcplus`) gives the whole of it instead of
`rom_base` and `rom_changed`:

```
rom_layout = <region>:<place>:<file>:<crc>[:<from>:<length>] ...   in hex; region p the program, c the sprites (a pair's
                                second file at an odd place), a and b the samples; from and length: a part of the file
```

and its `cart` undoes the bootleg maker's own order (machine/neogeo_bootleg.cpp).

A hack that keeps its game's code and work RAM takes in that game's facts: its `src/game.cpp` is `#include
"../../<game>/src/game.cpp"` (on a line of its own: the translator's scripts read it, tools/hook_sources.sh). Where its program
has a place elsewhere, the game's source names it `At(0x...)` and the hack's `src/places.h` says where it is
(runtime/places.h; `games/samsho5x`), which also has the few other things a hack may differ in: when its select screen comes, and
whether it has the secret characters without a switch.

Files are found by checksum, so another version's are not taken for this one's. Everything else is as for any game: find
again the addresses the hack moved, check each feature, and run the core comparison on the hack's set (`--dump-set` writes
it). A hack's code may be timing-sensitive: check it with the cartridge's wait states first (`kof94te`'s version 1.2.4 did
not run with KOF '94's `rom_wait`; 1.4.2 does).

## 2. game.cfg

Make `games/<id>/game.cfg` from the nearest game's. `<id>` is the set's name. Every key the others have:

```
name, title        the game's name as the launcher shows it
id                 the set's name, the same as the folder
app_id             io.github.tmcleroy.neogecomp.<id>
disclaimer         Not affiliated with <every maker named in the title screen>.
buttons            A|B|C|D
rom_set            the MAME set
rom_parent         neogeo
rom_name           libretro's name for it (its No-Intro-style "Name (NGM-xxxx)(NGH-xxxx)"), as in the others
released           the date (YYYY-MM-DD where known, else the year)
added              the day the game goes into main (YYYY-MM-DD): the launcher's Date added sort, the newest first
cover              the boxart's name in libretro-thumbnails' "SNK - Neo Geo" (usually rom_name); tools/check_covers.sh, or a whole address for one kept elsewhere (crswd2bl)
hardware           neogeo
title_frame        Start: Straight to the title: the frame from power-on to run unseen to (step 6)
title_screen       the frame from power-on that shows the title logo, nothing pressed (step 6)
fix                the fix tiles' file:crc (plain cartridges; an encrypted one cuts them from the sprites)
sound_program      the M1's file:crc
```

And only where the cartridge needs them:

```
cart               the chips undone at load: "cmc50" (the CMC50 alone: KOF 2001), "garou" (SMA + CMC42),
                   "kof99" (SMA + CMC42), "mslug3" (SMA + CMC42), "kof2000" (SMA + CMC50), "kof98", "matrim", "kof2002", "samsh5sp" (CMC50 + PCM2), "samsho5" (as samsh5sp, its program in another order), "kof2003" (PVC + CMC50 + PCM2), "svc" (as kof2003, its program in another order),
                   "mslug4" (CMC50 + the 1999 PCM2: its span found by sample_check, the CRC-32 of the samples' first 64 KB), "rotd" (as mslug4, its fix tiles 128 KB and not banked),
                   "mslug5" (PVC + CMC50 + PCM2, as kof2003, its fix tiles 128 KB and not banked; the first MB's XORs found by its commonest byte, 00),
                   "brezza" (BrezzaSoft's: battery RAM and two ports of its own; the game answers on them, Game::wire),
                   "jockeygp" (the same with CMC50),
                   "svcplus", "svcsplus", "kog", "kf2k2mp2", "kf2k3upl" (bootleg cartridges: machine/neogeo_bootleg.cpp),
                   "mslugx" (its protection chip, answered as the game reads it), "ct0" (the PRO-CT0 security chip: Fatal Fury 2, Super Sidekicks)
sprite_check       for CMC sprites: the CRC-32 of the decrypted 4 KB slice 64 KB before the sprites' end. The key
                   itself is never stored: it is found at load by trying all 256 (machine/neogeo_cart.cpp CmcSolveKey).
                   Where that slice is blank (two keys alike), CRC@place takes the slice that far from the end in hex
                   (Metal Slug 3: 20000, the fix font)
bios               a cabinet with a BIOS of its own: that file:crc, in the game's set (The Irritating Maze)
trackball = 1      a trackball where the sticks would be, turned by the stick (The Irritating Maze)
port_wait = 1      the cartridge's PWAIT (a cycle on each word at 200000-2FFFFF, the code's own words too), only where
                   romsets.xml gives p_wait and the core comparison agrees
rom_wait = 1       the cartridge's ROMWAIT (rom_wait there): a cycle on each word read at 000000-0FFFFF, the code's own
                   words too. The translator counts it into the code it makes: translate again after changing it
```

Comment each value the way the others do: what it is and how you know it. The file is read as `key = value`, `#`
lines are comments.

Then its catalog entry, `games/<id>/game.toml`, from the nearest game's: its developer, publisher, genre, players,
controls and the rest, for the launcher's catalog and filters (`recomp-common/launcher/catalog/README.md`; the
developer and publisher as MAME's manufacturer of the set says). `make check-catalog` checks it.

## 3. The cartridge's chips

A plain cartridge needs nothing here. Otherwise, in `machine/neogeo_cart.cpp` (`NeoGeo::Protect`, which undoes a cartridge's chips at
load, and `CartRead`/`CartWrite`/`CartOverlay` for its live banking and protection):

- `sprite_check`, for a new CMC game: the right key is the one of the 256 whose fix tiles (the sprites' last 128 KB) have
  the letters where the board's own `sfix` has them; every key gives the same tiles, only in another order.
- A chip another game already has (CMC42, CMC50, SMA, PCM2, PVC, KOF '98's overlay): add your game's kind beside theirs,
  chosen by `cart =`. A PCM2's values are found at load, as `samsh5sp`'s are (`Pcm2Solve`, by game.cfg's
  `sample_check`), never added to the table. The kind names go in the list in `machine/neogeo.h`'s comment.
- A new chip: write it from what the hardware does (MAME's or the MiSTer core's behaviour, in your own code), say
  in the file's first lines what you used as the reference, and name it in `THIRD_PARTY_NOTICES.md`.
- No key or table that is a game's secret goes in the tree: solve it at load from the player's own files, as
  `sprite_check` does (`tools/audit.sh` fails on a stored key).
- Banking and RNG rules follow the MiSTer core where it and MAME differ (Garou's SMA RNG is the core's rule).

`neogecomp-headless --dump-set FOLDER` writes the set as loaded and decrypted (for the core comparison in step 7).

## 4. Build it and see it run

```sh
make GAME=<id>
build/<id>/<id> --roms ../neogeo-roms
```

With no translated code it runs on the interpreters, which is fine for finding addresses. It must boot through the
BIOS to the attract mode, take a coin, play, and sound right. Check `make check` still passes (the audit, recomp-common,
the smoke start: `tools/ci_smoke.sh` picks up every `games/*/game.cfg` by itself).

## 5. The training mode's facts (fighting games)

A game of another genre does this step for its own genre's facts instead ("Other genres" above).

`games/<id>/src/game.cpp` gives `runtime/fight.h`'s `Facts` and returns `fight::MakeGame(Facts())` from
`ThisGame()`. Every game here fills every field below; a tool whose fact is missing just drops out of the menu, so a
missing fact is a missing feature. Read `runtime/fight.h`: each field's comment says exactly what it must answer.

Find each address in the game's own RAM as it runs (`--ramlog`, `--state-log`, `--hash-log`, savestates, and reading
the game's 68000 code from `--dump-program`). Public facts (fbneo-training-mode scripts, Dammit's hit box viewers)
may guide you to an address: take the fact, never the code, and check it in this game. Write in a comment where each
was found (the routine's address that reads or writes it), as `games/kof2002/src/game.cpp` does.

| Fact | What it is | Notes |
| --- | --- | --- |
| `fighting` | a round is on (intro and KO too) | use `fight::GameRunning(b, block)` first: the BIOS's RAM test must not be written to |
| `screenX`, `airborne`, `facingRight` | each fighter's place on the 320x224 screen, off the ground, facing | screenX = world x minus the screen's left edge |
| `life`, `setLife`, `lifeFull` | life now, set it, full | life refills after each combo |
| `fillPower` | power and stocks kept full | respect the game's own limit (KOF 2002's stocks depend on the team member) |
| `clockValue`, `holdClock` | the round's clock, held | hold only once the round has set it |
| `act` | Free, Busy, Hit, Guard this frame | frame data, the frame meter and the dummy's answers need it |
| `boxes`, `boxKinds` | every box the game tests now, with owner and kind | KOF-engine games use `fight::KofBoxes`/`ReadKofBoxes` |
| `landed` | the fighter's attack landed this frame | only where the attack's box stays set as it lands (KOF '94); else it is found by the box going |
| `start` | adds the hook at the game's box test routine: `AddHook(addr, "boxes tested", fight::BoxesTested)` | read at the test, or a first-frame hit is never seen |
| `zoom` | the camera's scale and fixed point | only games that zoom (LB2, WW7); then also `tools/check_zoom*.{sh,py}` |
| `selecting`, `chosen` | at the select screen; a side has made its whole choice | player 1 then chooses for player 2 |
| `laterBegun`, `laterChosen` | a choice both sides make after (team order, style, T.O.P.) | player 1's controls make player 2's too |
| `selectAfterJoin` | frames from both players joining to the first select screen, nothing pressed | Start training runs to it unseen |
| `selectClock`, `selectClockStep`, `selectClockFirst`, `selectClockSpace` | the byte the select screen's clock counts in (what a step adds; for one that steps each frame, the low byte and 1; a clock a side) | **Character select time**; left out where the game never chooses by itself |
| `givenToPerson` | clears the game's "computer plays this side" flag | Coin takes over in a replay; Matrimelee needed two fields (+8E and the input-list pointer) |
| `round`, `roundIsMatch`, `match` | the round number; KOF team battles are one "round"; a one-player stage | where a kept match is cut |

Gotchas found so far:

- A hook in `start` must be added once (a static flag), and before translation: the translator reads
  `games/<id>/src` for hooks (`--hook-sources`), so translate again after adding or moving one.
- A name in letters in the objects' blocks (KOF 2003 has one at +10 of each) says what every object is: dump the pool
  before reading any code. A cartridge may keep life and gauges in its own RAM (the PVC's), not in work RAM.
- Contact is an attack bit that is set and gone after the frame, confirmed only if the other fighter reels or
  guards within 2 frames (KOF's defender lags 1).
- Many games have no throw boxes (they test distances): leave the throw kinds out of `boxKinds` rather than invent them.
- `selectAfterJoin` depends on boot timing: measure it again if the board's timing changes.
- Windowed `--press` bits parse with `%i` (write `0x10`, not `10`); headless `--press` is hex.

## 6. Title frames

- `title_frame`: run from power-on, find the frame where the BIOS's check is over and the game's own logo or opening
  is about to come (before anything the player would want to see). Start: Straight to the title runs there unseen.
- `title_screen`: the frame from power-on showing the title logo with nothing pressed. Make it with
  `build/<id>/<id> --roms ../neogeo-roms --saves /tmp/t --make-title-here` (writes `/tmp/t/title.png`) and look at it. Some games
  never show a clean title (The Last Blade 2's coin goes to How to Play): pick the best frame and say why.

## 7. Accuracy: the MiSTer core, not MAME

The reference is the MiSTer NeoGeo core simulated cycle by cycle with Verilator (the board sim, kept
outside this repository, as its parts are not ours to publish: the maintainer's notes say where it is and its own README
how to build and run it). MAME agreeing is not enough.

1. `neogecomp-headless --dump-set runs/sets/<id>` writes the decrypted set the sim loads; give the sim the cartridge's
   options it needs (`args`: `--pwait`, `--romwait`, `--pchip`, `--cmc`).
2. Run the same presses in both. The sim's frame numbers are 8 ahead of the port's: shift its presses by -8
   (`runs/sets/*-port.txt`) or everything splits at the coin.
3. Compare frame hashes, work RAM (`tools/ramcmp.py`, `offsets.py`, `firstsplit.py`) and pictures (`piccmp.sh`) over a
   fight run (6000+ frames; KOF 10000). Wanted: no lasting split, the pictures the same. One-frame stack differences
   from the 68000's interrupt timing are known and open; anything else is a bug to find (`port_wait`, the cartridge's
   banking, the RNG).
4. Write the result in `game.cfg`'s comments and the commit (as KOF 2002's "in step for 6000 frames, every picture
   the same").

## 8. Translate and check

```sh
GAME=<id> tools/translate68k.sh ../neogeo-roms 3   # the 68000 code and the BIOS, 3 rounds of runs finding entries
GAME=<id> tools/translatez80.sh ../neogeo-roms     # the Z80 sound programs
make GAME=<id>
```

The game's custom soundtrack (`g.soundtrack`, machine/soundtrack.h) needs every command of its sound program that takes
another byte in `paramCmds` (two: `twoParamCmds`), or that byte is taken for a song. Play with
`NEOGECOMP_SOUNDTRACK_LOG=1`: a song asked for with every shot or hit is an effect's parameter, not a song.

The translated code goes to `work/<id>/gen` and never into git. Then every check for the game (each script's first
lines say its options; long ones can go to the fleet worker):

| Check | Proves |
| --- | --- |
| `GAME=<id> tools/check68k.sh ../neogeo-roms` | translated 68000 = interpreter, instruction by instruction and whole runs |
| `GAME=<id> tools/checkz80.sh ../neogeo-roms` | the same for the Z80 |
| `tools/check_video.sh ../neogeo-roms 7000 <id>` | the GPU's picture = the software model's, every pixel |
| `tools/check_tools.sh ../neogeo-roms <id>` | practice point, rewind and run-ahead put the game back exactly |
| `tools/check_replay.sh ../neogeo-roms <id>` | replay files end exactly as recorded |
| `CUT=1 tools/check_match_replay.sh ../neogeo-roms <id>` | match replays play in step, one file a match |
| `tools/check_online.sh ../neogeo-roms <id>`, `tools/check_watch.sh ../neogeo-roms <id>` | online and spectating stay in step |
| `tools/check_zoom.sh ../neogeo-roms <id>` | (zooming games) boxes on the fighters at every zoom |
| `tools/check_split_sets.sh`, `tools/check_covers.sh` | the set loads every way it comes; the cover is there |
| `make check-dummy GAME=<id>` | **every fighting game, always:** the training dummy records and replays: the same presses, jumps, moves and places, three passes over, from the other side, after a loaded state |
| `tools/gate.sh ../neogeo-roms <id>` | the first four and the dummy's together |
| `make check` | audit, recomp-common copy, smoke start |

Some scripts have per-game lines to extend:

- `tools/check_match_replay.sh`: the `case` of the most rounds a kept file may list (`kof*|wakuwak7) most=1`,
  `matrim) most=6`, otherwise 3). Add your game if it differs.
- `tools/check_zoom.sh` and `tools/check_zoom_boxes.py`: a zooming game's run and its measure.
- `tools/release/memcheck*.sh` lists one game of each cartridge kind: add yours if its kind is new.

A fighting game is not finished until `make check-dummy GAME=<id>` says ok (about two minutes; it builds the program it
needs, and opens no window). A failure names the part and the frames: the logs are in `work/check-dummy/<id>/`. Fix the
game's facts or the toolkit, never the check's demands. `make check-dummy` alone runs every fighting game: do that after a
change to `runtime/fight.cpp`. `tools/check_dummy.sh` checks what the main program adds around it (run-ahead, the input lag
readout, the menu's chord) in one game.

Then the training mode by hand (or by `--press` scripts with screenshots): Start in: Training reaches the select
screen; player 1 chooses for both at every step; the clock holds; life and power refill; Start over; hit boxes sit on
the fighters (attacks, projectiles, guard and push boxes); frame data and the meter for a known move; Coin takes over the computer's side in a replay. Look at the pictures before saying it works.

## 9. The repository's other files

- `README.md`, the table of games under "The games": a row for the new game, in the table's form:

  ```
  | **The King of Fighters 2002** | 2002 | Eolith, Playmore | `kof2002` |
  ```

  The game's name as its title screen gives it (in bold), the year it came out (`released` in game.cfg), every maker
  named on its title screen (developer and publisher, comma between), and the MAME set in backticks. Put it beside its
  series (the KOFs together), otherwise at the end. The row is how the title screens picture finds the game and its
  place (step 9a), so a game without one is left out of the picture.
- Elsewhere in `README.md`: the game count in words ("All eight games" in the status line, "the eight games" in the
  picture's alt text), and the game's name anywhere a list names games (the training mode's "no throw boxes" list).
- `docs/screenshots/titles.png`: the README's picture of every game's title screen. Add yours (step 9a).
- `CHANGELOG.md`: one line under the unreleased version: the game, with the training mode.
- `THIRD_PARTY_NOTICES.md`: where the cartridge's algorithms came from, if new.
- Nothing else names the games: the launcher, collection, release scripts and CI find every `games/*/game.cfg`.

## 9a. The README's title screens picture

The README opens with `docs/screenshots/titles.png`: every game's title screen, three to a row, in the order of the
README's table of games, and "Many more coming..." in the last row's empty places. A new game goes into it, never
by hand:

1. The game's row is in the README's table (step 9) and its `title_screen` frame is right (step 6).
2. Build every game's program (`make games`, or use the installed app's programs:
   `BUILDS=/Applications/Neogecomp.app/Contents/MacOS`).
3. `tools/make_titles.sh ../neogeo-roms`. It makes each game's title with `--make-title-here` (free play on, nothing
   pressed, as the launcher's Title screens makes it) into `work/titles/<id>/title.png`, using again any made already,
   and lays them out at twice the board's pixels. Delete `work/titles/<id>` to make a title again (after changing
   `title_screen`, or after a change to the boot's timing).
4. Look at the result before committing it: the logo whole, no "INSERT COIN" (free play off by mistake), nothing
   half-drawn mid-fade. Fix the game's `title_screen` frame if not.
5. If the README's alt text names the number of games ("The title screens of the eight games"), update it.

## 10. Pull request, app, devices

- One branch and PR per game (`add-<id>`), the commit message saying what was found and how it was checked (see
  `git show b4f96c0`). List the checks run in the PR.
- After merging, the Mac app, the Steam Machine and the Windows PC are updated with the game's ROM set placed and the
  launcher pointed at it (the maintainer's setup: their own notes say where). Release builds are
  [RELEASING.md](RELEASING.md)'s.

## The colour editor's facts

The editor (`runtime/colour_editor.h`) comes with the model viewer once the facts give a `colours::Description`
(`Facts::colours`, `runtime/colours.h`; `Colours()` in `games/garou/src/model_facts.cpp`): where each character's sets are in the
program (`palette`, one at a time), which set each side has loaded now (where the game's loader notes it), the board's palettes they
go in, and the character's parts. The ROM's sets have to be what is in the board's palettes, colour for colour (`--dump-video`),
or a shade of it (KOF's engine tints them by the stage): a palette the game puts something else in is left out of `rows`. If the
program has none of the board's palettes as they are, the loader makes them from something else (`games/matrim/src/model_facts.cpp`:
5 bits a channel, through a table).

Which set a side has is said in one of three ways:

- `loaded`: the game's RAM has the character and the set (Garou).
- No `loaded`: the set is told by the palettes on the board, with `who` (the side's character, from RAM) for sets that two
  characters have alike (`runtime/samsho_model.h`). A team loaded at once has `places` and `placeSize` (KOF 2003).
- `boardPalette`: a game with every character's palettes on the board all the time, each at its own place. Which are drawn says who
  is there and in which set (`colours::Standing`, `games/karnovr`). Look at a match of two alike for what the second one has,
  and at every stage: a darker one may have palettes of its own (`darkPalette`, `games/fatfury3`).

The parts come from `colours::PartsOf` (`runtime/colour_parts.h`), given how many tiles of each palette an animation's frame has, which
the picture's own data says: each palette is then shown by the animation that has the most of it.
If nothing in the toolkit reads the game's pictures, run the model viewer once for every character with `NEOGECOMP_REPORT_MODEL=1`,
which says each animation's palettes, and have `tools/colour_parts.py` make `games/<id>/src/colour_parts.h` of it.

`tools/check_colours.sh ROMS HEADLESS CHARACTERS` must say ok for every character and both sides: it puts each in a match with each
button and compares the set the facts say with the board. A menu may need more presses of A before the characters (`FIRST=1`), and a
button may not be its set's place (`"0 3=1"`: the fourth button gives the second set). Where a game gives the second set only to
the second of two alike, or keeps the colour beside the character's number, `POKE` writes it (`POKE="1500:4500:10102B:%02x"`: the
same character on player 2's side), and the ok says player 2's set. Check the game's hacks too: they share its facts, and one may have
its banks elsewhere (`BankAt`, `runtime/places.h`). The colours are only drawn, so a run's
`--hash-log` is the same with files in `palettes/` and without.

## The model viewer's facts

A fighting game gets the viewer from a `model::Description` (`runtime/model.h`), given to the training mode's facts as
`f.model`. Games on one engine share the part that reads its animations (`runtime/kof_model.h`, KOF '97's engine: a
game gives its addresses, `games/kof98/src/game.cpp`); a game alone on its engine has it in its own folder
(`games/garou/src/model_facts.cpp`). What to find, in this order, and how it was found in those two:

1. **The match.** Start training to its select screen, player 1's first button pressed every 40 frames, and work RAM
   written out from there to the round (`--command 0:0`, `--press`, `--ramlog`): the bytes that change as each side
   chooses are the characters', one that changes once just before the round is the stage's. Written with `--poke` until the
   round, they must give any character on any stage; each number is tried, with a picture, up to where the game breaks.
2. **The step routine.** The fighter's block written out frame by frame while it stands: a count going down (the time left
   of a frame) and a place going up (the frame). What writes them in the program's listing is the routine that steps an
   animation: it says where an animation's list is, how a frame, an end and a going round are told, and where the bank of
   the program is.
3. **A routine that does nothing but step the animation and have the fighter drawn**, to put in the fighter's block in
   place of what it does by the controls: a victory pose's or an effect's is often one. The game's own must begin
   standing again (`showFrame` with 0).
4. **The second fighter out of the way**: not drawn, not pushing, hitting nothing, and where the camera stays on the first.
   What else is around them (shadows, a waiting team, the faces beside the life bars) is objects of the round.
5. **The palettes** player 1's sprites are drawn in, and no other object's (`kind`), and the feet's place (`anchor`).

`tools/check_model_viewer.sh ROMS HEADLESS COUNT` must then say ok for every character: it goes through each one's whole list, as
the last entries are where a table's end is taken for an animation and the game begins again. It does not see everything: look
at pictures of several characters at 1x and 2x, on more than one stage, of the character played (Start) and after C, and
with a plain background, in which nothing but the character may be left.
