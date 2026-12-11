// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// The feature "Gadgets": framed panels in the space the picture leaves at its sides in a wide window: the game's
// speed (slowdown) graph, this machine's FPS graph, the controls held, and (when a game has them) its hidden counters.
// Drawn on a picture of its own a whole fraction of the window's size (about 360 lines, so a dot is a few of the
// window's pixels and sharp, as the board's own picture is), laid over the whole window by whichever draws it, in the
// place of the touch controls' layer (port/touch.h: those and the gadgets want the same sides; the touch controls,
// while shown, come first). Only read from the board, never written to it. Each gadget is a feature of its own
// (runtime/game.h's GadgetFeatures), on or off by itself.
#pragma once

#include "../recomp-common/text.h"
#include "../runtime/game.h"
#include "hud.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace port {

class Gadgets {
public:
    std::vector<uint32_t> pixels; // red in the low byte, alpha in the high; width x height, each dot `scale` window pixels
    int width = 0, height = 0, scale = 1;
    int bottom[2] = {0, 0}; // (how far down the window the panels reach on the left and the right, in its pixels; 0: none)

    // A frame presented, `ms` after the last one (0: not a frame to count, the pause, the menu, fast forward or a
    // stall of a second or more: the next starts afresh), `targetMs` the time the board gives a frame. The FPS
    // gadget's: the worst frame of each few shown is the graph's point, and a frame later than half again its time a
    // drop. It is the host's, wall-clock between presents: the game's own slowdown (the Speed gadget's) paces the
    // same and shows nothing here.
    void HostFrame(double ms, double targetMs, double fps) {
        m_hostFps = fps;
        if (ms <= 0 || ms >= 1000 || targetMs <= 0) {
            m_hostCount = 0;
            m_hostWorst = 0;
            return;
        }
        m_hostWorst = std::max(m_hostWorst, ms);
        if (++m_hostCount < kGraphEvery) {
            return;
        }
        m_fpsHistory.push_back(static_cast<float>(std::min(1.0, targetMs / m_hostWorst)));
        m_fpsDrops.push_back(m_hostWorst > targetMs * 1.5 ? 1 : 0);
        if (m_fpsHistory.size() > kGraphSamples) {
            m_fpsHistory.erase(m_fpsHistory.begin());
            m_fpsDrops.erase(m_fpsDrops.begin());
        }
        m_hostCount = 0;
        m_hostWorst = 0;
    }

