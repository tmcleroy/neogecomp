// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// The line renderer and its timing are from vornoff's Neo Geo Launcher (MIT): see neogeo_video.h.
#include "neogeo_video.h"

#include "../runtime/state.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace neogecomp {

namespace {
    constexpr int kMaxSprites = 381, kMaxPerLine = 96;
    // The order pixels are added in as a sprite is zoomed wider
    constexpr uint8_t kZoomOrder[16] = {8, 4, 12, 2, 14, 6, 10, 0, 9, 3, 15, 7, 13, 1, 11, 5};
    // The C ROM pairs' bit planes (cartridge format: bytes 0, 2, 1, 3)
    constexpr int kPlanes[4] = {0, 2, 1, 3};

    // The colour DAC: each 5-bit component (its four bits and the colour's own low bit) through resistors of 3900, 2200,
    // 1000, 470 and 220 ohms, the dark bit pulling every one down through 8.2k, the shadow (REG_SHADOW) through 150.
    // MAME's model of the board's network (src/mame/snk/neogeo_v.cpp create_rgb_lookups, BSD-3-Clause), the same sums
    // as its resnet.cpp
    struct Dac {
        uint8_t level[4][32]; // [dark + 2 x shadow][component]
        Dac() {
            static constexpr double kOhms[5] = {3900, 2200, 1000, 470, 220};
            auto weights = [](double pulldown, double out[5]) {
                for (int i = 0; i < 5; i++) {
                    double others = pulldown > 0 ? 1.0 / pulldown : 0.0;
                    for (int j = 0; j < 5; j++) {
                        if (j != i) {
                            others += 1.0 / kOhms[j];
                        }
                    }
                    const double r0 = 1.0 / others;
                    out[i] = r0 / (kOhms[i] + r0);
                }
            };
            double w[4][5];
            weights(0, w[0]);
            weights(8200, w[1]);
            weights(150, w[2]);
            weights(1.0 / (1.0 / 8200 + 1.0 / 150), w[3]);
            double sum = 0;
            for (double v : w[0]) {
                sum += v;
            }
            const double scale = 255.0 / sum; // (every network scaled as the plain one, whose top is 255)
            for (int k = 0; k < 4; k++) {
                for (int c = 0; c < 32; c++) {
                    double v = 0;
                    for (int i = 0; i < 5; i++) {
                        v += ((c >> i) & 1) * w[k][i] * scale;
                    }
                    level[k][c] = static_cast<uint8_t>(static_cast<int>(v + 0.5));
                }
            }
        }
    };

    struct Tables {
        uint32_t colour[0x10000], shadowed[0x10000];
        uint8_t zoomX[16][16];
        Tables() {
            const Dac dac;
            for (int c = 0; c < 0x10000; c++) {
                const int r = ((c >> 8) & 0xF) << 1 | ((c >> 14) & 1);
                const int g = ((c >> 4) & 0xF) << 1 | ((c >> 13) & 1);
                const int b = ((c >> 0) & 0xF) << 1 | ((c >> 12) & 1);
                const int dark = (c >> 15) & 1;
                for (int sh = 0; sh < 2; sh++) {
                    const uint8_t *l = dac.level[dark + 2 * sh];
                    (sh ? shadowed : colour)[c] = 0xFF000000u | static_cast<uint32_t>(l[b]) << 16 | static_cast<uint32_t>(l[g]) << 8 | l[r];
                }
            }
            std::memset(zoomX, 0, sizeof zoomX);
            for (int z = 0; z < 16; z++) {
                for (int k = 0; k <= z; k++) {
                    zoomX[z][kZoomOrder[k]] = 1;
                }
            }
        }
    };
    const Tables &T() {
        static const Tables t;
        return t;
    }

    inline int SpritePixel(const uint8_t *tile, int x, int y) {
        const int block = (x < 8 ? 2 : 0) + (y >= 8 ? 1 : 0);
        const uint8_t *p = tile + block * 32 + (y & 7) * 4;
        const int s = x & 7;
        return ((p[0] >> s) & 1) << kPlanes[0] | ((p[1] >> s) & 1) << kPlanes[1] | ((p[2] >> s) & 1) << kPlanes[2] | ((p[3] >> s) & 1) << kPlanes[3];
    }
    inline int FixPixel(const uint8_t *tile, int x, int y) {
        static constexpr uint8_t kColumn[4] = {0x10, 0x18, 0x00, 0x08};
        const uint8_t v = tile[kColumn[x >> 1] + y];
        return (x & 1) ? v >> 4 : v & 15;
    }
} // namespace

int NeoVideo::ColumnPens(const Shown::Column &c, uint8_t (&pens)[16]) const {
    const Tables &t = T();
    const uint8_t *data = sprites + static_cast<size_t>(c.tile) * 128;
    int n = 0;
    for (int i = 0; i < 16; i++) {
        if (t.zoomX[c.zoom][i]) {
            pens[n++] = static_cast<uint8_t>(SpritePixel(data, c.flip ? 15 - i : i, c.row));
        }
    }
    return n;
}

uint32_t NeoVideo::ShownColour(const Shown::Line &line, int palette, int colour) const {
    const Tables &t = T();
    return (line.shadow ? t.shadowed : t.colour)[shown.palettes[line.colours * 0x1000 + static_cast<size_t>(palette << 4 | colour)]] & 0xFFFFFFu;
}

uint32_t NeoVideo::Colour(uint16_t c) {
    return T().colour[c];
}

