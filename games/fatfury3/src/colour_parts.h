// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// Made by tools/colour_parts.py from a run of the model viewer: the board's palettes each character's
// animations have, the most seen first, and the animation that shows each best (runtime/colour_parts.h).
#pragma once

#include "../../../runtime/colour_parts.h"

namespace neogecomp::fatfury3 {

inline const colours::Seen kColourParts = {
    {{0x10, 416}}, // Terry Bogard
    {{0x14, 416}, {0x46, 204}, {0x6C, 208}}, // Andy Bogard
    {{0x18, 416}, {0x5E, 187}}, // Joe Higashi
    {{0x1C, 416}, {0xFA, 205}}, // Mai Shiranui
    {{0x34, 416}}, // Geese Howard
    {{0x30, 416}, {0x4A, 179}}, // Sokaku Mochizuki
    {{0x28, 416}, {0x6B, 452}}, // Bob Wilson
    {{0x24, 416}}, // Hon-Fu
    {{0x2C, 416}, {0x6B, 452}}, // Blue Mary
    {{0x20, 416}}, // Franco Bash
    {{0x38, 416}}, // Ryuji Yamazaki
    {{0x40, 416}}, // Jin Chonshu
    {{0x3C, 416}}, // Jin Chonrei
};

} // namespace neogecomp::fatfury3
