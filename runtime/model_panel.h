// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
//
// The model viewer's panel, drawn over the picture: the character, what is behind it, its size, the animation and its
// frames, and what the buttons do. It is told what to show (Panel) and knows nothing of a board, a game or the viewer
// (runtime/model.h), so a port of another system can use it as it is. In the menu's look (recomp-common/menu_look.h).
#pragma once

#include "../recomp-common/menu_look.h"
#include "../recomp-common/text.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace neogecomp::model {

struct Panel {
    struct Row {
        std::string name, value; // (no value: something A does, not a choice)
        bool dim = false;        // (nothing to change just now)
        bool line = false;       // a line above it: another group
        bool changed = false;    // (not as it is to begin with: its value in another colour)
        // (the colour editor's) A slider: the colours along it (red in the low byte) and how far along it is; and a colour
        // shown at the row's end (0: none)
        std::vector<uint32_t> bar = {};
        float at = 0;
        uint32_t chip = 0;
    };
    struct Hint {
        std::string button, what;
    };
    bool shown = false;
    std::string title;
    std::vector<Row> rows;
    int chosen = 0;
    // The animation's frames: how long each is shown for, and the one shown now
    std::vector<int> times;
    int frame = 0;
    bool paused = false;
    std::vector<Hint> hints; // along the bottom (also with the panel put away)
    std::string note;        // over the hints: what was saved
    // The colour editor's (runtime/colour_editor.h): its pages, in place of the title, and the one shown; and under row
    // `swatchesAfter` (-1: none) a palette's colours, the one chosen, and that one as the game has it and as it is now
    struct Swatch {
        uint32_t colour;
        bool reached, locked; // (a change is made to it; or never)
    };
    std::vector<std::string> tabs;
    int tab = 0;
    int swatchesAfter = -1, swatch = 0;
    std::vector<Swatch> swatches;
    uint32_t was = 0, now = 0;
    std::string colour;

    // Everything the drawing is made of: it is drawn again when this changes
    std::string Key() const {
        std::string key = std::to_string(shown) + title + "|" + std::to_string(chosen) + "|" + std::to_string(frame) + std::to_string(paused) + "|" + note;
        for (const Row &row : rows) {
            key += "|" + row.name + "=" + row.value + (row.dim ? "-" : "") + (row.changed ? "*" : "") + std::to_string(row.chip) + "@" + std::to_string(row.at);
            for (uint32_t cell : row.bar) {
                key += "," + std::to_string(cell);
            }
        }
        key += "#" + std::to_string(tabs.size()) + std::to_string(tab) + std::to_string(swatch) + "," + std::to_string(was) + "," + std::to_string(now) + colour;
        for (const Swatch &one : swatches) {
            key += "," + std::to_string(one.colour) + (one.reached ? "r" : "") + (one.locked ? "l" : "");
        }
        for (const Hint &hint : hints) {
            key += "|" + hint.button + ":" + hint.what;
        }
        for (int time : times) {
            key += "," + std::to_string(time);
        }
        return key;
    }
    bool Any() const { return shown || !hints.empty() || !note.empty(); }

