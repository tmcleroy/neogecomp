// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
#include "adx.h"

#include <algorithm>
#include <cmath>

namespace port {

bool DecodeAdx(const std::vector<uint8_t> &data, Adx &out) {
    const auto u16 = [&](size_t at) { return static_cast<uint32_t>(data[at] << 8 | data[at + 1]); };
    const auto u32 = [&](size_t at) { return u16(at) << 16 | u16(at + 2); };
    constexpr size_t kFrame = 18, kFrameSamples = 32;
    if (data.size() < 0x34 || u16(0) != 0x8000) {
        return false;
    }
    const size_t body = u16(2) + size_t{4};
    const size_t channels = data[7];
    const uint32_t rate = u32(8), samples = u32(12), highpass = u16(16);
    const int version = data[18];
    if (data[4] != 3 || data[5] != kFrame || data[6] != 4 || channels < 1 || channels > 2 || rate < 8000 || rate > 96000 ||
        data[19] != 0 || (version != 3 && version != 4) || body < 0x1A || body > data.size()) {
        return false;
    }
    const size_t frames = (size_t{samples} + kFrameSamples - 1) / kFrameSamples;
    if (samples == 0 || (data.size() - body) / (kFrame * channels) < frames) {
        return false;
    }
    // The prediction: a high-pass filter's two coefficients, in 4096ths
    const double kPi = 3.14159265358979323846;
    const double a = std::sqrt(2.0) - std::cos(2.0 * kPi * highpass / rate), b = std::sqrt(2.0) - 1.0;
    const double c = (a - std::sqrt((a + b) * (a - b))) / b;
    const int c1 = static_cast<int>(c * 8192.0), c2 = static_cast<int>(c * c * -4096.0);

    out.rate = static_cast<int>(rate);
    out.pcm.assign(size_t{samples} * 2, 0);
    for (size_t channel = 0; channel < channels; channel++) {
        int before = 0, before2 = 0;
        for (size_t f = 0; f < frames; f++) {
            const uint8_t *frame = &data[body + (f * channels + channel) * kFrame];
            const int scale = ((frame[0] << 8 | frame[1]) & 0x1FFF) + 1;
            for (size_t i = 0; i < kFrameSamples; i++) {
                const int nibble = i & 1 ? frame[2 + i / 2] & 15 : frame[2 + i / 2] >> 4;
                const int difference = nibble >= 8 ? nibble - 16 : nibble;
                const int value = std::clamp(difference * scale + ((c1 * before + c2 * before2) >> 12), -32768, 32767);
                before2 = before;
                before = value;
                const size_t at = f * kFrameSamples + i;
                if (at < samples) {
                    out.pcm[2 * at + channel] = static_cast<int16_t>(value);
                    if (channels == 1) {
                        out.pcm[2 * at + 1] = static_cast<int16_t>(value);
                    }
                }
            }
        }
    }
    // The loop: its count of loops, then the loop's start and end, each in samples and in bytes (version 4 has them
    // 12 bytes further on)
    const size_t loop = version == 4 ? 0x24 : 0x18;
    out.looped = false;
    if (body >= loop + 20 + 6 && u32(loop) != 0) {
        const size_t start = u32(loop + 4), end = std::min<size_t>(u32(loop + 12), samples);
        if (start < end) {
            out.looped = true;
            out.loopStart = start;
            out.loopEnd = end;
        }
    }
    return true;
}

} // namespace port
