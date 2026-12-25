// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogeocomp.
//
// HarmonyOS: the picture drawn by GLES directly. SDL's OpenHarmony renderer presents its clears but not its textured
// draws (SDL 3.5.2), and the software renderer's window surface is not shown; SDL's GL context on the XComponent does
// work, so the game's 304x224 picture goes up as one textured quad, as port/gpu_neo.cpp does with SDL_GPU elsewhere.
#pragma once

#include <SDL3/SDL.h>

#include <cstdint>
#include <string>

namespace port {

class OhosGl {
public:
    ~OhosGl();

    bool Open(SDL_Window *window, std::string &error);
    bool IsOpen() const { return m_program != 0; }
    // The picture, w x h pixels (0xAABBGGRR), in `to` of the window (its pixels)
    void Show(const uint32_t *pixels, int w, int h, const SDL_FRect &to);
    // The touch controls (0xAABBGGRR, alpha) laid over the picture, the window's size. `dirty` is the part that
    // changed, in the picture's pixels; its default is the whole picture.
    void SetWindowLayer(const uint32_t *pixels, int w, int h, int dirtyX = 0, int dirtyY = 0, int dirtyW = -1, int dirtyH = -1);
    void Close();

private:
    SDL_Window *m_window = nullptr;
    SDL_GLContext m_context = nullptr;
    unsigned m_program = 0;
    unsigned m_vao = 0;
    unsigned m_vbo = 0;
    unsigned m_texture = 0;
    unsigned m_layerTexture = 0;
    bool m_layerValid = false;
    int m_layerW = 0;
    int m_layerH = 0;
    int m_textureW = 0;
    int m_textureH = 0;
    int m_uniformTexture = -1;
    int m_uniformMin = -1;
    int m_uniformMax = -1;
};

} // namespace port
