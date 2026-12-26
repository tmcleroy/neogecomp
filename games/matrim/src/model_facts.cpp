// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// Power Instinct Matrimelee: its facts for the model viewer (runtime/noise_model.h). Read from the game's own program.
#include "model_facts.h"

#include "../../../runtime/noise_model.h"

namespace neogecomp::matrim {

namespace {
    using namespace noise;

    // Each character's number in the table of tables at 200000, 8 bytes a character (01F94C, for the block's long at 4C)
    constexpr uint32_t kNumbers = 0x01F95A, kTables = 0x100000;
    // Each side's choice: its character, and FF once it is made (012C80); the stage, from then on, taken as the fight is
    // made (00A26C, 00B9AA)
    constexpr uint32_t kPick1 = 0x10B81E, kPick2 = 0x10B84E, kPicked = 0x0E, kStage = 0x10B134;

    constexpr uint32_t kReferee = 0x1034BA, kTime = 0x58;

    uint32_t Table(const Board &b, int character) {
        const uint32_t number = engine::RomWord(b, kNumbers + 8 * static_cast<uint32_t>(character));
        return engine::RomPlace(b, engine::RomPlace(b, kTables + 4 * number));
    }
    // (not drawn, 0047E2; not pushing, 07AE54, and not hit, 079DBC and 07A166, by the marks these are copied from as the
    // fight looks at them, 0796B0)
    void HideOne(Board &b, uint32_t at) {
        SetByte(b, at + 0x157, Byte(b, at + 0x157) | 0x08);
        SetByte(b, at + 0x14C, Byte(b, at + 0x14C) | 0x10);
        SetByte(b, at + 0x14D, Byte(b, at + 0x14D) & ~0x01);
        SetByte(b, at + 0x14E, Byte(b, at + 0x14E) & ~0x80);
        SetByte(b, at + 0x150, Byte(b, at + 0x150) | 0x04);
    }
    // The second fighter, and the referee, who squats behind them and is a block as theirs (what can be hit is looked for in
    // his too: 079DA2)
    void Hide(Board &b, uint32_t at) {
        HideOne(b, at);
        HideOne(b, kReferee);
        SetWord(b, kReferee + kTime, 4);
    }
} // namespace

const model::Description &Model() {
    static const model::Description d = [] {
        Places p;
        p.player1 = 0x102F56;
        p.player2 = 0x102D8A;
        p.x = 0x18;
        p.height = 0x1C;
        p.facing = 0x5B;
        p.picture = 0x46;
        p.time = kTime;
        p.left = 0x10B142;
        p.top = 0x10B146;
        p.stageWidth = 0x10B136;
        p.stageHeight = 0x10B138;
        // (their routines at 005A8C)
        p.lengths = {4, 4, 2, 2, 2, 2, 28, 4, 4, 6, 6, 6, 14, 6, 6, 6, 14, 10, 10, 2, 2, 2, 4, 2, 2,
                     2, 6, 18, 4, 20, 2, 4, 2, 4, 4, 2, 4, 2, 2, 2, 4, 4, 4, 4, 2, 8, 2, 2, 4, 2};
        p.withOther = 26;
        p.another = 48;
        p.table = Table;
        p.speed = 0x24;
        p.hide = Hide;
        model::Description m = Describe(p);
        m.characters = {"Reiji", "Keith", "Chinnen", "Saizo", "White", "Anny", "Clara", "Kanji", "Poochy", "Tane",
                        "Ume", "Olof", "Buntaro", "Shintaro", "Hikaru", "Sissy", "Jones", "Lynn", "Elias", "Jimmy"};
        m.stages = {"Sale at the supermarket", "Arena, the swing", "Night club", "Haunted wood", "Arena, the dinner", "Arena, the wooden stage",
                    "Arena, the chessboard", "Arena, the boards", "Arena, the band", "Arena, the neon angels", "Bare corridor",
                    "Dressing room", "Dressing room, the totem", "Dressing room, the screen"};
        m.choose = [](Board &b, int character, int stage) {
            if (Byte(b, kPick1 + kPicked) == 0xFF && Byte(b, kPick2 + kPicked) == 0xFF) {
                SetWord(b, kPick1, static_cast<uint16_t>(character));
                SetWord(b, kStage, static_cast<uint16_t>(stage));
            }
        };
        m.ready = [](const Board &b) { return Word(b, 0x108210) == 0x07 && (Word(b, 0x108212) & 0xFFFF) == 0x889A; };
        // (50 to 5E are player 1's and 60 to 6E player 2's; 5F and 6F the faces beside the bars, which are of the fix layer)
        m.kind = [](uint8_t palette) {
            const bool second = palette >= 0x60 && palette < 0x70;
            return palette == 0x5F || second ? NeoVideo::Parts::Neither
                   : palette >= 0x50 && palette < 0x60 ? NeoVideo::Parts::Model : NeoVideo::Parts::Stage;
        };
        return m;
    }();
    return d;
}

// The characters' colours: a list each (its number at 1FA32, the lists' longs at the program's second bank's first long): how
// many palettes, and for each its place in the sixteen, 10 more a colour, and fifteen colours of 5 bits a channel, which
// the loader (006E08) turns into the board's by the table at 936DC. They go to 50 on for player 1 and 60 on for player 2.
const colours::Description &Colours() {
    static const colours::Description d = [] {
        static constexpr uint32_t kLists = 0x01FA32, kWords = 0x0936DC, kBlocks[2] = {0x102F56, 0x102D8A};
        colours::Description c;
        c.sets = {"A", "B", "C", "D"};
        c.palette = [](const Board &b, int character, int set, int row, uint16_t out[]) {
            const uint32_t number = engine::RomWord(b, kLists + 2 * static_cast<uint32_t>(character));
            uint32_t at = engine::RomPlace(b, engine::RomPlace(b, kTables) + 4 * number);
            const uint32_t count = engine::RomWord(b, at), wanted = static_cast<uint32_t>(16 * set + row);
            at += 2;
            for (uint32_t n = 0; n < count; n++, at += 32) {
                if (engine::RomWord(b, at) == wanted) {
                    out[0] = 0;
                    for (uint32_t i = 1; i < 16; i++) {
                        // (its index is signed: the upper half is before the table)
                        const auto place = static_cast<int16_t>(2 * engine::RomWord(b, at + 2 * i));
                        out[i] = static_cast<uint16_t>(engine::RomWord(b, kWords + static_cast<uint32_t>(place)));
                    }
                    return true;
                }
            }
            return false;
        };
        c.loaded = [](const Board &b, int side, int &character, int &set) {
            character = Word(b, kBlocks[side] + 0xB2);
            set = Word(b, kBlocks[side] + 0xB4);
            return character >= 0 && character < static_cast<int>(Model().characters.size()) && set >= 0 && set < 4;
        };
        c.firstPalette[0] = 0x50;
        c.firstPalette[1] = 0x60;
        c.rows = 0x7FFF; // (the last is the face by the bar)
        c.parts = [](const Board &b, int character) {
            return colours::PartsOf(Model(), Colours().rows, b, character, [](const Board &board, int who, uint32_t frame, colours::Tiles &tiles) {
                const uint32_t numbers = kNumbers + 8 * static_cast<uint32_t>(who);
                engine::CountTiles(board, 0x100000 * (engine::RomWord(board, numbers + 2) + 1), 4 * engine::RomWord(board, numbers + 4),
                                   engine::PictureOf(board, who, frame).number, tiles);
            });
        };
        return c;
    }();
    return d;
}

} // namespace neogecomp::matrim
