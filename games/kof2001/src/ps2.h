// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// The King of Fighters 2001: its PlayStation 2 version's arranged soundtrack (runtime/game.h, Ps2Soundtrack; port/ps2_soundtrack.h).
#pragma once

#include "../../../runtime/game.h"

namespace neogecomp {

inline Ps2Soundtrack GamePs2Soundtrack() {
    Ps2Soundtrack ps2;
    ps2.disc = "NeoGeo Online Collection Vol. 7: The King of Fighters - NESTS-hen";
    ps2.archive = "ADX/SND01.AFS";
    // The archive's files all have one name: 29 songs as the board plays them, then the same arranged, from file 29 on. They
    // are in the order of their commands but for 23, 24 and 2F, the last three (each found by its sound).
    ps2.files = {
        {0x21, "#29"}, {0x22, "#30"}, {0x23, "#55"}, {0x24, "#56"}, {0x25, "#31"}, {0x26, "#32"}, {0x27, "#33"},
        {0x28, "#34"}, {0x29, "#35"}, {0x2A, "#36"}, {0x2B, "#37"}, {0x2C, "#38"}, {0x2D, "#39"}, {0x2E, "#40"},
        {0x2F, "#57"}, {0x30, "#41"}, {0x31, "#42"}, {0x32, "#43"}, {0x33, "#44"}, {0x34, "#45"}, {0x35, "#46"},
        {0x36, "#47"}, {0x37, "#48"}, {0x38, "#49"}, {0x3A, "#50"}, {0x3B, "#51"}, {0x3C, "#52"}, {0x3D, "#53"},
        {0x3E, "#54"},
    };
    ps2.volume = 49; // (as loud against the board as KOF '95's Neo Geo CD music is, NG+'s choice; measured)
    return ps2;
}

} // namespace neogecomp
