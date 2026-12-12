// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// What the game program (port/main.cpp) does in the way of the Neo Geo: the picture (the video's, made a line at a
// time, shown through the GPU, port/gpu_neo.h, or through SDL's renderer), the training tools' memory of the game
// (runtime/moments.h), the battery RAM and the sound.
#pragma once

#include "../machine/neogeo.h"
#include "../runtime/board_settings.h"
#include "../runtime/game.h"
#include "../runtime/moments.h"
#include "../runtime/state.h"
#include "gpu_neo.h"
#include "hud.h"
#include "png_write.h"
#include "scene.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

namespace port {

using namespace neogecomp;

struct Hw {
    static constexpr int kWidth = NeoVideo::kWidth, kHeight = NeoVideo::kHeight;
    // How many frames after its code ran a frame's picture is shown (the game writes its sprites in the vertical blank
    // and the LSPC draws them in the frame after): hit boxes are drawn that late
    static constexpr uint64_t kPictureLag = 1;
    // The board's frame: 264 lines of 384 pixels at 6 MHz (59.1856 Hz)
    static constexpr std::chrono::nanoseconds kFrameTime{NeoGeo::kFrameNanoseconds};
    // Online play: the most frames run on guessed controls before the game waits for the other side (port/netplay.h;
    // a frame run again is cheap: well under a millisecond)
    static constexpr int kNetMostAhead = 8;
    static constexpr const char *kStateHeader = "neogecomp neogeo state 5 ";

    std::unique_ptr<NeoGeo> &board; // (the program's: made anew at a reset)
    GpuNeo gpu;
    bool useGpu = false, checkVideo = false;
    uint32_t picturesBefore = 0, framePictures = 0, frameLatches = 0, maxSprites = 0;
    uint64_t checkedFrames = 0, wrongFrames = 0;
    std::string checkShots = getenv("NEOGECOMP_CHECK_SHOTS") ? getenv("NEOGECOMP_CHECK_SHOTS") : "";

    explicit Hw(std::unique_ptr<NeoGeo> &board)
        : board(board) {}

    static void StartCpu(NeoGeo &b) {
        b.mode = M68K::Mode::Native;
        b.sound.z80Mode = Z80::Mode::Native;
        if (ThisGame().start) {
            ThisGame().start(b);
        }
    }
    // Where the game keeps its settings (runtime/board_settings.h): the battery RAM (the BIOS's soft DIPs and the
    // games' own, their high scores)
    SettingsStore Store() {
        SettingsStore store;
        store.bytes = board->backup.data();
        store.byteCount = board->backup.size();
        store.ramBase = 0xD00000;
        return store;
    }
    uint8_t *Saved(size_t &size) {
        size = board->backup.size();
        return board->backup.data();
    }
    bool &SavedChanged() {
        return board->backupChanged;
    }
    void CarryOver(NeoGeo &fresh) {
        fresh.backup = board->backup;
        fresh.backupChanged = board->backupChanged;
    }
    static constexpr const char *kFlashFile = nullptr;
    std::vector<uint8_t> Flash() const {
        return {};
    }
    bool PutFlash(const std::vector<uint8_t> &) {
        return false;
    }
    uint8_t *ScoreRam(uint32_t &base) {
        base = 0x100000;
        return board->ram.data();
    }
    uint32_t SampleRate() const {
        return NeoSound::kSampleRate;
    }
    static constexpr int kSoundChannels = NeoSound::kChannels; // (Sound(): left and right in turn)
    std::vector<int16_t> &Sound() {
        return board->SoundOut();
    }
    // The picture: the native renderer, or (softwareOnly, or no GPU that will do) the software model's through SDL's
    // renderer
    bool Init(SDL_Window *window, bool softwareOnly, bool check) {
        checkVideo = check;
        useGpu = !softwareOnly && gpu.Init(window);
        return useGpu;
    }
    void Attach() {
        if (useGpu) {
            framePictures = ~0u;
            Render();
        }
    }
    void SelfTest() {}
    void SetTiming(int choice) {
        board->SetCpuSpeed(choice ? NeoGeo::kOverclock : 1);
    }
    // (GPU only) the window in real pixels; and a picture made by the program (the menu) shown
    // (GPU only) the window drawn into from now on; none while the picture goes through a shader (port/shading.h)
    bool SetWindow(SDL_Window *window) {
        return !useGpu || gpu.SetWindow(window);
    }
    void OutputSize(int &width, int &height) const {
        gpu.OutputSize(width, height);
    }
    void PresentPicture(const uint32_t *pixels, int width, int height, const SDL_FRect &to) {
        gpu.PresentPicture(pixels, width, height, to);
    }
    // The screen as the board has it now, as pixels here (from the GPU when that is where the picture is)
    void ReadScreen(uint32_t *out) {
        if (useGpu) {
            gpu.ReadScreen(out);
        } else {
            board->Picture(out);
        }
    }
    // (GPU only) The same in two halves, for a shader's own thread (port/shading.h): asked for, with no wait; and, on
    // that thread, waited for and given
    void StartShadeRead() {
        gpu.StartScreenRead(gpu.kShadeRead);
    }
    bool EndShadeRead(uint32_t *out) {
        return gpu.EndScreenRead(gpu.kShadeRead, out);
    }
    // The frame the video handed on, drawn by the GPU when there is something new in it
    void Render() {
        if (!useGpu || board->pictures == framePictures) {
            return;
        }
        framePictures = board->pictures;
        gpu.Render(board->PictureData().data());
    }

