// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
//
// The model viewer (runtime/model.h) of the games on Fatal Fury 3's engine (Fatal Fury 3, the Real Bouts): how that engine
// keeps an animation, read from the games' own programs (Real Bout Fatal Fury 2's: an action begun at 117BA, stepped at
// 11B46, its lists taken up at 11BC6, a frame of it at 11DA6). A game gives a FuryModel, its own addresses. Garou, a later
// relative, has its own (games/garou/src/model_facts.cpp).
//
// A fighter's block (a4) has its character at +10, the action it is in at +60, the action's row (+62, and +64: another
// there begins it again), the frame of it shown (+66, a byte), the time that one has left (+6F), and bit 7 of +7E once the
// action is over. A character's table of words gives an action's row (0: it has none), and its other table where the times
// of the action's frames are (a word each, the low byte one less than the frames of the game). The Real Bouts from Special
// on: a row is 16 words, a frame's record each; it goes on into the next row. Before: a row gives a list of 4 bytes a
// frame. Either way a frame's flags say whether the action ends with it or goes round to its beginning.
#pragma once

#include "one_game.h"
#include "colour_parts.h"
#include "fight.h"
#include "model.h"

#include <vector>

namespace neogecomp::fight {
inline namespace NEOGECOMP_ONE_GAME {

struct FuryModel {
    uint32_t rows = 0;  // the characters' tables of rows, a long each
    uint32_t times = 0; // the characters' times, two longs each: where they are from the table of words after it
    // The frames' records, in rows of 16: the characters' tables (two longs each: where the records are from the table of
    // rows after it), how far apart, the word that says the bank they are in, and how far apart those are
    uint32_t records = 0, recordSpace = 0, banks = 0, bankSpace = 0;
    // ... or in lists: the characters' places (words) in the tables of lists there are at 200080 and 200100
    uint32_t places = 0;
    // The routines a fighter's block begins with the address of: the one that begins standing, the one that steps the
    // action and has the fighter drawn, nothing else, and an `rts`
    uint32_t stand = 0, step = 0, nothing = 0;
    uint32_t follows = 0; // the camera's two longs of whom it follows (0: always the two of them)
    // A fighter's byte that says its shadow is drawn (its bit 0, or with `shadowOff` any bit that it is not); 0: always,
    // by an object of its own, begun by the routine shadowObject
    uint32_t shadow = 0xD8;
    bool shadowOff = false;
    uint32_t shadowObject = 0;
    // Whose palettes the sprites are in: 60 to 6F player 1's and 70 to 7F player 2's; or, if this is not 0, each character
    // has its own, whichever side it is on, from 10 up to this, and the stage the rest
    uint8_t ownPalettes = 0;
    uint8_t fire = 0; // one more of the fighters' by itself, theirs who burn as they strike (0: none)
    uint32_t player1 = 0x100400, player2 = 0x100500, stage = 0x100E00; // (what the picture is placed by)
    int apart = 0x80; // how far off player 2 is kept
};

// (the game's: one a program)
inline FuryModel &TheFuryModel() {
    static FuryModel f;
    return f;
}

namespace fury_model {
    // The program as the board has it with the bank chosen (what is seen at 200000)
    inline uint8_t ByteAt(const Board &b, uint32_t at, uint32_t bank = 0) {
        at &= 0xFFFFFF;
        const size_t place = at < 0x200000 ? at : 0x100000 + (bank << 20) + (at & 0xFFFFF);
        return place < b.program.size() ? b.program[place] : 0;
    }
    inline uint32_t WordAt(const Board &b, uint32_t at, uint32_t bank = 0) {
        return static_cast<uint32_t>(ByteAt(b, at, bank)) << 8 | ByteAt(b, at + 1, bank);
    }
    inline uint32_t LongAt(const Board &b, uint32_t at, uint32_t bank = 0) {
        return WordAt(b, at, bank) << 16 | WordAt(b, at + 2, bank);
    }
    inline uint32_t Long(const Board &b, uint32_t at) {
        return static_cast<uint32_t>(Word(b, at) & 0xFFFF) << 16 | static_cast<uint32_t>(Word(b, at + 2) & 0xFFFF);
    }
    inline void SetLong(Board &b, uint32_t at, uint32_t value) {
        SetWord(b, at, static_cast<uint16_t>(value >> 16));
        SetWord(b, at + 2, static_cast<uint16_t>(value));
    }
    constexpr int kFrames = 0x80;

    // (a frame of an action, as the viewer has it: never 0, a later one of the same action larger)
    inline uint32_t FrameOf(int action, int frame) {
        return 0x1000000u | static_cast<uint32_t>(action) << 8 | static_cast<uint32_t>(frame);
    }
    inline int ActionOf(uint32_t frame) {
        return static_cast<int>(frame >> 8 & 0xFFFF);
    }
    // (the viewer's characters are the game's from 1 on)
    inline uint32_t Table(const Board &b, int character) {
        return LongAt(b, TheFuryModel().rows + 4 * static_cast<uint32_t>(character + 1));
    }
    inline uint32_t Row(const Board &b, int character, int action) {
        return WordAt(b, Table(b, character) + 2 * static_cast<uint32_t>(action));
    }
    // How many actions the character's table has: up to the table of its times, which follows it
    inline int Actions(const Board &b, int character) {
        const uint32_t from = Table(b, character), to = LongAt(b, TheFuryModel().times + 8 * static_cast<uint32_t>(character + 1) + 4);
        return to > from && to - from < 0x1000 ? static_cast<int>((to - from) / 2) : 0;
    }
    inline uint32_t Times(const Board &b, int character, int action) {
        const uint32_t at = TheFuryModel().times + 8 * static_cast<uint32_t>(character + 1);
        return LongAt(b, at) + WordAt(b, LongAt(b, at + 4) + 2 * static_cast<uint32_t>(action));
    }
    // (the older games' lists: 4 bytes a frame)
    inline uint32_t List(const Board &b, int character, int action) {
        const uint32_t place = WordAt(b, TheFuryModel().places + 2 * static_cast<uint32_t>(character + 1));
        const uint32_t at = WordAt(b, LongAt(b, 0x200100 + place) + 4 * Row(b, character, action));
        return LongAt(b, 0x200080 + place) + static_cast<uint32_t>(4 * static_cast<int16_t>(at));
    }
    inline uint32_t Bank(const Board &b, int character) {
        const FuryModel &f = TheFuryModel();
        return f.banks ? WordAt(b, f.banks + f.bankSpace * static_cast<uint32_t>(character + 1)) & 3 : 0;
    }
    // (the later games' records, 8 bytes a frame: the picture, its place in two words, the flags)
    inline uint32_t Record(const Board &b, int character, uint32_t frame) {
        const FuryModel &f = TheFuryModel();
        const uint32_t at = f.records + f.recordSpace * static_cast<uint32_t>(character + 1), base = LongAt(b, at + 4);
        const uint32_t word = WordAt(b, base + 2 * (16 * Row(b, character, ActionOf(frame)) + (frame & 0xFF)), Bank(b, character));
        return base + LongAt(b, at) + static_cast<uint32_t>(4 * static_cast<int16_t>(word));
    }
    // Whether the action ends with a frame, or goes round from it
    inline void Flags(const Board &b, int character, uint32_t frame, bool &ends, bool &round) {
        const FuryModel &f = TheFuryModel();
        const uint32_t number = frame & 0xFF;
        if (f.places) {
            const uint8_t flags = ByteAt(b, List(b, character, ActionOf(frame)) + 4 * number + 2);
            ends = (flags & 0x20) != 0;
            round = (flags & 0x40) != 0;
            return;
        }
        const uint8_t flags = ByteAt(b, Record(b, character, frame) + 6, Bank(b, character));
        ends = (flags & 0x10) != 0;
        round = (flags & 0x20) != 0;
    }
    // Whether a picture is a single tile, the blank one: what a frame with nothing to be seen has. (Real Bout Fatal Fury
    // 2's 11E7A: the pictures of all are in bank 0, a character's a long each, its columns and rows and where its tiles are)
    inline bool Blank(const Board &b, int character, uint32_t picture) {
        const uint32_t of = 0x201000 + 4 * static_cast<uint32_t>(character + 1);
        const uint32_t what = LongAt(b, 0x201000 + LongAt(b, of) + 4 * (picture & 0x7FF));
        return what >> 19 == 0x600 && !LongAt(b, 0x201000 + LongAt(b, of + 0x80) + (what & 0x7FFFF));
    }
    // Whether nothing is drawn in any frame of an action: each has no place (0, 0), or a blank picture
    inline bool Nothing(const Board &b, int character, int action) {
        if (TheFuryModel().places) {
            return false;
        }
        bool ends = false, round = false;
        for (int number = 0; number < kFrames && !ends && !round; number++) {
            const uint32_t frame = FrameOf(action, number);
            const uint32_t record = Record(b, character, frame), bank = Bank(b, character);
            if (LongAt(b, record + 2, bank) && !Blank(b, character, WordAt(b, record, bank))) {
                return false;
            }
            Flags(b, character, frame, ends, round);
        }
        return true;
    }
    inline uint32_t AnimationAt(const Board &b, int character, int list, int index) {
        const int action = list * 256 + index;
        if (action >= Actions(b, character) || !Row(b, character, action)) {
            return 0;
        }
        // (several actions are the same one, one after another: shown once)
        for (int before = 0; before < action; before++) {
            if (Row(b, character, before) == Row(b, character, action) && Times(b, character, before) == Times(b, character, action)) {
                return 0;
            }
        }
        if (Nothing(b, character, action)) {
            return 0;
        }
        return FrameOf(action, 0);
    }
    inline int FrameTime(const Board &b, int character, uint32_t frame) {
        return ByteAt(b, Times(b, character, ActionOf(frame)) + 2 * (frame & 0xFF) + 1) + 1;
    }
    inline uint32_t NextFrame(const Board &b, int character, uint32_t frame) {
        bool ends = false, round = false;
        Flags(b, character, frame, ends, round);
        return round ? FrameOf(ActionOf(frame), 0) : ends || static_cast<int>(frame & 0xFF) + 1 >= kFrames ? 0 : frame + 1;
    }

    // The frame given to the step routine as the one the action goes on to, which it then takes in itself; once it has, its
    // time held, so that it never gets to the one after
    inline void ShowFrame(Board &b, int character, uint32_t frame) {
        const FuryModel &f = TheFuryModel();
        const uint32_t at = f.player1;
        if (!frame) {
            SetWord(b, at + 0x64, 0xFFFF);
            SetByte(b, at + 0x66, 0);
            SetWord(b, at + 0x6E, 0);
            SetByte(b, at + 0x6A, 0);
            SetByte(b, at + 0x7E, 0);
            SetLong(b, at, f.stand);
            return;
        }
        SetLong(b, at, f.step);
        SetLong(b, at + 0x28, 0); // (on the ground, and moving nowhere)
        for (uint32_t n = 0x34; n < 0x54; n += 4) {
            SetLong(b, at + n, 0);
        }
        const int action = ActionOf(frame);
        const uint8_t number = static_cast<uint8_t>(frame);
        const uint16_t row = static_cast<uint16_t>(Row(b, character, action));
        SetByte(b, at + 0x7E, 0);
        SetByte(b, at + 0x7F, Byte(b, at + 0x7F) & 0x0F); // (drawn where it is, not where another holds it)
        if (Word(b, at + 0x60) == action && Word(b, at + 0x62) == static_cast<int16_t>(row) && Word(b, at + 0x64) == static_cast<int16_t>(row) &&
            Byte(b, at + 0x66) == number) {
            SetByte(b, at + 0x6F, 0x40);
            return;
        }
        SetWord(b, at + 0x60, static_cast<uint16_t>(action));
        SetWord(b, at + 0x6E, 0);
        if (!number) {
            SetWord(b, at + 0x62, 0);
            SetWord(b, at + 0x64, 0xFFFF);
            SetByte(b, at + 0x66, 0);
            SetByte(b, at + 0x6A, 0);
            return;
        }
        SetWord(b, at + 0x62, row);
        SetWord(b, at + 0x64, row);
        if (f.places) {
            SetLong(b, at + 0x66, List(b, character, action));
        }
        SetByte(b, at + 0x66, static_cast<uint8_t>(number - 1));
        SetLong(b, at + 0x6A, Times(b, character, action) & 0xFFFFFF);
    }

    // The camera on player 1 alone, and player 2 doing nothing and not drawn, a way off to the right (player 1 faces it),
    // with no boxes to hit or be hit by. Each one's shadow is drawn while a bit of its block is set
    inline void Keep(Board &b, bool shadow) {
        const FuryModel &f = TheFuryModel();
        if (f.follows) {
            SetLong(b, f.follows, f.player1);
            SetLong(b, f.follows + 4, f.player1);
        }
        SetLong(b, f.player2, f.nothing);
        SetWord(b, f.player2 + 0x20, static_cast<uint16_t>(Word(b, f.player1 + 0x20) + f.apart));
        SetLong(b, f.player2 + 0x28, 0);
        SetLong(b, f.player2 + 0x7A, 0);
        if (f.shadow) {
            const uint8_t on = f.shadowOff ? 0 : 1, off = f.shadowOff ? 1 : 0;
            SetByte(b, f.player2 + f.shadow, static_cast<uint8_t>((Byte(b, f.player2 + f.shadow) & ~1) | off));
            SetByte(b, f.player1 + f.shadow, static_cast<uint8_t>((Byte(b, f.player1 + f.shadow) & ~1) | (shadow ? on : off)));
            return;
        }
        // (the shadows' objects, by the name each has at +18, and the fighter each is of at +A)
        for (uint32_t at = 0x100600; at < 0x105600; at += 0x100) {
            if (Long(b, at + 0x18) != 0x20534841) {
                continue;
            }
            const bool wanted = shadow && static_cast<uint32_t>(Word(b, at + 0xA) & 0xFFFF) == (f.player1 & 0xFFFF);
            if (!wanted) {
                SetLong(b, at, f.nothing);
            } else if (Long(b, at) == f.nothing) {
                SetLong(b, at, f.shadowObject);
            }
        }
    }
    inline void Begin(Board &b) {
        const FuryModel &f = TheFuryModel();
        // (in the middle of what the camera has: the stage's columns are put up as it goes, and are not there if it is moved)
        for (uint32_t at : {f.player1 + 0x20, f.player1 + 0x2C}) {
            SetWord(b, at, static_cast<uint16_t>(Word(b, f.stage + 0x20) + NeoVideo::kWidth / 2));
        }
        SetByte(b, f.player1 + 0x58, Byte(b, f.player1 + 0x58) & 0x7F); // (facing right)
    }
    inline void Anchor(const Board &b, int &x, int &y) {
        const FuryModel &f = TheFuryModel();
        x = Word(b, f.player1 + 0x20) - Word(b, f.stage + 0x20);
        y = 224 - Word(b, f.player1 + 0x24) + Word(b, f.stage + 0x28);
    }
} // namespace fury_model

// What is the same in all of them: the animations and the picture. The names, `choose` and `ready` are the game's
inline model::Description FuryDescription(const FuryModel &f) {
    TheFuryModel() = f;
    model::Description m;
    m.lists = 4;
    m.begin = fury_model::Begin;
    m.keep = fury_model::Keep;
    m.animationAt = fury_model::AnimationAt;
    m.frameTime = fury_model::FrameTime;
    m.nextFrame = fury_model::NextFrame;
    m.showFrame = fury_model::ShowFrame;
    m.kind = [](uint8_t palette) {
        if (const uint8_t end = TheFuryModel().ownPalettes) {
            return (palette >= 0x10 && palette < end) || (palette && palette == TheFuryModel().fire) ? NeoVideo::Parts::Model : NeoVideo::Parts::Stage;
        }
        return (palette & 0xF0) == 0x60 ? NeoVideo::Parts::Model : (palette & 0xF0) == 0x70 ? NeoVideo::Parts::Neither : NeoVideo::Parts::Stage;
    };
    m.anchor = fury_model::Anchor;
    return m;
}

// The characters' colours (runtime/colours.h) in the Real Bouts from Special on: sixteen palettes a set, two sets a character,
// one after another from `First` on; player 1's go to 60 on and player 2's to 70 on. `Chosen`: where each side's character is,
// a word, from 1 on. (The set's thirteenth to fifteenth the game puts others in.)
template <const model::Description &(*Model)(), uint32_t First, uint32_t Chosen, uint32_t Order = 0> colours::Description FuryColours(const colours::Seen &seen) {
    static const colours::Seen *parts = nullptr;
    parts = &seen;
    colours::Description c;
    c.sets = {"A", "D"};
    c.palette = [](const Board &b, int character, int set, int row, uint16_t out[]) {
        // (Order: a table of words, where each character's are among them, counted from the first's)
        const auto word = [&](int n) { return b.program[Order + 2 * static_cast<uint32_t>(n)] << 8 | b.program[Order + 2 * static_cast<uint32_t>(n) + 1]; };
        const int place = Order ? word(character) - word(0) : character;
        return colours::InProgram(b, First + 32 * static_cast<uint32_t>(16 * (2 * place + set) + row), out);
    };
    c.who = [](const Board &b, int side, int, int &character) {
        character = Word(b, Chosen + 2 * static_cast<uint32_t>(side)) - 1;
        return character >= 0 && character < static_cast<int>(Model().characters.size());
    };
    c.firstPalette[0] = 0x60;
    c.firstPalette[1] = 0x70;
    c.rows = 0x8FFF;
    c.parts = [](const Board &b, int character) { return colours::PartsOf(*parts, 0x8FFF, b, character); };
    return c;
}

} // namespace NEOGECOMP_ONE_GAME
} // namespace neogecomp::fight
