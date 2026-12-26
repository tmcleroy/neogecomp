// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// Made by tools/colour_parts.py from a run of the model viewer: the board's palettes each character's
// animations have, the most seen first, and the animation that shows each best (runtime/colour_parts.h).
#pragma once

#include "../../../runtime/colour_parts.h"

namespace neogecomp::aodk {

inline const colours::Seen kColourParts = {
    {{0x1E, 1066}}, // Kisarah
    {{0x14, 628}}, // Fuuma
    {{0x10, 544}}, // Goh
    {{0x1C, 1449}}, // Leonhalt
    {{0x12, 629}}, // Sheen
    {{0x18, 628}}, // Joe
    {{0x16, 16}}, // Lee
    {{0x1A, 1285}}, // Bobby
};

} // namespace neogecomp::aodk
