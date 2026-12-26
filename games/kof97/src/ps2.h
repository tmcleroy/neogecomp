// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// The King of Fighters '97: its PlayStation 2 version's arranged soundtrack (runtime/game.h, Ps2Soundtrack; port/ps2_soundtrack.h).
#pragma once

#include "../../../runtime/game.h"

namespace neogecomp {

inline Ps2Soundtrack GamePs2Soundtrack() {
    Ps2Soundtrack ps2;
    ps2.disc = "NeoGeo Online Collection Vol. 3: The King of Fighters - Orochi-hen";
    ps2.archive = "DATA/SOUND/KOF97/232R.AFS";
    ps2.original = "DATA/SOUND/KOF97/232.AFS";
    ps2.prefix = "kof97_00";
    ps2.volume = 45; // (as loud against the board as KOF '95's Neo Geo CD music is, NG+'s choice; not measured on this board: from the disc's level and the other three games' measures)
    return ps2;
}

} // namespace neogecomp
