// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// What the three ways of showing the picture (the GPU's, port/gpu_base.h; the shader's, port/shading.h; SDL's renderer,
// port/main.cpp) share of Side art's Blurred game: the game's own picture, much smaller, blurred, dimmed and stretched
// to cover the window, drawn under the picture itself. Each makes the small blurred picture its
// own way (a few tiny passes on the GPU) and the cost is the same in all: nothing is read back and no pixel is blurred
// on the processor.
#pragma once

#include <cmath>

namespace port {

// How bright the backdrop is, of the picture's own brightness
constexpr float kBackdropBright = 0.55f;

// How wide the blur is, by Side art blur's choice (0 Medium, 1 Light, 2 Heavy): the picture is made smaller, a divisor
// of its size as the window shows it, and blurred there with taps a texel apart. Medium: an eighth; Light: a quarter
// (half as wide); Heavy: a sixteenth (twice). The blur's width goes as the divisor times the taps' spacing: these are a
// notch lighter each than Blurred game first had them (Medium is what Light was: an eighth, a texel apart; Heavy what
// Medium was, an eighth with the taps two apart, made at a sixteenth instead, as taps more than a texel apart show as
// a lattice over sharp edges)
inline int BackdropDivisor(int strength) {
    return strength == 1 ? 4 : strength == 2 ? 16 : 8;
}
// (SDL's renderer, which only halves the picture with linear filtering: the smallest it is halved to, across, each
// halving twice as blurred: 160 Light, 80 Medium, 40 Heavy)
inline int BackdropSmallest(int strength) {
    return strength == 1 ? 160 : strength == 2 ? 40 : 80;
}

// The part of the picture (a texture of the picture's shape, as shown) drawn over a window `windowW` x `windowH`: the
// middle of it. Not quite as a cover would be (all across or all down, the other way cut): a tall picture in a wide
// window would show a thin slice of itself, grown to the window's width, with nothing of the action in it. The cut
// is half way (in proportion) between that and stretching all of the picture over the window; the picture is blurred,
// and it is not seen distorted. uv = v * scale + offset: map = {scaleU, scaleV, offsetU, offsetV}
inline void BackdropCover(float pictureW, float pictureH, float windowW, float windowH, float map[4]) {
    const float picture = pictureW / pictureH, window = windowW / windowH;
    map[0] = window > picture ? 1.0f : std::sqrt(window / picture);
    map[1] = window > picture ? std::sqrt(picture / window) : 1.0f;
    map[2] = (1 - map[0]) / 2;
    map[3] = (1 - map[1]) / 2;
}

} // namespace port
