// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// Made by tools/colour_parts.py from a run of the model viewer: the palettes of a side's set each character's
// animations have, the most seen first, and the animation that shows each best (runtime/colour_parts.h).
#pragma once

#include "../../../runtime/colour_parts.h"

namespace neogecomp::samsho {

inline const colours::Seen kColourParts = {
    {{0x00, 98}, {0x06, 58}, {0x03, 385}, {0x04, 157}, {0x02, 385}, {0x05, 385}}, // Haohmaru
    {{0x00, 54}, {0x04, 288}, {0x03, 198}}, // Nakoruru
    {{0x00, 164}, {0x06, 294}, {0x04, 158}, {0x03, 474}, {0x02, 474}, {0x05, 474}}, // Hanzo Hattori
    {{0x00, 164}, {0x04, 158}, {0x03, 474}}, // Galford
    {{0x00, 147}, {0x06, 195}, {0x04, 196}, {0x03, 412}, {0x02, 413}, {0x05, 413}}, // Wan-Fu
    {{0x00, 96}, {0x06, 176}, {0x03, 355}, {0x02, 355}, {0x05, 355}, {0x04, 161}}, // Ukyo Tachibana
    {{0x00, 215}, {0x06, 129}, {0x04, 108}, {0x03, 417}, {0x02, 111}, {0x05, 111}}, // Kyoshiro Senryo
    {{0x00, 120}, {0x06, 18}, {0x05, 227}, {0x03, 227}, {0x04, 209}}, // Gen-an Shiranui
    {{0x00, 25}, {0x06, 197}, {0x04, 162}, {0x02, 257}, {0x03, 246}, {0x05, 244}}, // Earthquake
    {{0x00, 2}, {0x06, 151}, {0x03, 190}, {0x02, 188}, {0x04, 129}, {0x05, 189}}, // Jubei Yagyu
    {{0x00, 29}, {0x04, 85}, {0x03, 425}}, // Tam Tam
    {{0x00, 332}, {0x06, 48}, {0x03, 200}, {0x04, 147}, {0x02, 200}, {0x05, 202}}, // Charlotte
    {{0x00, 276}, {0x05, 30}, {0x03, 323}, {0x04, 123}, {0x01, 323}}, // Shiro Tokisada Amakusa
};

} // namespace neogecomp::samsho
