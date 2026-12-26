// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
//
// The picture's sprites taken apart (the scene export's: port/scene.h says what the layers are). The Neo Geo has no
// planes and no priorities, only a list of sprites, so what is scenery and who is who is told from the sprites
// themselves, for every game alike:
//
//  - Scenery: chains of sprites that follow one another in the list, each beginning where the one before ends, and
//    together cross the picture.
//  - The fighters: a fighter's sprites are in palettes of its own, and are where the game's own hit boxes for it are. So
//    each palette is watched as a fight goes on (Watch): one that keeps to one fighter's boxes and not the other's is
//    that fighter's, wherever its sprites are then (a leg out past the boxes, a shot across the picture). What is over the
//    fighters or under them is by its place in the list.
//
// Taken from what the video kept of the picture's own lines (NeoVideo::shown), so a layer has its pixels under the others
// too, and the wide picture is taken apart as the board's is. Where a layer is in front its pixels are the picture's own;
// one drawn later is empty there. So the layers laid over one another make the picture again, pixel for pixel.
// Nothing here is the game's or the board's state: the palettes' owners are learnt again after a state is loaded.
#pragma once

#include "../machine/neogeo_video.h"
#include "../runtime/game.h"
#include "scene.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace port {

class SceneSplit {
public:
    // A frame of a fight, the game's hit boxes as its picture has them (none: no fight is on): whose each palette is
    void Watch(const neogecomp::NeoVideo &video, const std::vector<neogecomp::HitBox> &boxes) {
        Bounds of[2];
        const bool both = BoundsOf(boxes, of);
        m_now[0] = of[0];
        m_now[1] = of[1];
        if (!both) { // (one of them with none for now, knocked down: nothing learnt, nothing forgotten)
            if (boxes.empty() && ++m_without > kForget) {
                m_owned = {};
            }
            return;
        }
        m_without = 0;
        FindChains(video);
        std::array<float, 256> all{}, planes{}, in[2]{};
        for (int y = 0; y < Video::kHeight; y++) {
            const Shown::Line &line = video.shown.lines[y];
            for (uint32_t n = line.first; n < line.first + line.count; n++) {
                const Shown::Column &c = video.shown.columns[n];
                if (c.x == Shown::kNowhere) {
                    continue;
                }
                const float wide = static_cast<float>(c.zoom + 1), middle = static_cast<float>(OnBoard(c.x)) + wide / 2;
                all[c.palette] += wide;
                planes[c.palette] += m_chains[c.head].plane ? wide : 0;
                for (int p = 0; p < 2; p++) {
                    in[p][c.palette] += of[p].Has(middle, static_cast<float>(y)) ? wide : 0;
                }
            }
        }
        // (fighters over one another say little of whose a palette is)
        const float apart = 1 - 0.9f * of[0].Shared(of[1]);
        for (size_t n = 0; n < 256; n++) {
            if (all[n] <= 0) {
                continue;
            }
            Owned &o = m_owned[n];
            o.weight = o.weight * kKept + apart;
            o.plane = o.plane * kKept + apart * planes[n] / all[n];
            for (int p = 0; p < 2; p++) {
                o.in[p] = o.in[p] * kKept + apart * in[p][n] / all[n];
            }
        }
    }

