// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// Made by tools/colour_parts.py from a run of the model viewer: the board's palettes each character's
// animations have, the most seen first, and the animation that shows each best (runtime/colour_parts.h).
#pragma once

#include "../../../runtime/colour_parts.h"

namespace neogecomp::fatfury2 {

inline const colours::Seen kColourParts = {
    {{0x40, 75}}, // Terry Bogard
    {{0x41, 99}, {0x4F, 18}, {0x58, 50}, {0x4D, 180}}, // Andy Bogard
    {{0x42, 87}}, // Joe Higashi
    {{0x43, 66}}, // Big Bear
    {{0x44, 38}}, // Jubei Yamada
    {{0x45, 51}}, // Cheng Sinzan
    {{0x46, 43}, {0x59, 174}, {0x4F, 62}, {0x4E, 200}, {0x5B, 91}, {0x4D, 77}, {0x58, 140}}, // Kim Kaphwan
    {{0x48, 38}, {0x53, 100}}, // Mai Shiranui
    {{0x47, 38}}, // Billy Kane
    {{0x4A, 87}}, // Axel Hawk
    {{0x49, 116}}, // Laurence Blood
    {{0x4B, 74}}, // Wolfgang Krauser
};

} // namespace neogecomp::fatfury2