NeoVideo::NeoVideo() {
    std::memset(&s, 0, sizeof s);
    s.line = 0;
    m_stamp.assign(0x8800, 0);
    m_writes.reserve(1024);
    m_paletteWrites.reserve(1024);
    // (no 000-lo.lo: an even choice of lines)
    for (int z = 0; z < 256; z++) {
        for (int l = 0; l < 256; l++) {
            zoomY[z << 8 | l] = static_cast<uint8_t>(l <= z ? (l * 256) / (z + 1) : 255);
        }
    }
}

uint16_t NeoVideo::ReadRegister(uint32_t address, bool nextLine) const {
    switch (address & 0xE) {
    case 0x0:
    case 0x2:
        return s.vram[s.vramAddress];
    case 0x4:
        return s.vramModulo;
    case 0x6:
    case 0xE: {
        // The line counter: F8-FF the sync, 100-10F the top border, 110-1EF the picture, 1F0-1FF the bottom
        const int now = nextLine ? (s.line + 1) % kLines : s.line;
        const unsigned line = now < 0x100 ? static_cast<unsigned>(now) + 0x100 : static_cast<unsigned>(now) - 8;
        return static_cast<uint16_t>(line << 7 | (s.animCounter & 7));
    }
    }
    return 0xFFFF;
}

int NeoVideo::Lands(uint16_t address, int pixel) {
    // The chip carries a CPU write out at its next slot for it: fast VRAM (8000 up) at pixels 1 mod 4, slow VRAM (SCB1,
    // the fix map) at 0 mod 4 and at least a pixel later
    return address >= 0x8000 ? pixel + ((1 - pixel) & 3) : pixel + 1 + ((-(pixel + 1)) & 3);
}

int NeoVideo::LogVram(uint16_t address, int pixel) {
    if (address >= 0x8800 || m_writes.size() >= 1024) {
        return -1;
    }
    m_writes.push_back({address, s.vram[address], Lands(address, pixel)});
    m_stamp[address] = m_lineStamp;
    return static_cast<int>(m_writes.size()) - 1;
}

bool NeoVideo::WriteRegister(uint32_t address, uint16_t value, int pixel) {
    const int reg = static_cast<int>(address & 0xE);
    bool timerChanged = false;
    // (a long write's two words: the first came 4 cycles, 2 pixels, before the second)
    if (reg == m_lastRegister + 2 && pixel == m_lastPixel && s.line == m_lastLine) {
        if (m_lastRegister == 0x2 && m_lastWrite >= 0) {
            m_writes[static_cast<size_t>(m_lastWrite)].pixel = Lands(m_writes[static_cast<size_t>(m_lastWrite)].address, pixel - 2);
        }
        if (m_lastRegister == 0xA && (s.mode & 0x20)) {
            s.timerCount -= 2;
        }
    }
    m_lastRegister = reg;
    m_lastPixel = pixel;
    m_lastWrite = -1;
    m_lastLine = s.line;
    switch (reg) {
    case 0x0:
        s.vramAddress = value;
        break;
    case 0x2:
        m_lastWrite = LogVram(s.vramAddress, pixel);
        s.vram[s.vramAddress] = value;
        s.vramAddress = static_cast<uint16_t>((s.vramAddress & 0x8000) | ((s.vramAddress + s.vramModulo) & 0x7FFF));
        break;
    case 0x4:
        s.vramModulo = value;
        break;
    case 0x6:
        s.mode = value;
        break;
    case 0x8:
        s.timerReload = (s.timerReload & 0xFFFF) | static_cast<uint32_t>(value) << 16;
        break;
    case 0xA:
        s.timerReload = (s.timerReload & 0xFFFF0000u) | value;
        if (s.mode & 0x20) { // (loaded 2 pixels after the write)
            s.timerCount = pixel + 2 + static_cast<int64_t>(s.timerReload) + 1;
            timerChanged = true;
        }
        break;
    case 0xC:
        acknowledged |= value;
        break;
    }
    return timerChanged;
}

void NeoVideo::WritePalette(uint32_t address, uint16_t value, uint16_t mask, int pixel) {
    const int index = static_cast<int>((address >> 1) & 0xFFF), bank = s.paletteBank;
    if (m_paletteWrites.size() < 1024) {
        m_paletteWrites.push_back({static_cast<uint16_t>(index), s.palette[bank][index], static_cast<uint8_t>(bank), pixel});
        m_paletteStamp[bank][index] = m_lineStamp;
    }
    m_coloursKept = false;
    m_repaintStale = true;
    uint16_t &p = s.palette[bank][index];
    p = static_cast<uint16_t>((p & ~mask) | (value & mask));
}

uint16_t NeoVideo::VramAt(uint16_t address, int pixel) const {
    uint16_t v = s.vram[address];
    if (m_stamp[address] != m_lineStamp) {
        return v;
    }
    for (size_t i = m_writes.size(); i-- > 0;) {
        if (m_writes[i].address == address && m_writes[i].pixel > pixel) {
            v = m_writes[i].old;
        }
    }
    return v;
}

uint16_t NeoVideo::PaletteAt(int bank, int index, int pixel) const {
    uint16_t v = s.palette[bank][index];
    if (m_paletteStamp[bank][index] != m_lineStamp) {
        return v;
    }
    for (size_t i = m_paletteWrites.size(); i-- > 0;) {
        const PaletteWrite &w = m_paletteWrites[i];
        if (w.index == index && w.bank == bank && w.pixel > pixel) {
            v = w.old;
        }
    }
    return v;
}

