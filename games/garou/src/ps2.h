// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// Garou: Mark of the Wolves: its PlayStation 2 version's arranged soundtrack (runtime/game.h, Ps2Soundtrack; port/ps2_soundtrack.h).
#pragma once

#include "../../../runtime/game.h"

namespace neogecomp {

inline Ps2Soundtrack GamePs2Soundtrack() {
    Ps2Soundtrack ps2;
    ps2.disc = "NeoGeo Online Collection Vol. 1: Garou - Mark of the Wolves";
    ps2.archive = "ADX/BGM.AFS";
    ps2.prefix = "";
    // (the disc's program's table, where it is not the command's own file; 2E and 5E have no arrangement)
    ps2.files = {{0x27, "27new.adx"}, {0x29, "29-2.adx"}, {0x2E, nullptr}, {0x5D, "5D-2.adx"}, {0x5E, nullptr}};
    ps2.volume = 90; // (as loud against the board as KOF '95's Neo Geo CD music is, NG+'s choice; measured)
    return ps2;
}

} // namespace neogecomp
