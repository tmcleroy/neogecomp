#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
# The README's picture of the games' title screens (docs/screenshots/titles.png): each game's title (game.cfg's
# title_screen frame, made by its program with --make-title-here from your own ROM set) at twice the board's pixels,
# three to a row in the order of the README's table of games, with "Many more coming..." in the last row's empty places.
# A title made already (work/titles/<id>/title.png) is used again: delete it to make it anew.
#   tools/make_titles.sh ROMS   (BUILDS=build: each game's program at BUILDS/<id>/<id>, or BUILDS/<id> as in the app's
#                               Contents/MacOS; OUT=docs/screenshots/titles.png)
# Needs ImageMagick (magick).
set -e
cd "$(dirname "$0")/.."
ROMS=${1:?usage: tools/make_titles.sh ROMS}
BUILDS=${BUILDS:-build}
OUT=${OUT:-docs/screenshots/titles.png}
FONT=${FONT:-/System/Library/Fonts/Supplemental/Arial Bold.ttf}
command -v magick > /dev/null || { echo "make_titles: needs ImageMagick's magick" >&2; exit 1; }

# (the games in the README's order: its table's rows, each ending in the set's name)
# (a row that is no game, the table's "MANY MORE TO COME", is passed over)
GAMES=$(for id in $(sed -n 's/^| \*\*.*| `\([a-z0-9_]*\)` |$/\1/p' README.md); do if [ -f games/$id/game.cfg ]; then echo $id; fi; done)
[ -n "$GAMES" ] || { echo "make_titles: no games found in README.md's table" >&2; exit 1; }

# The layout: tiles of 640 x 448 (the board's 320 x 224 doubled, nearest pixel), 12 apart, 6 from the edges
TW=640 TH=448 GAP=12 EDGE=6 COLS=3
n=0
for id in $GAMES; do
    [ -f games/$id/game.cfg ] || { echo "make_titles: README names $id, which has no games/$id/game.cfg" >&2; exit 1; }
    dir=work/titles/$id
    if [ ! -s $dir/title.png ]; then
        prog=$BUILDS/$id/$id
        [ -x "$prog" ] || prog=$BUILDS/$id
        [ -x "$prog" ] || { echo "make_titles: no program for $id ($BUILDS/$id/$id): make GAME=$id" >&2; exit 1; }
        mkdir -p $dir
        NEOGECOMP_HIDDEN_WINDOW=1 "$prog" --roms "$ROMS" --saves "$dir" --make-title-here > $dir/make.log 2>&1 || true
        [ -s $dir/title.png ] || { echo "make_titles: $id made no title (see $dir/make.log)" >&2; exit 1; }
    fi
    n=$((n + 1))
done
rows=$(((n + COLS - 1) / COLS))
W=$((EDGE * 2 + COLS * TW + (COLS - 1) * GAP))
H=$((EDGE * 2 + rows * TH + (rows - 1) * GAP))

set -- -size ${W}x${H} xc:'#0B0B14'
i=0
for id in $GAMES; do
    x=$((EDGE + (i % COLS) * (TW + GAP))) y=$((EDGE + (i / COLS) * (TH + GAP)))
    set -- "$@" '(' work/titles/$id/title.png -filter point -resize ${TW}x${TH}! ')' -geometry +$x+$y -composite
    i=$((i + 1))
done
# (the last row's empty places: a panel each, the first with the words)
first=1
while [ $((i % COLS)) -ne 0 ]; do
    x=$((EDGE + (i % COLS) * (TW + GAP))) y=$((EDGE + (i / COLS) * (TH + GAP)))
    set -- "$@" '(' -size ${TW}x${TH} gradient:'#1B1B2F'-'#0B0B14'
    if [ $first = 1 ]; then
        set -- "$@" -font "$FONT" -pointsize 54 -gravity center -fill '#F5C542' -annotate +0-36 'Many more' \
            -fill white -annotate +0+36 'coming...' -gravity northwest
        first=0
    fi
    set -- "$@" ')' -geometry +$x+$y -composite
    i=$((i + 1))
done
mkdir -p "$(dirname "$OUT")"
magick "$@" -strip -depth 8 "$OUT"
echo "make_titles: $OUT, $n games ($(echo $GAMES | tr ' ' ,))"
