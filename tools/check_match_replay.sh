#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Tommy McLeroy. Part of neogecomp; from cps2recomp: https://github.com/tmcleroy/cps2recomp
# The match replays' check (port/match_replay.h): a scripted two-player match is kept as a file by itself, and the
# file played with --match-replay runs to its end with every hash the recording took agreeing ("in step"). One game
# at a time, one window (hidden) at a time.
#   tools/check_match_replay.sh ROMS [GAME...]   (BUILDS=build: the folder of each game's build, BUILDS/<id>/<id>;
#   CUT=1: also one match after another, each its own file (CUT_ONLY=1: that alone); ONLINE=1: also online)
set -e
cd "$(dirname "$0")/.."
ROMS=${1:?usage: tools/check_match_replay.sh ROMS [GAME...]}
shift
GAMES=${*:-$(for cfg in games/*/game.cfg; do basename "$(dirname "$cfg")"; done)}
BUILDS=${BUILDS:-./build}
FRAMES=${FRAMES:-9000}
# (both players: coins and Start, a pick of the first character, then the sticks and buttons moving for the rest)
MOVES=$(awk -v n=$FRAMES 'BEGIN { f = 5200; for (i = 0; f < n; i++) { k = 2 + (i * 7) % 9; printf " --press %d:%d:%d:1 --press %d:%d:%d:2", f, k, 2 ^ (i % 8), f + 3, k, 2 ^ ((i * 3) % 8); f += k + 1 + i % 3 } }')
START="--system 4100:5:0x10 --system 4120:5:0x20 --press 4300:5:0x10 --press 4400:5:0x10 --press 4500:5:0x10 --press 4600:5:0x10 --press 4700:5:0x10 --press 4800:5:0x10 --press 4900:5:0x10:2 --press 5000:5:0x10:2 --press 5100:5:0x10:2"
fail=0
for g in $GAMES; do
    [ -z "$ONLINE_ONLY$CUT_ONLY" ] || break
    [ -x $BUILDS/$g/$g ] || { echo "$g: not built"; continue; }
    out=work/$g/match
    rm -rf $out
    mkdir -p $out
    NEOGECOMP_HIDDEN_WINDOW=1 NEOGECOMP_REPORT_STATE=1 $BUILDS/$g/$g --roms "$ROMS" --saves $out --mute --frames $FRAMES $START $MOVES > $out/record.log 2>&1 || true
    file=$(ls $out/replays/*.ngr 2>/dev/null | head -1)
    if [ -z "$file" ]; then
        echo "$g: FAIL: no match kept ($(grep '^replay:' $out/record.log | tr '\n' ' ')) ($out/record.log)"; fail=1; continue
    fi
    NEOGECOMP_HIDDEN_WINDOW=1 NEOGECOMP_REPORT_STATE=1 $BUILDS/$g/$g --roms "$ROMS" --saves $out --mute --frames 8000 --match-replay "$file" > $out/play.log 2>&1 || true
    if grep -q '^replay: over after [0-9]* frames, in step' $out/play.log && ! grep -q 'out of step' $out/play.log; then
        echo "$g: ok: $(grep '^replay: kept' $out/record.log | head -1 | sed 's/^replay: //'); $(grep '^replay: over' $out/play.log)"
    else
        echo "$g: FAIL: $(grep '^replay:' $out/play.log | tr '\n' ' ') ($out/play.log)"; fail=1
    fi
done

# CUT=1: each match is a file of its own. Made-up play through one match into the next, 1P against the computer
# (PLAYERS=2: two players, the loser's rematch): NEOGECOMP_TEST_KO has player 1 lose a round and win two (runtime/fight.cpp),
# so the matches follow one another as fast as the game goes from one to the next (1P on to the next opponent, a
# continue). Kept: several files, none with more rounds than a match has (3; KOF's team battles and Waku Waku 7's
# matches, which stay a round from one to the next, are one), each as the game played it (the second, a match begun
# where the one before it ended, played in step)
if [ -n "$CUT" ]; then
    CUT_FRAMES=${CUT_FRAMES:-30000}
    PLAYERS=${PLAYERS:-1}
    for g in $GAMES; do
        [ -x $BUILDS/$g/$g ] || { echo "$g cut: not built"; continue; }
        # (the rounds a file lists are the times Game::playing began: Matrimelee's goes off and on in some moves)
        case $g in kof*|wakuwak7) most=1 ;; matrim) most=6 ;; *) most=3 ;; esac
        out=work/$g/match-cut
        rm -rf $out
        mkdir -p $out
        play=$(awk -v n=$CUT_FRAMES -v pl=$PLAYERS 'BEGIN { srand(7)
            for (p = 1; p <= pl; p++) { f = 4200 + 100 * p; while (f < n) { k = 2 + int(rand() * 8); printf " --press %d:%d:%d:%d", f, k, 2 ^ int(rand() * 8), p; f += k + 1 + int(rand() * 3) } }
            for (f = 4100; f < n; f += 300) { printf " --system %d:5:0x10", f; if (pl == 2) printf " --system %d:5:0x20", f + 20 } }')
        NEOGECOMP_TEST_KO=1,2,2 NEOGECOMP_HIDDEN_WINDOW=1 $BUILDS/$g/$g --roms "$ROMS" --saves $out --mute --frames $CUT_FRAMES $play > $out/record.log 2>&1 || true
        kept=$(grep -c '^replay: kept' $out/record.log || true)
        rounds=$(grep '^replay: kept' $out/record.log | sed 's/.*, \([0-9]*\) rounds,.*/\1/' | tr '\n' ' ')
        over=$(for r in $rounds; do [ $r -le $most ] || echo $r; done)
        # (1P: matches player 1 won, each followed by the next opponent's: the cut that waits on no continue)
        won=$(grep '^replay: kept' $out/record.log | grep -c 'P1 won' || true)
        if [ $kept -lt 3 ] || [ -n "$over" ] || { [ $PLAYERS = 1 ] && [ $won -lt 2 ]; }; then
            echo "$g cut: FAIL: $kept kept, $won won by player 1, rounds: $rounds(at most $most each) ($out/record.log)"; fail=1; continue
        fi
        file=$(ls $out/replays/*.ngr | sed -n 2p)
        NEOGECOMP_TEST_KO=1,2,2 NEOGECOMP_HIDDEN_WINDOW=1 $BUILDS/$g/$g --roms "$ROMS" --saves $out --mute --frames 12000 --match-replay "$file" > $out/play.log 2>&1 || true
        if grep -q '^replay: over after [0-9]* frames, in step' $out/play.log && ! grep -q 'out of step' $out/play.log; then
            echo "$g cut: ok: $kept matches kept ($won won by player 1), rounds: $rounds; the second $(grep '^replay: over' $out/play.log | sed 's/^replay: //')"
        else
            echo "$g cut: FAIL: the second: $(grep '^replay:' $out/play.log | tr '\n' ' ') ($out/play.log)"; fail=1
        fi
    done
fi

# ONLINE=1: the same, as a match online: two copies on this machine (hosting and joining; both windows hidden), each with
# its own saves folder, both keep the match (the session from its character select), and each file plays again in step.
if [ -n "$ONLINE" ]; then
    PORT=${PORT:-7931}
    for g in $GAMES; do
        [ -x $BUILDS/$g/$g ] || continue
        out=work/$g/match-online
        rm -rf $out
        mkdir -p $out/host $out/join
        side() { # seed
            awk -v seed="$1" -v n=$FRAMES 'BEGIN { srand(seed); for (f = 300; f < 4500; f += 150) printf "--system %d:5:0x10 --press %d:5:0x10 ", f, f + 60
                for (f = 4500; f < n; f += k) { k = 3 + int(rand() * 20); printf "--press %d:%d:%d ", f, k, 1 + int(rand() * 255) } }'
        }
        NEOGECOMP_HIDDEN_WINDOW=1 $BUILDS/$g/$g --roms "$ROMS" --saves $out/host --mute --frames $FRAMES --host $PORT --net-service off --net-name HOST $(side 1) > $out/host.log 2>&1 &
        sleep 1
        NEOGECOMP_HIDDEN_WINDOW=1 $BUILDS/$g/$g --roms "$ROMS" --saves $out/join --mute --frames $FRAMES --join 127.0.0.1:$PORT --net-service off --net-name GUEST $(side 2) > $out/join.log 2>&1 || true
        wait
        for who in host join; do
            file=$(ls $out/$who/replays/*.ngr 2>/dev/null | head -1)
            if [ -z "$file" ]; then
                echo "$g online: $who: FAIL: no match kept ($(grep '^replay:' $out/$who.log | tr '\n' ' '))"; fail=1; continue
            fi
            NEOGECOMP_HIDDEN_WINDOW=1 $BUILDS/$g/$g --roms "$ROMS" --saves $out/$who --mute --frames $FRAMES --match-replay "$file" > $out/$who-play.log 2>&1 || true
            if grep -q '^replay: over after [0-9]* frames, in step' $out/$who-play.log && ! grep -q 'out of step' $out/$who-play.log; then
                echo "$g online: $who: ok: $(grep '^replay: kept' $out/$who.log | head -1 | sed 's/^replay: //'); $(grep '^replay: over' $out/$who-play.log)"
            else
                echo "$g online: $who: FAIL: $(grep '^replay:' $out/$who-play.log | tr '\n' ' ')"; fail=1
            fi
        done
    done
fi
exit $fail
