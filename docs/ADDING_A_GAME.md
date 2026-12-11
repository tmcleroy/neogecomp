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

Every game here but two is a fighting game (Neo Turf Masters and Neo Drift Out have no mode of their own yet). What a game needs is in two parts: what every game has whatever its genre,
and the feature set every fighting game has in common. A game is done when all that applies to it works, as it does in
the games here. Each is checked, not assumed (the checks are in step 8).

### Every game

| Feature | Where it comes from |
| --- | --- |
| Boots from the player's own set (zip, 7z or folder; split, merged or non-merged) | `game.cfg` and the set's layout table |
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
| Frame data, frame meter, combo readout, input history, the Dummy page | `act` (the rest is the toolkit's) |
| Match replays: one file a match, cut where the game ends the match; Coin takes over the computer's side | `round`, `roundIsMatch`, `match`, `givenToPerson` |

A feature added to one fighting game later (a new training tool, a new replay control) is added to all of them, in
the toolkit, with each game's facts.

### Every beat-'em-up: the common feature set

A beat-'em-up gives `runtime/beat.h`'s `Facts` and returns `beat::MakeGame(Facts())` from `ThisGame()` (as
`games/sengoku3/src/game.cpp` does). Every beat-'em-up has the same feature set:

| Feature | Where it comes from |
| --- | --- |
| Start at stage (`Game` / `Training mode` page) and **Begin at the stage** (runs unseen to that stage's beginning) | `stages`, `start` hook (reading `beat::TargetStage`), `stage`, `unseenTo` |
| Cheats page: Infinite health, Infinite lives, Infinite time (disabled automatically during Score attack) | `infiniteHealth`, `infiniteLives`, `infiniteTime` |
| Score attack (`Alternative modes → Start score attack`): one player, one credit, no continues, no cheats, from the first stage; best score saved in `score_attack.txt` | `canStart`, `inGame`, `score`, `unseenTo` |

### Every shoot-'em-up: the common feature set

A shoot-'em-up gives `runtime/shmup.h`'s `Facts` and returns `shmup::MakeGame(Facts())` from `ThisGame()` (as
`games/s1945p/src/game.cpp` does). Every shoot-'em-up has the same feature set:

| Feature | Where it comes from |
| --- | --- |
| Hit boxes with customizable colours (`Training mode → Hit boxes`): Player, Enemy bullets, Enemies, Player shots, and Ground enemies (where applicable) | `boxes`, `boxKinds` (`runtime/hit_boxes.h`) |
| Start at stage, **Straight to the boss**, and **Begin at the stage** (runs unseen with the ship out of harm to the stage's start or its boss) | `stages`, `start` hook (reading `shmup::TargetStage`), `stage`, `inStage`, `bossOn`, `unseenTo` |
| Cheats page: Invincibility, Infinite ships, Infinite bombs, and Max power | `invincible`, `infiniteShips`, `infiniteBombs`, `maxPower` |

### Run-and-guns (`runtime/runngun.h`)

A run-and-gun returns `runngun::MakeGame(facts)` from `games/<id>/src/game.cpp`, filling `runngun::Facts` (`games/shocktro` is the first example):

| Feature | Facts to fill |
| --- | --- |
| Start at stage, **Straight to the boss**, and **Begin at the stage** (runs unseen with the player out of harm to the stage's start or its boss) | `stages`, `start` hook (reading `runngun::TargetStage`), `stage`, `inStage`, `bossOn`, `unseenTo` |
| Hit boxes with customisable colours (`Training mode → Hit boxes`): Player, Enemy bullets, Enemies, Player shots, and Ground enemies (where applicable) | `boxes`, `boxKinds` (`runtime/hit_boxes.h`) |
| Cheats page: Invincibility / Infinite health, Infinite lives, Infinite bombs, and Infinite time | `invincible`, `infiniteHealth`, `infiniteLives`, `infiniteBombs`, `infiniteTime` |
| Score attack (`Alternative modes → Start score attack`): one player, one credit, no continues, no cheats, saved best score (`score_attack.txt`) with HUD readout | `inGame`, `score`, `unseenTo` (`stage == -1`) |

### Arcade sports (`runtime/sports.h`)

An arcade sports / 1v1 versus game returns `sports::MakeGame(facts)` from `games/<id>/src/game.cpp`, filling `sports::Facts` (`games/wjammers` is the first example):

| Feature | Facts to fill |
| --- | --- |
| Court / stage select (`Start at court` + **Begin at the stage**) | `stages`, `start` hook (reading `sports::TargetStage`), `stage`, `unseenTo` |
| Match replays (`Keep my matches`, frame-by-frame playback, take over either player) and online first-to sets | `playing`, `lives`, `round`, `match`, `givenToPerson` |
| Practice aids (`Training mode`: **Infinite time**, **Endless set**) | `infiniteTime`, `endlessSet` |
| Hit boxes with customisable colours (`Training mode → Hit boxes`) | `boxes`, `boxKinds` (`runtime/hit_boxes.h`) |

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
cover              the boxart's name in libretro-thumbnails' "SNK - Neo Geo" (usually rom_name); tools/check_covers.sh
hardware           neogeo
title_frame        Start: Straight to the title: the frame from power-on to run unseen to (step 6)
title_screen       the frame from power-on that shows the title logo, nothing pressed (step 6)
fix                the fix tiles' file:crc (plain cartridges; an encrypted one cuts them from the sprites)
sound_program      the M1's file:crc
```

And only where the cartridge needs them:

```
cart               the chips undone at load: "garou" (SMA + CMC42), "kof98", "matrim", "kof2002" (CMC50 + PCM2)
sprite_check       for CMC sprites: the CRC-32 of the decrypted 4 KB slice 64 KB before the sprites' end. The key
                   itself is never stored: it is found at load by trying all 256 (machine/neogeo_cart.cpp CmcSolveKey)
port_wait = 1      the cartridge's PWAIT, only where romsets.xml gives p_wait and the core comparison agrees
```

Comment each value the way the others do: what it is and how you know it. The file is read as `key = value`, `#`
lines are comments.

## 3. The cartridge's chips

A plain cartridge needs nothing here. Otherwise, in `machine/neogeo_cart.cpp` (`NeoGeo::Protect`, which undoes a cartridge's chips at
load, and `CartRead`/`CartWrite`/`CartOverlay` for its live banking and protection):

- A chip another game already has (CMC42, CMC50, SMA, PCM2, KOF '98's overlay): add your game's values beside theirs,
  chosen by `cart =`. The kind names go in the list in `machine/neogeo.h`'s comment.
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
| `start` | adds the hook at the game's box test routine: `AddHook(addr, "boxes tested", fight::BoxesTested)` | read at the test, or a first-frame hit is never seen |
| `zoom` | the camera's scale and fixed point | only games that zoom (LB2, WW7); then also `tools/check_zoom*.{sh,py}` |
| `selecting`, `chosen` | at the select screen; a side has made its whole choice | player 1 then chooses for player 2 |
| `laterBegun`, `laterChosen` | a choice both sides make after (team order, style, T.O.P.) | player 1's controls make player 2's too |
| `selectAfterJoin` | frames from both players joining to the first select screen, nothing pressed | Start training runs to it unseen |
| `givenToPerson` | clears the game's "computer plays this side" flag | Coin takes over in a replay; Matrimelee needed two fields (+8E and the input-list pointer) |
| `round`, `roundIsMatch`, `match` | the round number; KOF team battles are one "round"; a one-player stage | where a kept match is cut |

Gotchas found so far:

- A hook in `start` must be added once (a static flag), and before translation: the translator reads
  `games/<id>/src` for hooks (`--hook-sources`), so translate again after adding or moving one.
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
| `tools/gate.sh ../neogeo-roms <id>` | the first four together |
| `make check` | audit, recomp-common copy, smoke start |

Some scripts have per-game lines to extend:

- `tools/check_match_replay.sh`: the `case` of the most rounds a kept file may list (`kof*|wakuwak7) most=1`,
  `matrim) most=6`, otherwise 3). Add your game if it differs.
- `tools/check_zoom.sh` and `tools/check_zoom_boxes.py`: a zooming game's run and its measure.
- `tools/release/memcheck*.sh` lists one game of each cartridge kind: add yours if its kind is new.

Then the training mode by hand (or by `--press` scripts with screenshots): Start in: Training reaches the select
screen; player 1 chooses for both at every step; the clock holds; life and power refill; Start over; hit boxes sit on
the fighters (attacks, projectiles, guard and push boxes); frame data and the meter for a known move; the dummy
records and replays; Coin takes over the computer's side in a replay. Look at the pictures before saying it works.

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