    // ---- The scene export (port/scene.h): the frame on show taken apart, from what it was drawn from ----
    // The Neo Geo's picture is the backdrop colour, the sprites over it (all 381 in their own order: one layer) and the
    // fix layer over them: two layers, drawn by the video as it makes each line (machine/neogeo_video.h). Its sprites
    // are not given each by itself (no entries)
    bool TakeScene(Scene &scene, int) {
        const std::vector<uint32_t> &picture = board->PictureData();
        const size_t size = static_cast<size_t>(kWidth) * kHeight;
        if (picture.size() < size || board->video.sceneSprites.size() < size) {
            return false;
        }
        scene.width = kWidth;
        scene.height = kHeight;
        scene.frame = board->frame;
        scene.backdrop = board->video.sceneBackdrop;
        scene.picture.assign(picture.begin(), picture.begin() + size);
        scene.layers.clear();
        scene.entries.clear();
        scene.entryMap.clear();
        const std::vector<uint32_t> *sources[2] = {&board->video.sceneSprites, &board->video.sceneFix};
        for (int n = 0; n < 2; n++) {
            SceneLayer layer;
            layer.name = n == 0 ? "sprites" : "fix";
            layer.kind = n == 0 ? "objects" : "scroll";
            layer.tile = n == 0 ? 0 : 8;
            layer.Clear(size);
            for (size_t i = 0; i < size; i++) {
                if ((*sources[n])[i] >> 24) {
                    layer.Set(i, (*sources[n])[i] & 0xFFFFFFu);
                }
            }
            scene.layers.push_back(std::move(layer));
        }
        return true;
    }

    // ---- The training tools: the practice point and rewind, each moment the whole board ----
    void MakeTools() {}
    void PointSet() {
        Keep(m_point);
        m_pointSet = true;
    }
    void PointBack() {
        Put(m_point);
        moments.Clear();
    }
    void ToolsLost() {
        moments.Clear();
    }
    void TimelineKeep() {
        Keep(m_now);
        moments.Keep(m_now);
    }
    bool TimelineStepBack() {
        const std::vector<uint8_t> *then = moments.StepBack();
        if (then) {
            m_now = *then;
            Put(m_now);
        }
        return then != nullptr;
    }
    // (the names the other ports' tools have, for the program's one loop)
    struct PointView {
        Hw &hw;
        bool IsSet() const { return hw.m_pointSet; }
        void Clear() { hw.m_pointSet = false; }
    } point{*this};
    struct TimelineView {
        Hw &hw;
        bool Begun() const { return hw.moments.Begun(); }
        void Clear() { hw.moments.Clear(); }
        uint32_t Frames() const { return hw.moments.Frames(); }
        size_t Moments() const { return hw.moments.Count(); }
        size_t Bytes() const { return hw.moments.Bytes(); }
    } timeline{*this};
    Moments moments;

    void BeforeSave() {}
    void AfterLoad() {
        board->Redraw();
        Render();
    }

