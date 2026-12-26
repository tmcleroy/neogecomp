// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// Made by tools/colour_parts.py from a run of the model viewer: the board's palettes each character's
// animations have, the most seen first, and the animation that shows each best (runtime/colour_parts.h).
#pragma once

#include "../../../runtime/colour_parts.h"

namespace neogecomp::wh1 {

inline const colours::Seen kColourParts = {
    {{0x14, 194}}, // Kim Dragon
    {{0x10, 0}}, // Hanzou
    {{0x1A, 41}}, // Muscle Power
    {{0x18, 192}}, // J. Carn
    {{0x12, 195}}, // Janne
    {{0x16, 45}, {0x2B, 96}}, // Rasputin
    {{0x20, 74}}, // Fuuma
    {{0x1B, 55}, {0x28, 192}}, // Brocken
    {{0x21, 210}, {0x30, 21}}, // Geegus
};

} // namespace neogecomp::wh1
