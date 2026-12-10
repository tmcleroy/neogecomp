#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Tommy McLeroy. Part of neogecomp; from Fighting Vipers Recomp: https://github.com/tmcleroy/fighting-vipers-recomp
# Starts what was built, with no game and no window: each game program built (build/<id>/<id>, from `make` or
# `make games`) lists its features, and the collection's launcher (`make launcher`) draws its pages to pictures.
# Used by CI and by `make smoke`. Run from the repository's top.
set -eu
cd "$(dirname "$0")/.."
EXE=""
case "$(uname -s)" in MINGW*|MSYS*|CYGWIN*) EXE=.exe ;; esac
started=0
for cfg in games/*/game.cfg; do
    id=$(basename "$(dirname "$cfg")")
    program="build/$id/$id$EXE"
    [ -f "$program" ] || continue
    features="$("$program" --list-features)"
    echo "$features" | grep -q free_play || { echo "$id: the program's features have no free_play"; exit 1; }
    # (the Shader kept by name, and what its numbers meant in the releases before the names, which must never change:
    # runtime/own_shader.h)
    echo "$features" | grep "^shader$(printf '\t')" | cut -f8 |
        grep -qx 'off|crt|crt-lottes|crt-royale|crt-guest|crt-light|scanlines-light|scanlines-strong|scanlines-ossc|scanlines-dark|xbrz|scalefx|your-own|crt-newpixie' ||
        { echo "$id: the Shader's old numbers are not those of 0.1.0-beta.2 and 0.2.0-beta.1"; exit 1; }
    # (each board option game.cfg declares is on the Board page: runtime/board_settings.h; a declaration that cannot be
    # read stops --list-features. The training mode is every fighting game's: runtime/fight.h; a game with no mode of its
    # own yet, runtime/arcade.h's PlainGame, has none)
    declared=$(grep -c '^board_option_' "$cfg" || true)
    listed=$(echo "$features" | grep -c "^[^$(printf '\t')]*$(printf '\t')Board$(printf '\t')" || true)
    [ "$declared" = "$listed" ] || { echo "$id: game.cfg declares $declared board options, the program lists $listed"; exit 1; }
    if grep -q 'fight::MakeGame' games/$id/src/*.cpp; then
        echo "$features" | grep -q "^show_boxes$(printf '\t')\|^training_clock$(printf '\t')" || { echo "$id: the program's features have no training mode"; exit 1; }
    fi
    started=$((started + 1))
done
[ "$started" -gt 0 ] || { echo "no game program built (make, or make games)"; exit 1; }
echo "ok: $started game programs start and list their features"

L="build/collection/build"
OUT="$L/smoke"
rm -rf "$OUT" && mkdir -p "$OUT/home"
env SDL_VIDEO_DRIVER=dummy SDL_RENDER_DRIVER=software SDL_AUDIODRIVER=dummy "NEOGECOMP_HOME=$OUT/home" \
    "$L/neogecomp-launcher$EXE" --screenshot "$OUT/page"
pages="$(ls "$OUT"/page*.png | wc -l | tr -d ' ')"
[ "$pages" -ge 3 ] || { echo "the launcher drew $pages pages, not 3"; exit 1; }
echo "ok: the launcher starts and draws its pages ($pages)"
