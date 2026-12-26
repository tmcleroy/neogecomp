// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// The Last Blade 2: its PlayStation 2 version's arranged soundtrack (runtime/game.h, Ps2Soundtrack; port/ps2_soundtrack.h).
#pragma once

#include "../../../runtime/game.h"

namespace neogecomp {

inline Ps2Soundtrack GamePs2Soundtrack() {
    Ps2Soundtrack ps2;
    ps2.disc = "NeoGeo Online Collection Vol. 2: Bakumatsu Roman - Gekka no Kenshi 1, 2";
    ps2.archive = "DISK/243R.AFS";
    ps2.original = "DISK/243.AFS";
    ps2.prefix = "gekka2_00";
    // (the disc's file for 2B is at 12 kHz: the board's own is clearer)
    ps2.files = {{0x2B, nullptr}};
    // (as loud against the board as KOF '95's Neo Geo CD music is, NG+'s choice; measured: this disc's music is some
    // 12 dB louder than the KOF disc's)
    ps2.volume = 16;
    return ps2;
}

} // namespace neogecomp
