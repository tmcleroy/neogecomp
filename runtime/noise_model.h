// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// Power Instinct Matrimelee and Rage of the Dragons for the model viewer (runtime/model.h): Noise Factory's engine, the
// same in both but for where it keeps things and how its lists' numbers go (Places, from each game's model_facts.cpp).
//
// A character has a table of its animations, a long each. An animation is a list of things to do, each a byte for what it
// is and what it needs after it: 0 shows the picture it has come to for so many frames, 1 puts a picture's number, 2 and 3
// go round what is between them so many times (0: for ever), 4 holds the last picture, 5 is the object gone. The others
// (speeds, sounds, attacks, objects) are gone past here by their lengths. (Matrimelee's routine for it is at 005A5E, Rage
// of the Dragons' at 018EAE.)
#pragma once

#include "one_game.h"
#include "colour_parts.h"
#include "fight.h"
#include "model.h"

#include <algorithm>
#include <map>
#include <vector>

namespace neogecomp::noise {
inline namespace NEOGECOMP_ONE_GAME {

using fight::Byte;
using fight::SetByte;
using fight::SetWord;
using fight::Word;

struct Places {
    uint32_t player1 = 0, player2 = 0;
    // In a fighter's block: its place and its height, which way it faces (bit 0: left), the picture shown and the frames left
    // of it
    uint32_t x = 0, height = 0, facing = 0, picture = 0, time = 0;
    uint32_t left = 0, top = 0, stageWidth = 0, stageHeight = 0; // the picture's place in the stage, and its size
    std::vector<uint8_t> lengths;  // a list's things to do: each one's bytes in all
    int withOther = 0;             // the one that puts a picture and moves the other fighter by it
    int another = -1;              // the one that goes on with another animation
    // A character's table of animations, in the program
    uint32_t (*table)(const Board &b, int character) = nullptr;
    // (its speed, where it would turn if it went past the second fighter as it walks or runs)
    uint32_t speed = 0;
    // The second fighter kept out of the way
    void (*hide)(Board &b, uint32_t block) = nullptr;
};

namespace engine {
    constexpr int kPicturesMost = 0xFF, kAnimationsMost = 0x300;

    // (one game in a program: its places)
    inline Places &At() {
        static Places places;
        return places;
    }
    inline uint32_t RomWord(const Board &b, uint32_t at) {
        return at + 1 < b.program.size() ? static_cast<uint32_t>(b.program[at]) << 8 | b.program[at + 1] : 0;
    }
    // A long the program has as a place: in the program's file (its first bank is at 200000)
    inline uint32_t RomPlace(const Board &b, uint32_t at) {
        const uint32_t place = RomWord(b, at) << 16 | RomWord(b, at + 2);
        return place >= 0x200000 && place < 0x300000 ? place - 0x100000 : place;
    }

    // --- The animations ---
    struct Picture {
        uint32_t number = 0;
        int time = 1;
        bool operator==(const Picture &o) const = default;
    };

    // The list at a place: its pictures (none: it is not one)
    inline std::vector<Picture> Read(const Board &b, uint32_t at) {
        std::vector<Picture> all;
        const std::vector<uint8_t> &lengths = At().lengths;
        uint32_t number = 0, round = 0;
        int rounds = 0;
        bool known = false;
        for (int n = 0; n < 0x1000 && all.size() < kPicturesMost; n++) {
            const uint32_t word = RomWord(b, at), what = word >> 8;
            if (what >= lengths.size()) {
                return {};
            }
            if (what == 0 && known) {
                all.push_back({number, std::max(static_cast<int>(RomWord(b, at + 2)), 1)});
            } else if (what == 1 || static_cast<int>(what) == At().withOther) {
                number = RomWord(b, at + 2);
                known = true;
            } else if (what == 2) {
                round = at + 2;
                rounds = static_cast<int>(word & 0xFF);
            } else if (what == 3) {
                // (for ever: once is all of it)
                if (rounds == 0) {
                    return all;
                }
                if (--rounds > 0) {
                    at = round;
                    continue;
                }
            } else if (what == 4 || what == 5 || static_cast<int>(what) == At().another) {
                return all;
            }
            at += lengths[what];
        }
        return all;
    }

    // A character's animations, found once: in the table's order, the same one twice left out. The table is over where its
    // first list begins
    inline const std::vector<std::vector<Picture>> &Animations(const Board &b, int character) {
        static std::map<int, std::vector<std::vector<Picture>>> found;
        std::vector<std::vector<Picture>> &all = found[character];
        if (all.empty()) {
            const uint32_t table = At().table(b, character);
            uint32_t end = table + 4 * kAnimationsMost;
            for (uint32_t at = table; at < end; at += 4) {
                const uint32_t place = RomPlace(b, at);
                if (place <= at || place >= b.program.size()) {
                    continue;
                }
                end = std::min(end, place);
                std::vector<Picture> pictures = Read(b, place);
                if (!pictures.empty() && std::find(all.begin(), all.end(), pictures) == all.end()) {
                    all.push_back(std::move(pictures));
                }
            }
        }
        return all;
    }

    // (a frame for the viewer: its animation and its place there, and a bit so that it is never 0)
    constexpr size_t AnimationOf(uint32_t frame) {
        return frame >> 8 & 0xFFFF;
    }
    inline const Picture &PictureOf(const Board &b, int character, uint32_t frame) {
        return Animations(b, character)[AnimationOf(frame)][frame & 0xFF];
    }
    inline uint32_t AnimationAt(const Board &b, int character, int list, int index) {
        const uint32_t n = static_cast<uint32_t>(list * 256 + index);
        return n < Animations(b, character).size() ? 0x80000000u | n << 8 : 0;
    }
    // A frame's tiles by palette, for the colour editor (colour_parts.h): a picture is a word for how many sprites it has,
    // and for each five words (the second its columns and the third its rows) and its tiles, two words each, the second
    // one's high byte the palette (004876). `list`: where the character's pictures are, a long each, in its bank
    inline void CountTiles(const Board &b, uint32_t bank, uint32_t list, uint32_t number, colours::Tiles &tiles) {
        const auto in = [&](uint32_t at) { return bank + (at & 0xFFFFF); };
        const auto longAt = [&](uint32_t at) { return RomWord(b, in(at)) << 16 | RomWord(b, in(at + 2)); };
        uint32_t at = longAt(longAt(list) + 4 * number);
        for (uint32_t sprites = std::min(RomWord(b, in(at)), 32u), next = at + 2; sprites; sprites--) {
            const uint32_t count = std::min(RomWord(b, in(next + 2)) * RomWord(b, in(next + 4)), 0x400u);
            for (uint32_t n = 0; n < count; n++) {
                const uint32_t row = RomWord(b, in(next + 12 + 4 * n)) >> 8;
                if (row < colours::kRows && RomWord(b, in(next + 10 + 4 * n))) {
                    tiles[row]++;
                }
            }
            next += 10 + 4 * count;
        }
    }

    // A palette of a character's colours (runtime/colours.h). A character's list: how many palettes, and for each its place in
    // the sixteen, 10 more a colour, and fifteen colours of 5 bits a channel, which the loader turns into the board's by a
    // table of words, `words`
    inline bool ListedPalette(const Board &b, uint32_t list, uint32_t words, uint32_t wanted, uint16_t out[]) {
        uint32_t at = list + 2;
        for (uint32_t n = RomWord(b, list); n; n--, at += 32) {
            if (RomWord(b, at) == wanted) {
                out[0] = 0;
                for (uint32_t i = 1; i < 16; i++) {
                    // (its index is signed: the upper half is before the table)
                    const auto place = static_cast<int16_t>(2 * RomWord(b, at + 2 * i));
                    out[i] = static_cast<uint16_t>(RomWord(b, words + static_cast<uint32_t>(place)));
                }
                return true;
            }
        }
        return false;
    }

    inline int FrameTime(const Board &b, int character, uint32_t frame) {
        return PictureOf(b, character, frame).time;
    }
    inline uint32_t NextFrame(const Board &b, int character, uint32_t frame) {
        return (frame & 0xFF) + 1 < Animations(b, character)[AnimationOf(frame)].size() ? frame + 1 : 0;
    }

    // The picture put in the block, its own list kept from going on by the frames left of it
    inline void ShowFrame(Board &b, int character, uint32_t frame) {
        const Places &p = At();
        SetWord(b, p.player1 + p.time, frame ? 4 : 0);
        if (frame) {
            SetWord(b, p.player1 + p.picture, static_cast<uint16_t>(PictureOf(b, character, frame).number));
            SetWord(b, p.player1 + p.height, 0);
        }
    }

    inline void Keep(Board &b, bool) {
        const Places &p = At();
        const int ahead = p.speed ? std::max(static_cast<int>(Word(b, p.player1 + p.speed)), 0) : 0;
        SetWord(b, p.player2 + p.x, static_cast<uint16_t>(Word(b, p.player1 + p.x) + ahead + (ahead ? 2 : 1)));
        SetWord(b, p.player2 + p.height, 0);
        // (its list, which would draw it again as it gets up, kept from going on)
        SetWord(b, p.player2 + p.time, 4);
        p.hide(b, p.player2);
    }
} // namespace engine

// The description but for its names and how a character and a stage are chosen
inline model::Description Describe(const Places &places) {
    using namespace engine;
    At() = places;
    model::Description m;
    m.begin = [](Board &b) {
        const Places &p = At();
        const int middle = Word(b, p.stageWidth) / 2;
        SetWord(b, p.player1 + p.x, static_cast<uint16_t>(middle));
        SetByte(b, p.player1 + p.facing, Byte(b, p.player1 + p.facing) & ~1);
        SetWord(b, p.left, static_cast<uint16_t>(middle - NeoVideo::kWidth / 2));
    };
    m.keep = Keep;
    m.animationAt = AnimationAt;
    m.frameTime = FrameTime;
    m.nextFrame = NextFrame;
    m.showFrame = ShowFrame;
    m.anchor = [](const Board &b, int &x, int &y) {
        const Places &p = At();
        x = Word(b, p.player1 + p.x) - Word(b, p.left);
        y = Word(b, p.stageHeight) - 36 - Word(b, p.top) - Word(b, p.player1 + p.height);
    };
    return m;
}

} // namespace NEOGECOMP_ONE_GAME
} // namespace neogecomp::noise