    // The picture last shown (`picture`: 320 x 224, or `wide`, the wide one) into `scene`: its layers and, where the
    // palettes' owners are known, a fight's parts. False: nothing to take apart yet
    bool Take(const neogecomp::NeoVideo &video, const std::vector<uint32_t> &picture, bool wide, Scene &scene) {
        const int width = wide ? Video::kWideWidth : Video::kWidth, height = Video::kHeight;
        const size_t size = static_cast<size_t>(width) * height;
        if (picture.size() < size || video.shown.palettes.empty() || video.sceneFix.size() < static_cast<size_t>(Video::kWidth) * height) {
            return false;
        }
        scene.width = width;
        scene.height = height;
        scene.backdrop = video.sceneBackdrop;
        scene.picture.assign(picture.begin(), picture.begin() + static_cast<std::ptrdiff_t>(size));
        scene.layers.clear();
        scene.parts.clear();
        FindChains(video);
        const int layers = FindLayers();
        // (a fight on another game's stage: that stage, as its own game drew it, behind the sprites and in front of them, and
        // none of this game's own)
        const Video::Stage &other = video.stage;
        const bool guest = Guest(video);
        const size_t front = static_cast<size_t>(layers) + 1, fixAt = front + guest;
        std::vector<SceneLayer> made(fixAt + 1), parts;
        made[0].name = guest ? "stage-behind" : "backdrop";
        if (guest) {
            made[front].name = "stage-front";
        }
        int plane = 0, objects = 0;
        for (int n = 0; n < layers; n++) {
            made[static_cast<size_t>(n) + 1].name = m_layerIsPlane[static_cast<size_t>(n)] ? "plane-" + std::to_string(++plane) : "objects-" + std::to_string(++objects);
        }
        made.back().name = "fix";
        made.back().tile = 8;
        const bool fight = FindParts(video);
        if (fight) {
            static const char *const kNames[kParts] = {"part-stage-behind", "part-player1", "part-player2", "part-other", "part-stage-front", "part-panel"};
            parts.resize(kParts);
            for (int n = 0; n < kParts; n++) {
                parts[static_cast<size_t>(m_partAt[n])].name = kNames[n];
            }
        }
        for (std::vector<SceneLayer> *list : {&made, &parts}) {
            for (SceneLayer &layer : *list) {
                layer.kind = layer.name == "fix" || layer.name.starts_with("plane") || layer.name.starts_with("stage") ? "scroll" : "objects";
                layer.Clear(size);
            }
        }
        // (which layer and part each pixel of the picture is in: the last drawn there; 0 the backdrop's, and the stage)
        std::vector<uint8_t> layerOf(size, 0), partOf(size, 0);
        for (int y = 0; y < height; y++) {
            const Shown::Line &line = video.shown.lines[y];
            const size_t row = static_cast<size_t>(y) * width;
            if (guest) {
                for (int x = 0; x < width; x++) {
                    const uint32_t colour = OtherStage(video, line, other.behind, x + (wide ? 0 : Video::kMargin), y);
                    made[0].Set(row + x, colour);
                    if (fight) {
                        parts[static_cast<size_t>(m_partAt[Behind])].Set(row + x, colour);
                    }
                }
            }
            for (uint32_t n = line.first; n < line.first + line.count; n++) {
                const Shown::Column &c = video.shown.columns[n];
                const int16_t at = wide ? c.wideX : c.x;
                if (at == Shown::kNowhere || (guest && other.is(c.sprite, c.palette))) {
                    continue;
                }
                const bool over = guest && other.panel && other.panel(c.sprite, c.palette); // (over the other stage's front)
                const int left = wide ? at - line.viewLeft : OnBoard(at);
                if (left <= -16 || left >= width) {
                    continue;
                }
                const Chain &chain = m_chains[c.head];
                const int layer = chain.layer + 1, part = fight ? m_partAt[PartOf(chain, c)] : 0;
                uint8_t pens[16];
                const int count = video.ColumnPens(c, pens);
                for (int i = 0; i < count; i++) {
                    const int x = left + i;
                    if (!pens[i] || x < 0 || x >= width) {
                        continue;
                    }
                    const bool under = guest && !over && other.front && (OtherStage(video, line, other.front, x + (wide ? 0 : Video::kMargin), y) >> 24);
                    const uint32_t colour = video.ShownColour(line, c.palette, pens[i]);
                    made[static_cast<size_t>(layer)].Set(row + x, colour);
                    layerOf[row + x] = static_cast<uint8_t>(under ? front : static_cast<size_t>(layer));
                    if (fight) {
                        parts[static_cast<size_t>(part)].Set(row + x, colour);
                        partOf[row + x] = static_cast<uint8_t>(under ? m_partAt[Front] : part);
                    }
                }
            }
            if (guest && other.front) {
                for (int x = 0; x < width; x++) {
                    const uint32_t colour = OtherStage(video, line, other.front, x + (wide ? 0 : Video::kMargin), y);
                    if (!(colour >> 24)) {
                        continue;
                    }
                    made[front].Set(row + x, colour);
                    if (layerOf[row + x] == 0) { // (nothing of this game's there)
                        layerOf[row + x] = static_cast<uint8_t>(front);
                    }
                    if (fight) {
                        parts[static_cast<size_t>(m_partAt[Front])].Set(row + x, colour);
                        if (partOf[row + x] == 0) {
                            partOf[row + x] = static_cast<uint8_t>(m_partAt[Front]);
                        }
                    }
                }
            }
            // (the fix layer: in the wide picture only within the board's sides, or a bar at them going on to the edges)
            const uint32_t *fix = &video.sceneFix[static_cast<size_t>(y) * Video::kWidth];
            for (int x = 0; x < width; x++) {
                int from = x;
                if (wide) {
                    from = x - Video::kMargin;
                    if (from < 8 || from >= Video::kWidth - 8) {
                        if (!video.fixEdges) {
                            continue;
                        }
                        from = from < 8 ? 8 : Video::kWidth - 9;
                    }
                }
                if (fix[from] >> 24) {
                    layerOf[row + x] = static_cast<uint8_t>(fixAt);
                    partOf[row + x] = kParts - 1;
                }
            }
        }
        // Each pixel of the picture in the layer it is in, and nothing in front of it there
        const auto settle = [&](std::vector<SceneLayer> &list, const std::vector<uint8_t> &of) {
            for (size_t n = 0; n < list.size(); n++) {
                SceneLayer &layer = list[n];
                layer.empty = true;
                for (size_t i = 0; i < size; i++) {
                    if (of[i] < n) {
                        layer.pixels[i] = 0;
                    } else if (of[i] == n && (n > 0 || (layer.pixels[i] >> 24) || (picture[i] & 0xFFFFFFu) != scene.backdrop)) {
                        layer.pixels[i] = picture[i] | 0xFF000000u;
                    }
                    layer.empty = layer.empty && !(layer.pixels[i] >> 24);
                }
            }
        };
        settle(made, layerOf);
        for (SceneLayer &layer : made) {
            if (!layer.empty) {
                scene.layers.push_back(std::move(layer));
            }
        }
        if (fight) {
            settle(parts, partOf);
            scene.parts = std::move(parts);
        }
        return true;
    }

private:
    using Video = neogecomp::NeoVideo;
    using Shown = Video::Shown;
    static constexpr int kForget = 120;      // (so long after a fight, its palettes' owners are forgotten)
    static constexpr float kKept = 0.98f;    // (what was seen counts half as much 35 looks on)
    static constexpr int kMostLayers = 12;
    enum Part { Behind, Player1, Player2, Other, Front, Panel, kParts };

