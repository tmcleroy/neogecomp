// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// What the port writes over the game's picture (the training tools' notes and readouts): a picture of its own, three
// times the game's size so its text is fine, see-through where nothing is written. The GPU lays it over the screen
// (Gpu::SetOverlay); the software path blends it into the picture.
#pragma once

#include "../recomp-common/menu_turn.h"
#include "../recomp-common/text.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

namespace port {

// The Overlay opacity (the feature "overlay_opacity", as cps2recomp's: Soft, Faint, High contrast): how solid the boxes
// behind the words are (`panel`), and the words and marks themselves (`ink`). Soft is how everything was drawn before
// the choice, so each alpha is taken as Soft's and made the choice's share of it
struct OverlayOpacity {
    uint8_t panel, ink;
};
constexpr OverlayOpacity kOverlayOpacity[] = {{112, 232}, {64, 190}, {220, 255}};
inline const OverlayOpacity &OverlayOpacityOf(int choice) {
    return kOverlayOpacity[std::clamp(choice, 0, 2)];
}
// (a colour's alpha, red in the low byte, as Soft's made `share` of `soft`'s, at most `most`)
inline uint32_t Faded(uint32_t colour, unsigned share, unsigned soft, unsigned most) {
    const unsigned a = std::min(most, (colour >> 24) * share / soft);
    return (colour & 0x00FFFFFFu) | (a << 24);
}
// A box behind words, a see-through one (kept under 255, so the words' pass below never takes it for words)
inline uint32_t PlateAlpha(uint32_t colour, const OverlayOpacity &o) {
    return Faded(colour, o.panel, 112, 254);
}
// Every pixel of a picture as the opacity has it: the solid ones (words, lines) the ink's, the see-through ones the
// panel's (`plates`: those are boxes; else they were made with PlateAlpha already, and only the solid are changed)
inline void FadePixels(std::vector<uint32_t> &pixels, const OverlayOpacity &o, bool plates) {
    if (o.panel == kOverlayOpacity[0].panel && o.ink == kOverlayOpacity[0].ink) {
        return; // (Soft: as drawn)
    }
    for (uint32_t &p : pixels) {
        const uint32_t a = p >> 24;
        if (a == 255) {
            p = Faded(p, o.ink, 232, 255);
        } else if (a && plates) {
            p = PlateAlpha(p, o);
        }
    }
}

class Hud {
public:
    static constexpr int kScale = 3;
    int width = 0, height = 0;
    std::vector<uint32_t> pixels; // red in the low byte, alpha in the high

