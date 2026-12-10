#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
# Input lag, measured (docs/LAG.md): a button is pressed at a known frame and the first frame whose picture differs
# from the same run without the press is found, for each Run-ahead setting. Also checks that run-ahead leaves the game
# itself exactly as it was (the same state after the same frames).
#   tools/lag.sh ROMS   (GAME=kof97, B=build/$GAME; INTO: the controls that take the game to where PRESS is pressed)
# KOF '97 by default: a coin at frame 1500, Start at 1600 and A at 2000 bring the timed mode select (Advanced or
# Extra), where the stick pushed right at frame PRESS (2300) moves the choice. Another game needs its own INTO and PRESS.
set -e
cd "$(dirname "$0")/.."
ROMS=${1:?usage: tools/lag.sh ROMS}
GAME=${GAME:-kof97}
B=${B:-build/$GAME}
OUT=work/$GAME/lag
mkdir -p $OUT/saves
INTO=${INTO:-"--system 1500:5:0x04 --system 1600:5:0x10 --press 2000:5:0x10"}
PRESS=${PRESS:-2300}
END=$((PRESS + 40))
run() { # name run-ahead [press]
    rm -rf "$OUT/saves/$1" && mkdir -p "$OUT/saves/$1"
    NEOGECOMP_HIDDEN_WINDOW=1 ./$B/$GAME --roms "$ROMS" --saves "$OUT/saves/$1" --settings "$OUT/saves/$1/settings.ini" --mute \
        --frames $END --features run_ahead=$2 $INTO $3 --picture-log $OUT/$1.txt --state-log $OUT/$1.state 2> $OUT/$1.err
}
fail=0
# (two copies at a time: each opens a window, hidden, and the machine's rule is at most two of those at once)
for n in 0 1 2 3; do
    run base$n $n "" &
    run press$n $n "--press $PRESS:30:0x08" &
    wait
done
for n in 0 1 2 3; do
    first=$(paste -d' ' $OUT/base$n.txt $OUT/press$n.txt | awk '$2 != $4 { print $1; exit }')
    [ -n "$first" ] && echo "$GAME run-ahead $n: a press read in frame $((PRESS + 1)) first shows in the picture of frame $first: $((first - PRESS - 1)) frames after" \
        || echo "$GAME run-ahead $n: the press never showed"
    # (the game itself: the same state whatever the run-ahead)
    a=$(tail -1 $OUT/press0.state); b=$(tail -1 $OUT/press$n.state)
    [ -n "$a" ] && [ "$a" = "$b" ] || { echo "FAIL: run-ahead $n changed the game ($a / $b)"; fail=1; }
done
[ $fail = 0 ] && echo "ok: run-ahead leaves the game's state the same"
exit $fail
