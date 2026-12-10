#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
# The hit boxes on their fighters at every zoom, for the games whose picture zooms out as the fighters part
# (tools/check_zoom_boxes.py): each game's training session run headless to its first round (Start in Training, the
# first characters chosen), then player 1 steps away from player 2 a few steps at a time, standing between them, to the
# stage's edge (the picture zooming out step by step), player 2 jumps (the camera rising), and player 1 steps back in;
# each frame's boxes, picture and memory logged and measured.
#   tools/check_zoom.sh ROMS [GAME...]   (BUILDS=build: each game's build, BUILDS/<id>/neogecomp-headless; KEEP=1: the
#                                        log kept, work/<id>/zoom/box.log)
set -e
cd "$(dirname "$0")/.."
ROMS=${1:?usage: tools/check_zoom.sh ROMS [GAME...]}
shift
GAMES=${*:-lastbld2 wakuwak7 samsho2}
BUILDS=${BUILDS:-./build}
fail=0
for g in $GAMES; do
    run=$BUILDS/$g/neogecomp-headless
    [ -x $run ] || { echo "$g: not built"; fail=1; continue; }
    case $g in
    # (FIGHT: a frame of the first round, both standing; CHOOSE: the frames player 1's A chooses at the select screens;
    # STEPS of HOLD frames: player 1's way to the stage's edge)
    lastbld2) FIGHT=4900 CHOOSE=$(seq 2800 60 3400) STEPS=14 HOLD=8 ;;
    wakuwak7) FIGHT=5600 CHOOSE=$(seq 1500 40 3400) STEPS=24 HOLD=12 ;;
    samsho2) FIGHT=5000 CHOOSE=$(seq 3400 20 4200) STEPS=14 HOLD=8 ;;
    *) echo "$g: no zoom to check"; continue ;;
    esac
    out=work/$g/zoom
    mkdir -p $out
    P=""
    for f in $CHOOSE; do P="$P --press $f:4:10"; done
    $run --rom "$ROMS" --training --frames $FIGHT $P --save-state $FIGHT:$out/fight.state > $out/to-fight.log 2>&1
    # (from the round's frame: 60 standing, then steps away (left: 8 frames held, 24 let go), a jump of player 2's at
    # the edge, steps back in (right), player 2 stepping away (right) and back)
    P="" f=$((FIGHT + 60))
    for i in $(seq 1 $STEPS); do P="$P --press $f:$HOLD:4:0"; f=$((f + HOLD + 24)); done
    P="$P --press $f:10:0:1"; f=$((f + 70))
    for i in $(seq 1 $((STEPS - 2))); do P="$P --press $f:$HOLD:8:0"; f=$((f + HOLD + 24)); done
    for i in $(seq 1 6); do P="$P --press $f:$HOLD:0:8"; f=$((f + HOLD + 24)); done
    end=$((f + 40))
    $run --rom "$ROMS" --features --load-state $out/fight.state --frames $((end - FIGHT)) $P --box-log $out/box.log $FIGHT-$end \
        > $out/run.log 2>&1
    echo "$g:"
    python3 tools/check_zoom_boxes.py $g $out/box.log || fail=1
    [ -n "$KEEP" ] || rm -f $out/box.log # (some hundreds of MB)
done
exit $fail
