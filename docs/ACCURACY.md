# Arcade accuracy

Accuracy is Neogecomp's first priority. With every feature off, a game runs as the MVS board runs it: the same frames,
the same slowdown, the same sound, at the board's 59.19 Hz. Every feature that changes how a game plays, looks or is
controlled is opt-in ([CONTRIBUTING.md](../CONTRIBUTING.md)), and none of them adds input lag ([LAG.md](LAG.md)).

This page says what the games are checked against, how, and what the checks show.

## The reference: the MiSTer NeoGeo core, cycle by cycle

The board is checked against the [MiSTer NeoGeo core](https://github.com/MiSTer-devel/NeoGeo_MiSTer), simulated clock
by clock with Verilator: fx68k for the 68000, the core's LSPC2 video chip, NEO-C1, NEO-B1 and NEO-ZMC, the NEO-B1
watchdog, a T80 Z80, jotego's jt10 YM2610 and the cartridges' chips (NEO-SMA, NEO-CMC). The core is built from the
board's chips as they were measured and traced; it is a model of the board, not the board, but it can be run with
every byte of its memory read at every frame, which a real board cannot. MAME's rule is not the reference where it
differs from the core's.

The simulation is kept outside this repository (it carries the core's code under its own licences); nothing from it
goes into Neogecomp.

## How a game is compared

- **The same run.** The core and Neogecomp start from power-on with the same ROM set and get the same inputs on the
  same frames: the coin, the start, character select and a scripted fight of 6,000 to 10,000 frames.
- **Every frame's memory.** The 68000's 64 KB of work RAM is compared at the end of every frame. Work RAM holds the
  whole game: the random numbers, the fighters, the timers, the score. A run that parts from the core's shows here
  first, long before it shows on the screen.
- **The pictures.** Frames along the run are compared pixel for pixel, and the LSPC2's sprite lines are replayed on
  vornoff's LSPC model and compared line by line.
- **The sound.** The core's YM2610 output is recorded on the same run and set beside Neogecomp's.

When the two part, the first byte that differs is traced back to its cause, the cycle where the board and Neogecomp
did different things, and the board code is fixed to do what the core does. Matched this way so far:

- the cartridges' wait states (KOF '97 has one; the others none), as the core's ROM list sets them;
- the NEO-B1 watchdog, and the reset it makes;
- the LSPC2's auto-animation counter (KOF '97's random numbers read it) and sprites taller than 32 tiles;
- when the 68000 takes an interrupt and how long its acknowledge takes, the reset's release, the Z80's start;
- the YM2610's timers, the SSG's volume curve and ADPCM-A's steps, as jt10 and jt49 have them;
- when the 68000 sees the Z80's reply (The Last Blade 2's fight parted at frame 1004 over 5 cycles of this);
- Garou's NEO-SMA random numbers, which step at every read of the cartridge's second bank, as the core has them
  (MAME steps them only at its two addresses, and Garou's first random choice goes another way).

## The results

Fight runs from power-on against the core:

| Game | Run | Result |
| --- | --- | --- |
| The King of Fighters '97 | 10,000 frames | in step to the end |
| The King of Fighters '98 | fight run | in step to the end |
| The King of Fighters 2002 | 6,000 frames | in step to the end, every picture compared the same |
| The Last Blade 2 | 6,000 frames | in step to the end: 5,548 of 5,992 frames' work RAM the same, none differing for more than 3 frames in a row |
| Garou: Mark of the Wolves | 6,000 frames | in step to the end |
| Waku Waku 7 | 6,000 frames | in step to the end |
| Breakers Revenge | 6,000 frames | in step to the end |
| Power Instinct Matrimelee | fight run | checked against the core's run; its figures are still to be written up here |
| Samurai Shodown II | 6,000 frames | in step to the end, every picture compared the same: 5,691 of 5,992 frames' work RAM the same, none differing for more than 7 frames in a row (the stack and counters a frame apart) |
| Neo Turf Masters | 6,000 frames | in step to the end, every picture compared the same: 5,199 of 5,992 frames' work RAM the same, none differing for more than 6 frames in a row |
| Neo Drift Out: New Technology | 6,000 frames | in step to the end, every picture compared the same: 5,050 of 5,992 frames' work RAM the same, none differing for more than 6 frames in a row |

"In step" means the two runs never part: the same random numbers, the same fight, the same rounds, from power-on to
the end of the run. Nothing builds up and nothing drifts.

What is left are one-frame hiccups that undo themselves. The 68000 still takes some interrupts a few cycles away from
where fx68k takes them, so at the moment the frame's memory is read, a byte or two can be caught a few instructions
apart. The Last Blade 2's fight run, measured on main with every frame of work RAM compared:

| Frames (5,992) | |
| --- | --- |
| Work RAM the same, byte for byte | 5,548 (92.6%) |
| A difference only in the 68000's stack, or the stack and the BIOS's scratch area | 385 (6.4%) |
| A difference in the game's own memory | 59 (1.0%) |

Every difference is gone again within 3 frames (364 of the 402 within 1 frame), and most are a single byte. Those
bytes are return addresses and work part way through being written: one to three frames later
the memory is the core's again. That is being worked on until every frame is the same.

## The translated code is the interpreter, exactly

Each game's 68000 and Z80 code (and the BIOS) is translated into C++ ahead of time; code the translation did not
reach runs in an interpreter. The translated code must give exactly what the interpreter gives:

- `tools/check68k.sh` steps both an instruction at a time (registers, flags, cycles, every write, and where the next
  interrupt lands), then runs a whole scripted fight of 20,000 frames in each and compares a hash of the whole board's
  state after every frame;
- `tools/checkz80.sh` does the same for the Z80;
- `tools/check_video.sh` compares the GPU's picture with the software renderer's;
- `tools/gate.sh` runs them all for every game before any change to the board, the translators or the frame loop.

## Compared with the common emulators

Not measured yet. Running MAME, FinalBurn Neo and Geolith through the same fight runs against the core, for a table
beside Neogecomp's, is [#20](https://github.com/tmcleroy/neogecomp/issues/20).
