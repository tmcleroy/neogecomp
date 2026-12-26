#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
# Every check, for every game with a build (or those named): the translated 68000 and Z80 code against the
# interpreters (tools/check68k.sh, tools/checkz80.sh); the GPU's picture against the software renderer's
# (tools/check_video.sh); the training tools' exactness (tools/check_tools.sh); a fighting game's dummy, recording and
# replaying (tools/check_dummy.py). Run before a commit that touches the
# translator, the machine or the port's frame loop. About 15 minutes a game; the last two open a hidden window each,
# so nothing else that draws should be running.
#   tools/gate.sh ROMS [GAME...]
set -e
cd "$(dirname "$0")/.."
ROMS=${1:?usage: tools/gate.sh ROMS [GAME...]}
shift
GAMES=${*:-$(for cfg in games/*/game.cfg; do basename "$(dirname "$cfg")"; done)}
fail=0
for g in $GAMES; do
    [ -x build/$g/$g ] || { echo "$g: not built"; continue; }
    GAME=$g tools/check68k.sh "$ROMS" 7000 | tail -2 | head -1 || fail=1
    GAME=$g tools/checkz80.sh "$ROMS" 7000 | tail -2 | head -1 || fail=1
done
# (the GPU against the software renderer)
tools/check_video.sh "$ROMS" 7000 $GAMES || fail=1
tools/check_tools.sh "$ROMS" $GAMES || fail=1
# (every fighting game's dummy: what it records comes back the same)
tools/check_dummy.py --roms "$ROMS" $GAMES || fail=1
[ $fail = 0 ] && echo "gate: ok" || echo "gate: FAILED"
exit $fail