void NeoVideo::LineBegin() {
    // Writes the last instruction of the line before made past its end belong to this line
    m_lineStamp++;
    size_t keep = 0;
    for (size_t i = 0; i < m_paletteWrites.size(); i++) {
        if (m_paletteWrites[i].pixel >= kLinePixels) {
            m_paletteWrites[keep] = m_paletteWrites[i];
            m_paletteWrites[keep].pixel -= kLinePixels;
            m_paletteStamp[m_paletteWrites[keep].bank][m_paletteWrites[keep].index] = m_lineStamp;
            keep++;
        }
    }
    m_paletteWrites.resize(keep);
    keep = 0;
    for (size_t i = 0; i < m_writes.size(); i++) {
        if (m_writes[i].pixel >= kLinePixels) {
            m_writes[keep] = m_writes[i];
            m_writes[keep].pixel -= kLinePixels;
            m_stamp[m_writes[keep].address] = m_lineStamp;
            keep++;
        }
    }
    m_writes.resize(keep);
    m_lastWrite = -1;
}

// The sprites on line `line`, found at the end of line `line` - 2: SCB3 of sprites 1, 2... in turn from about pixel 1,
// 0.8 pixels a sprite, 1.6 for one that goes into the list (up to 96)
void NeoVideo::FindSprites(int line) {
    uint16_t *list = s.active[line & 3];
    int count = 0, y = 0, rows = 0, t5 = 5; // (t5: the time in fifths of a pixel)
    for (int n = 1; n < kMaxSprites && count < kMaxPerLine; n++) {
        const uint16_t scb3 = VramAt(static_cast<uint16_t>(0x8200 + n), t5 / 5);
        if (!(scb3 & 0x40)) {
            y = 0x200 - (scb3 >> 7);
            rows = scb3 & 0x3F;
        }
        bool on = false;
        if (rows) {
            const int sline = (line - y) & 0x1FF;
            on = rows > 0x20 || sline < rows * 16;
        }
        if (on) {
            list[count++] = static_cast<uint16_t>(n);
        }
        t5 += on ? 8 : 4;
    }
    list[count] = 0;
}

