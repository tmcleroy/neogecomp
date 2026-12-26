// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// The King of Fighters 2000: its PlayStation 2 version's arranged soundtrack (runtime/game.h, Ps2Soundtrack; port/ps2_soundtrack.h).
#pragma once

#include "../../../runtime/game.h"

namespace neogecomp {

inline Ps2Soundtrack GamePs2Soundtrack() {
    Ps2Soundtrack ps2;
    ps2.disc = "NeoGeo Online Collection Vol. 7: The King of Fighters - NESTS-hen";
    ps2.archive = "ADX/SND2K.AFS";
    // The archive's files all have one name. They are the songs in the order of their commands (songs.h), the board's own
    // recorded first and the arranged ones from file 40 on. (2B's there is the board's own too.)
    ps2.files = {
        {0x21, "#40"}, {0x22, "#41"}, {0x23, "#42"}, {0x24, "#43"}, {0x25, "#44"}, {0x26, "#45"}, {0x27, "#46"},
        {0x28, "#47"}, {0x29, "#48"}, {0x2A, "#49"}, {0x2B, nullptr}, {0x2C, "#51"}, {0x2D, "#52"}, {0x2E, "#53"},
        {0x31, "#54"}, {0x32, "#55"}, {0x33, "#56"}, {0x34, "#57"}, {0x35, "#58"}, {0x38, "#59"}, {0x39, "#60"},
        {0x3A, "#61"}, {0x3B, "#62"}, {0x3C, "#63"}, {0x40, "#64"}, {0x41, "#65"}, {0x42, "#66"}, {0x43, "#67"},
        {0x44, "#68"}, {0x45, "#69"}, {0x46, "#70"}, {0x47, "#71"}, {0x48, "#72"}, {0x49, "#73"}, {0x4A, "#74"},
    };
    ps2.volume = 46; // (as loud against the board as KOF '95's Neo Geo CD music is, NG+'s choice; measured)
    return ps2;
}

} // namespace neogecomp