    // A frame's writing begins: nothing written yet. `turn`: the words' turn on this picture, in degrees clockwise
    // (the Menu orientation: recomp-common/menu_turn.h), so they stand upright on a monitor turned on its side; the
    // marks (the hit boxes) are the picture's own, never turned
    // `large`: the words' letters a board pixel a dot (8 of the board's lines tall, not 16 of the 3x picture's 24): an
    // arcade monitor at the board's own lines (the compact menu's screen), where the small ones are a few lines and blur
    void Begin(int w, int h, int turn = 0, bool large = false) {
        m_wordsBefore.swap(m_words);
        m_words.clear();
        if (w != width || h != height || recomp::turn::Normal(turn) != m_turn || large != m_large) {
            m_large = large;
            width = w;
            height = h;
            m_turn = recomp::turn::Normal(turn);
            pixels.assign(static_cast<size_t>(w) * h, 0);
            m_wordsBefore = "\x01"; // (drawn again)
        }
        m_drawn = false;
        m_marks.clear();
        m_showInputs = false;
        m_showCorner = false;
        m_showLine = false;
        m_texts.clear();
        m_custom.clear();
    }
    // Something drawn by the caller (a match replay's bar): `key` says everything it is made of (it is drawn again when
    // that changes), `draw` paints into the picture it is given (upright: width x height in the turn's own shape, and
    // the size of a dot of the hud's letters)
    void Custom(const std::string &key, std::function<void(uint32_t *pixels, int w, int h, float dot)> draw) {
        m_words += "B:" + key + "\n";
        m_custom.push_back({std::move(draw), false, false});
    }
    // Something drawn by the caller as on the game's own picture (cps2recomp's way: recomp::text::Canvas's boxes with their
    // alpha, the menu's card over the darkened game): drawn twice, over black and over white, and what shows of each kept
    // with its alpha. `solid`: kept as it is drawn whatever the Overlay opacity (the online match's menu), else its words
    // are faded as the opacity says, as every other word here
    void Layer(const std::string &key, std::function<void(uint32_t *pixels, int w, int h, float dot)> draw, bool solid) {
        m_words += "Y:" + key + "\n";
        m_custom.push_back({std::move(draw), true, solid});
    }
    // The Overlay opacity the frame's writing is drawn with (a change draws it again)
    void Opacity(const OverlayOpacity &o) {
        m_opacity = o;
    }
    // A line of words in a box near the top, in the middle
    void Note(const char *words) {
        m_words += "N:";
        m_words += words;
        m_words += '\n';
        m_note = words;
    }
    // The stick and buttons held (machine/inputs.h's kIn bits), in the bottom left corner
    void Inputs(uint32_t bits) {
        m_words += "I:" + std::to_string(bits & 0xFF) + "\n";
        m_inputs = bits & 0xFF;
        m_showInputs = true;
    }
    // A box over the picture (the hit boxes), in this picture's pixels: from x0, y0 up to x1, y1; filled with `fill`
    // (its alpha as how much shows) inside an outline of `edge` (none if its alpha is 0)
    void Mark(int x0, int y0, int x1, int y1, uint32_t fill, uint32_t edge) {
        m_marks.push_back({x0, y0, x1, y1, fill, edge});
        m_words += "M:" + std::to_string(x0) + "," + std::to_string(y0) + "," + std::to_string(x1) + "," + std::to_string(y1) + "," +
                   std::to_string(fill) + "\n";
    }
    // A short line in the bottom right corner (the game's speed)
    void Corner(const char *words) {
        m_words += "C:";
        m_words += words;
        m_words += '\n';
        m_corner = words;
        m_showCorner = true;
    }
    // A line along the bottom, in the middle (the input lag readout), at the foot of the picture where the input
    // display and the corner leave it room, above them where they do not
    void Line(const char *words) {
        m_words += "L:";
        m_words += words;
        m_words += '\n';
        m_line = words;
        m_showLine = true;
    }
    // Words anywhere (online play's names, ping, chat and notes): at x, y (fractions of the picture's width and height:
    // its left, middle or right at x as `align` is -1, 0 or 1; its top at y), in a colour (red in the low byte), on a
    // dark box
    void Text(float x, float y, int align, const std::string &words, uint32_t colour = 0xFFFFFFFFu) {
        if (words.empty()) {
            return;
        }
        m_texts.push_back({x, y, align, words, colour});
        m_words += "T:" + std::to_string(x) + "," + std::to_string(y) + "," + std::to_string(align) + "," + std::to_string(colour) + ":" + words + "\n";
    }
    // Something is written this frame
    bool Any() const {
        return !m_words.empty();
    }
    // What is written differs from the frame before: the picture is drawn again (call once, after the frame's writing)
    bool Changed() {
        const bool sameOpacity = m_opacity.panel == m_drawnOpacity.panel && m_opacity.ink == m_drawnOpacity.ink;
        if (m_words == m_wordsBefore && sameOpacity) {
            return false;
        }
        m_drawnOpacity = m_opacity;
        m_drawings++;
        std::fill(pixels.begin(), pixels.end(), 0u);
        if (m_words.empty()) {
            return true;
        }
        m_to = pixels.data();
        m_toW = width;
        m_toH = height;
        // (one over another: both show, and no outline is under a box)
        for (const MarkBox &m : m_marks) {
            Tint(m.x0, m.y0, m.x1 - m.x0, m.y1 - m.y0, Faded(m.fill, m_opacity.ink, 232, 254));
        }
        for (const MarkBox &m : m_marks) {
            if (m.edge >> 24) {
                const int t = 2; // (the outline's thickness)
                Box(m.x0 - t, m.y0 - t, m.x1 - m.x0 + 2 * t, t, m.edge);
                Box(m.x0 - t, m.y1, m.x1 - m.x0 + 2 * t, t, m.edge);
                Box(m.x0 - t, m.y0, t, m.y1 - m.y0, m.edge);
                Box(m.x1, m.y0, t, m.y1 - m.y0, m.edge);
            }
        }
        if (m_turn == 0) {
            Words(width, height);
            FadePixels(pixels, m_opacity, false);
            return true;
        }
        // (turned: the words drawn upright on a picture of the turned screen's shape, then turned onto this one over
        // the marks)
        int uw = 0, uh = 0;
        recomp::turn::TurnedSize(m_turn, width, height, uw, uh);
        m_upright.assign(static_cast<size_t>(uw) * uh, 0);
        m_to = m_upright.data();
        m_toW = uw;
        m_toH = uh;
        Words(uw, uh);
        m_turned.resize(pixels.size());
        recomp::turn::TurnPixels(m_upright.data(), uw, uh, m_turn, m_turned.data());
        for (size_t i = 0; i < pixels.size(); i++) {
            if (m_turned[i] >> 24) {
                pixels[i] = m_turned[i];
            }
        }
        m_to = pixels.data();
        m_toW = width;
        m_toH = height;
        FadePixels(pixels, m_opacity, false);
        return true;
    }
    // What is written this frame without the marks and the note (the scene export's readout layer, port/scene.h: the
    // note is what the port says, as "SCENE SAVED"), drawn again into `out`, this picture's size, see-through where
    // nothing is written. The picture itself is left as it is.
    // (`noted`: the note too, as Play in 3D shows it)
    void WordsPicture(std::vector<uint32_t> &out, bool noted = false) {
        const unsigned drawn = m_drawings;
        out.assign(pixels.size(), 0);
        std::vector<MarkBox> marks;
        marks.swap(m_marks);
        std::string note;
        if (!noted) {
            note.swap(m_note);
        }
        const std::string before = m_wordsBefore;
        m_wordsBefore = "\x01"; // (drawn again)
        out.swap(pixels);
        Changed();
        out.swap(pixels);
        m_wordsBefore = before;
        marks.swap(m_marks);
        if (!noted) {
            note.swap(m_note);
        }
        m_to = pixels.data();
        m_drawings = drawn;
    }
    // How many times what is written has been drawn: another number, other writing
    unsigned Drawings() const {
        return m_drawings;
    }
    // Blended into a picture of the same size (the software path)
    void Over(uint32_t *picture) const {
        for (size_t i = 0; i < pixels.size(); i++) {
            const uint32_t o = pixels[i], a = o >> 24;
            if (!a) {
                continue;
            }
            const uint32_t p = picture[i];
            const uint32_t r = ((p & 0xFF) * (255 - a) + (o & 0xFF) * a) / 255;
            const uint32_t g = (((p >> 8) & 0xFF) * (255 - a) + ((o >> 8) & 0xFF) * a) / 255;
            const uint32_t b = (((p >> 16) & 0xFF) * (255 - a) + ((o >> 16) & 0xFF) * a) / 255;
            picture[i] = 0xFF000000u | (b << 16) | (g << 8) | r;
        }
    }

private:
    struct CustomDraw {
        std::function<void(uint32_t *, int, int, float)> draw;
        bool layered, solid;
    };
    // The words (all but the marks) on the picture m_to is (width x height: this one's, or the turned screen's)
    void Words(int width, int height) {
        const recomp::text::Canvas canvas{m_to, width, height};
        if (!m_note.empty() && m_words.find("N:") != std::string::npos) {
            // (a long one, a shader's error say, in lines across the picture)
            const float dot = Dot(), most = static_cast<float>(width) - 48;
            const float w = std::min(recomp::text::TextWidth(m_note.c_str(), dot), most);
            const int lines = recomp::text::TextLines(m_note.c_str(), dot, most);
            const float x = (width - w) / 2, y = height * 0.12f;
            Box(static_cast<int>(x - 8), static_cast<int>(y - 6), static_cast<int>(w + 16),
                static_cast<int>((lines - 1) * recomp::text::kLineHeight * dot + 8 * dot + 12), PlateAlpha(0xC0000000u, m_opacity));
            canvas.Text(x, y, dot, most, {255, 255, 255, 255}, m_note.c_str());
        }
        for (const CustomDraw &c : m_custom) {
            if (!c.solid) {
                DrawCustom(c, width, height); // (the solid ones, the match's menu, last: over everything else)
            }
        }
        for (const TextAt &t : m_texts) {
            const float dot = Dot();
            const float w = recomp::text::TextWidth(t.words.c_str(), dot);
            float x = t.x * width - (t.align == 0 ? w / 2 : t.align > 0 ? w : 0);
            x = std::max(8.0f, std::min(x, width - w - 8.0f));
            const float y = std::max(6.0f, std::min(t.y * height, height - 8 * dot - 6.0f));
            Box(static_cast<int>(x - 6), static_cast<int>(y - 5), static_cast<int>(w + 12), static_cast<int>(8 * dot + 10), PlateAlpha(0xA0000000u, m_opacity));
            canvas.Text(x, y, dot, 0,
                        {static_cast<uint8_t>(t.colour), static_cast<uint8_t>(t.colour >> 8), static_cast<uint8_t>(t.colour >> 16), 255},
                        t.words.c_str());
        }
        if (m_showCorner) {
            const float dot = Dot();
            const float w = recomp::text::TextWidth(m_corner.c_str(), dot);
            const float x = width - w - 14, y = height - 8 * dot - 14;
            Box(static_cast<int>(x - 6), static_cast<int>(y - 5), static_cast<int>(w + 12), static_cast<int>(8 * dot + 10), PlateAlpha(0x90000000u, m_opacity));
            canvas.Text(x, y, dot, 0, {255, 255, 255, 255}, m_corner.c_str());
        }
        if (m_showLine) {
            // (at the foot of the picture, on the corner's line, clear of the game's play; moved over in the room
            // between the input display and the corner, or above whichever of those, or words along the bottom, it
            // would cover)
            const float dot = Dot();
            const float w = recomp::text::TextWidth(m_line.c_str(), dot), h = 8 * dot + 10;
            struct Room {
                float x0, y0, x1, y1;
            };
            std::vector<Room> taken;
            if (m_showInputs) {
                taken.push_back({8, static_cast<float>(InputsTop(height)) - 6, static_cast<float>(14 + 7 * (kCell + kCellGap) + 10),
                                 static_cast<float>(height)});
            }
            if (m_showCorner) {
                const float cw = recomp::text::TextWidth(m_corner.c_str(), dot);
                taken.push_back({width - cw - 20, height - 8 * dot - 19, static_cast<float>(width), static_cast<float>(height)});
            }
            for (const TextAt &t : m_texts) {
                if (t.y > 0.85f) {
                    const float tw = recomp::text::TextWidth(t.words.c_str(), dot);
                    const float tx = std::max(8.0f, std::min(t.x * width - (t.align == 0 ? tw / 2 : t.align > 0 ? tw : 0), width - tw - 8.0f));
                    const float ty = std::max(6.0f, std::min(t.y * height, height - 8 * dot - 6.0f));
                    taken.push_back({tx - 6, ty - 5, tx + tw + 6, static_cast<float>(height)});
                }
            }
            // (the room on the line at y: from left to right, the boxes there; the line centred in it if it can be)
            float y = height - 8 * dot - 14, x = (width - w) / 2;
            for (int tries = 0; tries < 4; tries++) {
                float left = 8, right = static_cast<float>(width) - 8, top = y - 5;
                bool clear = true;
                for (const Room &r : taken) {
                    if (r.y1 <= y - 5 || r.y0 >= y - 5 + h) {
                        continue;
                    }
                    if (r.x0 + r.x1 < width) {
                        left = std::max(left, r.x1 + 4); // (one in the left half: the room begins after it)
                    } else {
                        right = std::min(right, r.x0 - 4);
                    }
                    top = std::min(top, r.y0);
                }
                if (right - left >= w + 12) {
                    x = std::clamp((width - w) / 2, left + 6, right - 6 - w);
                } else {
                    clear = false;
                }
                // (a box in the middle, words along the bottom, is in the way too)
                for (const Room &r : taken) {
                    if (clear && !(r.y1 <= y - 5 || r.y0 >= y - 5 + h) && r.x0 < x + w + 6 && r.x1 > x - 6) {
                        clear = false;
                    }
                }
                if (clear) {
                    break;
                }
                y = top - h - 4 + 5; // (above the highest in the way)
                x = (width - w) / 2;
            }
            Box(static_cast<int>(x - 6), static_cast<int>(y - 5), static_cast<int>(w + 12), static_cast<int>(h), PlateAlpha(0x90000000u, m_opacity));
            canvas.Text(x, y, dot, 0, {255, 255, 255, 255}, m_line.c_str());
        }
        if (m_showInputs) {
            // (the stick as a 3 x 3 grid with the way it leans lit, then the four buttons)
            const int cell = kCell, gap = kCellGap, x0 = 14, y0 = InputsTop(height);
            Box(x0 - 6, y0 - 6, 7 * (cell + gap) + 16, 3 * (cell + gap) + 9, PlateAlpha(0x90000000u, m_opacity));
            const int sx = (m_inputs & 0x08 ? 1 : 0) - (m_inputs & 0x04 ? 1 : 0), sy = (m_inputs & 0x02 ? 1 : 0) - (m_inputs & 0x01 ? 1 : 0);
            for (int gy = -1; gy <= 1; gy++) {
                for (int gx = -1; gx <= 1; gx++) {
                    const bool lit = gx == sx && gy == sy;
                    Box(x0 + (gx + 1) * (cell + gap), y0 + (gy + 1) * (cell + gap), cell, cell, lit ? 0xFF40E0FFu : PlateAlpha(0xA0404040u, m_opacity));
                }
            }
            for (int b = 0; b < 4; b++) {
                const bool held = m_inputs & (0x10u << b);
                const int bx = x0 + 3 * (cell + gap) + 8 + b * (cell + gap), by = y0 + (cell + gap);
                Box(bx, by, cell, cell, held ? 0xFF60FF60u : PlateAlpha(0xA0404040u, m_opacity));
                const char digit[2] = {static_cast<char>('1' + b), 0};
                canvas.Text(static_cast<float>(bx + 5), static_cast<float>(by - cell + 2), 2, 0, {220, 220, 220, 255}, digit);
            }
        }
        for (const CustomDraw &c : m_custom) {
            if (c.solid) {
                DrawCustom(c, width, height);
            }
        }
    }
    // A caller's drawing (Custom, Layer) onto the picture m_to is
    void DrawCustom(const CustomDraw &c, int width, int height) {
        {
            if (!c.layered) {
                c.draw(m_to, width, height, Dot());
                return;
            }
            const size_t n = static_cast<size_t>(width) * height;
            m_onBlack.assign(n, 0xFF000000u);
            m_onWhite.assign(n, 0xFFFFFFFFu);
            c.draw(m_onBlack.data(), width, height, Dot());
            c.draw(m_onWhite.data(), width, height, Dot());
            for (size_t i = 0; i < n; i++) {
                const uint32_t k = m_onBlack[i], w = m_onWhite[i];
                if (k == 0xFF000000u && w == 0xFFFFFFFFu) {
                    continue; // (nothing drawn here)
                }
                // (each channel drawn over black is colour x alpha; over white, that and 1 - alpha of white)
                const int kg = (k >> 8) & 0xFF, wg = (w >> 8) & 0xFF;
                const uint32_t a = static_cast<uint32_t>(std::clamp(255 - (wg - kg), 0, 255));
                if (!a) {
                    continue;
                }
                const auto ch = [&](int shift) { return std::min<uint32_t>(255, ((k >> shift) & 0xFF) * 255 / a); };
                const uint32_t sa = c.solid ? std::min<uint32_t>(a, 254) : a; // (under 255: FadePixels leaves it)
                const uint32_t d = m_to[i], da = d >> 24;
                if (!da) {
                    m_to[i] = (sa << 24) | (ch(16) << 16) | (ch(8) << 8) | ch(0);
                    continue;
                }
                // (over what is there already: the usual "over", in straight alpha)
                const uint32_t keep = da * (255 - sa) / 255, oa = sa + keep;
                const auto mix = [&](int shift) { return (ch(shift) * sa + ((d >> shift) & 0xFF) * keep) / oa; };
                m_to[i] = (std::min<uint32_t>(oa, c.solid ? 254 : 255) << 24) | (mix(16) << 16) | (mix(8) << 8) | mix(0);
            }
        }
    }