// The list of line `line` drawn into the line buffer at the end of line `line` - 1: entry k reads SCB2-4 at pixel 4k
// and its SCB1 tile at 4k + 6
template<bool wide> void NeoVideo::DrawSprites(int line) {
    uint16_t *buffer = s.lineBuffer[line & 1];
    std::memset(buffer, 0, sizeof s.lineBuffer[0]);
    uint16_t *owners = spriteOwners.empty() ? nullptr : m_ownerBuffer[line & 1];
    if (owners) {
        std::memset(owners, 0, sizeof m_ownerBuffer[0]);
    }
    uint16_t(*part)[512] = parts.on ? m_partBuffer[line & 1] : nullptr;
    if (part) {
        std::memset(part, 0, sizeof m_partBuffer[0]);
    }
    uint16_t *staged = stage.is ? m_stageBuffer[line & 1] : nullptr;
    if (staged) {
        std::memset(staged, 0, sizeof m_stageBuffer[0]);
    }
    std::vector<Shown::Column> &kept = m_lineColumns[line & 1];
    if (keepShown) {
        kept.clear();
    }
    const uint16_t *list = s.active[line & 3];
    if (!sprites || !spriteBytes) {
        return;
    }
    const Tables &t = T();
    int y = 0, rows = 0, zoomYv = 0xFF, x = 0, zoomXv = 0xF, head = 0;
    const uint8_t anim = s.animCounter;
    const uint32_t tiles = spriteBytes / 128;
    uint32_t mask = 1;
    while (mask < tiles) {
        mask <<= 1;
    }
    mask--;
    const bool animOff = s.mode & 0x08;
    if constexpr (wide) {
        m_firstX[line & 1] = kSceneLeft;
        m_endX[line & 1] = kSceneRight;
        std::memset(m_scene[line & 1], 0, sizeof m_scene[0]);
    }
    uint16_t *scene = m_scene[line & 1];
    int sceneX = 0;
    auto column = [&](int n, int x, int zoomXv, int tt, bool track, const uint16_t *words = nullptr) {
        const int sline = (line - y) & 0x1FF;
        int zline = sline & 0xFF;
        bool invert = sline & 0x100;
        if (invert) {
            zline ^= 0xFF;
        }
        if ((rows & 0x21) == 0x21 && zline > zoomYv) {
            // (33 to 63 tall, odd, past the end of one zoomed copy: the chip goes on with a second line, 2 * (0x7F - zoom)
            // further on, counted backwards, and reads the tile rows the other way round)
            zline = ~(zline + ((~zoomYv & 0x7F) << 1)) & 0xFF;
            invert = !invert;
        }
        const uint8_t zy = zoomY[zoomYv << 8 | zline];
        int tileRow = zy >> 4, pixelRow = zy & 0xF;
        if (invert) {
            tileRow ^= 0x1F;
            pixelRow ^= 0xF;
        }
        tileRow &= 0x1F;
        const uint16_t lo = words ? words[tileRow * 2] : VramAt(static_cast<uint16_t>(n * 64 + tileRow * 2), tt);
        const uint16_t attr = words ? words[tileRow * 2 + 1] : VramAt(static_cast<uint16_t>(n * 64 + tileRow * 2 + 1), tt);
        uint32_t tile = lo | static_cast<uint32_t>(attr & 0xF0) << 12;
        if (!animOff) {
            if (attr & 0x08) {
                tile = (tile & ~7u) | (anim & 7);
            } else if (attr & 0x04) {
                tile = (tile & ~3u) | (anim & 3);
            }
        }
        if (tile >= tiles) {
            tile &= mask;
            if (tile >= tiles) {
                return;
            }
        }
        // (another game's stage: runtime/guest.h)
        const bool scenery = staged && stage.is(n, static_cast<uint8_t>(attr >> 8));
        const bool front = scenery && stage.only && n >= stage.frontFrom;
        if (staged && stage.only && !scenery) {
            return;
        }
        const uint16_t over = staged && !stage.only && stage.panel && stage.panel(n, static_cast<uint8_t>(attr >> 8)) ? 0x4000 : 0;
        const uint8_t *data = sprites + static_cast<size_t>(tile) * 128;
        if (attr & 2) {
            pixelRow ^= 0xF;
        }
        const uint16_t base = static_cast<uint16_t>((attr >> 8) << 4);
        const bool flip = attr & 1;
        if (keepShown) {
            kept.push_back({tile, static_cast<uint16_t>(n), static_cast<uint16_t>(track ? head : n), track ? static_cast<int16_t>(x & 511) : Shown::kNowhere,
                            wide ? static_cast<int16_t>(track ? sceneX : x) : Shown::kNowhere, static_cast<uint8_t>(zoomXv), static_cast<uint8_t>(pixelRow),
                            static_cast<uint8_t>(attr >> 8), flip});
        }
        const Parts::Kind kind = part && track ? parts.kind(static_cast<uint8_t>(attr >> 8)) : Parts::Neither;
        int ox = x;
        for (int i = 0; i < 16; i++) {
            if (!t.zoomX[zoomXv][i]) {
                continue;
            }
            const int c = SpritePixel(data, flip ? 15 - i : i, pixelRow);
            if (c) {
                const auto colour = static_cast<uint16_t>((base | c) | 0x8000);
                if constexpr (wide) {
                    // The hardware wraps X modulo 512. A long strip can run
                    // through zero and appear on the opposite edge. Only the
                    // board buffer wraps; keep continuous X for the wider view.
                    const int sx = track ? sceneX + ox - x : ox;
                    if (sx >= kSceneLeft && sx < kSceneRight) {
                        if (!staged) {
                            scene[sx & 511] = colour;
                        } else if (stage.only) {
                            (front ? staged : scene)[sx & 511] = colour;
                        } else if (!scenery) {
                            scene[sx & 511] = colour | over;
                        }
                    }
                } else if (staged && !scenery) {
                    staged[ox & 511] = colour | over;
                }
                if (track) {
                    buffer[ox & 511] = colour;
                }
                if (kind != Parts::Neither) {
                    part[kind == Parts::Model][ox & 511] = colour;
                }
                if (track && owners) {
                    owners[ox & 0x1FF] = static_cast<uint16_t>(n);
                }
            }
            ox++;
        }
    };
    // Merge the omitted columns by sprite number so a foreground layer
    // still covers the actors and a background layer stays behind them.
    size_t layer = 0, stageColumn = 0;
    auto placedAt = [&](int n) -> const PlacedColumn * {
        for (const auto &p : placed) {
            if (p.sprite == n) {
                return &p;
            }
        }
        return nullptr;
    };
    auto scenery = [&](int before) {
        for (; stageColumn < columns.size() && columns[stageColumn].sprite < before; stageColumn++) {
            const auto &c = columns[stageColumn];
            if (((line - c.y) & 511) >= c.rows * 16) {
                continue;
            }
            const int oldY = y, oldRows = rows, oldZoom = zoomYv;
            y = c.y, rows = c.rows, zoomYv = 0xFF;
            column(c.sprite, c.x, 15, 0, false, c.words);
            y = oldY, rows = oldRows, zoomYv = oldZoom;
        }
        while (layer < layers.size() && layers[layer].first < before) {
            const auto &l = layers[layer++];
            if (((line - l.y) & 511) >= l.rows * 16) {
                continue;
            }
            const int oldY = y, oldRows = rows, oldZoom = zoomYv;
            y = l.y;
            rows = l.rows;
            zoomYv = l.scaleY;
            int left = l.x;
            for (int i = 0; l.follows && i < l.count; ++i) {
                const int n = l.first + i;
                if ((s.vram[0x8200 + n] & 127) == l.rows) {
                    left = ((s.vram[0x8400 + n] >> 7) + 128) % 512 - 128 - i * l.scaleX / 16;
                    break;
                }
            }
            for (int i = 0; i < l.count; ++i) {
                const int n = l.first + i;
                const int start = left + i * l.scaleX / 16;
                const int end = left + (i + 1) * l.scaleX / 16;
                if (end <= kSceneLeft || start >= kSceneRight || start == end || (!l.repeat && (s.vram[0x8200 + n] & 127))) {
                    continue;
                }
                column(n, start, end - start - 1, 0, false);
            }
            y = oldY;
            rows = oldRows;
            zoomYv = oldZoom;
        }
    };
    for (int k = 0; k < kMaxPerLine && list[k]; k++) {
        const int n = list[k], ta = 4 * k, tt = 4 * k + 6;
        const uint16_t scb2 = VramAt(static_cast<uint16_t>(0x8000 + n), ta), scb3 = VramAt(static_cast<uint16_t>(0x8200 + n), ta),
                       scb4 = VramAt(static_cast<uint16_t>(0x8400 + n), ta);
        if constexpr (wide) {
            scenery(n + 1);
            if (scb3 & 64) {
                sceneX += zoomXv + 1;
            } else {
                sceneX = scb4 >> 7;
                const bool stage = strip.first && n >= strip.first && n <= strip.last && (scb3 & 63) == 32;
                // (one that begins past the view's right end is only seen where it goes round to the left)
                if (sceneX >= (stage ? 256 : viewLeft + kWideWidth)) {
                    sceneX -= 512;
                }
                sceneX += sceneOffset[n];
                if (n >= strip.fixedFrom) {
                    sceneX += viewLeft + kMargin;
                }
            }
        }
        if (scb3 & 0x40) {
            x = (x + zoomXv + 1) & 0x1FF;
            zoomXv = (scb2 >> 8) & 0xF;
        } else {
            head = n;
            y = 0x200 - (scb3 >> 7);
            rows = scb3 & 0x3F;
            zoomYv = scb2 & 0xFF;
            x = scb4 >> 7;
            zoomXv = (scb2 >> 8) & 0xF;
        }
        const PlacedColumn *instead = wide && !placed.empty() ? placedAt(n) : nullptr;
        if constexpr (wide) {
            const int own = sceneX;
            if (instead) {
                sceneX = kSceneRight; // (its own place is only the board's)
            }
            column(n, x, zoomXv, tt, true);
            sceneX = own;
            if (instead) {
                column(n, instead->x, zoomXv, tt, false, instead->given ? instead->words : nullptr);
            }
        } else {
            column(n, x, zoomXv, tt, true);
        }
        if constexpr (wide) {
            if (static_cast<unsigned>(n - ringFirst) < static_cast<unsigned>(ringCount)) {
                column(n, sceneX - 512, zoomXv, tt, false);
            }
            if (!(scb3 & 64)) {
                for (const auto &c : extra) {
                    if (c.anchor == n) {
                        column(n, c.x, zoomXv, tt, false, c.words);
                    }
                }
            }
            // A background may be in VRAM in full, with just its currently visible
            // columns chained. Draw its inactive neighbours behind the live sprites.
            if (strip.first && n >= strip.first && n <= strip.last && rows == 32 && !(scb3 & 64)) {
                int left = sceneX;
                // The Last Blade 2 distributes fractional zoom over a repeating
                // 16-column pattern. Continue the live widths across both seams.
                auto widthAt = [&](int i) {
                    const int sample = n + ((i - n) & 15);
                    if (sample <= strip.last && (s.vram[0x8200 + sample] & 64)) {
                        return (s.vram[0x8000 + sample] >> 8) & 15;
                    }
                    return zoomXv;
                };
                const int step = zoomXv + 1;
                // (a stage that goes round has no first or last column)
                auto around = [&](int i) { return strip.turn ? strip.first + (i - strip.first + 4 * strip.turn) % strip.turn : i; };
                for (int i = n - 1; (i >= strip.first || strip.turn) && left > kSceneLeft; --i) {
                    const int z = widthAt(i);
                    left -= z + 1;
                    column(around(i), left, z, tt, false);
                }
                int right = sceneX + step;
                bool active = true; // (a column chained to one that isn't shown isn't either)
                for (int i = n + 1; (i <= strip.last || strip.turn) && right < kSceneRight; ++i) {
                    active = active && i <= strip.last && (s.vram[0x8200 + i] & 64);
                    const int z = active ? (s.vram[0x8000 + i] >> 8) & 15 : widthAt(i);
                    if (!active) {
                        column(around(i), right, z, tt, false);
                    }
                    right += z + 1;
                }
                // Pan the viewport back inside the actual tile map. A map
                // narrower than the display at maximum zoom is centred.
                m_firstX[line & 1] = left;
                m_endX[line & 1] = right;
                if (right - left >= kWideWidth) {
                    viewLeft = std::clamp(-kMargin, left, right - kWideWidth);
                } else {
                    // Invisible walls can expose the entire stage. Keep the
                    // board's centre stable to within a column's rounding.
                    const int centre = (left + right - kWideWidth) / 2;
                    viewLeft = std::abs(centre + kMargin) <= 1 ? -kMargin : centre;
                }
                viewLeft = std::clamp(viewLeft, kSceneLeft, kSceneRight - kWideWidth);
            }
        }
    }
    if constexpr (wide) {
        scenery(kMaxSprites);
        for (int i = 0; i < 512; i++) {
            emptyLines[i] = static_cast<uint16_t>(emptyLines[i] + (scene[i] == 0));
        }
    }
}

