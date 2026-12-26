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
    // For the scene export (port/scene_split.h), kept only while a scene is being taken or a clip recorded (keepShown), so
    // that nothing of it is done as a game is played; not state. The fix layer of the last picture shown, 320 x 224 (red in
    // the low byte, alpha 0xFF where it has a pixel), and the backdrop's colour
    std::vector<uint32_t> sceneFix;
    bool keepShown = false;
    uint32_t sceneBackdrop = 0;
    // What the last picture shown was drawn from, for the scene export to take its sprites apart (port/scene_split.h): each
    // line's columns of sprites, in the order they were drawn, and the colours they were shown in (not state)
    struct Shown {
        struct Column {
            uint32_t tile;
            uint16_t sprite, head; // (its number, and the first of the chain it is in)
            int16_t x, wideX;      // on the board (0 to 511), and in the wide picture's scene; kNowhere: not there
            uint8_t zoom, row, palette, flip;
        };
        static constexpr int16_t kNowhere = -0x4000;
        struct Line {
            uint32_t first = 0, count = 0;
            uint32_t colours = 0; // (which of `palettes`)
            int viewLeft = 0;     // (the wide picture's first pixel in the scene)
            bool shadow = false;
        };
        Line lines[kHeight];
        std::vector<Column> columns;
        std::vector<uint16_t> palettes; // (0x1000 colours each)
    } shown;
    // A column's 16 pixels or fewer as they are shown from its left, each a colour of its palette (0: nothing); how many
    int ColumnPens(const Shown::Column &c, uint8_t (&pens)[16]) const;
    // Entry `colour` of a palette as a line of the picture showed it (red in the low byte, no alpha)
    uint32_t ShownColour(const Shown::Line &line, int palette, int colour) const;
    // The checks' map of the last picture shown, 320 x 224 when it is that size (empty: not kept): the sprite each pixel
    // is from, 0 where none is (the fix layer over it or not), so a fighter's own pixels can be found (tools/check_zoom_boxes.py)
    std::vector<uint16_t> spriteOwners;

    // The picture's sprites taken apart as it is made, for the model viewer (runtime/model.h; not state): what each one is
    // is asked by its palette, and each part kept, 320 x 224 (red in the low byte, alpha 0xFF where a sprite has a pixel).
    // The fix layer is in none of them. The board's own picture is made as ever; `made` is then called with it, to be
    // drawn over
    struct Parts {
        enum Kind : uint8_t { Stage, Model, Neither };
        bool on = false;
        Kind (*kind)(uint8_t palette) = nullptr;
        void (*made)(void *of, uint32_t *picture) = nullptr;
        void *of = nullptr;
        std::vector<uint32_t> stage, model; // (stage: the backdrop's colour where no sprite is)
        std::vector<uint16_t> modelEntry;   // (the model's pixels' palette entries, 0 where it has none)
    } parts;
    // The player's own colours for some palettes (runtime/colours.h; not state): put in as the picture is drawn, so the
    // board's palettes, what is saved of them and what an online match compares are the game's own. `game` is what the
    // game loads the palette with and `own` what is shown for it; while the game fades or flashes the palette, the same is
    // done to the player's colours (Repaint)
    struct Recolour {
        struct Palette {
            uint8_t palette;
            uint16_t game[16], own[16];
        };
        std::vector<Palette> palettes;
        // Called as a picture's first line is about to be shown, to put `palettes` right (none: no colours but the game's)
        void (*ready)(void *of, Recolour &recolour) = nullptr;
        void *of = nullptr;
    } recolour;
    // A palette as the game shows it now (`now`), in the player's colours: false, it is no shade of `game` (another palette
    // altogether, which stays as it is)
    static bool Repaint(const uint16_t game[16], const uint16_t own[16], const uint16_t now[16], uint16_t out[16]);
    // A fight on another game's stage (runtime/guest.h; not state). That game's board draws nothing but its stage (`only`):
    // the sprites that are not are left out, the fix layer too. The game's own board draws all but its stage (`behind`):
    // where nothing else is, the picture shows `behind`'s, the wide picture of that board (kWideWidth x kHeight), and over
    // the fighters what of that stage is in front of them (`front`: alpha 0xFF where there is something). The board's own
    // line buffers have every sprite as ever.
    struct Stage {
        bool (*is)(int sprite, uint8_t palette) = nullptr; // whether a sprite is the game's stage (none: all as ever)
        bool only = false;
        const uint32_t *behind = nullptr, *front = nullptr;
        int across = 0, down = 0; // (the place in `behind` of the wide picture's first pixel)
        bool (*panel)(int sprite, uint8_t palette) = nullptr; // (its sprites that are over the stage's front: the life bars)
        // `only`: the sprites from this one on are in front of the fighters, drawn into frontPicture and not the picture
        int frontFrom = 0;
        std::vector<uint32_t> frontPicture;
        // Called as the picture's first line is about to be shown: `behind` and the rest are to be right by then
        void (*ready)(void *of) = nullptr;
        void *of = nullptr;
    } stage;
    // Optional presentation data. Never part of the board's saved line buffers.
    static constexpr int kWideWidth = 406, kMargin = (kWideWidth - kWidth) / 2;
    struct StageStrip {
        int first = 0, last = 0; // inclusive range of the stage's columns in SCB1
        int fixedFrom = 381;     // screen-relative sprites (portraits)
        int turn = 0;            // the stage goes round after so many columns (0: it ends)
    };
    StageStrip strip;
    // Optional presentation offsets for individual sprite chains, indexed by
    // their first sprite. The original line buffer always uses hardware X.
    int sceneOffset[381] = {};
    bool shiftedScene = false;
    // A game can turn off a whole layer or its outer columns in SCB3 even
    // though the tiles in SCB1 and the layer placement are still available.
    struct StageLayer {
        int first, count, x, y, rows, scaleX, scaleY;
        bool repeat = false; // drawn even where a column is on the screen: the scenery goes round
        bool follows = false; // its X is that of its columns on the screen as the board has it now (each with an X of its own or
                              // chained to the first): `x` is a frame old where a game moves its planes in the blanking
    };
    std::vector<StageLayer> layers;
    int viewLeft = -kMargin; // source X of the first pixel; FIX stays screen-relative
    bool fixEdges = false; // a solid fix pixel at the edge of the board's picture (a bar behind the scores) goes on to the wide one's
    struct ExtraColumn {
        int anchor, x; // inherit vertical placement, zoom and priority from this sprite
        uint16_t words[64];
    };
    std::vector<ExtraColumn> extra;
    // A stage whose columns go round the hardware's 512 pixels, its next ones written just before the board shows them: in
    // the wide picture such a sprite is drawn at `x` instead of its own place, with `words` for its tiles where `given`
    struct PlacedColumn {
        int sprite, x;
        bool given;
        uint16_t words[64];
    };
    std::vector<PlacedColumn> placed;
    // Columns of scenery the board does not show, as sprites of full size, in the order of their numbers
    struct StageColumn {
        int sprite, x, y, rows;
        uint16_t words[64];
    };
    std::vector<StageColumn> columns;
    // Where the view goes when the scenery may end past either of the board's edges: the middle, or as far from it as keeps
    // what is empty out of sight, a few pixels a frame. Told from the last frame drawn wide: `least` empty lines are no end yet
    int SettledView(int least = 60);
    // Sprites (a first and a count) making one chain as long as the hardware's 512 pixels around: drawn once more before
    // itself, where the board's X goes round
    int ringFirst = 0, ringCount = 0;
    std::vector<uint32_t> widePicture;
    int settledView = kNoView; // (not state: only the picture's)
    static constexpr int kNoView = 1 << 20;
    uint16_t emptyLines[512] = {}; // of the last wide frame, by the scene's X & 511
    // Called as the wide picture's first line is about to be drawn: the scenery above made from the sprites as they are
    // shown, the game done changing them
    void (*beforeScene)(void *) = nullptr;
    void *beforeSceneOf = nullptr;
    void Wide(bool on);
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
    // (stage: the line buffers without the stage, the board's and the wide one's; or, `only`, the stage's front. Bit 14: the
    // panel's. Not state)
    uint16_t m_stageBuffer[2][512] = {};
    bool OnStage(int column, int row, uint16_t c, uint32_t &pixel) const;
    uint16_t m_partBuffer[2][2][512] = {}; // (parts on: the line buffers' stage and model; not state)
    void ShowParts(int line);
    std::vector<Shown::Column> m_lineColumns[2]; // (the line buffers' columns, for `shown`; not state)
    bool m_coloursKept = false;                  // (the colours as they are now are the last of shown.palettes)
    uint8_t m_bankKept = 0;
    uint16_t m_ownerBuffer[2][512] = {}; // (spriteOwners kept: the sprite each pixel of the line buffers is from; not state)
    // (a long write is two word writes: the first's time put right when the second comes, as the bus has them)
    int m_lastRegister = -1, m_lastPixel = 0, m_lastWrite = -1, m_lastLine = -1;

    std::vector<uint16_t> m_repainted; // (recolour: the bank shown with the player's colours in it; empty: the board's)
    bool m_repaintedPalette[0x100] = {}, m_repaintStale = true;
    uint8_t m_repaintedBank = 0;
    void MakeRepainted(bool first);
    uint16_t ShownAt(int index, int pixel) const {
        return !m_repainted.empty() && m_repaintedPalette[index >> 4] ? m_repainted[static_cast<size_t>(index)] : PaletteAt(s.paletteBank, index, pixel);
    }
    uint16_t VramAt(uint16_t address, int pixel) const;
    uint16_t PaletteAt(int bank, int index, int pixel) const;
    int LogVram(uint16_t address, int pixel);
    static int Lands(uint16_t address, int pixel);
    void FindSprites(int line);
    // The 512-pixel line buffer leaves 96 spare pixels on either side of 320.
    static constexpr int kSceneLeft = (kWidth - 512) / 2, kSceneRight = kSceneLeft + 512;
    uint16_t m_scene[2][512] = {};
    int m_firstX[2] = {}, m_endX[2] = {};
    template<bool Wide> void DrawSprites(int line);
    void ShowLine(int line, uint32_t *out);
};

} // namespace neogecomp
