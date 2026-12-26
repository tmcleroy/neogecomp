// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// Made by tools/colour_parts.py from a run of the model viewer: the board's palettes each character's
// animations have, the most seen first, and the animation that shows each best (runtime/colour_parts.h).
#pragma once

#include "../../../runtime/colour_parts.h"

namespace neogecomp::whp {

inline const colours::Seen kColourParts = {
    {{0x14, 262}}, // Kim Dragon
    {{0x10, 13}, {0x80, 279}}, // Hanzou
    {{0x1A, 237}}, // Muscle Power
    {{0x18, 133}}, // J. Carn
    {{0x16, 72}, {0x93, 291}, {0x91, 291}}, // Janne
    {{0x1E, 134}, {0xBD, 299}, {0xA4, 358}, {0xBF, 266}}, // Rasputin
    {{0x12, 13}}, // Fuuma
    {{0x1C, 242}, {0xA4, 11}}, // Brocken
    {{0x20, 35}, {0x8E, 263}, {0x8D, 263}, {0x8F, 263}}, // Shura
    {{0x22, 237}}, // Ryoko
    {{0x24, 13}, {0xB1, 266}}, // Captain Kidd
    {{0x26, 259}}, // Mudman
    {{0x28, 64}, {0x62, 344}}, // Erick
    {{0x2A, 36}}, // Johnny Maximum
    {{0x2C, 38}}, // Jack
    {{0x2E, 212}}, // Ryofu
    {{0x34, 171}}, // Zeus
    {{0x32, 40}}, // Neo Dio
    {{0x30, 291}, {0x9B, 266}, {0x96, 206}}, // Son Goku
};

} // namespace neogecomp::whp