int NeoVideo::SettledView(int least) {
    // (as empty as the emptiest of the board's own columns is no end of the scenery: a sky may be the backdrop's colour)
    int most = least;
    for (int x = 16; x < kWidth - 16; x++) {
        most = std::max<int>(most, emptyLines[x]);
    }
    int left = 0, right = kWidth;
    while (left > kSceneLeft && emptyLines[(left - 1) & 511] <= most) {
        left--;
    }
    while (right < kSceneRight && emptyLines[right & 511] <= most) {
        right++;
    }
    // (a game may itself scroll a few pixels past its scenery's end, where there is nothing from top to bottom: as much of
    // that goes as the scenery drawn on the other side can make up for)
    if (most < kHeight) {
        while (right - left > kWideWidth && left >= 0 && left < 16 && emptyLines[left] == kHeight) {
            left++;
        }
        while (right - left > kWideWidth && right <= kWidth && right > kWidth - 16 && emptyLines[right - 1] == kHeight) {
            right--;
        }
    }
    std::memset(emptyLines, 0, sizeof emptyLines);
    int target = -kMargin;
    if (right - left >= kWideWidth) {
        target = std::clamp(target, left, right - kWideWidth);
    }
    settledView = settledView == kNoView ? target : settledView + std::clamp(target - settledView, -4, 4);
    return settledView;
}

