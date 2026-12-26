// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// Made by tools/colour_parts.py from a run of the model viewer: the palettes of a side's set each character's
// animations have, the most seen first, and the animation that shows each best (runtime/colour_parts.h).
#pragma once

#include "../../../runtime/colour_parts.h"

namespace neogecomp::rotd {

inline const colours::Seen kColourParts = {
    {{0x00, 108}, {0x03, 75}, {0x01, 63}, {0x02, 60}}, // Billy
    {{0x00, 8}, {0x02, 59}, {0x01, 54}, {0x03, 49}}, // Lynn
    {{0x00, 117}, {0x01, 62}}, // Radel
    {{0x00, 57}, {0x02, 75}, {0x01, 72}}, // Annie
    {{0x00, 98}, {0x03, 62}, {0x01, 45}, {0x02, 53}}, // Cassandra
    {{0x00, 136}, {0x02, 70}, {0x01, 64}, {0x03, 79}}, // Oni
    {{0x00, 125}, {0x02, 108}, {0x03, 70}, {0x01, 54}}, // Pepe
    {{0x00, 92}, {0x01, 75}, {0x02, 78}}, // Pupa
    {{0x00, 8}, {0x01, 50}, {0x02, 59}, {0x03, 61}}, // Alice
    {{0x00, 9}, {0x03, 53}, {0x06, 67}, {0x07, 58}, {0x05, 60}, {0x02, 50}}, // Elias
    {{0x00, 57}, {0x01, 60}}, // Jones
    {{0x00, 71}, {0x01, 50}}, // Kang
    {{0x00, 86}, {0x01, 67}, {0x02, 53}}, // Sonia
    {{0x00, 60}, {0x02, 127}, {0x03, 66}, {0x01, 46}}, // Jimmy
    {{0x00, 132}, {0x02, 78}, {0x01, 72}}, // Abubo
    {{0x00, 16}, {0x01, 40}, {0x02, 47}, {0x04, 52}, {0x05, 33}, {0x03, 48}}, // Johann
};

} // namespace neogecomp::rotd
