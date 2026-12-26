// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// Made by tools/colour_parts.py from a run of the model viewer: the board's palettes each character's
// animations have, the most seen first, and the animation that shows each best (runtime/colour_parts.h).
#pragma once

#include "../../../runtime/colour_parts.h"

namespace neogecomp::rbff1 {

inline const colours::Seen kColourParts = {
    {{0x10, 511}}, // Terry Bogard
    {{0x14, 511}, {0x6C, 262}, {0x46, 253}}, // Andy Bogard
    {{0x18, 511}, {0x5E, 198}}, // Joe Higashi
    {{0x1C, 511}, {0x7E, 479}, {0x4C, 254}}, // Mai Shiranui
    {{0x34, 511}}, // Geese Howard
    {{0x30, 511}, {0x4A, 222}}, // Sokaku Mochizuki
    {{0x28, 511}}, // Bob Wilson
    {{0x24, 511}}, // Hon-Fu
    {{0x2C, 511}}, // Blue Mary
    {{0x20, 511}}, // Franco Bash
    {{0x38, 511}}, // Ryuji Yamazaki
    {{0x40, 511}}, // Jin Chonshu
    {{0x3C, 511}}, // Jin Chonrei
    {{0x70, 188}, {0x6B, 332}}, // Duck King
    {{0x74, 82}}, // Kim Kaphwan
    {{0x78, 511}}, // Billy Kane
};

} // namespace neogecomp::rbff1
