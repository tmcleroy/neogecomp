// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// Made by tools/colour_parts.py from a run of the model viewer: the board's palettes each character's
// animations have, the most seen first, and the animation that shows each best (runtime/colour_parts.h).
#pragma once

#include "../../../runtime/colour_parts.h"

namespace neogecomp::wh2 {

inline const colours::Seen kColourParts = {
    {{0x14, 162}, {0x34, 161}}, // Kim Dragon
    {{0x10, 160}}, // Hanzou
    {{0x1A, 42}}, // Muscle Power
    {{0x18, 75}}, // J. Carn
    {{0x16, 163}}, // Janne
    {{0x1E, 77}}, // Rasputin
    {{0x12, 166}}, // Fuuma
    {{0x1C, 118}, {0x30, 165}, {0x2F, 164}}, // Brocken
    {{0x20, 162}}, // Shura
    {{0x22, 164}}, // Ryoko
    {{0x24, 177}}, // Captain Kidd
    {{0x26, 178}}, // Mudman
    {{0x28, 118}}, // Erick
    {{0x2A, 160}}, // Johnny Maximum
    {{0x2C, 15}}, // Dio
    {{0x2D, 125}}, // Neo Geegus
};

} // namespace neogecomp::wh2
