// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// The game's own facts and hooks, chosen at run time: the app's launcher writes the id it wants, and
// game_config.cpp's SelectedGameId() names it. Every games/<id>/src is built in with ThisGame renamed
// (ThisGame_<id>): the collection's launcher can then start any of them in one program.
#include "game.h"
#include "romset.h"

namespace neogecomp {

#include "game_this.inc"

} // namespace neogecomp
