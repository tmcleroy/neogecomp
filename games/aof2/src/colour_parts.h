// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// Made by tools/colour_parts.py from a run of the model viewer: the palettes of a side's set each character's
// animations have, the most seen first, and the animation that shows each best (runtime/colour_parts.h).
#pragma once

#include "../../../runtime/colour_parts.h"

namespace neogecomp::aof2 {

inline const colours::Seen kColourParts = {
    {{0x00, 72}, {0x03, 112}, {0x01, 100}, {0x07, 87}}, // Ryo
    {{0x00, 115}, {0x03, 110}, {0x02, 99}}, // Robert
    {{0x00, 29}, {0x03, 103}, {0x07, 13}}, // Eiji
    {{0x00, 45}, {0x03, 19}, {0x02, 89}}, // Jack
    {{0x00, 25}, {0x01, 69}}, // Lee
    {{0x00, 74}, {0x07, 13}, {0x03, 98}, {0x04, 77}, {0x02, 89}}, // King
    {{0x00, 27}, {0x03, 62}, {0x01, 3}}, // Mickey
    {{0x00, 27}, {0x03, 105}}, // John
    {{0x00, 3}, {0x03, 93}, {0x02, 82}}, // Mr. Big
    {{0x00, 13}, {0x03, 111}, {0x02, 100}}, // Takuma
    {{0x00, 64}, {0x03, 112}, {0x02, 98}}, // Yuri
    {{0x00, 26}, {0x03, 52}, {0x07, 23}, {0x02, 33}, {0x01, 60}}, // Temjin
    {{0x00, 19}, {0x05, 13}, {0x03, 45}, {0x07, 25}}, // Geese
};

} // namespace neogecomp::aof2