    // (the input display's: its squares and the gap between, and its top on a picture `height` tall)
    static constexpr int kCell = 20, kCellGap = 4;
    static int InputsTop(int height) {
        return height - 12 - 3 * (kCell + kCellGap);
    }

    struct MarkBox {
        int x0, y0, x1, y1;
        uint32_t fill, edge;
    };
    std::vector<MarkBox> m_marks;
    struct TextAt {
        float x, y;
        int align;
        std::string words;
        uint32_t colour;
    };
    std::vector<TextAt> m_texts;
    std::vector<CustomDraw> m_custom;
    std::vector<uint32_t> m_onBlack, m_onWhite; // (a Layer's two drawings)
    unsigned m_drawings = 0;
    std::string m_words, m_wordsBefore, m_note;
    bool m_large = false;
    OverlayOpacity m_opacity = kOverlayOpacity[0], m_drawnOpacity = kOverlayOpacity[0];
    float Dot() const {
        return m_large ? static_cast<float>(kScale) : 2.0f;
    }
    bool m_drawn = false, m_showInputs = false, m_showCorner = false, m_showLine = false;
    std::string m_corner, m_line;
    uint32_t m_inputs = 0;
    int m_turn = 0;
    std::vector<uint32_t> m_upright, m_turned; // (the words upright, and turned: m_turn)
    uint32_t *m_to = nullptr;                  // (where Box draws, m_toW x m_toH)
    int m_toW = 0, m_toH = 0;
    // A see-through box over what is drawn already (kept under 255, as PlateAlpha)
    void Tint(int x, int y, int w, int h, uint32_t colour) {
        const uint32_t a = colour >> 24;
        for (int py = std::max(y, 0); a && py < std::min(y + h, m_toH); py++) {
            for (int px = std::max(x, 0); px < std::min(x + w, m_toW); px++) {
                uint32_t &to = m_to[static_cast<size_t>(py) * m_toW + px];
                const uint32_t under = (to >> 24) * (255 - a) / 255, both = a + under;
                if (!under) {
                    to = colour;
                    continue;
                }
                const auto mix = [&](int shift) { return (((colour >> shift) & 0xFF) * a + ((to >> shift) & 0xFF) * under) / both; };
                to = std::min<uint32_t>(both, 254) << 24 | mix(16) << 16 | mix(8) << 8 | mix(0);
            }
        }
    }
    void Box(int x, int y, int w, int h, uint32_t colour) {
        for (int py = std::max(y, 0); py < std::min(y + h, m_toH); py++) {
            for (int px = std::max(x, 0); px < std::min(x + w, m_toW); px++) {
                m_to[static_cast<size_t>(py) * m_toW + px] = colour;
            }
        }
    }
};

} // namespace port