    // A chain of sprites: the first and those stuck to it, or one by itself
    struct Chain {
        bool on = false, plane = false;
        int left = 0, right = 0, top = 0, bottom = 0; // (its left and right on the first line it is on)
        uint32_t area = 0;
        int whole = -1; // (all of it a fighter's, whatever its palettes)
        std::array<uint32_t, 2> own{}; // (how much of it is in each fighter's palettes)
        int layer = 0;
        Part part = Other;
    };
    struct Owned {
        float weight = 0, plane = 0, in[2] = {};
    };
    struct Bounds {
        float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
        bool Has(float x, float y) const { return x >= x0 && x < x1 && y >= y0 && y < y1; }
        // How much of the smaller of two is in both, 0 to 1
        float Shared(const Bounds &o) const {
            const float w = std::min(x1, o.x1) - std::max(x0, o.x0), h = std::min(y1, o.y1) - std::max(y0, o.y0);
            const float least = std::min((x1 - x0) * (y1 - y0), (o.x1 - o.x0) * (o.y1 - o.y0));
            return w <= 0 || h <= 0 || least <= 0 ? 0 : std::min(1.0f, w * h / least);
        }
    };
    std::array<Chain, 512> m_chains{};
    std::vector<int> m_order; // (the chains there are, in the list's order)
    std::vector<bool> m_layerIsPlane;
    std::array<Owned, 256> m_owned{};
    Bounds m_now[2]; // (where the fighters are in the frame last watched)
    int m_without = 0;
    int m_partAt[kParts] = {0, 1, 2, 3, 4, 5}; // (where each part is, back to front)

