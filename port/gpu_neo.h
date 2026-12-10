// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// The Neo Geo's picture on the GPU: the video's own (machine/neogeo_video.cpp draws it a line at a time, as the
// board's LSPC does, so mid-frame changes are exact) uploaded each frame and drawn into the window with the shaders,
// the overlay and the CRT looks the toolkit's presenter has (port/gpu_base.h).
#pragma once

#include "../machine/neogeo_video.h"
#include "gpu_base.h"

#include <vector>

namespace neogecomp {

class GpuNeo : public GpuBase {
public:
    ~GpuNeo();
    bool Init(SDL_Window *window);
    void Shutdown();
    // The board's picture (RGBA, red in the low byte) sent to the GPU
    void Render(const uint32_t *pixels);
    void PresentScreen(int turn, const SDL_FRect &to);
    void ScreenToPixels(int turn, int width, int height, std::vector<uint32_t> &out);
    void ReadScreen(uint32_t *out);
    void StartScreenRead(int which);
    bool EndScreenRead(int which, uint32_t *out);

private:
    SDL_GPUTexture *m_screen = nullptr;
};

} // namespace neogecomp
