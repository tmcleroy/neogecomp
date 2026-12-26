// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp; from cps2recomp's port/scene.h.
//
// The scene export: the picture shown, and each of the board's layers by itself as a PNG with nothing where the layer
// has nothing, so that the picture can be taken apart and put together again; and a scene.json that says what each
// file is and the layers' order, back to front. The files are cps2recomp's, so its scene diorama
// (tools/diorama/diorama.html) opens them. The Neo Geo's picture is one list of sprites, a later one covering an
// earlier one, and the fix layer over them: the board has no planes of its own. The list is taken apart by what the
// sprites make (port/scene_split.h), back to front:
//
//  - "backdrop": where there is no sprite and the picture isn't the backdrop's one colour (left out when there is none);
//  - "plane-1" and on: a run of sprites that crosses the whole picture, the game's scenery;
//  - "objects-1" and on: the sprites between one plane and the next (the fighters, soldiers, shots, gauges);
//  - "fix": the fix layer, the 8 x 8 tiles over everything (the score, the timer, the writing).
//
// A fight's scene has its parts too, by what they are: "part-stage-behind", "part-player1", "part-player2",
// "part-other" (sparks, shadows, what is neither's), "part-stage-front" and "part-panel".
//
// Every layer of a scene is the picture's size; scene.json says the shape of a pixel as the screen shows it
// (pixelAspect: wide over high). What the port draws over the picture (the training tools' hit boxes and writing) is
// in it too, as layers of its own, and the hit boxes are listed in scene.json. The sprites are not saved each by
// itself (no entries.png), so the diorama cannot pick one out of its layer.
//
// A clip is the same for each frame of a few seconds, in a folder per layer, written by threads beside the game.
#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace port {

struct SceneLayer {
    std::string name;
    std::string board = "game"; // ("game"; "overlay": what the port draws over the picture)
    std::string kind;           // ("scroll": a layer of tiles; "objects": sprites or draws)
    int tile = 0;               // (a layer of tiles: its tiles' size in pixels)
    std::string extra;          // (more for scene.json, as `"key": value` pairs after a comma: a priority, a VRAM page)
    int width = 0, height = 0;  // (0: the scene's; an overlay may be larger, its writing finer)
    std::vector<uint32_t> pixels; // (red in the low byte, alpha in the top: 0xFF where the layer has something)
    bool empty = true;
    // (pixels made the scene's size, all nothing)
    void Clear(size_t size) {
        pixels.assign(size, 0);
        empty = true;
    }
    void Set(size_t at, uint32_t colour) {
        pixels[at] = colour | 0xFF000000u;
        empty = false;
    }
};

// A sprite by itself (the diorama picks one out of its layer): drawn alone in the box of the picture it covers
struct SceneEntry {
    int entry = 0;           // (its place in the board's list)
    uint32_t tile = 0;       // (its first pixels' place in the sprite ROMs)
    int colour = 0, level = 0; // (its colour set, and its priority)
    uint32_t attributes = 0;
    int x = 0, y = 0, w = 0, h = 0;
    std::string layer;       // (the layer it is in)
    std::vector<uint32_t> pixels; // (w x h; a still's only)
};

// A hit box the port shows, in the picture's pixels
struct SceneBox {
    int player = -1; // (0: player 1's ship; -1 not a player's)
    std::string kind;
    int x = 0, y = 0, width = 0, height = 0;
    uint32_t colour = 0; // (red in the low byte)
    uint8_t fill = 0;    // (how solid its inside is, of 255)
};

struct Scene {
    int width = 0, height = 0;
    uint64_t frame = 0;
    uint32_t backdrop = 0;
    double pixelAspect = 1; // (a pixel's width over its height as the screen shows it)
    std::vector<uint32_t> picture; // (as shown, solid)
    std::vector<SceneLayer> layers; // (back to front)
    std::vector<SceneLayer> parts;  // (a fight's, back to front: the same picture by what is in it; else none)
    std::vector<SceneEntry> entries; // (front to back)
    std::vector<uint32_t> entryMap;  // (each pixel: 1 + the front entry's place in `entries`; 0 none)
    std::vector<SceneLayer> overlays;
    std::vector<SceneBox> boxes;
};

// The scene turned `degrees` clockwise (the board's picture to the picture as shown: port/main.cpp's TurnTo)
void TurnScene(Scene &scene, int degrees);
// `side` columns taken off each side of the picture and its layers (the overscan the window doesn't show)
void CropScene(Scene &scene, int side);

class SceneExport {
public:
    ~SceneExport();
    // A scene, in a folder of its own under `under` named `name`; what to say of it
    std::string Save(const Scene &scene, const std::string &under, const std::string &name);
    // A clip of the next `frames` frames at `fps`, in a folder of its own; what to say of it (it is begun, or why not)
    std::string StartClip(const std::string &under, const std::string &name, int frames, double fps);
    // Ended before its length, the frames so far kept
    void StopClip(bool cutShort = false);
    bool Recording() const {
        return m_clip.on;
    }
    // Each frame the game ran and showed, while a clip is recorded: its scene; or none (no picture to take apart yet)
    void Frame(Scene &&scene);
    void Missed();
    // What is to be said now (a clip finished writing, or could not be): true once for each
    bool TakeSaid(std::string &said);

private:
    struct Clip {
        std::atomic<bool> on{false};
        std::string folder;
        int wanted = 0, taken = 0, missed = 0;
        double fps = 60;
        std::vector<std::string> names; // (the layers' names, as first seen: the folders)
        std::string json;               // (their lines of scene.json)
        std::vector<std::string> partNames;
        std::string partsJson;
        bool entries = false;           // (a frame had sprites: entry-map/ and entries/)
        std::vector<std::string> overlayNames;
        std::string overlaysJson;
    } m_clip;
    struct Job {
        std::string folder;
        int number = 0;
        Scene scene;
    };
    std::mutex m_lock;
    std::condition_variable m_wake;
    std::deque<Job> m_jobs;
    std::vector<std::thread> m_writers;
    int m_writing = 0; // (jobs taken and not yet written)
    bool m_failed = false, m_stopping = false, m_finishing = false, m_cutShort = false;
    std::string m_frameJson;
    int m_width = 0, m_height = 0;
    double m_pixelAspect = 1;
    std::string m_finalJson, m_finalFolder;
    int m_finalFrames = 0;
    std::string m_said;
    bool m_saying = false;
    void Writer();
    void Finish();
};

} // namespace port