    // The board's X, 0 to 511, as a place on the picture: one that begins just left of it is less than 0
    static int OnBoard(int x) {
        return x >= 512 - 160 ? x - 512 : x;
    }
    // The room each fighter's bodies take, and a little around them
    static bool BoundsOf(const std::vector<neogecomp::HitBox> &boxes, Bounds (&of)[2]) {
        for (const neogecomp::HitBox &b : boxes) {
            if (b.owner > 1 || (b.kind != neogecomp::HitBox::Hurt && b.kind != neogecomp::HitBox::Push)) {
                continue;
            }
            Bounds &o = of[b.owner];
            o.x0 = std::min(o.x0, b.x0 - 16);
            o.y0 = std::min(o.y0, b.y0 - 16);
            o.x1 = std::max(o.x1, b.x1 + 16);
            o.y1 = std::max(o.y1, b.y1 + 16);
        }
        return of[0].x1 > of[0].x0 && of[1].x1 > of[1].x0;
    }
    // Whether the fight is on another game's stage (runtime/guest.h)
    static bool Guest(const Video &video) {
        return video.stage.is && !video.stage.only && video.stage.behind;
    }
    // A pixel of that stage (`of`: its picture, or what of it is in front) at the wide picture's column `x`, line `y`, as
    // NeoVideo::OnStage puts it on show
    static uint32_t OtherStage(const Video &video, const Shown::Line &line, const uint32_t *of, int x, int y) {
        const int down = y + video.stage.down;
        const uint32_t pixel = of[static_cast<size_t>(std::clamp(down < 0 ? -1 - down : down, 0, Video::kHeight - 1)) * Video::kWideWidth +
                                  static_cast<size_t>(std::clamp(x + video.stage.across, 0, Video::kWideWidth - 1))];
        return line.shadow ? (pixel & 0xFF000000u) | ((pixel >> 1) & 0x7F7F7Fu) : pixel;
    }
    // Whose a palette is: 0 or 1, or -1
    int OwnerOf(int palette) const {
        const Owned &o = m_owned[static_cast<size_t>(palette)];
        if (o.weight <= 0 || o.plane > o.weight * 0.5f) {
            return -1;
        }
        const int p = o.in[0] >= o.in[1] ? 0 : 1;
        return o.in[p] >= o.weight * 0.5f && o.in[p] - o.in[1 - p] >= o.weight * 0.15f ? p : -1;
    }

    void FindChains(const Video &video) {
        m_chains = {};
        m_order.clear();
        const bool guest = Guest(video);
        for (int y = 0; y < Video::kHeight; y++) {
            const Shown::Line &line = video.shown.lines[y];
            for (uint32_t n = line.first; n < line.first + line.count; n++) {
                const Shown::Column &c = video.shown.columns[n];
                if (guest && video.stage.is(c.sprite, c.palette)) {
                    continue; // (this game's own stage, not on show)
                }
                Chain &chain = m_chains[c.head];
                if (c.x == Shown::kNowhere) { // (scenery the wide picture alone has: with the chain it goes on, if it is on)
                    if (!chain.on) {
                        chain.on = chain.plane = true;
                        chain.left = chain.right = c.wideX;
                        chain.top = y;
                    }
                    chain.bottom = y + 1;
                    continue;
                }
                const int x = OnBoard(c.x);
                if (!chain.on) {
                    chain.on = true;
                    chain.left = chain.right = x;
                    chain.top = y;
                }
                if (chain.top == y) { // (its columns side by side; past the hardware's 512 they come round again)
                    chain.right += c.zoom + 1;
                }
                chain.bottom = y + 1;
                chain.area += c.zoom + 1u;
                if (const int owner = OwnerOf(c.palette); owner >= 0) {
                    chain.own[static_cast<size_t>(owner)] += c.zoom + 1u;
                }
            }
        }
        for (int n = 0; n < static_cast<int>(m_chains.size()); n++) {
            if (m_chains[static_cast<size_t>(n)].on) {
                m_order.push_back(n);
            }
        }
        // Chains side by side in the list and on the screen, crossing the picture together (or all but a tenth of it). A
        // game that scrolls by giving the column that went off one side the place past the other has its columns in two
        // rows, the end of the second against the beginning of the first
        for (size_t from = 0; from < m_order.size();) {
            size_t to = from + 1;
            const Chain &first = At(from);
            int least = first.left, most = first.right;
            uint32_t area = first.area, own = first.own[0] + first.own[1];
            for (bool turned = false; to < m_order.size(); to++) {
                const Chain &a = At(to - 1), &b = At(to);
                const int shared = std::min(a.bottom, b.bottom) - std::max(a.top, b.top);
                const bool after = Near(b.left, a.right), before = Near(b.right, a.left);
                if (shared * 2 < std::min(a.bottom - a.top, b.bottom - b.top)) {
                    break;
                }
                if (!after && !before) {
                    if (turned || !Turns(to, first)) {
                        break;
                    }
                    turned = true;
                }
                least = std::min(least, b.left);
                most = std::max(most, b.right);
                area += b.area;
                own += b.own[0] + b.own[1];
            }
            // (one that goes round the hardware's 512 pixels is in two pieces on the picture, all of its columns counted)
            uint32_t across = 0;
            for (size_t n = from; n < to; n++) {
                across += static_cast<uint32_t>(std::max(0, At(n).right - At(n).left));
            }
            const int seen = std::min(most, static_cast<int>(Video::kWidth)) - std::max(least, 0);
            if ((seen >= Video::kWidth * 9 / 10 || across >= Video::kWidth) && own * 2 < area) {
                for (size_t n = from; n < to; n++) {
                    At(n).plane = true;
                }
            }
            from = to;
        }
    }
    // Whether the chains from place `at` on go side by side up to where `first` begins
    bool Turns(size_t at, const Chain &first) {
        for (; !Near(At(at).right, first.left); at++) {
            if (at + 1 >= m_order.size() || !Near(At(at + 1).left, At(at).right) || At(at).top != At(at + 1).top) {
                return false;
            }
        }
        return true;
    }
    Chain &At(size_t n) {
        return m_chains[static_cast<size_t>(m_order[n])];
    }
    static bool Near(int a, int b) {
        const int d = (a - b) & 511;
        return d <= 2 || d >= 510;
    }

