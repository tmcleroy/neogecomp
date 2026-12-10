#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
# A game's translated 68000 code (the cartridge's and the BIOS's: tools/translate68k.sh) against the interpreter: an
# instruction at a time (registers, flags, cycles, every write, and the tail the next interrupt is timed by) in a
# build with CHECK68K on, over a run; then whole runs: the translated code's and the interpreter's must give the same
# hash of the whole board's saved state after every frame (and the Z80's, interpreted in both, too), and two
# translated runs the same.
#   tools/check68k.sh ROMS [FRAMES [RUN OPTIONS...]]   (GAME=kof97; FRAMES 20000; the run options: a scripted fight,
#   given as --press options)
# A run that reaches code by a computed jump the translator had not seen is not a fault: the places are added to
# work/<game>/entries.txt, the code translated again and the check run again (up to 8 times).
set -e
cd "$(dirname "$0")/.."
ROMS=${1:?usage: tools/check68k.sh ROMS [FRAMES [RUN OPTIONS...]]}
FRAMES=${2:-20000}
shift; [ $# -gt 0 ] && shift
GAME=${GAME:-kof97}
W=work/$GAME
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
translate() {
    python3 tools/m68k/recomp.py --program $W/program.bin --entries $W/entries.txt --out $W/gen --guess $W/guesses.txt \
        --hook-sources games/$GAME/src --list $W/program.lst
    python3 tools/m68k/recomp.py --program $W/bios.bin --base C00000 --name bios --entries $W/entries.txt --out $W/gen \
        --guess $W/guesses_bios.txt --list $W/bios.lst
}
n=0
while :; do
    cmake -S . -B build/$GAME -G Ninja -DGAME=$GAME -DCMAKE_BUILD_TYPE=Release >/dev/null
    ninja -C build/$GAME neogecomp-headless >/dev/null
    # (a run on the translated code, noting where it came out of it at a place no translated code starts)
    cp $W/entries.txt "$T/before"
    ./build/$GAME/neogecomp-headless --roms "$ROMS" --frames "$FRAMES" --z80 interpreter --record-entries $W/entries.txt --state-log "$T/native" "$@" 2>"$T/log"
    if ! cmp -s "$T/before" $W/entries.txt; then
        n=$((n + 1))
        [ $n -le 8 ] || { echo "check68k: still finding new places after 8 rounds"; exit 1; }
        echo "check68k: $(($(grep -vc '^#' $W/entries.txt) - $(grep -vc '^#' "$T/before"))) new places reached: translating again"
        translate
        continue
    fi
    break
done
cmake -S . -B build/$GAME-check -G Ninja -DGAME=$GAME -DCMAKE_BUILD_TYPE=Release -DCHECK68K=ON >/dev/null
ninja -C build/$GAME-check neogecomp-headless >/dev/null
./build/$GAME-check/neogecomp-headless --roms "$ROMS" --frames "$FRAMES" --z80 interpreter --cpu check --state-log "$T/check" "$@" 2>"$T/checklog" || { tail -12 "$T/checklog"; exit 1; }
./build/$GAME/neogecomp-headless --roms "$ROMS" --frames "$FRAMES" --z80 interpreter --cpu interpreter --state-log "$T/interpreter" "$@" 2>/dev/null
./build/$GAME/neogecomp-headless --roms "$ROMS" --frames "$FRAMES" --z80 interpreter --state-log "$T/native2" "$@" 2>/dev/null
fail=0
cmp -s "$T/native" "$T/interpreter" || { echo "FAIL: translated 68000 code differs from the interpreter: the board's state at frame $(cmp "$T/native" "$T/interpreter" | sed 's/.*line //')"; fail=1; }
cmp -s "$T/check" "$T/interpreter" || { echo "FAIL: the check build's run differs from the interpreter's"; fail=1; }
cmp -s "$T/native" "$T/native2" || { echo "FAIL: two translated runs differ"; fail=1; }
[ $fail = 0 ] && echo "check68k: $GAME: every translated instruction == the interpreter's, and the board's state every frame for $FRAMES frames; two runs alike" && grep 'frames in' "$T/log"
exit $fail
