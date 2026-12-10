#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
# Spectating's check on a real game (port/netplay.h, docs/ONLINE.md): tools/check_online.sh's two copies, a host and a
# guest, play a co-op game with made-up controls, and a third copy joins the running match as a viewer (--watch, by
# address: the host's --net-service is off) once it is under way. The viewer's game must then be the host's, frame for
# frame: every frame it ran, from the one it began at, has the same controls and the same hash as the host's
# (--net-log: every confirmed frame's controls and hash), and its every-second hashes are the host's. Three game
# windows open (hidden), so this is for a machine that can take three; tests/netplay_watch_test.cpp is the same check
# in one process, on a made-up game, with no game data.
#   tools/check_watch.sh ROMS [GAME...]
#   FRAMES=6000  the match's frames      FAKE=LAG:JITTER:LOSS (none unless said)
#   START=1500   the frame Start is first pressed      WATCHAT=4  the seconds after which the viewer joins
#   EXTRA='...'  more options for all three copies (--software, say)
set -e
cd "$(dirname "$0")/.."
ROMS=${1:?usage: tools/check_watch.sh ROMS [GAME...]}
shift
GAMES=${*:-kof97}
FRAMES=${FRAMES:-6000}
START=${START:-1500}
WATCHAT=${WATCHAT:-4}
PORT=${PORT:-7921}
# The made-up play of one side: SEED START UNTIL
play() {
    awk -v seed="$1" -v start="$2" -v until="$3" 'BEGIN {
        srand(seed)
        for (f = start; f < until; f += 200) printf "--system %d:5:0x10 ", f
        split("0 1 2 4 8 5 6 9 10", dirs, " ")
        for (f = start + 400; f < until; f += n) {
            n = 3 + int(rand() * 23)
            bits = dirs[1 + int(rand() * 9)] + (rand() < 0.8 ? 16 : 0) + (rand() < 0.05 ? 32 : 0)
            printf "--press %d:%d:0x%x ", f, n, bits
        }
    }'
}
fail=0
for g in $GAMES; do
    [ -x build/$g/$g ] || { echo "$g: not built"; fail=1; continue; }
    set_=$ROMS
    [ -f "$ROMS/$g.zip" ] && set_=$ROMS/$g.zip
    out=work/$g/online
    mkdir -p $out
    rm -f $out/host-controls.txt $out/join-controls.txt $out/view-controls.txt $out/view.txt
    fake=${FAKE:+--net-fake $FAKE}
    a=$(play 1 $START $FRAMES)
    b=$(play 1001 $((START + 300)) $FRAMES)
    lockf -k /tmp/neogecomp-gpu.lock sh -c "
        NEOGECOMP_HIDDEN_WINDOW=1 ./build/$g/$g --roms '$set_' --mute --frames $FRAMES --host $PORT --net-spectators --net-service off \
            --net-name HOST $fake --net-log $out/host-controls.txt $EXTRA $a > $out/host.log 2>&1 &
        sleep 1
        NEOGECOMP_HIDDEN_WINDOW=1 ./build/$g/$g --roms '$set_' --mute --frames $FRAMES --join 127.0.0.1:$PORT --net-service off \
            --net-name GUEST $fake --net-log $out/join-controls.txt $EXTRA $b > $out/join.log 2>&1 &
        sleep $WATCHAT
        NEOGECOMP_HIDDEN_WINDOW=1 ./build/$g/$g --roms '$set_' --mute --frames $FRAMES --watch 127.0.0.1:$PORT --net-service off \
            --net-name VIEWER $fake --net-log $out/view-controls.txt --net-hashes $out/view.txt $EXTRA > $out/view.log 2>&1
        wait"
    # (the viewer's frames, each in the host's list, alike; it began after the match did, and ran to near its end)
    result=$(awk 'NR == FNR { host[$1] = $0; next } { n++; if (!($1 in host)) missing++; else if (host[$1] != $0) differ++; if (n == 1) first = $1 }
        END { printf "%d %d %d %d", n, first, differ + 0, missing + 0 }' $out/host-controls.txt $out/view-controls.txt)
    set -- $result
    frames=$1; first=$2; differ=$3; missing=$4
    stats=$(grep '^online: spectating' $out/view.log | head -1 | sed 's/^online: //')
    if [ "$frames" -ge $((FRAMES / 2)) ] && [ "$first" -gt 0 ] && [ "$differ" -eq 0 ] && [ "$missing" -le 5 ]; then
        echo "$g: ok: the viewer's $frames frames from frame $first are the host's ($stats)"
    else
        echo "$g: FAIL: the viewer has $frames frames from frame $first, $differ differ, $missing not in the host's; see $out/*.log"
        fail=1
    fi
done
exit $fail
