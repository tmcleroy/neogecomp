// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp; from cps2recomp's port/view3d.h.
//
// View in 3D (the menu's Scene export page): the picture taken apart (scene.h) shown in the game's own window as flat
// cut-outs at their own depths, to turn, move about, pull apart and photograph; what the web page's scene diorama
// (tools/diorama/diorama.html) does with a saved scene, with nothing saved and no browser.
//
// Each cut-out is put further back and made larger by as much, so that from the front the picture is the game's own at
// any spread. The world's unit is the window's pixel, its front plane where the game's picture is shown.
//
// Drawn with SDL's GPU API: in the presenter's frame where it draws with that (Draw), else on a device of its own and
// read back (Picture), for a shader preset's OpenGL window and SDL's renderer.
//
// It opens over the menu, which stays open under it, so the game stands still and hears none of its controls. SetScene
// may be given another scene at any time, the camera and what is hidden kept.
//
// Play in 3D (Start or P in it, or the menu's own row): the game goes on, each of its frames shown so, from where the
// camera was left. The controls are the game's then. Only the drawing is changed: nothing of the game's is written.
#pragma once

#include "scene.h"

#include <SDL3/SDL.h>

#include <cstdint>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace port {

class View3D {
public:
    ~View3D();
    // Opened on a scene, from the front, the camera easing to one side
    void Open(Scene &&scene);
    void SetScene(Scene &&scene);
    void Close();
    // Play in 3D: begun (the view itself closed, its camera kept) and ended
    void Play();
    void Stop();
    bool Playing() const {
        return m_playing;
    }
    // Whether Start or P was pressed in the view: true once
    bool TakePlay() {
        const bool asked = m_playAsked;
        m_playAsked = false;
        return asked;
    }
    // The port's writing as Play in 3D shows it, flat over all (32 bits a pixel, red in the low byte, its own alpha; none:
    // nullptr). In the view itself it is the scene's own layer
    void SetWords(const uint32_t *pixels, int width, int height);
    bool HasScene() const {
        return m_scene.width > 0;
    }
    bool IsOpen() const {
        return m_open;
    }
    // An event while it is open: true if it was the view's (all but the window's own, and full screen's keys)
    bool Event(const SDL_Event &event, SDL_Window *window);
    // Each time round while open: the sticks, triggers and keys held, and the camera's easing
    void Step(bool controls = true);
    // The view for a `width` x `height` window whose game picture is at `where`: drawn in `commands`, its texture (none:
    // it could not be, `Error` says why)
    SDL_GPUTexture *Draw(SDL_GPUCommandBuffer *commands, SDL_GPUDevice *device, int width, int height, const SDL_FRect &where);
    // ... and as pixels, on `device`, or on one of its own when none; `panel`: with the list of layers and controls
    bool Picture(SDL_GPUDevice *device, int width, int height, const SDL_FRect &where, bool panel, std::vector<uint32_t> &out);
    // The photo asked for (RB, F12), if one was: what is shown, without the list, at twice the size
    void TakePhoto(SDL_GPUDevice *device, int width, int height, const SDL_FRect &where);
    const std::string &Error() const {
        return m_error;
    }
    // What the GPU holds let go: before the presenter's device is
    void Release();
    // Writes a photo (its pixels, red in the low byte); what to say of it. The port's: Port::SavePhoto
    std::function<std::string(const std::vector<uint32_t> &pixels, int width, int height)> photo;

    // For tests: the camera there at once (radians), and which layers (the board's, or the parts)
    void Place(float yaw, float pitch, float spread, bool parts);
    bool HasParts() const {
        return !m_scene.parts.empty();
    }

private:
    struct Camera {
        float yaw = 0, pitch = 0, zoom = 1, x = 0, y = 0, spread = 1; // (zoom: times the distance; x, y: parts of the window's height)
    };
    struct Sheet { // (a cut-out's picture on the GPU)
        SDL_GPUTexture *texture = nullptr;
        int width = 0, height = 0;
        SDL_GPUTransferBuffer *transfer = nullptr; // (kept: a moving scene sends its pixels every frame)
    };
    struct Vec4 {
        float x, y, z, w;
    };
    struct Listed {
        const SceneLayer *layer;
        int place; // (how many of the scene's are behind it, the empty ones counted, so that none moves as another empties)
    };
    std::vector<Listed> Layers() const; // (those listed, back to front: the board's or the parts, then the overlays)
    static std::string Title(const std::string &name);
    void Front();
    void Choose(int by);
    void Toggle();
    void Swap();
    void Limit();
    bool Ready(SDL_GPUDevice *device);
    bool Upload(SDL_GPUCopyPass *copy, Sheet &sheet, const uint32_t *pixels, int width, int height, bool opaque);
    bool Paint(SDL_GPUCommandBuffer *commands, SDL_GPUTexture *target, int width, int height, const SDL_FRect &where, bool panel);
    void Drop(Sheet &sheet);
    void Quad(SDL_GPUCommandBuffer *commands, SDL_GPURenderPass *pass, const Sheet &sheet, const Vec4 *corners, float bright);
    void DrawPanel(int height, std::vector<uint32_t> &pixels, int &w, int &h) const;
    SDL_GPUTexture *Target(int width, int height) const;

    bool m_open = false, m_playing = false, m_playAsked = false;
    bool m_hadParts = false; // (playing: the game gives its parts in a round, so with none it is in a menu: from the front)
    Scene m_scene;
    bool m_wantParts = true; // (the player's choice, kept while the game has none to give)
    bool m_parts = false;  // (the parts listed, not the board's layers)
    bool m_panel = true;   // (the list and the controls shown)
    int m_chosen = 0;      // (of Layers)
    std::set<std::string> m_hidden;
    Camera m_now, m_to;
    uint64_t m_stepped = 0, m_chosenAt = 0, m_saidAt = 0;
    std::string m_said;
    int m_dragging = 0; // (the mouse's button held: 0 none, 1 turning, 2 moving)
    bool m_photo = false;

    SDL_GPUDevice *m_device = nullptr, *m_own = nullptr;
    SDL_GPUGraphicsPipeline *m_pipeline = nullptr;
    SDL_GPUSampler *m_sampler = nullptr;
    SDL_GPUTexture *m_target = nullptr;
    int m_targetWidth = 0, m_targetHeight = 0;
    std::vector<Sheet> m_sheets; // (as Layers)
    Sheet m_backdrop, m_panelSheet, m_wordsSheet;
    bool m_sheetsOld = true, m_wordsOld = false;
    std::vector<uint32_t> m_words;
    // (playing: how far back each layer is, in gaps, easing to its place: the planes come and go from frame to frame)
    std::map<std::string, float> m_depths;
    float m_boards = 0;
    int m_wordsWidth = 0, m_wordsHeight = 0;
    std::string m_error;
};

} // namespace port
