// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// Made by tools/colour_parts.py from a run of the model viewer: the board's palettes each character's
// animations have, the most seen first, and the animation that shows each best (runtime/colour_parts.h).
#pragma once

#include "../../../runtime/colour_parts.h"

namespace neogecomp::fatfursp {

inline const colours::Seen kColourParts = {
    {{0x10, 75}}, // Terry Bogard
    {{0x11, 103}}, // Andy Bogard
    {{0x12, 89}}, // Joe Higashi
    {{0x13, 62}}, // Big Bear
    {{0x14, 38}}, // Jubei Yamada
    {{0x15, 53}}, // Cheng Sinzan
    {{0x16, 43}}, // Kim Kaphwan
    {{0x18, 86}, {0x23, 104}}, // Mai Shiranui
    {{0x1C, 125}}, // Duck King
    {{0x1D, 103}}, // Tung Fu Rue
    {{0x17, 38}}, // Billy Kane
    {{0x1A, 85}}, // Axel Hawk
    {{0x19, 113}}, // Laurence Blood
    {{0x1E, 78}}, // Geese Howard
    {{0x1B, 80}}, // Wolfgang Krauser
    {{0x1F, 77}}, // Ryo Sakazaki
};

} // namespace neogecomp::fatfursp
