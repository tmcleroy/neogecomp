// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// The Neo Geo's video (the LSPC2 and the chips that draw for it): 64 K words of VRAM (the sprites' tile lists, the fix
// layer's map, the sprites' zoom, height and positions), two banks of 4,096 colours, the raster timer, and a picture
// made a line at a time as the chip makes it: the sprites of a line found two lines before it is shown, drawn into a
// line buffer the line before, and shown with the fix layer over them. VRAM and palette writes made during a line are
// kept with the pixel they land at, so each step reads VRAM as it was at that moment of the line.
//
// The line renderer, its timing and the raster timer are from vornoff's Neo Geo Launcher (MIT,
// https://github.com/vornoff/neogeo-launcher: src/video.c and src/main.c), measured there against a Verilator
// simulation of the MiSTer NeoGeo core's LSPC2 (transcribed from the die by Furrtek). The fix layer's banking is MAME's
// (src/mame/snk/neogeo_spr.cpp, BSD-3-Clause). See THIRD_PARTY_NOTICES.md.
//
// VRAM:  0000-6FFF  SCB1, the sprites' tiles (64 words a sprite)     7000-74FF  the fix layer's map (40 x 32)
//        8000       SCB2, zoom      8200  SCB3, y, sticky, height      8400  SCB4, x
#pragma once

#include <cstdint>
#include <cstring>
#include <vector>

namespace neogecomp {

class Archive;

class NeoVideo {
public:
    static constexpr int kWidth = 320, kHeight = 224;
    static constexpr int kLines = 264;     // a frame's lines
    static constexpr int kFirstLine = 16;  // the first line shown
    static constexpr int kBlankLine = kFirstLine + kHeight; // the vertical blank begins (its interrupt)
    static constexpr int kLinePixels = 384;
    static constexpr int kVblankReloadPixel = 271; // (the timer's reload at the blank, mode bit 6: its pixel in the first blank line)

    NeoVideo();

    // What the chip draws from (the set's: never changes after loading)
    const uint8_t *sprites = nullptr; // the C ROMs, pairs byte-interleaved: 128 bytes a 16 x 16 tile
    uint32_t spriteBytes = 0;
    const uint8_t *fix = nullptr;     // the cartridge's S ROM (8 x 8 tiles, 32 bytes each)
    uint32_t fixBytes = 0;
    const uint8_t *boardFix = nullptr; // the board's SFIX (128 KB), shown while the system says so (REG_BRDFIX)
    uint8_t zoomY[0x10000] = {};       // 000-lo.lo: each vertical zoom's line choice
    int fixBankType = 0;               // (a cartridge with more than 128 KB of S data: how it banks it; 0: none)

    // The chip's state (what a save state keeps)
    struct State {
        uint16_t vram[0x10000];
        uint16_t palette[2][0x1000];
        uint16_t vramAddress, vramModulo;
        uint16_t mode;                  // REG_LSPCMODE: animation speed, timer control
        uint8_t animCounter, animTimer;
        uint8_t paletteBank;            // 0 or 1
        uint8_t shadow;                 // the picture darkened (REG_SHADOW)
        uint8_t useBoardFix;            // the board's fix tiles (REG_BRDFIX), not the cartridge's
        uint8_t pad[3];
        uint32_t timerReload;
        int64_t timerCount;             // pixels from the start of the line until the timer expires
        int32_t line;                   // the line now (0..263)
        uint16_t active[4][97];         // the sprites found on each of the next lines (by line & 3), 0-terminated
        uint16_t lineBuffer[2][512];    // the drawn sprites' colours | 0x8000, by line & 1
    } s;

    // ---- the CPU's side (`pixel`: where in the line the write lands, from the 68000's time) ----
    uint16_t ReadRegister(uint32_t address, bool nextLine = false) const;
    // A register write; true if the timer's next expiry changed (the board's run of the line must stop to see it)
    bool WriteRegister(uint32_t address, uint16_t value, int pixel);
    uint16_t ReadPalette(uint32_t address) const {
        return s.palette[s.paletteBank][(address >> 1) & 0xFFF];
    }
    void WritePalette(uint32_t address, uint16_t value, uint16_t mask, int pixel);

    // ---- a line ----
    void LineBegin();
    // The end of line `line`: it shown (into `picture`, 320 x 224 32-bit pixels, red in the low byte), the next one's
    // sprites drawn, the sprites of the one after that found. `draw` false: nothing shown (a frame run unseen)
    void LineEnd(int line, uint32_t *picture, bool draw);
    void FrameEnd();
    // The interrupt acknowledge register's bits written this line (the board takes the interrupts)
    uint16_t acknowledged = 0;
    // The scene export's layers of the last picture shown, 320 x 224 (red in the low byte, alpha 0xFF where the layer
    // has a pixel): the sprites by themselves, and the fix layer; and the backdrop's colour (not state)
    std::vector<uint32_t> sceneSprites, sceneFix;
    uint32_t sceneBackdrop = 0;
    // The checks' map of the last picture shown, 320 x 224 when it is that size (empty: not kept): the sprite each pixel
    // is from, 0 where none is (the fix layer over it or not), so a fighter's own pixels can be found (tools/check_zoom_boxes.py)
    std::vector<uint16_t> spriteOwners;

    void Serialize(Archive &ar);
    static uint32_t Colour(uint16_t c);

private:
    struct Write {
        uint16_t address, old;
        int pixel;
    };
    struct PaletteWrite {
        uint16_t index, old;
        uint8_t bank;
        int pixel;
    };
    std::vector<Write> m_writes;
    std::vector<PaletteWrite> m_paletteWrites;
    std::vector<uint32_t> m_stamp;
    uint32_t m_paletteStamp[2][0x1000] = {};
    uint32_t m_lineStamp = 1;
    uint16_t m_ownerBuffer[2][512] = {}; // (spriteOwners kept: the sprite each pixel of the line buffers is from; not state)
    // (a long write is two word writes: the first's time put right when the second comes, as the bus has them)
    int m_lastRegister = -1, m_lastPixel = 0, m_lastWrite = -1, m_lastLine = -1;

    uint16_t VramAt(uint16_t address, int pixel) const;
    uint16_t PaletteAt(int bank, int index, int pixel) const;
    int LogVram(uint16_t address, int pixel);
    static int Lands(uint16_t address, int pixel);
    void FindSprites(int line);
    void DrawSprites(int line);
    void ShowLine(int line, uint32_t *out);
};

} // namespace neogecomp
