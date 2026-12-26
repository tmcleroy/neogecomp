#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
# The colour editor's facts (runtime/colours.h): each character put in a match in each of its colours, one button after
# another. The game must have the set the facts say is that button's on the board, palette for palette (a set of the ROM's
# read wrongly, a palette the game puts something else in, a button taken for another), for both sides.
#   tools/check_colours.sh ROMS HEADLESS CHARACTERS [BUTTONS]
# (POKE="0:14000:106BE3:%02x": the character written there in those frames, for a game whose select the match does not steer)
# (the same for player 2's character has two alike, where a game gives the second set: the ok says player 2's; every %02x is the character)
# (BUTTONS: which, "0 1 2 3"; 3=1: the fourth button, for the second set; FIRST=n: so many presses of A before, through the menus; JOBS=n at a time, 4; OUT=folder: a picture of each kept there, red and blue swapped)
cd "$(dirname "$0")/.." || exit 1
ROMS=${1:?usage: tools/check_colours.sh ROMS HEADLESS CHARACTERS [BUTTONS]}
RUN=${2:?usage: tools/check_colours.sh ROMS HEADLESS CHARACTERS [BUTTONS]}
COUNT=${3:?usage: tools/check_colours.sh ROMS HEADLESS CHARACTERS [BUTTONS]}
[ -x "$RUN" ] || { echo "check_colours.sh: no program at $RUN"; exit 2; }
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
# (the select screen's clock let run, where the game has one held in training: some have a screen after it that waits for it)
CLOCK="--feature select_time=2"
"$RUN" --roms "$ROMS" $CLOCK --frames 1 2>&1 | grep -q "no feature" && CLOCK=
export ROMS RUN out OUT FIRST FRAMES CLOCK POKE
cat > "$out/one.sh" <<'ONE'
c=$1 n=${2%=*} set=${2#*=} at="$out/$1-${2%=*}"
"$RUN" --roms "$ROMS" --features --training --match "$c:0:$at.st" --match-button "$n:${FIRST:-0}" --frames ${FRAMES:-20000} $CLOCK --saves "$at" ${POKE:+--poke $(printf "%s" "$POKE" | sed "s/%02x/$(printf %02x "$c")/g; s/%x/$(printf %x "$c")/g")} > "$at.log" 2>&1
f=$(sed -n 's/^match: \([0-9]*\) .*/\1/p' "$at.log")
[ -n "$f" ] || { echo "character $c button $n: FAIL (no match)"; exit 0; }
[ -z "$OUT" ] || shot="--shot $((f + 100)):$OUT/$c-$n.png"
NEOGECOMP_REPORT_COLOURS=1 "$RUN" --roms "$ROMS" --features --load-state "$at.st" --frames 120 --saves "$at" $shot > "$at.log" 2>&1
rm -f "$at.st"
awk -v c="$c" -v n="$n" -v wanted="$set" '
    /^colours:/ { who[$2] = $3; set[$2] = $4; found[$2] = $5; other[$2] = $6 }
    END {
        why = ""
        if (!(0 in who)) why = "player 1 in no set"
        else {
            if (who[0] != c) why = why "; shown as character " who[0]
            if (set[0] != wanted) why = why "; in set " set[0]
            if (other[0] != "0") why = why "; palettes not the set" "\x27" "s: " other[0]
        }
        if (!(1 in who)) why = why "; player 2 in no set"
        else if (other[1] != "0") why = why "; player 2 (character " who[1] ", set " set[1] "): not the set" "\x27" "s: " other[1]
        sub(/^; /, "", why)
        print "character " c " button " n ": " (why == "" ? "ok (" found[0] "; player 2: character " who[1] ", set " set[1] ")" : "FAIL (" why ")")
    }' "$at.log"
ONE
c=0
while [ "$c" -lt "$COUNT" ]; do
    for n in ${4:-0 1 2 3}; do echo "$c $n"; done
    c=$((c + 1))
done | xargs -n2 -P"${JOBS:-4}" sh "$out/one.sh" > "$out/said"
sort -k2n -k4n "$out/said"
! grep -q FAIL "$out/said"
