// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
#include "gpu_neo.h"

#include "shaders.inc"

#include <cstdio>
#include <cstring>

namespace neogecomp {

namespace {
    constexpr int kW = NeoVideo::kWidth, kH = NeoVideo::kHeight;
}

GpuNeo::~GpuNeo() {
    Shutdown();
}

void GpuNeo::Shutdown() {
    if (!m_device) {
        return;
    }
    SDL_WaitForGPUIdle(m_device);
    if (m_screen) {
        SDL_ReleaseGPUTexture(m_device, m_screen);
        m_screen = nullptr;
    }
    Close();
}

bool GpuNeo::Init(SDL_Window *window) {
    if (!Open(window)) {
        return false;
    }
    m_screen = MakeTexture(SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, kW, kH, SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET);
    SDL_GPUShader *screen = MakeShader(k_screen68k_frag_spirv, sizeof k_screen68k_frag_spirv, k_screen68k_frag_msl, true, 1, 1);
    const bool ok = m_screen && screen && SetScreenShader(screen);
    if (!ok) {
        fprintf(stderr, "gpu: could not be set up: %s\n", SDL_GetError());
        Shutdown();
        return false;
    }
    return true;
}

void GpuNeo::Render(const uint32_t *pixels) {
    const uint32_t bytes = kW * kH * 4;
    void *to = MapUpload(bytes);
    std::memcpy(to, pixels, bytes);
    SDL_UnmapGPUTransferBuffer(m_device, m_upload);
    SDL_GPUCommandBuffer *cmd = SDL_AcquireGPUCommandBuffer(m_device);
    SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass(cmd);
    UploadRows(copy, m_screen, 0, 0, kW, kH);
    SDL_EndGPUCopyPass(copy);
    SubmitWork(cmd);
}

void GpuNeo::PresentScreen(int turn, const SDL_FRect &to) {
    const int32_t params[4] = {turn, 0, 0, 0};
    Present(m_screenPipeline, m_screen, params, to, true);
}

void GpuNeo::ScreenToPixels(int turn, int width, int height, std::vector<uint32_t> &out) {
    const int32_t params[4] = {turn, 0, 0, 0};
    PresentToPixels(m_screenPipeline, m_screen, params, width, height, out);
}

void GpuNeo::ReadScreen(uint32_t *out) {
    Download(m_screen, 0, 0, kW, kH, out, kW * kH * 4);
}

void GpuNeo::StartScreenRead(int which) {
    StartRead(which, m_screen, 0, 0, kW, kH, kW * kH * 4);
}

bool GpuNeo::EndScreenRead(int which, uint32_t *out) {
    return EndRead(which, out, kW * kH * 4);
}

} // namespace neogecomp
