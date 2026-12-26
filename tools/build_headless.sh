#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
# neogecomp-headless of each game named, in OUT/<id>, made in one build folder, one game after another (what the games
# share is compiled once). For the checks that need no translated code: a game with none in work/<id>/gen runs
# interpreted, as they are written to take.
#   tools/build_headless.sh OUT GAME...
set -eu
cd "$(dirname "$0")/.."
OUT=${1:?usage: tools/build_headless.sh OUT GAME...}
shift
mkdir -p "$OUT"
for g in "$@"; do
    cmake -S . -B build/headless -G Ninja -DGAME="$g" -DCMAKE_BUILD_TYPE=Release ${CCACHE_ARGS:-} > "$OUT/$g.build.log" 2>&1 &&
        ninja -C build/headless neogecomp-headless >> "$OUT/$g.build.log" 2>&1 || { echo "$g: does not build ($OUT/$g.build.log)"; exit 1; }
    cp build/headless/neogecomp-headless "$OUT/$g"
done
