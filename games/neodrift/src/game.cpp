// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// Neo Drift Out: New Technology: no mode of its own yet (no training mode), only what the toolkit gives every game (runtime/arcade.h).
#include "../../../runtime/arcade.h"

namespace neogecomp {

const Game &ThisGame() {
    static const Game game = arcade::PlainGame();
    return game;
}

} // namespace neogecomp
