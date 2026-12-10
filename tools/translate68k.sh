#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
# Translates a game's 68000 code, and the board's BIOS's: everything fixed branches and calls reach from the vectors
# and the places kept in work/<game>/entries.txt (reached by computed jumps, returns and interrupts: found by running
# the game) becomes C++ (tools/m68k/recomp.py) in work/<game>/gen: the cartridge's program (its first MB, at 000000:
# native_*.cpp) and the BIOS (the 128 KB at C00000, from the player's own neogeo set: bios_*.cpp). Each keeps the CRC
# of the program it was made from and runs only where the program loaded is that one (M68K::UseNativeCode): another
# BIOS, another version of the game, is interpreted. Then the game is built with it.
#   tools/translate68k.sh ROMS [RUNS [FRAMES [RUN OPTIONS...]]]   (GAME=kof97 and B=build/$GAME by default)
# RUNS rounds (0 by default: only translate from the entries there) of runs side by side, FRAMES long (20000), noting
# entries, each round built with what the one before found: the run options given (a scripted fight: --press
# options), the attract mode (no one playing), and made-up play for both players (--auto) with
# AUTO seeds a round (4).
set -e
cd "$(dirname "$0")/.."
ROMS=${1:?usage: tools/translate68k.sh ROMS [RUNS [FRAMES [RUN OPTIONS...]]]}
RUNS=${2:-0}
FRAMES=${3:-20000}
shift; [ $# -gt 0 ] && shift; [ $# -gt 0 ] && shift
GAME=${GAME:-kof97}
B=${B:-build/$GAME}
AUTO=${AUTO:-4}
W=work/$GAME
mkdir -p $W
build() {
    cmake -S . -B $B -G Ninja -DGAME=$GAME -DCMAKE_BUILD_TYPE=Release >/dev/null
    ninja -C $B neogecomp-headless >/dev/null
}
translate() {
    python3 tools/m68k/recomp.py --program $W/program.bin --entries $W/entries.txt --out $W/gen --guess $W/guesses.txt \
        --hook-sources games/$GAME/src --list $W/program.lst
    python3 tools/m68k/recomp.py --program $W/bios.bin --base C00000 --name bios --entries $W/entries.txt --out $W/gen \
        --guess $W/guesses_bios.txt --list $W/bios.lst
}
# (the images: the program's first MB and the BIOS, as the board loads them; written by a build with no translated code,
# as the code there may be of an older translator)
if [ ! -f $W/program.bin ] || [ ! -f $W/bios.bin ]; then
    mkdir -p build/none
    cmake -S . -B build/dump-$GAME -G Ninja -DGAME=$GAME -DCMAKE_BUILD_TYPE=Release -DWORK_DIR="$PWD/build/none" >/dev/null
    ninja -C build/dump-$GAME neogecomp-headless >/dev/null
    ./build/dump-$GAME/neogecomp-headless --roms "$ROMS" --dump-program $W/program.bin --dump-bios $W/bios.bin
fi
# (the vectors are places to start from too: the cartridge's interrupts', and the BIOS's exceptions')
[ -f $W/entries.txt ] || echo "# Places the game's code was seen to reach in ways the translator cannot follow" > $W/entries.txt
python3 - $W/program.bin $W/bios.bin $W/entries.txt <<'PY'
import sys
program, bios = open(sys.argv[1], "rb").read(), open(sys.argv[2], "rb").read()
have = {int(l, 16) for l in open(sys.argv[3]) if l.strip() and not l.startswith("#")}
more = {v for v in (int.from_bytes(program[a:a + 4], "big") for a in range(0x60, 0x80, 4)) if v < len(program) and not v & 1}
more |= {v for v in (int.from_bytes(bios[a:a + 4], "big") for a in range(0x08, 0x100, 4)) if 0xC00000 <= v < 0xC00000 + len(bios) and not v & 1}
with open(sys.argv[3], "a") as f:
    for v in sorted(more - have):
        f.write("%06X\n" % v)
PY
round=0
while [ $round -lt "$RUNS" ]; do
    translate
    build
    if [ $# -gt 0 ]; then
        ./$B/neogecomp-headless --roms "$ROMS" --frames "$FRAMES" --record-entries $W/entries-script.txt "$@" 2>/dev/null &
    fi
    ./$B/neogecomp-headless --roms "$ROMS" --frames "$FRAMES" --record-entries $W/entries-attract.txt 2>/dev/null &
    seed=1
    while [ $seed -le "$AUTO" ]; do
        ./$B/neogecomp-headless --roms "$ROMS" --frames "$FRAMES" --auto $((round * AUTO + seed)) --record-entries $W/entries-$seed.txt 2>/dev/null &
        seed=$((seed + 1))
    done
    wait
    before=$(grep -vc '^#' $W/entries.txt)
    { echo "# Places the game's code was seen to reach in ways the translator cannot follow"; cat $W/entries.txt $W/entries-*.txt | grep -v '^#' | sort -u; } > $W/entries.new
    mv $W/entries.new $W/entries.txt
    rm -f $W/entries-*.txt
    echo "round $((round + 1)): $before -> $(grep -vc '^#' $W/entries.txt) entries"
    round=$((round + 1))
done
translate
build
