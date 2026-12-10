#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
# Translates a game's Z80 sound programs: the cartridge's driver (its M1 ROM) and the board's own (SM1, which runs from
# power-on until the BIOS hands the Z80 to the cartridge). On the Neo Geo the Z80 always has its ROM's first 32 KB at
# 0000-7FFF; 8000-F7FF are four windows the driver banks (machine/neogeo_sound.h), F800-FFFF its RAM. Translated, each a
# piece of its own (tools/z80/recompz80.py, runtime/native_z80.h): the fixed 32 KB of SM1 (sm1) and of M1 (m1), and
# what each driver runs from its RAM (sm1ram, m1ram: an idle loop there, when the runs reached one). The banks are left
# to the interpreter: the drivers keep their data there, and run next to nothing from them.
# The game is run (the fight script given, and made-up play) noting where the Z80's code goes by computed jumps and
# returns (work/<game>/entries_z80.txt, a line each: the program mapped, the address), and translated again, RUNS times;
# then the game is built with it. Each piece keeps the bytes it was made from and runs only while the Z80 sees them:
# another version's driver, a bank switched in, is interpreted.
#   tools/translatez80.sh ROMS [RUNS [FRAMES [RUN OPTIONS...]]]   (GAME=kof97, B=build/$GAME; RUNS 2, FRAMES 20000;
#   the run options: the scripted run's presses, as --press options)
set -e
cd "$(dirname "$0")/.."
ROMS=${1:?usage: tools/translatez80.sh ROMS [RUNS [FRAMES [RUN OPTIONS...]]]}
RUNS=${2:-2}
FRAMES=${3:-20000}
shift; [ $# -gt 0 ] && shift; [ $# -gt 0 ] && shift
GAME=${GAME:-kof97}
B=${B:-build/$GAME}
W=work/$GAME
mkdir -p $W/gen
build() {
    cmake -S . -B $B -G Ninja -DGAME=$GAME -DCMAKE_BUILD_TYPE=Release >/dev/null
    ninja -C $B neogecomp-headless >/dev/null
}
translate() {
    # (the ROMs' fixed halves from the views: 0000-7FFF is the ROM there whatever the banks hold)
    python3 tools/z80/recompz80.py --program $W/z80_sm1.bin --name sm1 --limit 8000 --entries $W/entries_z80.txt --out $W/gen --list $W/z80_sm1.lst
    python3 tools/z80/recompz80.py --program $W/z80_m1.bin --name m1 --limit 8000 --entries $W/entries_z80.txt --out $W/gen --list $W/z80_m1.lst
    # (RAM: only where the runs saw the code go, from a view of it as the driver left it)
    if grep -q '^sm1 F[89A-F]' $W/entries_z80.txt; then
        python3 tools/z80/recompz80.py --program $W/z80_sm1.bin --name sm1ram --tag sm1 --base F800 --limit 10000 --entries $W/entries_z80.txt --out $W/gen
    fi
    if grep -q '^m1 F[89A-F]' $W/entries_z80.txt; then
        python3 tools/z80/recompz80.py --program $W/z80_m1.bin --name m1ram --tag m1 --base F800 --limit 10000 --entries $W/entries_z80.txt --out $W/gen
    fi
}
build
# (the Z80's 64 KB with each program mapped: SM1 a little after power-on, M1 at the end of the run; its RAM as the
# driver keeps it then)
./$B/neogecomp-headless --roms "$ROMS" --frames "$FRAMES" --z80 interpreter --dump-z80 200:$W/z80_sm1.bin --dump-z80 "$FRAMES:$W/z80_m1.bin" "$@" 2>/dev/null
[ "$(cat $W/z80_sm1.bin.program)" = sm1 ] || { echo "translatez80: the board's SM1 is not mapped at frame 200"; exit 1; }
[ "$(cat $W/z80_m1.bin.program)" = m1 ] || { echo "translatez80: the cartridge's M1 is not mapped at frame $FRAMES"; exit 1; }
rm -f $W/z80_sm1.bin.program $W/z80_m1.bin.program
[ -f $W/entries_z80.txt ] || echo "# Places the Z80's code was seen to reach in ways the translator cannot follow: the program mapped, the address" > $W/entries_z80.txt
round=0
while [ $round -lt "$RUNS" ]; do
    translate
    build
    ./$B/neogecomp-headless --roms "$ROMS" --frames "$FRAMES" --record-z80-entries $W/entries_z80-r.txt "$@" 2>/dev/null &
    for seed in 1 2 3; do
        s=$((round * 3 + seed))
        ./$B/neogecomp-headless --roms "$ROMS" --frames "$FRAMES" --auto $s --record-z80-entries $W/entries_z80-$s.txt 2>/dev/null &
    done
    wait
    before=$(grep -vc '^#' $W/entries_z80.txt || true)
    { echo "# Places the Z80's code was seen to reach in ways the translator cannot follow: the program mapped, the address"
      cat $W/entries_z80.txt $W/entries_z80-*.txt | grep -v '^#' | sort -u; } > $W/entries_z80.new
    mv $W/entries_z80.new $W/entries_z80.txt
    rm -f $W/entries_z80-*.txt
    echo "round $((round + 1)): $before -> $(grep -vc '^#' $W/entries_z80.txt) entries"
    round=$((round + 1))
done
translate
build