void NeoVideo::Wide(bool on) {
    if (!on || widePicture.empty()) {
        settledView = kNoView;
        std::memset(emptyLines, 0, sizeof emptyLines);
    }
    widePicture.resize(on ? kWideWidth * kHeight : 0);
}

bool NeoVideo::Repaint(const uint16_t game[16], const uint16_t own[16], const uint16_t now[16], uint16_t out[16]) {
    // (entry 0 is never seen)
    if (std::equal(game + 1, game + 16, now + 1)) {
        std::copy_n(own, 16, out);
        return true;
    }
    // A light or a glow is a few colours the game goes on changing by themselves: those stay the game's, the rest are the
    // player's (most of the palette has to be there as it is, blacks not counted: many palettes have the same empty places)
    int same = 0, others = 0;
    for (int n = 1; n < 16; n++) {
        same += game[n] == now[n] && (game[n] & 0x7FFF) != 0;
        others += game[n] != now[n];
    }
    if (others <= 4 && same >= 8) {
        for (int n = 0; n < 16; n++) {
            out[n] = game[n] == now[n] ? own[n] : now[n];
        }
        return true;
    }
    // A fade or a flash is one scale for all three of red, green and blue and something added to each: the best such by
    // least squares, in the colours' 32 levels. Too far from what is shown at any colour, it is not this palette
    const auto level = [](uint16_t c, int part) { return static_cast<float>(((c >> (8 - 4 * part)) & 15) << 1 | ((c >> (14 - part)) & 1)); };
    float meanGame[3] = {}, meanNow[3] = {}, both = 0, square = 0;
    for (int part = 0; part < 3; part++) {
        for (int n = 1; n < 16; n++) {
            meanGame[part] += level(game[n], part) / 15;
            meanNow[part] += level(now[n], part) / 15;
        }
        for (int n = 1; n < 16; n++) {
            const float g = level(game[n], part) - meanGame[part];
            both += g * (level(now[n], part) - meanNow[part]);
            square += g * g;
        }
    }
    const float scale = square > 0 ? both / square : 0;
    constexpr float kFar = 4.5f; // (levels: the game's own steps round each colour down, and stop at black and at white)
    if (square <= 0 || scale < -0.05f || scale > 1.5f) {
        return false;
    }
    for (int n = 1; n < 16; n++) {
        for (int part = 0; part < 3; part++) {
            const float made = std::clamp(meanNow[part] + scale * (level(game[n], part) - meanGame[part]), 0.0f, 31.0f);
            if (std::abs(made - level(now[n], part)) > kFar) {
                return false;
            }
        }
    }
    out[0] = now[0];
    for (int n = 1; n < 16; n++) {
        if (own[n] == game[n]) {
            out[n] = now[n];
            continue;
        }
        int c = now[n] & 0x8000;
        for (int part = 0; part < 3; part++) {
            const int v = static_cast<int>(std::clamp(meanNow[part] + scale * (level(own[n], part) - meanGame[part]), 0.0f, 31.0f) + 0.5f);
            c |= (v >> 1) << (8 - 4 * part) | (v & 1) << (14 - part);
        }
        out[n] = static_cast<uint16_t>(c);
    }
    return true;
}

void NeoVideo::MakeRepainted(bool first) {
    if (first) {
        if (recolour.ready) {
            recolour.ready(recolour.of, recolour);
        } else {
            recolour.palettes.clear();
        }
    } else if (!m_repaintStale && m_repaintedBank == s.paletteBank) {
        return;
    }
    m_repaintStale = false;
    m_repaintedBank = s.paletteBank;
    m_coloursKept = false; // (the scene export's copy of the colours too)
    m_repainted.clear();
    if (recolour.palettes.empty()) {
        return;
    }
    const uint16_t *pal = s.palette[s.paletteBank];
    m_repainted.assign(pal, pal + 0x1000);
    std::memset(m_repaintedPalette, 0, sizeof m_repaintedPalette);
    for (const Recolour::Palette &p : recolour.palettes) {
        const size_t at = static_cast<size_t>(p.palette) << 4;
        m_repaintedPalette[p.palette] = Repaint(p.game, p.own, pal + at, m_repainted.data() + at);
    }
}