    // This frame's panels, for a window of ow x oh pixels with the picture at `picture` (its pixels too). `inputs`:
    // player 1's controls held (machine/neogeo.h). `speed`: the game's speed over the last second, as the Speed
    // readout has it (the share of the last 60 refreshes the game finished before VBlank, 0 to 100). `features`:
    // every feature's value (AllFeatures' order), for which gadgets are on; `opacity`: the Overlay opacity's. True if
    // the picture differs from the last (to be handed on again); none to show: pixels empty
    bool Frame(const neogecomp::Game &game, const neogecomp::Board &board, uint32_t inputs, int speed, const SDL_FRect &picture, int ow,
               int oh, const std::vector<int> &features, const OverlayOpacity &opacity, bool sample = true) {
        m_words.clear();
        auto on = [&](const char *name) {
            const size_t at = neogecomp::FeatureIndex(std::string(name));
            return at < features.size() && features[at] != 0;
        };
        if (sample) {
            m_frame++;
        }
        // (the layer's size: a whole fraction of the window, about 360 lines)
        const int s = std::max(1, (oh + 180) / 360);
        const int lw = (ow + s - 1) / s, lh = (oh + s - 1) / s;
        const int px0 = static_cast<int>(std::floor(picture.x / s)), px1 = static_cast<int>(std::ceil((picture.x + picture.w) / s));
        const int leftRoom = px0 - 2 * kMargin, rightRoom = lw - px1 - 2 * kMargin;
        const int leftW = std::min(kMostWidth, leftRoom), rightW = std::min(kMostWidth, rightRoom);
        const bool left = leftW >= kLeastWidth, right = rightW >= kLeastWidth;

        // (what each gadget shows now: kept, for the graphs, whether or not there is room)
        m_items.clear();
        if (!game.readouts.empty() && on("gadget_counters")) {
            std::string lines;
            for (const neogecomp::Readout &r : game.readouts) {
                if (const std::string value = r.value(board); !value.empty()) {
                    lines += (lines.empty() ? "" : "\n") + std::string(r.name) + " " + value;
                }
            }
            if (!lines.empty()) {
                Item item;
                item.title = "COUNTERS";
                item.kind = Kind::Words;
                item.words = lines;
                m_items.push_back(std::move(item));
            }
        }
        {
            // (the game's speed, as a graph: where it slows down)
            Item item;
            item.title = "SPEED";
            item.kind = Kind::Graph;
            item.value = std::clamp(speed, 0, 100);
            item.most = 100;
            item.words = std::to_string(item.value) + "%";
            item.colour = 0xFF40FF80u;
            item.right = true;
            if (sample && m_frame % kGraphEvery == 0) {
                m_speedHistory.push_back(item.value / 100.0f);
                if (m_speedHistory.size() > kGraphSamples) {
                    m_speedHistory.erase(m_speedHistory.begin(), m_speedHistory.begin() + static_cast<long>(m_speedHistory.size() - kGraphSamples));
                }
            }
            item.history = &m_speedHistory;
            if (on("gadget_speed")) {
                m_items.push_back(std::move(item));
            }
        }
        {
            // (the host's frame rate, as a graph: where this machine drops frames, a red bar for each)
            Item item;
            item.title = "FPS";
            item.kind = Kind::Graph;
            item.value = static_cast<int>(std::lround(std::clamp(m_hostFps, 0.0, 999.0)));
            item.most = std::max(item.value, 1);
            item.words = std::to_string(item.value) + " FPS";
            item.colour = 0xFFFFB040u;
            item.right = true;
            item.history = &m_fpsHistory;
            item.drops = &m_fpsDrops;
            if (on("gadget_fps")) {
                m_items.push_back(std::move(item));
            }
        }
        if (on("gadget_controls")) {
            Item item;
            item.title = "CONTROLS";
            item.kind = Kind::Controls;
            item.value = static_cast<int>(inputs & 0xFF);
            item.right = true;
            m_items.push_back(std::move(item));
        }

        // (the signature of what is drawn: the same as the last frame's, nothing drawn again)
        m_words = std::to_string(lw) + "x" + std::to_string(lh) + "@" + std::to_string(px0) + "," + std::to_string(px1) + (left ? "L" : "") +
                  (right ? "R" : "") + "/" + std::to_string(opacity.panel) + "," + std::to_string(opacity.ink) + "\n";
        if (left || right) {
            for (const Item &item : m_items) {
                m_words += item.title + "|" + std::to_string(static_cast<int>(item.kind)) + "|" + item.words + "|" + std::to_string(item.value) +
                           "/" + std::to_string(item.most) + "|" + std::to_string(item.history ? item.history->size() : 0) + "|" +
                           std::to_string(item.history && !item.history->empty() ? item.history->back() : 0.0f) +
                           (item.drops && !item.drops->empty() ? (*item.drops)[item.drops->size() - 1] ? "!" : "." : "") + "\n";
            }
        }
        if (m_words == m_wordsBefore) {
            return false;
        }
        m_wordsBefore = m_words;
        if ((!left && !right) || m_items.empty()) {
            const bool had = !pixels.empty();
            pixels.clear();
            width = height = 0;
            bottom[0] = bottom[1] = 0;
            return had;
        }
        width = lw;
        height = lh;
        scale = s;
        pixels.assign(static_cast<size_t>(lw) * lh, 0u);
        // (a side too narrow: its gadgets go to the other)
        int y[2] = {kMargin, kMargin};
        for (const Item &item : m_items) {
            const int side = (item.right && right) || !left ? 1 : 0;
            // (no room left on its side: the other side's, if it has some)
            for (const int at : {side, 1 - side}) {
                if (!(at ? right : left)) {
                    continue;
                }
                const int w = at ? rightW : leftW;
                const int x = at ? px1 + kMargin : px0 - kMargin - w;
                if (const int h = Draw(item, x, y[at], w, lh)) {
                    y[at] += h + kGap;
                    break;
                }
            }
        }
        // (how far down each side the panels reach, in window pixels: side art fits below them, port/side_art.h)
        for (int at = 0; at < 2; at++) {
            bottom[at] = y[at] > kMargin ? (y[at] - kGap + kMargin) * s : 0;
        }
        // (the panels as solid as the Overlay opacity has them: Soft as they were drawn)
        FadePixels(pixels, opacity, true);
        return true;
    }
    // The feature off: nothing shown (true if something was)
    bool Off() {
        m_wordsBefore.clear();
        m_speedHistory.clear();
        m_fpsHistory.clear();
        m_fpsDrops.clear();
        m_hostCount = 0;
        m_hostWorst = 0;
        const bool had = !pixels.empty();
        pixels.clear();
        width = height = 0;
        bottom[0] = bottom[1] = 0;
        return had;
    }

private:
    enum class Kind : uint8_t { Words, Meter, Graph, Controls };
    static constexpr int kMargin = 4, kGap = 4, kMostWidth = 156, kLeastWidth = 56;
    static constexpr int kHeader = 11, kPad = 3;
    static constexpr size_t kGraphSamples = 240; // (one every kGraphEvery frames shown: the last 32 seconds)
    static constexpr uint64_t kGraphEvery = 8;
    static constexpr int kGraphHeight = 36;

