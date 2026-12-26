// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// Made by tools/colour_parts.py from a run of the model viewer: the board's palettes each character's
// animations have, the most seen first, and the animation that shows each best (runtime/colour_parts.h).
#pragma once

#include "../../../runtime/colour_parts.h"

namespace neogecomp::wh2j {

inline const colours::Seen kColourParts = {
    {{0x14, 160}, {0x44, 163}}, // Kim Dragon
    {{0x10, 8}}, // Hanzou
    {{0x1A, 80}}, // Muscle Power
    {{0x18, 73}}, // J. Carn
    {{0x16, 163}}, // Janne
    {{0x1E, 8}, {0x30, 129}}, // Rasputin
    {{0x12, 8}}, // Fuuma
    {{0x1C, 210}, {0x30, 7}, {0x2F, 164}}, // Brocken
    {{0x20, 32}}, // Shura
    {{0x22, 165}}, // Ryoko
    {{0x24, 177}, {0x42, 163}}, // Captain Kidd
    {{0x26, 164}}, // Mudman
    {{0x28, 169}}, // Erick
    {{0x2A, 14}}, // Johnny Maximum
    {{0x6A, 15}}, // Jack
    {{0x6C, 178}}, // Ryofu
    {{0x6E, 107}}, // Zeus
};

} // namespace neogecomp::wh2j
