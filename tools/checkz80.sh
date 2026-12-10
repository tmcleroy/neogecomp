#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
# A game's translated Z80 code (tools/translatez80.sh: the board's SM1 and the cartridge's M1) against the interpreter:
# the same run with the Z80 interpreted and on its translated code must give the same hash of the whole board's saved
# state after every frame (both CPUs' registers, the Z80's RAM and banks, the YM2610, everything a save state keeps),
# the same frame hashes, and the same sound, sample for sample; and two translated runs must repeat each other. Then how
# much of the Z80's time ran translated. (The 68000 runs as CPU says, native by default, the same in all three runs.)
#   tools/checkz80.sh ROMS [FRAMES [RUN OPTIONS...]]   (GAME=kof97, B=build/$GAME; FRAMES 20000; CPU=native)
set -e
cd "$(dirname "$0")/.."
ROMS=${1:?usage: tools/checkz80.sh ROMS [FRAMES [RUN OPTIONS...]]}
FRAMES=${2:-20000}
shift; [ $# -gt 0 ] && shift
GAME=${GAME:-kof97}
B=${B:-build/$GAME}
CPU=${CPU:-native}
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
cmake -S . -B $B -G Ninja -DGAME=$GAME -DCMAKE_BUILD_TYPE=Release >/dev/null
ninja -C $B neogecomp-headless >/dev/null
run() { # name, Z80 mode, the run options
    n=$1; m=$2; shift 2
    ./$B/neogecomp-headless --roms "$ROMS" --frames "$FRAMES" --cpu $CPU --z80 $m --state-log "$T/$n.states" --hash-log "$T/$n.hashes" --wav "$T/$n.wav" "$@" 2>"$T/$n.log"
}
run interpreter interpreter "$@" &
run native native "$@" &
run native2 native "$@" &
wait
fail=0
cmp -s "$T/interpreter.states" "$T/native.states" || { echo "FAIL: translated Z80 code differs from the interpreter: the board's state at frame $(cmp "$T/interpreter.states" "$T/native.states" | sed 's/.*line //')"; fail=1; }
cmp -s "$T/interpreter.hashes" "$T/native.hashes" || { echo "FAIL: the frame hashes differ"; fail=1; }
cmp -s "$T/interpreter.wav" "$T/native.wav" || { echo "FAIL: the sound differs"; fail=1; }
cmp -s "$T/native.states" "$T/native2.states" && cmp -s "$T/native.wav" "$T/native2.wav" || { echo "FAIL: two translated runs differ"; fail=1; }
grep '^z80:' "$T/native.log"
[ $fail = 0 ] && echo "checkz80: $GAME, $FRAMES frames: translated Z80 == interpreted (the whole board's state every frame, the sound sample for sample), and repeatable"
exit $fail