    // The layers: each plane (its pieces one above the other in one), and the sprites between; how many
    int FindLayers() {
        std::vector<uint32_t> area;
        m_layerIsPlane.clear();
        int top = 0, bottom = 0; // (of the plane being made)
        const Chain *last = nullptr;
        for (const int n : m_order) {
            Chain &c = m_chains[static_cast<size_t>(n)];
            const bool sameRow = last && last->plane && c.plane && c.top == last->top && c.bottom == last->bottom &&
                                 (Near(c.left, last->right) || Near(c.right, last->left));
            const bool stacked = last && last->plane && c.plane && (c.top >= bottom || c.bottom <= top);
            if (!last || c.plane != m_layerIsPlane.back() || (c.plane && !sameRow && !stacked && !SamePlane(*last, c))) {
                m_layerIsPlane.push_back(c.plane);
                area.push_back(0);
                top = c.top;
                bottom = c.bottom;
            }
            top = std::min(top, c.top);
            bottom = std::max(bottom, c.bottom);
            c.layer = static_cast<int>(area.size()) - 1;
            area.back() += c.area;
            last = &c;
        }
        // (no more than kMostLayers: the two neighbours of the least together made one, until there are)
        while (area.size() > static_cast<size_t>(kMostLayers)) {
            size_t best = 0;
            for (size_t n = 1; n + 1 < area.size(); n++) {
                if (area[n] + area[n + 1] < area[best] + area[best + 1]) {
                    best = n;
                }
            }
            m_layerIsPlane[best] = area[best] >= area[best + 1] ? m_layerIsPlane[best] : m_layerIsPlane[best + 1];
            area[best] += area[best + 1];
            area.erase(area.begin() + static_cast<std::ptrdiff_t>(best) + 1);
            m_layerIsPlane.erase(m_layerIsPlane.begin() + static_cast<std::ptrdiff_t>(best) + 1);
            for (const int n : m_order) {
                Chain &c = m_chains[static_cast<size_t>(n)];
                c.layer -= c.layer > static_cast<int>(best);
            }
        }
        return static_cast<int>(area.size());
    }
    // Two chains of a plane side by side though not of one height
    static bool SamePlane(const Chain &a, const Chain &b) {
        return Near(b.left, a.right) || Near(b.right, a.left);
    }

