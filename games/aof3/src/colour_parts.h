// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// Made by tools/colour_parts.py from a run of the model viewer: the palettes of a side's set each character's
// animations have, the most seen first, and the animation that shows each best (runtime/colour_parts.h).
#pragma once

#include "../../../runtime/colour_parts.h"

namespace neogecomp::aof3 {

inline const colours::Seen kColourParts = {
    {{0x00, 186}, {0x06, 160}, {0x03, 149}}, // Robert Garcia
    {{0x00, 253}, {0x07, 209}, {0x03, 160}, {0x02, 149}}, // Ryo Sakazaki
    {{0x00, 220}, {0x06, 187}, {0x03, 149}}, // Karman Cole
    {{0x00, 76}, {0x01, 37}, {0x03, 149}}, // Kasumi Todoh
    {{0x00, 39}, {0x01, 27}, {0x03, 178}, {0x02, 149}}, // Rody Birts
    {{0x00, 54}, {0x01, 170}, {0x04, 149}, {0x06, 169}}, // Lenny Creston
    {{0x00, 180}, {0x01, 37}, {0x03, 149}, {0x06, 165}}, // Wang Koh-San
    {{0x00, 38}, {0x06, 164}, {0x03, 149}}, // Jin Fu-Ha
    {{0x00, 138}, {0x01, 209}, {0x03, 149}}, // Sinclair
    {{0x00, 87}, {0x07, 210}, {0x06, 211}, {0x05, 240}, {0x04, 242}, {0x03, 149}, {0x02, 161}}, // Wyler
};

} // namespace neogecomp::aof3
