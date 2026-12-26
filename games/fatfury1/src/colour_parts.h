// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// Made by tools/colour_parts.py from a run of the model viewer: the board's palettes each character's
// animations have, the most seen first, and the animation that shows each best (runtime/colour_parts.h).
#pragma once

#include "../../../runtime/colour_parts.h"

namespace neogecomp::fatfury1 {

inline const colours::Seen kColourParts = {
    {{0x30, 52}}, // Terry Bogard
    {{0x31, 83}}, // Andy Bogard
    {{0x32, 52}}, // Joe Higashi
    {{0x40, 10}}, // Duck King
    {{0x48, 68}}, // Richard Meyer
    {{0x41, 124}}, // Michael Max
    {{0x49, 82}}, // Tung Fu Rue
    {{0x32, 124}}, // Hwa Jai
    {{0x48, 85}}, // Raiden
    {{0x41, 124}}, // Billy Kane
    {{0x49, 111}}, // Geese Howard
    {{0x48, 124}}, // Richard Meyer, on his hands
    {{0x49, 46}}, // Tung Fu Rue, grown
    {{0x32, 52}}, // Hwa Jai, after his drink
    {{0x41, 44}}, // Billy Kane, without his stick
};

} // namespace neogecomp::fatfury1