    // A fighter in palettes the scenery has too, next to nothing found by them: the chain with the most to be seen where the
    // fighter is now and little outside it, and those beside it in the list that are there too
    void FindByPlace(const Video &video, size_t p) {
        const Bounds &b = m_now[p];
        float own = 0;
        for (const int n : m_order) {
            own += static_cast<float>(m_chains[static_cast<size_t>(n)].own[p]);
        }
        if (b.x1 <= b.x0 || own > (b.x1 - b.x0) * (b.y1 - b.y0) * 0.1f) {
            return;
        }
        std::array<uint32_t, 512> all{}, in{};
        for (int y = 0; y < Video::kHeight; y++) {
            const Shown::Line &line = video.shown.lines[y];
            for (uint32_t n = line.first; n < line.first + line.count; n++) {
                const Shown::Column &c = video.shown.columns[n];
                if (c.x == Shown::kNowhere || m_chains[c.head].plane) {
                    continue;
                }
                uint8_t pens[16];
                const int count = video.ColumnPens(c, pens);
                for (int i = 0; i < count; i++) {
                    all[c.head] += pens[i] != 0;
                    in[c.head] += pens[i] != 0 && b.Has(static_cast<float>(OnBoard(c.x) + i), static_cast<float>(y));
                }
            }
        }
        const auto there = [&](size_t n) {
            const size_t c = static_cast<size_t>(m_order[n]);
            return !m_chains[c].plane && m_chains[c].own[1 - p] == 0 && in[c] > 0 && in[c] * 4 >= all[c] * 3;
        };
        size_t best = m_order.size();
        for (size_t n = 0; n < m_order.size(); n++) {
            if (there(n) && (best == m_order.size() || in[static_cast<size_t>(m_order[n])] >= in[static_cast<size_t>(m_order[best])])) {
                best = n;
            }
        }
        if (best == m_order.size()) {
            return;
        }
        size_t from = best, to = best;
        while (from > 0 && there(from - 1)) {
            from--;
        }
        while (to + 1 < m_order.size() && there(to + 1)) {
            to++;
        }
        for (const int n : m_order) {
            m_chains[static_cast<size_t>(n)].own[p] = 0;
        }
        for (size_t n = from; n <= to; n++) {
            At(n).whole = static_cast<int>(p);
            At(n).own[p] = all[static_cast<size_t>(m_order[n])];
        }
    }

    // What each chain is in a fight, and the parts' order; false: no fighter found
    bool FindParts(const Video &video) {
        // (a fighter's sprites are together in the list; a piece of scenery that happens to stand by one is elsewhere: the
        // most of its chains with no more than two others between them are the fighter)
        for (size_t p = 0; p < 2; p++) {
            size_t from = 0, last = 0, bestFrom = 0, bestTo = 0;
            uint32_t sum = 0, best = 0;
            for (size_t n = 0; n < m_order.size(); n++) {
                const uint32_t own = At(n).plane ? 0 : At(n).own[p];
                if (own == 0) {
                    continue;
                }
                if (sum == 0 || n - last > 3) {
                    from = n;
                    sum = 0;
                }
                last = n;
                sum += own;
                if (sum > best) {
                    best = sum;
                    bestFrom = from;
                    bestTo = n;
                }
            }
            for (size_t n = 0; n < m_order.size(); n++) {
                if (n < bestFrom || n > bestTo) {
                    At(n).own[p] = 0;
                }
            }
        }
        for (size_t p = 0; p < 2; p++) {
            FindByPlace(video, p);
        }
        // (where in the list each fighter is, on the whole)
        double place[2] = {}, weight[2] = {};
        for (size_t n = 0; n < m_order.size(); n++) {
            for (size_t p = 0; p < 2; p++) {
                place[p] += static_cast<double>(n) * At(n).own[p];
                weight[p] += At(n).own[p];
            }
        }
        if (weight[0] <= 0 && weight[1] <= 0) {
            return false;
        }
        double at[2];
        for (size_t p = 0; p < 2; p++) { // (one of them not to be seen: the other's place for both)
            const size_t of = weight[p] > 0 ? p : 1 - p;
            at[p] = place[of] / weight[of];
        }
        place[0] = at[0];
        place[1] = at[1];
        const double first = std::min(place[0], place[1]), last = std::max(place[0], place[1]);
        for (size_t n = 0; n < m_order.size(); n++) {
            Chain &c = At(n);
            const double here = static_cast<double>(n);
            if (c.plane) {
                c.part = here > last ? Front : Behind;
            } else if (here < first) {
                c.part = Behind;
            } else {
                c.part = here > last && c.bottom <= 48 ? Panel : Other;
            }
        }
        const bool turned = place[0] > place[1];
        m_partAt[Player1] = turned ? 2 : 1;
        m_partAt[Player2] = turned ? 1 : 2;
        return true;
    }
    int PartOf(const Chain &chain, const Shown::Column &c) const {
        const int owner = chain.plane ? -1 : chain.whole >= 0 ? chain.whole : OwnerOf(c.palette);
        return owner < 0 || chain.own[static_cast<size_t>(owner)] == 0 ? chain.part : owner == 0 ? Player1 : Player2;
    }
};

} // namespace port
