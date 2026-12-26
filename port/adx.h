// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
//
// ADX, the compressed sound many discs of the PlayStation 2's and Dreamcast's time keep their music in: 4-bit
// differences in frames of 18 bytes, 32 samples each, one a channel in turn, against a prediction from the two samples
// before. Read here for a custom soundtrack made from the player's disc (port/ps2_soundtrack.h).
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace port {

struct Adx {
    int rate = 0;
    std::vector<int16_t> pcm; // (left and right; a mono file's one channel in both)
    bool looped = false;
    size_t loopStart = 0, loopEnd = 0; // (stereo samples; the end is the first not played)
};
// False if `data` is not a whole ADX file of the plain kind (type 3, one or two channels, not encrypted)
bool DecodeAdx(const std::vector<uint8_t> &data, Adx &out);

} // namespace port
