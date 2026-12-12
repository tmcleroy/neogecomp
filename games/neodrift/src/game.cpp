// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// Neo Drift Out: New Technology: no mode of its own yet (no training mode), only what the toolkit gives every game (runtime/arcade.h).
#include "../../../runtime/arcade.h"

namespace neogecomp {

const Game &ThisGame() {
    static const Game game = [] {
        Game g = arcade::PlainGame();
        g.soundtrack = {Soundtrack::Driver::SnkTable, 0x4AB7, 0x00, 0, 0, 0x20, 0x0A};
        return g;
    }();
    return game;
}

} // namespace neogecomp