    // Onto a picture; `crt`: an arcade monitor's own few lines (larger letters, clear of the edges a television hides)
    void Draw(uint32_t *pixels, int width, int height, bool crt) const {
        using namespace recomp::menu_look;
        const Canvas canvas{pixels, width, height};
        Look look = crt ? CrtLook(width, height) : WindowLook(width, height);
        look.panel.a = crt ? 235 : 225;
        const float dot = look.dot, w = static_cast<float>(width), h = static_cast<float>(height);
        const float edge = crt ? std::round(w * 0.05f) : std::round(12 * look.u);
        const auto textWidth = [&](const std::string &s) { return recomp::text::TextWidth(s.c_str(), dot) - dot; };
        const auto text = [&](float x, float y, Color c, const std::string &s) { canvas.Chars(std::round(x), std::round(y), dot, s.c_str(), s.size(), c); };
        const auto fit = [&](std::string s, float room) {
            if (textWidth(s) <= room) {
                return s;
            }
            while (!s.empty() && textWidth(s + "..") > room) {
                s.pop_back();
            }
            return s + "..";
        };
        // ---- The hints and the note, along the bottom ----
        float low = h - (crt ? 14 * look.u : edge);
        if (!hints.empty()) {
            const float gap = (tabs.empty() ? 3 : 2) * recomp::text::kCharWidth * dot, space = recomp::text::kCharWidth * dot * 0.6f, tall = 13 * dot;
            const auto widthOf = [&](const Hint &hint) { return textWidth(hint.button) + 4 * dot + space + textWidth(hint.what); };
            // (as many lines as they need)
            std::vector<std::vector<const Hint *>> lines(1);
            float across = 0;
            for (const Hint &hint : hints) {
                const float more = widthOf(hint) + (lines.back().empty() ? 0 : gap);
                if (!lines.back().empty() && across + more > w - 2 * edge - 12 * dot) {
                    if (crt && !tabs.empty()) {
                        break; // (the colour editor's panel leaves room for one line there: the first hints say the most)
                    }
                    lines.emplace_back();
                    across = 0;
                }
                across += widthOf(hint) + (lines.back().empty() ? 0 : gap);
                lines.back().push_back(&hint);
            }
            for (size_t n = lines.size(); n-- > 0;) {
                float total = -gap;
                for (const Hint *hint : lines[n]) {
                    total += widthOf(*hint) + gap;
                }
                low -= tall;
                float x = (w - total) / 2;
                FillRound(canvas, std::round(x - 6 * dot), low, std::round(total + 12 * dot), tall, crt ? 0 : 4 * look.u, look.panel);
                for (const Hint *hint : lines[n]) {
                    const float key = textWidth(hint->button) + 4 * dot;
                    canvas.Fill(std::round(x), low + 1.5f * dot, std::round(key), 10 * dot, look.accent);
                    text(x + 2 * dot, low + 3 * dot, look.onAccent, hint->button);
                    text(x + key + space, low + 3 * dot, look.textColor, hint->what);
                    x += widthOf(*hint) + gap;
                }
                low -= 2 * dot;
            }
        }
        const auto drawNote = [&] { // (over the panel, where a small picture has them meet)
            if (note.empty()) {
                return;
            }
            const std::string words = fit(note, w - 2 * edge - 12 * dot);
            const float across = textWidth(words) + 12 * dot;
            low -= 15 * dot;
            FillRound(canvas, std::round((w - across) / 2), low, std::round(across), 13 * dot, crt ? 0 : 4 * look.u, look.panel);
            text((w - across) / 2 + 6 * dot, low + 3 * dot, look.value, words);
        };
        if (!shown) {
            drawNote();
            return;
        }
        // ---- The panel, at the left ----
        const float rowTall = crt ? 11 * look.u : 13 * dot, pad = crt ? 4 * look.u : 6 * dot;
        const float across = std::min(w - 2 * edge, std::max(std::round(w * (crt ? 0.46f : 0.35f)), 27 * recomp::text::kCharWidth * dot + 2 * pad));
        const bool strip = !times.empty();
        const Color changedInk = crt ? look.changed : Color{255, 200, 87, 255}; // (the window look's own is too near its values')
        float lines = 0;
        for (const Row &row : rows) {
            lines += row.line ? 4 * dot : 0;
        }
        const float swatchTall = swatches.empty() ? 0 : 27 * dot; // (the palette's colours, and the one chosen: two lines)
        const float tall = pad + swatchTall + 13 * dot + static_cast<float>(rows.size()) * rowTall + lines + (strip ? 14 * dot : 0) + pad;
        const float left = edge, top = crt ? 14 * look.u : edge;
        FillRound(canvas, left, top, across, tall, crt ? 0 : 8 * look.u, look.panel);
        float y = top + pad;
        if (tabs.empty()) {
            text(left + pad, y, look.accent, fit(title, across - 2 * pad));
        } else {
            float x = left + pad;
            for (size_t n = 0; n < tabs.size(); n++) {
                const bool on = static_cast<int>(n) == tab;
                const float cell = textWidth(tabs[n]) + 6 * dot;
                if (on) {
                    canvas.Fill(std::round(x), y - 1.5f * dot, std::round(cell), 10 * dot, look.accent);
                }
                text(x + 3 * dot, y, on ? look.onAccent : look.dim, tabs[n]);
                x += cell + 2 * dot;
            }
        }
        y += 13 * dot;
        const float inkDown = std::round((rowTall - 7 * dot) / 2);
        for (size_t n = 0; n < rows.size(); n++) {
            const Row &row = rows[n];
            if (row.line) {
                canvas.Fill(left + pad, y + 1.5f * dot, across - 2 * pad, std::max(1.0f, dot / 2), look.line);
                y += 4 * dot;
            }
            const bool on = static_cast<int>(n) == chosen;
            if (on) {
                canvas.Fill(left + 2 * dot, y, across - 4 * dot, rowTall, look.focusFill);
                canvas.Fill(left + 2 * dot, y, 1.5f * dot, rowTall, look.accent);
            }
            const Color name = on && crt ? look.onAccent : row.dim ? look.dim : look.textColor;
            text(left + pad, y + inkDown, name, row.name);
            const auto solid = [](uint32_t c) { return Color{static_cast<uint8_t>(c), static_cast<uint8_t>(c >> 8), static_cast<uint8_t>(c >> 16), 255}; };
            if (row.chip) {
                canvas.Fill(left + across - pad - 14 * dot, y + inkDown - dot, 14 * dot, 9 * dot, look.line);
                canvas.Fill(left + across - pad - 13 * dot, y + inkDown, 12 * dot, 7 * dot, solid(row.chip));
            }
            if (!row.bar.empty()) {
                // (the slider: from the names' widest to the values', its place marked in white with black about it)
                const float x0 = left + pad + 10 * recomp::text::kCharWidth * dot + 3 * dot, x1 = left + across - pad - 3 * recomp::text::kCharWidth * dot - 4 * dot;
                const float cell = (x1 - x0) / static_cast<float>(row.bar.size()), top0 = y + inkDown + dot / 2, high = 6 * dot;
                for (size_t c = 0; c < row.bar.size(); c++) {
                    const float from = std::round(x0 + cell * static_cast<float>(c)), to = std::round(x0 + cell * static_cast<float>(c + 1));
                    canvas.Fill(from, top0, to - from, high, solid(row.bar[c]));
                }
                const float mark = std::round(x0 + std::clamp(row.at, 0.0f, 1.0f) * (x1 - x0 - 2 * dot));
                canvas.Fill(mark - dot, top0 - 1.5f * dot, 4 * dot, high + 3 * dot, Color{0, 0, 0, 255});
                canvas.Fill(mark, top0 - dot, 2 * dot, high + 2 * dot, Color{255, 255, 255, 255});
                text(left + across - pad - textWidth(row.value), y + inkDown, on && crt ? look.onAccent : on ? look.textColor : look.value, row.value);
            } else if (!row.value.empty()) {
                const Color ink = on && crt ? look.onAccent : row.dim ? look.dim : row.changed ? changedInk : look.value;
                const float arrows = 9 * dot, room = across - 2 * pad - textWidth(row.name) - 8 * dot - 2 * arrows;
                const std::string value = fit(row.value, room);
                const float x = left + across - pad - arrows - textWidth(value);
                text(x, y + inkDown, ink, value);
                if (on && !row.dim) {
                    text(x - arrows, y + inkDown, ink, "<");
                    text(left + across - pad - 5 * dot, y + inkDown, ink, ">");
                }
            }
            y += rowTall;
            if (static_cast<int>(n) == swatchesAfter && !swatches.empty()) {
                // The palette's colours: those a change is made to underlined, a locked one with a dot in it, the one chosen framed
                y += 2 * dot;
                const float cell = std::floor((across - 2 * pad) / static_cast<float>(swatches.size()));
                for (size_t c = 0; c < swatches.size(); c++) {
                    const float x = left + pad + cell * static_cast<float>(c);
                    if (static_cast<int>(c) == swatch) {
                        canvas.Fill(x - dot, y - dot, cell + dot, 10 * dot, Color{255, 255, 255, 255});
                        canvas.Fill(x - dot / 2, y - dot / 2, cell, 9 * dot, Color{0, 0, 0, 255});
                    }
                    canvas.Fill(x, y, cell - dot, 8 * dot, solid(swatches[c].colour));
                    if (swatches[c].locked) {
                        canvas.Fill(x + (cell - dot) / 2 - 1.5f * dot, y + 2.5f * dot, 3 * dot, 3 * dot, Color{0, 0, 0, 255});
                        canvas.Fill(x + (cell - dot) / 2 - 0.5f * dot, y + 3.5f * dot, dot, dot, Color{255, 255, 255, 255});
                    } else if (swatches[c].reached) {
                        canvas.Fill(x, y + 10 * dot, cell - dot, 1.5f * dot, look.accent);
                    }
                }
                y += 14 * dot;
                // The one chosen: as the game has it, as it is now, and its number
                canvas.Fill(left + pad, y, 14 * dot, 8 * dot, solid(was));
                text(left + pad + 17 * dot, y + dot / 2, look.dim, ">");
                canvas.Fill(left + pad + 25 * dot, y, 14 * dot, 8 * dot, solid(now));
                text(left + pad + 44 * dot, y + dot / 2, look.value, colour);
                y += 11 * dot;
            }
        }
        if (strip) {
            // (the animation's frames, each as wide as the time it is shown for; what does not fit its width, evenly)
            y += 4 * dot;
            float all = 0;
            for (int time : times) {
                all += static_cast<float>(time);
            }
            const float room = across - 2 * pad, count = static_cast<float>(times.size());
            const float least = std::min(2 * dot, room / count), spare = room - least * count;
            float x = left + pad;
            for (size_t n = 0; n < times.size(); n++) {
                const float cell = least + spare * static_cast<float>(times[n]) / all;
                const float x0 = std::round(x), x1 = std::round(x + cell);
                const bool now = static_cast<int>(n) == frame;
                canvas.Fill(x0, y, std::max(1.0f, x1 - x0 - (cell > 3 ? 1.0f : 0.0f)), 6 * dot, now ? look.accent : static_cast<int>(n) < frame ? look.dim : Color{72, 84, 104, 255});
                x += cell;
            }
        }
        drawNote();
    }
};

} // namespace neogecomp::model
