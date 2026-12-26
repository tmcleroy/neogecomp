// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
//
// The model viewer (runtime/model.h) of Samurai Shodown III, IV, V and V Special: how their engine keeps an animation, read
// from the games' own programs (IV's step routine, 017AE, and what it calls). A game gives a SamshoModel, its own
// addresses.
//
// Everything in a round is an object, a block of 100 from 100000 (a4), its first long the routine that is run each frame;
// its name at +10, whose it is at +1C (1 and 2 the players' own, 21 and 22 what belongs to them), its character at +1E, the
// state it is in at +20 and the state it is to go to at +FE. The animation asked for is at +22, begun as bit 0 of +0E is
// set: the frame's place in the ROMs is then at +4E (its first byte the bank's), and once shown the next one's; its time so
// far is at +52, its own at +54 (0: it stays), the byte it began with at +58. (III has every field from +2E on 0A lower.) While bit 4 of +0E is set a frame's own
// movement is gone past, and bit 6 of +0F keeps its sound off.
//
// A character's animations are a list in its bank. III and IV give each number a word in the program first, the animation's place
// in the list and which of the character's two lists it is in; in V the number is the place. A frame: a byte (bit 0 the
// last one, bit 1 back to the first after it, bits 2 and 3 a second and a third picture), the time, a word for each
// picture, a word that says where it is drawn for each, a word for the boxes (3 bits their number, 6 bytes each, none if
// bit 4 is set; bit 3: a sound's word after them), then the movement, as long as its kind (the low 5 bits of the word
// before the boxes') says in a table of bytes.
#pragma once

#include "one_game.h"
#include "colour_parts.h"
#include "fight.h"
#include "model.h"

#include <algorithm>
#include <vector>