    struct Item {
        std::string title, words;
        Kind kind = Kind::Words;
        int value = 0, most = 0;
        uint32_t colour = 0xFFFFC040u;
        bool right = false;
        const std::vector<float> *history = nullptr;
        const std::vector<uint8_t> *drops = nullptr; // (a graph's: a 1 for each sample that was a drop, marked in red)
    };
    std::vector<Item> m_items;
    std::vector<float> m_speedHistory, m_fpsHistory;
    std::vector<uint8_t> m_fpsDrops;
    double m_hostFps = 0, m_hostWorst = 0;
    uint64_t m_hostCount = 0;
    std::string m_words, m_wordsBefore;
    uint64_t m_frame = 0;

    // A box of colour (red in the low byte) put in, not blended
    void Box(int x, int y, int w, int h, uint32_t colour) {
        for (int py = std::max(y, 0); py < std::min(y + h, height); py++) {
            for (int px = std::max(x, 0); px < std::min(x + w, width); px++) {
                pixels[static_cast<size_t>(py) * width + px] = colour;
            }
        }
    }
    void Words(int x, int y, const std::string &words, uint32_t colour) {
        const recomp::text::Canvas canvas{pixels.data(), width, height};
        const recomp::text::Color c{static_cast<uint8_t>(colour), static_cast<uint8_t>(colour >> 8), static_cast<uint8_t>(colour >> 16), 255};
        canvas.Chars(static_cast<float>(x), static_cast<float>(y), 1, words.c_str(), words.size(), c);
    }
    static std::vector<std::string> Wrapped(const std::string &s, size_t fits) {
        std::vector<std::string> out;
        fits = std::max<size_t>(fits, 4);
        size_t at = 0;
        while (at <= s.size()) {
            const size_t end = std::min(s.find('\n', at), s.size());
            std::string line = s.substr(at, end - at);
            while (line.size() > fits) {
                size_t cut = line.rfind(' ', fits);
                if (cut == std::string::npos || cut < 2) {
                    cut = fits;
                }
                out.push_back(line.substr(0, cut));
                line = " " + line.substr(line[cut] == ' ' ? cut + 1 : cut);
            }
            out.push_back(line);
            at = end + 1;
        }
        return out;
    }
    // One gadget at x, y, w wide; its height
    int Draw(const Item &item, int x, int y, int w, int most) {
        int body = 0;
        const int bx = x + kPad, by = y + kHeader + kPad, bw = w - 2 * kPad;
        auto fit = [&](std::string s) {
            s.resize(std::min(s.size(), static_cast<size_t>(bw / recomp::text::kCharWidth)));
            return s;
        };
        const std::vector<std::string> lines = item.kind == Kind::Words ? Wrapped(item.words, static_cast<size_t>(bw / recomp::text::kCharWidth))
                                                                        : std::vector<std::string>();
        switch (item.kind) {
        case Kind::Words: body = static_cast<int>(lines.size()) * recomp::text::kLineHeight; break;
        case Kind::Meter: body = recomp::text::kLineHeight + 9; break;
        case Kind::Graph: body = kGraphHeight + 2 + recomp::text::kLineHeight; break;
        case Kind::Controls: body = 3 * 8 + 2; break;
        }
        const int h = kHeader + 2 * kPad + body;
        if (y + h > most) {
            return 0; // (no room left on this side)
        }
        // (the frame: a dark panel, its title on a band)
        Box(x - 1, y - 1, w + 2, h + 2, 0xFF6A5A48u);
        Box(x, y, w, h, 0xD8180F0Au);
        Box(x, y, w, kHeader, 0xF0583C24u);
        Words(x + 3, y + 2, item.title, 0xFFE8E0D8u);
        switch (item.kind) {
        case Kind::Words: {
            for (size_t line = 0; line < lines.size(); line++) {
                const bool now = !lines[line].empty() && lines[line][0] == '>';
                Words(bx, by + static_cast<int>(line) * recomp::text::kLineHeight, lines[line], now ? 0xFF60E8FFu : 0xFFFFFFFFu);
            }
            break;
        }
        case Kind::Meter: {
            Words(bx, by, fit(item.words), 0xFFFFFFFFu);
            const int my = by + recomp::text::kLineHeight + 1;
            Box(bx, my, bw, 7, 0xFF402820u);
            Box(bx + 1, my + 1, (bw - 2) * item.value / item.most, 5, item.colour);
            break;
        }
        case Kind::Graph: {
            // (the line over the last half minute, filled under, newest at the right; a grid at the quarters)
            Box(bx, by, bw, kGraphHeight, 0xFF301E14u);
            for (int q = 1; q < 4; q++) {
                Box(bx, by + kGraphHeight * q / 4, bw, 1, 0xFF4A3426u);
            }
            const std::vector<float> &hist = *item.history;
            const uint32_t under = (item.colour & 0x00FFFFFFu) | 0x70000000u;
            const int n = static_cast<int>(hist.size());
            for (int col = 0; col < bw; col++) {
                const int i = n - bw + col;
                if (i < 0) {
                    continue;
                }
                const int top = by + kGraphHeight - 1 - static_cast<int>(std::lround(hist[i] * (kGraphHeight - 1)));
                Box(bx + col, top + 1, 1, by + kGraphHeight - top - 1, under);
                Box(bx + col, top, 1, 1, item.colour);
                if (item.drops && static_cast<size_t>(i) < item.drops->size() && (*item.drops)[i]) {
                    Box(bx + col, by, 1, kGraphHeight, 0xFF2020F0u); // (a drop: the whole column red)
                }
            }
            char pct[16];
            snprintf(pct, sizeof pct, "  %d%%", item.value * 100 / item.most);
            if (item.drops) {
                pct[0] = 0; // (the FPS graph's words are its number)
            }
            Words(bx, by + kGraphHeight + 2, fit(item.words.find('%') == std::string::npos ? item.words + pct : item.words), 0xFFFFFFFFu);
            break;
        }
        case Kind::Controls: {
            // (the stick as a 3 x 3 grid with the way it leans lit, then the four Neo Geo buttons A B C D)
            const bool compact = bw < 88;
            const int cell = compact ? 6 : 7, gap = 1;
            const int bits = item.value;
            const int sx = (bits & 0x08 ? 1 : 0) - (bits & 0x04 ? 1 : 0), sy = (bits & 0x02 ? 1 : 0) - (bits & 0x01 ? 1 : 0);
            for (int gy = -1; gy <= 1; gy++) {
                for (int gx = -1; gx <= 1; gx++) {
                    Box(bx + (gx + 1) * (cell + gap), by + (gy + 1) * (cell + gap), cell, cell, gx == sx && gy == sy ? 0xFF40E0FFu : 0xFF403020u);
                }
            }
            const int btnStart = bx + 3 * (cell + gap) + (compact ? 4 : 8);
            const int btnSize = compact ? 9 : 11, btnStep = compact ? 10 : 14;
            for (int b = 0; b < 4; b++) {
                const bool held = bits & (0x10 << b);
                const int x0 = btnStart + b * btnStep, y0 = by + (compact ? 5 : 6);
                Box(x0, y0, btnSize, btnSize, held ? 0xFF60FF60u : 0xFF403020u);
                const char label[2] = {static_cast<char>('A' + b), 0};
                Words(x0 + (compact ? 2 : 3), y0 + (compact ? 1 : 2), label, held ? 0xFF000000u : 0xFFB0B0B0u);
            }
            break;
        }
        }
        return h;
    }
};

} // namespace port
