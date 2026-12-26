// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// Made by tools/colour_parts.py from a run of the model viewer: the board's palettes each character's
// animations have, the most seen first, and the animation that shows each best (runtime/colour_parts.h).
#pragma once

#include "../../../runtime/colour_parts.h"

namespace neogecomp::aof {

inline const colours::Seen kColourParts = {
    {{0x80, 48}, {0xD4, 43}, {0x81, 49}, {0xDE, 51}}, // Ryo
    {{0x90, 35}}, // Robert
    {{0xA0, 0}, {0xDA, 43}}, // Todo
    {{0xA6, 25}, {0xA8, 27}, {0xDA, 39}}, // Jack
    {{0xAC, 38}, {0xAD, 29}, {0xDB, 36}}, // Lee
    {{0xB2, 36}, {0xDB, 37}}, // King
    {{0xB8, 36}, {0xB9, 39}, {0xDD, 38}}, // Micky
    {{0xBE, 46}, {0xBF, 28}, {0xDD, 39}}, // John
    {{0xC4, 3}}, // Mr. Big
    {{0xCA, 14}, {0xCB, 49}, {0xD4, 43}}, // Mr. Karate
};

} // namespace neogecomp::aof
