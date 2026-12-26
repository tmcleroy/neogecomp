// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// Made by tools/colour_parts.py from a run of the model viewer: the board's palettes each character's
// animations have, the most seen first, and the animation that shows each best (runtime/colour_parts.h).
#pragma once

#include "../../../runtime/colour_parts.h"

namespace neogecomp::karnovr {

inline const colours::Seen kColourParts = {
    {{0x40, 77}, {0x15, 70}}, // Ray
    {{0x41, 62}, {0x4E, 66}, {0x15, 70}, {0x1F, 73}}, // Feilin
    {{0x42, 48}}, // Ryoko
    {{0x43, 52}, {0x4F, 18}, {0x20, 81}, {0x16, 69}}, // Matlok
    {{0x44, 74}, {0x17, 74}}, // Samchay
    {{0x45, 67}, {0x2F, 74}}, // Lee
    {{0x46, 52}, {0x1A, 80}, {0x14, 83}, {0x01, 80}}, // Mizoguchi
    {{0x47, 72}, {0x4F, 50}, {0x14, 73}}, // Jean
    {{0x48, 31}}, // Marstorius
    {{0x49, 62}, {0x4D, 74}, {0x14, 70}, {0x1A, 72}, {0x17, 69}}, // Yungmie
    {{0x4A, 70}, {0x4D, 60}, {0x14, 69}, {0x1A, 71}}, // Zazie
    {{0x4B, 48}}, // Clown
    {{0x4C, 80}, {0x4F, 15}, {0x1A, 31}}, // Karnov
    {{0xDE, 60}}, // Ox
};

} // namespace neogecomp::karnovr