namespace neogecomp::fight {
inline namespace NEOGECOMP_ONE_GAME {

struct SamshoModel {
    bool third = false;       // III: its fields' places, its lists by the words alone, its pictures in the second bank
    uint32_t words = 0;       // III, IV: the characters' tables of a word for each number, a long each, in the program
    uint32_t places = 0;      // a byte for each character: IV its first list's number, V its bank (III: where list 0 is, in the program)
    uint32_t movements = 0;   // the bytes a frame's movement takes, by its kind
    int numbers = 0x800;      // the numbers a character has
    uint32_t blank = 0x10000; // the picture that is nothing but empty tiles
    std::vector<uint8_t> people, stages; // the characters' and the stages' numbers in the game (none: 0 on)
    // The routines an object's block begins with the address of: a fighter's as it stands, its shadow's, one that steps the
    // animation and has the object drawn and nothing else, and an `rts`
    uint32_t stand = 0, shadow = 0, step = 0, nothing = 0;
    uint8_t shadowPalette = 0x20, otherShadows = 0xFF; // (III has another where the floor is water)
    uint32_t blocks = 0;                 // the fighters' blocks, a long each
    uint32_t characters = 0, stage = 0;  // each side's character (FF until chosen), and the stage's word
    uint32_t cameraLeft = 0, cameraY = 0, cameraMiddle = 0; // (the middle: what the camera is moved by, 0A5F2; III: none)
    uint32_t clock = 0;       // the round's, and what it is at until the fighters may move
    int clockFull = 0x6000;
    // (III: whether both sides have chosen, and which bits of a side's choice are its character)
    bool (*chosen)(const Board &b) = nullptr;
    uint8_t characterBits = 0xFF;
};

// (the game's: one a program)
inline SamshoModel &TheSamshoModel() {
    static SamshoModel k;
    return k;
}

namespace samsho_model {
    constexpr int kMost = 0x100;     // (frames of an animation looked at)
    constexpr int kMiddle = 320;     // (of a stage)

    inline uint32_t RomByte(const Board &b, uint32_t place) {
        return place < b.program.size() ? b.program[place] : 0;
    }
    inline uint32_t RomWord(const Board &b, uint32_t place) {
        return RomByte(b, place) << 8 | RomByte(b, place + 1);
    }
    inline uint32_t RomLong(const Board &b, uint32_t place) {
        return RomWord(b, place) << 16 | RomWord(b, place + 2);
    }
    inline uint32_t Long(const Board &b, uint32_t at) {
        return static_cast<uint32_t>(Word(b, at) & 0xFFFF) << 16 | static_cast<uint32_t>(Word(b, at + 2) & 0xFFFF);
    }
    inline void SetLong(Board &b, uint32_t at, uint32_t value) {
        SetWord(b, at, static_cast<uint16_t>(value >> 16));
        SetWord(b, at + 2, static_cast<uint16_t>(value));
    }
    inline uint32_t Block(const Board &b, int player) {
        return Long(b, TheSamshoModel().blocks + 4 * static_cast<uint32_t>(player));
    }

    // A field of the block by its place in IV's
    inline uint32_t Field(uint32_t at) {
        return TheSamshoModel().third ? at - 0x0A : at;
    }

    inline uint32_t NumberOf(const std::vector<uint8_t> &numbers, int which) {
        return numbers.empty() ? static_cast<uint32_t>(which) : numbers[static_cast<size_t>(which)];
    }

    // Where animation `number` of a character begins in the program ROMs (0: none)
    inline uint32_t Find(const Board &b, int character, int number) {
        const SamshoModel &k = TheSamshoModel();
        const uint32_t c = NumberOf(k.people, character), n = static_cast<uint32_t>(number);
        if (k.third) { // (III's 129D8; a character's words end where the next's begin)
            const uint32_t words = RomLong(b, k.words + 4 * c);
            if (words + 2 * n >= RomLong(b, k.words + 4 * c + 4)) {
                return 0;
            }
            const uint32_t word = RomWord(b, words + 2 * n), which = word >> 11;
            const uint32_t from = which ? 0x100000 + (RomLong(b, 0x100000 + 4 * which) & 0xFFFFF) : k.places + RomLong(b, k.places);
            const uint32_t place = word & 0x7FF;
            return place && place < RomWord(b, from) ? from + 2 * RomWord(b, from + 2 * place) : 0;
        }
        if (k.words) { // (01AA0)
            const uint32_t word = RomWord(b, RomLong(b, k.words + 4 * c) + 2 * n);
            const uint32_t bank = word & 0x8000 ? 0x300000 : 0x200000;
            const uint32_t list = bank + (RomLong(b, bank + 4 * (RomByte(b, k.places + c) + (word >> 14 & 1))) & 0xFFFFF);
            const uint32_t place = word & 0x7FF;
            return place && place < RomWord(b, list) ? list + 2 * RomWord(b, list + 2 * place) : 0;
        }
        // (02DD8; its first animation begins where the list's longs end)
        const uint32_t bank = 0x200000 + (RomByte(b, k.places + c) & 3) * 0x100000;
        const uint32_t list = bank + (RomLong(b, bank + 4 * c) & 0xFFFFF);
        uint32_t end = 0x100000;
        for (uint32_t i = 0; i <= n; i++) {
            if (4 * i >= end) {
                return 0;
            }
            const uint32_t to = RomLong(b, list + 4 * i);
            end = std::min(end, to ? to : end);
        }
        const uint32_t to = RomLong(b, list + 4 * n);
        return to && to < 0x100000 && list + to < bank + 0x100000 ? list + to : 0;
    }

    // (a group of pictures: its long is from 200000 on, back into the program below 100000 for some: 01DFE to 01E22)
    // (III's are in the second bank, from 215000 on: 12C10)
    inline uint32_t PictureAt(const Board &b, uint32_t group) {
        const uint32_t start = TheSamshoModel().third ? 0x215000 : 0x200000, bank = TheSamshoModel().third ? 0x200000 : 0x100000;
        const uint32_t at = (start + (RomLong(b, bank + (start & 0xFFFFF) + 4 * group) & 0xFFFFFE)) & 0xFFFFFF;
        return at < 0x100000 ? at : bank + (at & 0xFFFFF);
    }
    // The palette of a picture's first tile (FF: a shape that draws nothing). A picture's long: its shape in the top four
    // bits, its rows less one in bits 24 to 27, its columns less one in 19 to 23, its data's place in the rest. The data:
    // a tile's number and its attributes, whose high byte is the palette, and what follows by the shape (03B84); some
    // shapes have first the bits of the rows that are not empty, a byte a column or a word a column
    inline uint32_t PaletteOf(const Board &b, uint32_t picture, uint32_t data) {
        const uint32_t shape = picture >> 28, columns = (picture >> 19 & 31) + 1;
        switch (shape) {
            case 5: case 8: case 11: data += (columns + 1) & ~1u; break;
            case 6: case 9: case 12: data += 2 * columns; break;
            case 13: case 14: case 15: return 0xFF;
        }
        return RomByte(b, data + (picture & 0x7FFFF) + 2);
    }
    struct Frame {
        uint32_t next = 0; // the one after it
        int time = 0;      // how long it is shown (0: it stays)
        bool over = false, picture = false, drawn = false;
    };
    inline Frame Read(const Board &b, uint32_t at) {
        Frame f;
        const uint32_t head = RomByte(b, at);
        const uint32_t more = (head >> 2 & 1) + (head >> 3 & 1);
        f.time = static_cast<int>(RomByte(b, at + 1));
        f.over = (head & 3) != 0 || f.time == 0;
        // (a picture: its group and its place there, in the first bank: 01DB4 to 01E64)
        f.picture = true;
        // (its top, in twos of lines up from the floor, is under the screen's edge, 16 lines below that: not drawn, 0338C, and
        // in III nor are the others if the first one's is)
        const auto below = [&](uint32_t n) {
            return static_cast<int8_t>(RomByte(b, at + 5 + 2 * more + 2 * n)) <= -8;
        };
        for (uint32_t n = 0; n <= more; n++) {
            const uint32_t word = RomWord(b, at + 2 + 2 * n), groups = TheSamshoModel().third ? 16 : 32, each = 0x10000 / groups;
            const uint32_t place = PictureAt(b, word / each) + 4 * (word % each), end = PictureAt(b, word / each + groups);
            if (place >= end) {
                f.picture = f.picture && n > 0;
            } else {
                // (a fighter's own palettes: not everyone's sparks, a blank, a shadow nor a pool on the floor)
                const uint32_t palette = PaletteOf(b, RomLong(b, place), end);
                f.drawn |= !below(n) && !(TheSamshoModel().third && below(0)) && word != TheSamshoModel().blank && palette >= 0x80 && palette < 0xA0;
            }
        }
        const uint32_t kind = RomWord(b, at + 6 + 4 * more) & 0x1F, boxes = RomWord(b, at + 8 + 4 * more);
        f.next = at + 10 + 4 * more + (boxes & 0x10 ? 0 : 6 * (boxes & 7)) + (boxes & 8 ? 2 : 0) + RomByte(b, TheSamshoModel().movements + kind);
        return f;
    }

    // A frame's tiles by palette, for the colour editor (colour_parts.h)
    inline void CountTiles(const Board &b, int, uint32_t frame, colours::Tiles &tiles) {
        const uint32_t head = RomByte(b, frame), groups = TheSamshoModel().third ? 16 : 32, each = 0x10000 / groups;
        for (uint32_t n = 0; n <= (head >> 2 & 1) + (head >> 3 & 1); n++) {
            const uint32_t word = RomWord(b, frame + 2 + 2 * n);
            const uint32_t place = PictureAt(b, word / each) + 4 * (word % each), end = PictureAt(b, word / each + groups);
            if (place < end && word != TheSamshoModel().blank) {
                const uint32_t picture = RomLong(b, place), palette = PaletteOf(b, picture, end);
                if (palette >= 0x80 && palette < 0xA0) {
                    tiles[palette - 0x80] += static_cast<int>(((picture >> 19 & 31) + 1) * ((picture >> 24 & 15) + 1));
                }
            }
        }
    }

    // (which numbers are animations of their own, found once a character: several numbers are the same one, one has
    // nothing of the fighter's in any frame, or its frames' pictures are not there)
    inline uint32_t AnimationAt(const Board &b, int character, int list, int index) {
        static std::vector<uint32_t> found[64];
        std::vector<uint32_t> &all = found[character & 63];
        if (all.empty()) {
            all.resize(static_cast<size_t>(TheSamshoModel().numbers));
            std::vector<uint32_t> seen;
            for (int number = 0; number < TheSamshoModel().numbers; number++) {
                const uint32_t first = Find(b, character, number);
                if (!first || std::find(seen.begin(), seen.end(), first) != seen.end()) {
                    continue;
                }
                seen.push_back(first);
                bool drawn = false;
                uint32_t at = first;
                for (int n = 0; n < kMost; n++) {
                    const Frame f = Read(b, at);
                    if (!f.picture) {
                        break;
                    }
                    drawn |= f.drawn;
                    if (f.over) {
                        all[static_cast<size_t>(number)] = drawn ? first : 0;
                        break;
                    }
                    at = f.next;
                }
            }
        }
        const size_t number = static_cast<size_t>(list * 256 + index);
        return number < all.size() ? all[number] : 0;
    }
    inline int FrameTime(const Board &b, int, uint32_t frame) {
        const int time = Read(b, frame).time;
        return time ? time : 60;
    }
    inline uint32_t NextFrame(const Board &b, int, uint32_t frame) {
        const Frame f = Read(b, frame);
        return f.over ? 0 : f.next;
    }

    // The frame put in the block as the one that comes next, its time come: the step routine takes it and has it drawn,
    // each frame again. Back to standing: the fighter's own routine, asked to go to state 0
    inline void ShowFrame(Board &b, int, uint32_t frame) {
        const SamshoModel &k = TheSamshoModel();
        const uint32_t at = Block(b, 0);
        for (uint32_t speed : {0x3Eu, 0x42u, 0x46u, 0x90u, 0x94u}) {
            SetLong(b, at + Field(speed), 0);
        }
        SetLong(b, at + Field(0x32), 0); // (on the ground)
        SetWord(b, at + 0x22, 0);
        const uint8_t flags = Byte(b, at + 0x0E) & ~0x1F, more = Byte(b, at + 0x0F) & ~0x40;
        if (!frame) {
            SetLong(b, at, k.stand);
            SetWord(b, at + 0xFE, 0);
            SetByte(b, at + 0x0E, flags | 1);
            SetByte(b, at + 0x0F, more);
            return;
        }
        SetLong(b, at, k.step);
        SetWord(b, at + 0xFE, 0xFFFF);
        SetWord(b, at + Field(0x4A), 0);
        const uint32_t bank = k.third ? 0 : (frame >> 20) - 2;
        SetLong(b, at + Field(0x4E), frame < 0x100000 ? frame : 0x200000u | (frame & 0xFFFFF) | (k.words ? bank << 30 : bank << 24));
        SetWord(b, at + Field(0x52), 0xFE00);
        SetByte(b, at + Field(0x58), 0);
        SetByte(b, at + 0x0E, flags | 0x10);
        SetByte(b, at + 0x0F, more | 0x40);
        SetByte(b, at + 0x0D, Byte(b, at + 0x0D) & ~1);
        SetByte(b, at + Field(0x5A), 0); // (no shadow the size of the last one's: 02C816)
    }

    // What goes with the first fighter (its animal, its crystal: 81 on the end of whose it is, A1 its shadow) as it stands
    // or is played, not in an animation shown by itself, nor its shadow where the fighter has none: the object's routine
    // kept here meanwhile
    inline void KeepCompanions(Board &b, bool everything, bool shadows) {
        static uint32_t routines[0x80];
        const SamshoModel &k = TheSamshoModel();
        for (uint32_t n = 2; n < 0x80; n++) {
            const uint32_t at = 0x100000 + 0x100 * n, side = Word(b, at + 0x1C) & 0xFFFF;
            const bool companion = Byte(b, at + 0x10) != 0 && (side == 0x81 || side == 0xA1);
            const bool away = everything || (shadows && side == 0xA1);
            const uint32_t now = Long(b, at);
            if (companion && away && now != k.nothing) {
                routines[n] = now;
                SetLong(b, at, k.nothing);
            } else if (companion && !away && now == k.nothing && routines[n]) {
                SetLong(b, at, routines[n]);
            }
        }
    }

    // The second fighter beside the first (the camera is between the two), neither drawn, stepped nor touched, and nothing
    // of its own; the first one's shadow, or none
    inline void Keep(Board &b, bool shadow) {
        const SamshoModel &k = TheSamshoModel();
        const uint32_t one = Block(b, 0), two = Block(b, 1);
        SetLong(b, two, k.nothing);
        SetWord(b, two + Field(0x2E), static_cast<uint16_t>(Word(b, one + Field(0x2E)) + 2));
        SetLong(b, two + Field(0x32), 0);
        KeepCompanions(b, Long(b, one) == k.step, !shadow);
        for (uint32_t at = 0x100200; at < 0x108000; at += 0x100) {
            const uint32_t routine = Long(b, at);
            if (Long(b, at + 0x10) == 0x53484144u && (Word(b, at + 0x1C) & 0x80) == 0 &&
                (routine == k.shadow || routine == k.nothing)) { // "SHAD"
                SetLong(b, at, shadow && Word(b, at + 0x1C) == 0x21 ? k.shadow : k.nothing);
            }
        }
    }
} // namespace samsho_model

// (an object's routine that is the viewer's own, for Facts::fighting)
inline bool SamshoViewerRoutine(uint32_t routine) {
    return routine == TheSamshoModel().step || routine == TheSamshoModel().nothing;
}

inline model::Description SamshoDescription(const SamshoModel &game, std::vector<const char *> characters, std::vector<const char *> stages) {
    using namespace samsho_model;
    TheSamshoModel() = game;
    model::Description m;
    m.characters = std::move(characters);
    m.stages = std::move(stages);
    m.lists = (game.numbers + 255) / 256;
    // (once both sides have chosen: the select screen's own pictures follow the cursors until then)
    m.choose = [](Board &b, int character, int stage) {
        const SamshoModel &k = TheSamshoModel();
        if (k.chosen ? k.chosen(b) : Byte(b, k.characters) != 0xFF && Byte(b, k.characters + 1) != 0xFF) {
            SetByte(b, k.characters, static_cast<uint8_t>((Byte(b, k.characters) & ~k.characterBits) | samsho_model::NumberOf(k.people, character)));
            SetByte(b, k.characters + 1, Byte(b, k.characters + 1) & ~k.characterBits);
            SetWord(b, k.stage, static_cast<uint16_t>(samsho_model::NumberOf(k.stages, stage)));
        }
    };
    m.ready = [](const Board &b) {
        const uint32_t one = Block(b, 0), two = Block(b, 1);
        const int clock = Word(b, TheSamshoModel().clock) & 0xFFFF;
        return one >= 0x100000 && one < 0x108000 && two >= 0x100000 && two < 0x108000 && clock > 0 && clock < TheSamshoModel().clockFull;
    };
    m.begin = [](Board &b) {
        const uint32_t one = Block(b, 0);
        SetLong(b, one + Field(0x2E), static_cast<uint32_t>(kMiddle) << 16);
        SetLong(b, one + Field(0x32), 0);
        if (TheSamshoModel().cameraMiddle) {
            SetWord(b, TheSamshoModel().cameraMiddle, kMiddle);
        }
        SetByte(b, one + 0x0F, Byte(b, one + 0x0F) & ~6);
        ShowFrame(b, 0, 0);
    };
    m.keep = Keep;
    m.animationAt = AnimationAt;
    m.frameTime = FrameTime;
    m.nextFrame = NextFrame;
    m.showFrame = ShowFrame;
    // (player 1's sprites, and what is player 1's, are in palettes 80 to 9F, player 2's in A0 to BF, the stage's from C0 on,
    // the round's own pictures and gauges below 80, but the shadows')
    m.kind = [](uint8_t palette) {
        const SamshoModel &k = TheSamshoModel();
        return palette == k.shadowPalette || palette == k.otherShadows || palette >= 0xC0 ? NeoVideo::Parts::Stage
             : palette >= 0x80 && palette < 0xA0 ? NeoVideo::Parts::Model : NeoVideo::Parts::Neither;
    };
    m.anchor = [](const Board &b, int &x, int &y) {
        const SamshoModel &k = TheSamshoModel();
        const uint32_t at = Block(b, 0);
        const int up = (Word(b, at + Field(0x36)) >> 1) + Word(b, at + Field(0x32));
        x = Word(b, at + Field(0x2E)) - Word(b, k.cameraLeft);
        y = k.third ? 240 - up + Word(b, k.cameraY) : 208 - up - Word(b, k.cameraY);
    };
    return m;
}

// The characters' colours (runtime/colours.h), in III, IV and V: 32 palettes a set, four sets a character, one after another
// from `first` on by the game's numbers of them; player 1's go to 80 on and player 2's to A0 on
template <const model::Description &(*Model)()> colours::Description SamshoColours(uint32_t first, std::vector<const char *> sets = {"A", "B", "C", "D"}) {
    static uint32_t from = 0;
    from = first;
    Model(); // (its places)
    colours::Description c;
    c.sets = std::move(sets);
    c.palette = [](const Board &b, int character, int set, int row, uint16_t out[]) {
        const uint32_t number = samsho_model::NumberOf(TheSamshoModel().people, character);
        // (III's seventh and eighth are the first set's in all of them)
        const int of = TheSamshoModel().third && (row == 6 || row == 7) ? 0 : set;
        return colours::InProgram(b, from + 32 * (32 * (4 * number + static_cast<uint32_t>(of)) + static_cast<uint32_t>(row)), out);
    };
    c.who = [](const Board &b, int side, int, int &character) {
        const SamshoModel &k = TheSamshoModel();
        const int number = Byte(b, k.characters + static_cast<uint32_t>(side)) & k.characterBits;
        const int count = static_cast<int>(Model().characters.size());
        for (character = 0; character < count; character++) {
            if (static_cast<int>(samsho_model::NumberOf(k.people, character)) == number) {
                return true;
            }
        }
        return false;
    };
    c.firstPalette[0] = 0x80;
    c.firstPalette[1] = 0xA0;
    c.rows = 0xFFFFFFFF;
    c.parts = [](const Board &b, int character) {
        return colours::PartsOf(Model(), 0xFFFFFFFF, b, character, samsho_model::CountTiles);
    };
    return c;
}

} // namespace NEOGECOMP_ONE_GAME
} // namespace neogecomp::fight