void NeoVideo::ShowLine(int line, uint32_t *out) {
    const Tables &t = T();
    if (recolour.ready || !m_repainted.empty()) {
        MakeRepainted(line == kFirstLine);
    }
    const uint16_t *pal = m_repainted.empty() ? s.palette[s.paletteBank] : m_repainted.data();
    uint16_t pix[kWidth];
    const uint16_t *buffer = s.lineBuffer[line & 1];
    // (the fix layer's pixels' palette entries, 0 where it has nothing)
    uint16_t fixIdx[kWidth] = {};
    // (another game's stage behind: the sprites but the stage's; the wide picture's own are in m_scene)
    const bool staged = stage.is && !stage.only && stage.behind;
    if (staged && widePicture.empty()) {
        buffer = m_stageBuffer[line & 1];
    }
    for (int i = 0; i < kWidth; i++) {
        pix[i] = buffer[i] ? (buffer[i] & 0xFFF) : 0xFFF;
    }
    const uint8_t *board = s.useBoardFix ? boardFix : nullptr;
    if ((board || fix) && !stage.only) {
        const int row = (line >> 3) & 31, py = line & 7;
        const bool banked = !board && fixBytes > 0x20000 && fixBankType;
        int bankOf[34] = {};
        if (banked && fixBankType == 1) {
            int bank = 0, k = 0, yy = 0;
            while (yy < 32) {
                if (s.vram[0x7500 + k] == 0x0200 && (s.vram[0x7580 + k] & 0xFF00) == 0xFF00) {
                    bank = s.vram[0x7580 + k] & 3;
                    bankOf[yy++] = bank;
                }
                bankOf[yy++] = bank;
                k += 2;
            }
        }
        const uint32_t fixMask = (fixBytes ? fixBytes : 0x20000) - 1;
        // The map entry of a column is read during the line: for its left 4 pixels at line pixel 9 + 8 col, for its
        // right 4 at 13 + 8 col
        for (int half = 0; half < kWidth / 4; half++) {
            const int col = half >> 1;
            const uint16_t e = VramAt(static_cast<uint16_t>(0x7000 + col * 32 + row), 9 + 4 * half);
            uint32_t code = e & 0xFFF;
            if (banked) {
                if (fixBankType == 1) {
                    code += 0x1000 * (bankOf[(row - 2) & 31] ^ 3);
                } else if (fixBankType == 3) {
                    code += 0x3000;
                } else {
                    code += 0x1000 * (((s.vram[0x7500 + ((row - 1) & 31) + 32 * (col / 6)] >> (5 - (col % 6)) * 2) & 3) ^ 3);
                }
            }
            const uint8_t *tile = board ? &board[((e & 0xFFF) * 32) & 0x1FFFF] : &fix[(code * 32) & fixMask];
            const uint16_t base = static_cast<uint16_t>((e >> 12) << 4);
            for (int k = (half & 1) * 4; k < (half & 1) * 4 + 4; k++) {
                const int c = FixPixel(tile, k, py);
                if (c) {
                    pix[col * 8 + k] = static_cast<uint16_t>(base | c);
                    fixIdx[col * 8 + k] = static_cast<uint16_t>(base | c);
                }
            }
        }
    }
    const uint32_t *colours = s.shadow ? t.shadowed : t.colour;
    if (!m_paletteWrites.empty()) {
        for (int x = 0; x < kWidth; x++) {
            out[x] = colours[ShownAt(pix[x], 14 + x)];
        }
    } else {
        for (int x = 0; x < kWidth; x++) {
            out[x] = colours[pal[pix[x]]];
        }
    }
    // The layers by themselves (alpha 0xFF where the layer has a pixel), and the backdrop's colour
    const int row = line - kFirstLine;
    if (staged && widePicture.empty()) {
        for (int x = 0; x < kWidth; x++) {
            if (!fixIdx[x]) {
                OnStage(x + kMargin, row, buffer[x], out[x]);
            }
        }
    }
    if (!widePicture.empty()) {
        uint32_t *dst = widePicture.data() + row * kWideWidth;
        for (int i = 0; i < kWideWidth; ++i) {
            const int fixed = i - kMargin;
            if (fixed >= 8 && fixed < kWidth - 8 && (fixIdx[fixed] || (!stage.is && viewLeft == -kMargin && !strip.first && !shiftedScene && columns.empty()))) {
                dst[i] = out[fixed];
                continue;
            }
            if (const int edge = fixed < 8 ? 8 : kWidth - 9; fixEdges && (fixed < 8 || fixed >= kWidth - 8) && fixIdx[edge]) {
                dst[i] = out[edge];
                continue;
            }
            const int sx = viewLeft + i;
            const uint16_t c = m_scene[line & 1][sx & 511];
            if (staged && !(c && (c & 0x4000)) && OnStage(i, row, c, dst[i])) {
                continue;
            }
            if (!c && (sx < m_firstX[line & 1] || sx >= m_endX[line & 1])) {
                dst[i] = 0xff000000u;
                continue;
            }
            const int idx = c ? c & 4095 : 4095;
            dst[i] = colours[m_paletteWrites.empty() ? pal[idx] : ShownAt(idx, 14 + std::clamp(sx, 0, kWidth - 1))];
        }
    }
    if (stage.only && !widePicture.empty()) {
        // (what of the stage is in front of the fighters)
        stage.frontPicture.resize(static_cast<size_t>(kWideWidth) * kHeight);
        uint32_t *dst = stage.frontPicture.data() + row * kWideWidth;
        for (int i = 0; i < kWideWidth; i++) {
            const int sx = viewLeft + i;
            const uint16_t c = sx >= kSceneLeft && sx < kSceneRight ? m_stageBuffer[line & 1][sx & 511] : uint16_t{0};
            dst[i] = c ? colours[m_paletteWrites.empty() ? pal[c & 4095] : ShownAt(c & 4095, 14 + std::clamp(sx, 0, kWidth - 1))] | 0xFF000000u : 0;
        }
    }
    if (row >= 0 && row < kHeight && keepShown) {
        sceneFix.resize(static_cast<size_t>(kWidth) * kHeight);
        const bool late = !m_paletteWrites.empty();
        const auto colourOf = [&](int idx, int x) { return (late ? colours[ShownAt(idx, 14 + x)] : colours[pal[idx]]) | 0xFF000000u; };
        for (int x = 0; x < kWidth; x++) {
            sceneFix[static_cast<size_t>(row) * kWidth + x] = fixIdx[x] ? colourOf(fixIdx[x], x) : 0;
        }
        sceneBackdrop = colourOf(0xFFF, 0) & 0xFFFFFFu;
        // (its columns, and the colours if any changed since the line before)
        if (row == 0) {
            shown.columns.clear();
            shown.palettes.clear();
        }
        if (row == 0 || late || !m_coloursKept || m_bankKept != s.paletteBank) {
            shown.palettes.insert(shown.palettes.end(), pal, pal + 0x1000);
            m_coloursKept = true;
            m_bankKept = s.paletteBank;
        }
        const std::vector<Shown::Column> &columnsNow = m_lineColumns[line & 1];
        shown.lines[row] = {static_cast<uint32_t>(shown.columns.size()), static_cast<uint32_t>(columnsNow.size()),
                            static_cast<uint32_t>(shown.palettes.size() / 0x1000 - 1), viewLeft, s.shadow != 0};
        shown.columns.insert(shown.columns.end(), columnsNow.begin(), columnsNow.end());
    }
    if (row >= 0 && row < kHeight && spriteOwners.size() == static_cast<size_t>(kWidth) * kHeight) {
        std::memcpy(&spriteOwners[static_cast<size_t>(row) * kWidth], m_ownerBuffer[line & 1], kWidth * sizeof(uint16_t));
    }
}