    // ---- A frame ----
    void BeforeFrame() {
        picturesBefore = board->pictures;
    }
    // After the board's frame: its picture drawn by the GPU. True: the game slowed down (was still busy at VBlank)
    bool AfterFrame(bool rewindOn) {
        if (rewindOn) {
            moments.Note();
        }
        Render();
        return board->frameLate;
    }
    // --check-video: the GPU's picture against the software model's, pixel for pixel
    void CheckFrame(uint64_t) {}
    void SetOverlay(const Hud &hud) {
        if (useGpu) {
            gpu.SetOverlay(hud.Any() ? hud.pixels.data() : nullptr, hud.width, hud.height);
        }
    }
    // Run-ahead: the board kept, frames run on for their picture only (drawn by the GPU as each is made), and the board
    // put back. Uses slot 2 so online run-ahead never collides with Netplay's anchors in slots 0 and 1.
    static constexpr int kAheadSlot = 2, kEarlySlot = 3;
    void BeginAhead() {
        board->KeepNow(false, kAheadSlot);
        if (useGpu) {
            gpu.AheadWork(true);
        }
    }
    void AheadFrame() {
        board->RunFrame();
        Render();
    }
    void EndAhead() {
        if (useGpu) {
            gpu.AheadWork(false);
        }
        board->PutBack(kAheadSlot);
    }
    // Early frame (port/early_frame.h): the board kept exact before a frame that may be run again with chords
    void EarlyKeep() {
        board->KeepNow(true, kEarlySlot);
    }
    void EarlyBack() {
        board->PutBack(kEarlySlot);
        framePictures = ~0u;
    }
    // The input lag readout's looks (port/main.cpp), spread over the frames shown: the board as it is now set aside
    // twice (LookKeep: the moment both of a look's runs start from), then, a frame at a time between the game's own,
    // the board and one of them changing places (LookIn: with what the video last handed on, which the next picture
    // is drawn from), a frame run unseen with the sound chips held and its picture drawn and read (LookFrame), and the
    // two changing back (LookOut), the game's own picture drawn again. Nothing of a look's frames is left in the
    // game's state, nor in what is shown.
    struct Look {
        NeoGeo::Aside board;
        uint32_t framePictures = 0;
    };
    void LookKeep() {
        board->SetAside(m_looks[0].board);
        m_looks[0].framePictures = framePictures;
        m_lookCopy = true; // (the second copy at the first frame of the look: the two copies not both in one frame)
    }
    void LookIn(int which) {
        if (m_lookCopy) {
            m_looks[1] = m_looks[0];
            m_lookCopy = false;
        }
        Trade(m_looks[which], true);
    }
    void LookFrame(int read) {
        board->RunFrame();
        if (useGpu) {
            // (drawn whether or not the frame made a new picture: the one drawn last may be another moment's)
            framePictures = board->pictures;
            gpu.Render(board->PictureData().data());
        }
        LookRead(read);
    }
    // (the picture of a look's frame, read without waiting for the GPU: asked for a frame on, by then long done;
    // `read`: one of two at once)
    bool LookReady(int read) {
        return !useGpu || gpu.ReadDone(read);
    }
    bool LookScreen(int read, uint32_t *out) {
        if (useGpu) {
            return gpu.EndScreenRead(read, out);
        }
        std::memcpy(out, m_lookScreens[read].data(), m_lookScreens[read].size() * 4);
        return true;
    }
    std::vector<uint32_t> m_lookScreens[2];
    void LookRead(int read) {
        if (useGpu) {
            gpu.StartScreenRead(read);
        } else {
            m_lookScreens[read].resize(static_cast<size_t>(kWidth) * kHeight);
            board->Picture(m_lookScreens[read].data());
        }
    }
    void LookOut(int which) {
        Trade(m_looks[which], false);
        if (useGpu) {
            gpu.Render(board->PictureData().data());
        }
    }
    void LookDrop() {
        m_looks[0] = {};
        m_looks[1] = {};
    }
    Look m_looks[2];
    bool m_lookCopy = false;
    void Trade(Look &look, bool hold) {
        board->Trade(look.board, hold);
        std::swap(framePictures, look.framePictures);
    }
    // Online play's rollback (port/netplay.h): the whole board kept exactly (the sound chips with it) and put back,
    // and a frame run unseen (no picture made: the next shown frame makes its own)
    // (two moments at once, `which`: the anchor and the next one)
    void NetKeep(int which) {
        board->KeepNow(true, which);
    }
    void NetDrop(int) {}
    void NetBack(int which) {
        board->PutBack(which);
        framePictures = ~0u; // (the next shown frame drawn whatever it says)
    }
    void NetFrame() {
        board->noPicture = true;
        board->RunFrame();
        board->noPicture = false;
    }
    // (GPU only) the window's own drawing of the screen, at three times the picture's size, into a file
    // (`w` x `h`: the picture's shape as shown, port/main.cpp's canvasSize)
    void WindowShot(const std::string &path, int degrees, int w, int h) {
        std::vector<uint32_t> out;
        gpu.ScreenToPixels(degrees / 90, w, h, out);
        WritePng(path.c_str(), out.data(), static_cast<uint32_t>(w), static_cast<uint32_t>(h));
    }
    void PresentScreen(int degrees, const SDL_FRect &to) {
        gpu.PresentScreen(degrees / 90, to);
    }
    int Report() {
        if (getenv("NEOGECOMP_REPORT_STATE")) {
            fprintf(stderr, "state: frame %llu hash %016llx vram %016llx\n", static_cast<unsigned long long>(board->frame),
                    static_cast<unsigned long long>(board->StateHash()), 0ull);
        }
        return checkVideo && wrongFrames ? 1 : 0;
    }

private:
    bool m_pointSet = false;
    std::vector<uint8_t> m_point, m_now;
    void Keep(std::vector<uint8_t> &into) {
        into.clear();
        Archive ar(into, true);
        board->Serialize(ar);
    }
    void Put(std::vector<uint8_t> &from) {
        Archive ar(from, false);
        board->Serialize(ar);
        board->Redraw();
        framePictures = ~0u;
        Render();
        board->SoundOut().clear();
    }
};

} // namespace port