// Another game's stage at a pixel of the wide picture, where the game has `c` (0: nothing but its own stage): false, the
// game's own is on show
bool NeoVideo::OnStage(int column, int row, uint16_t c, uint32_t &pixel) const {
    // (past its top, where that game's camera does not go as high: as in a mirror)
    const int down = row + stage.down;
    const size_t at = static_cast<size_t>(std::clamp(down < 0 ? -1 - down : down, 0, kHeight - 1)) * kWideWidth +
                      static_cast<size_t>(std::clamp(column + stage.across, 0, kWideWidth - 1));
    if (stage.front && !(c & 0x4000) && (stage.front[at] >> 24)) {
        pixel = stage.front[at];
    } else if (!c) {
        pixel = stage.behind[at] | 0xFF000000u;
    } else {
        return false;
    }
    if (s.shadow) { // (the game darkens its picture: the stage with it)
        pixel = 0xFF000000u | ((pixel >> 1) & 0x7F7F7Fu);
    }
    return true;
}

void NeoVideo::ShowParts(int line) {
    const size_t size = static_cast<size_t>(kWidth) * kHeight;
    const uint32_t *colours = s.shadow ? T().shadowed : T().colour;
    std::vector<uint32_t> *into[2] = {&parts.stage, &parts.model};
    parts.modelEntry.resize(size);
    for (int x = 0; x < kWidth; x++) {
        parts.modelEntry[static_cast<size_t>(line - kFirstLine) * kWidth + x] = m_partBuffer[line & 1][1][x] & 0xFFF;
    }
    for (int n = 0; n < 2; n++) {
        into[n]->resize(size);
        uint32_t *row = into[n]->data() + static_cast<size_t>(line - kFirstLine) * kWidth;
        for (int x = 0; x < kWidth; x++) {
            const uint16_t c = m_partBuffer[line & 1][n][x];
            row[x] = c || n == 0 ? colours[ShownAt(c ? c & 0xFFF : 0xFFF, 14 + x)] | 0xFF000000u : 0;
        }
    }
}

void NeoVideo::LineEnd(int line, uint32_t *picture, bool draw) {
    if (draw && line == kFirstLine && stage.ready) {
        stage.ready(stage.of);
    }
    if (draw && line >= kFirstLine && line < kFirstLine + kHeight) {
        ShowLine(line, &picture[(line - kFirstLine) * kWidth]);
        if (parts.on) {
            ShowParts(line);
            if (line == kFirstLine + kHeight - 1 && parts.made) {
                parts.made(parts.of, picture);
            }
        }
    }
    const int next = (line + 1) % kLines, after = (line + 2) % kLines;
    if (next >= kFirstLine && next < kFirstLine + kHeight) {
        if (widePicture.empty()) {
            DrawSprites<false>(next);
        } else {
            if (next == kFirstLine && beforeScene) {
                beforeScene(beforeSceneOf);
            }
            DrawSprites<true>(next);
        }
    }
    if (after >= kFirstLine && after < kFirstLine + kHeight) {
        FindSprites(after);
    }
}

void NeoVideo::FrameEnd() {
    // (the auto-animation counter, at the line counter's bit 8 rise, as the LSPC2 is (the MiSTer core's autoanim.v): an
    // 8-bit timer counting up, the count going on at 0xFF and the timer back to the speed's complement, so a speed of n
    // is n + 1 frames a step. It counts whether auto-animation is on or not (the mode's bit 3 keeps only the tiles from
    // it), and a watchdog reset leaves it be; a game that reads 3C0006 gets the count, KOF '97's random numbers among them)
    if (s.animTimer == 0xFF) {
        s.animTimer = static_cast<uint8_t>(~(s.mode >> 8));
        s.animCounter++;
    } else {
        s.animTimer++;
    }
}

void NeoVideo::Serialize(Archive &ar) {
    ar.Pod(s);
    if (!ar.Saving()) {
        m_writes.clear();
        m_paletteWrites.clear();
        m_repaintStale = true;
        m_lineStamp++;
        m_lastRegister = m_lastWrite = m_lastLine = -1;
    }
}

} // namespace neogecomp
