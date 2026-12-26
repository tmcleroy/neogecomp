// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// The Last Blade and The Last Blade 2 for the model viewer (runtime/model.h): one engine, a year apart, most of it at other
// places; each game gives its own (Places) from its model_facts.cpp.
//
// A table has a long for each character: its actions, a long each, where each one's list is from the table on. A list is
// words: a picture's number (its low 12 bits; not negative), FFFF the end, where it stays, or something to do, by the low
// 6 bits of its first byte: 1 the time of the pictures from here on, 3 the next picture moved, 16 and 17 round again so
// many times (none: for ever), 1F round to the beginning, the others (boxes, sounds, moves, objects) gone past here.
//
// The fighters are drawn by what the step left in a place of each (the character, the picture, the scale, the palette and
// the turns). With the game's own pause on (bit 3 of a byte of settings, and a byte that says it has begun) the task that
// does all the fighters do only draws them so.
#pragma once

#include "one_game.h"
#include "colour_parts.h"
#include "fight.h"
#include "model.h"

#include <algorithm>
#include <vector>

namespace neogecomp::lastblade {
inline namespace NEOGECOMP_ONE_GAME {

using fight::Byte;
using fight::SetByte;
using fight::SetWord;
using fight::Word;

// Where a game keeps it all
struct Places {
    uint32_t blocks = 0;                 // each fighter's block (a long each)
    uint32_t drawn = 0;                  // what player 1's fighter is drawn by
    uint32_t pauseBits = 0, paused = 0;  // the settings byte with the pause (bit 3), and 1 once it has begun
    uint32_t cameraX = 0, cameraY = 0;
    uint32_t clockState = 0;             // (2: counting)
    uint32_t boxTest = 0;                // the box test's object (its low word, FFFF or 0 none), and its routine that
    uint32_t notTesting = 0;             // tests nothing
    uint32_t objects = 0;                // the objects' blocks, 200 each, to 108000
    uint32_t end = 0, ended = 0;         // the routine that ends an object, and an ended one's
    uint32_t characters = 0, stage = 0;  // each side's character (a word each, twice), and the stage (0: player 2's character's)
    uint32_t actions = 0;                // the characters' tables
    // In a block
    uint32_t x = 0, height = 0, character = 0, facingRight = 0, side = 0;
    uint32_t moved = 0;                  // how far the picture is moved (x, y: a word each)
    uint32_t turned = 0;                 // two bytes the drawing goes by besides (0: as it is)
    uint32_t frozen = 0, push = 0;       // not stepped, and its push box on
    uint32_t picture = 0, atEnd = 0;     // the picture a frozen fighter goes on being drawn by, and bits: its list at its end
                                         // (0: a game that does not step its fighters in its pause)
    // Where the pictures are, in the second bank (0: not looked at), whose of them each character is drawn with (a byte
    // each), where what each one's are made of is (a long each, in the fourth bank), and a character who has another's but for his own, so many further on (Kaede before his power wakes)
    uint32_t pictures = 0, picturesOf = 0, made = 0;
    int another = -1;
    uint32_t further = 0;
    uint32_t outOfPlace = 0;             // a word that which way they turn goes by, with x (0: none)
};

namespace engine {
    constexpr int kActionsMost = 0x200, kPicturesMost = 0x100, kGround = 202, kMiddle = 400;
    // (nothing drawn: a fighter gone from sight, or its light all there is of it; shown for a moment, not for its time)
    constexpr uint32_t kNothing = 0x7FF;
    constexpr uint32_t kObjectsEnd = 0x108000, kObjectSpace = 0x200;

    // (the lists are in the first bank)
    inline uint8_t RomByte(const Board &b, uint32_t at) {
        const size_t place = at < 0x100000 ? at : 0x100000 + (at & 0xFFFFF);
        return b.program[place];
    }
    inline uint32_t RomWord(const Board &b, uint32_t at) {
        return static_cast<uint32_t>(RomByte(b, at)) << 8 | RomByte(b, at + 1);
    }
    inline uint32_t RomLong(const Board &b, uint32_t at) {
        return RomWord(b, at) << 16 | RomWord(b, at + 2);
    }
    inline uint32_t Long(const Board &b, uint32_t at) {
        return static_cast<uint32_t>(Word(b, at) & 0xFFFF) << 16 | static_cast<uint32_t>(Word(b, at + 2) & 0xFFFF);
    }
    inline void SetLong(Board &b, uint32_t at, uint32_t value) {
        SetWord(b, at, static_cast<uint16_t>(value >> 16));
        SetWord(b, at + 2, static_cast<uint16_t>(value));
    }
    // (one game in a program: its places)
    inline Places &At() {
        static Places places;
        return places;
    }
    inline uint32_t Block(const Board &b, int player) {
        return Long(b, At().blocks + 4 * static_cast<uint32_t>(player));
    }

    // --- The actions ---
    struct Picture {
        uint32_t number = 0;
        int time = 1, x = 0, y = 0; // (the frames it is shown for, and how far it is moved)
        bool operator==(const Picture &o) const = default;
    };
    // The bytes of each thing to do, by its number (the routines' own; 0: none the lists have)
    constexpr uint8_t kLengths[64] = {0,  4,  2,  6,  14, 10, 4,  4,  4,  2,  0,  4,  0,  0,  0,  0,  8,  14, 4,  4, 2, 4,
                                      2,  2,  0,  22, 22, 14, 10, 14, 10, 2,  4,  2,  4,  22, 2,  2,  4,  22, 22, 22, 22, 2,
                                      6,  10, 10, 10, 10, 10, 10, 10, 2,  8,  2,  2,  4,  4,  2,  2,  0,  0,  0,  0};

    // Whether a picture is there to see. What it is made of (0E48C), 8 bytes a part: which picture is drawn, so many from its
    // number (13 bits, the top one the sign), its place, and a word, negative if another part follows, whose number is its
    // low 12 bits. The pictures (0E5CC): a long for each character from their third byte on, where its own are, then a long
    // there for where its list is and a word for how many it has; the list has a long for each, all counted from the
    // pictures' first byte. A picture: a byte of its palette and one of its shape, its columns and its rows, two bytes of where
    // it is drawn, and its tiles (shape 3: a long each, and tile 0 by itself is nothing)
    // (`part`: called with each part's picture, a function of its bytes; until it says false)
    template <class Part> void Parts(const Board &b, int character, uint32_t number, const Part &part) {
        const Places &p = At();
        const auto word = [&](uint32_t bank, uint32_t at) {
            at = 0x100000 * (bank + 1) + (at & 0xFFFFF);
            return static_cast<uint32_t>(b.program[at]) << 8 | b.program[at + 1];
        };
        const auto place = [&](uint32_t at) { return p.pictures + (word(1, at) << 16 | word(1, at + 2)); };
        const uint32_t who = static_cast<uint32_t>(character), made = RomLong(b, p.made + 4 * who);
        const uint32_t own = place(p.pictures + 2 + 4u * RomByte(b, p.picturesOf + who)), list = place(own);
        number += character == p.another ? p.further : 0;
        for (int n = 0; n < 6; n++) {
            const uint32_t at = made + 8 * number, from = word(3, at), next = word(3, at + 6);
            const uint32_t drawn = from & 0x1000 ? number - (from & 0xFFF) : number + (from & 0xFFF);
            if (drawn < word(1, own + 4)) {
                const uint32_t picture = place(list + 4 * drawn);
                if (!part([&](uint32_t offset) { return word(1, picture + offset); })) {
                    return;
                }
            }
            if (next < 0x8000) {
                break;
            }
            number = next & 0xFFF;
        }
    }
    inline bool Seen(const Board &b, int character, uint32_t number) {
        if (number >= kNothing || !At().pictures) {
            return number < kNothing;
        }
        bool seen = false;
        Parts(b, character, number, [&](const auto &word) {
            seen = (word(0) & 0xFF) != 3 || word(2) != 0x0101 || word(6) || word(8);
            return !seen;
        });
        return seen;
    }

    // An action's pictures (none: it is not one)
    inline std::vector<Picture> Read(const Board &b, int character, int action) {
        const uint32_t table = RomLong(b, At().actions + 4 * static_cast<uint32_t>(character));
        uint32_t at = table + RomLong(b, table + 4 * static_cast<uint32_t>(action));
        std::vector<Picture> all;
        Picture next;
        int rounds = 0;
        for (int n = 0; n < 0x400 && all.size() < kPicturesMost; n++) {
            if (at < 0x200000 || at >= 0x300000 || (at & 1)) {
                return {};
            }
            const uint32_t word = RomWord(b, at);
            if (word == 0xFFFF) {
                return all;
            }
            if (word < 0x8000) {
                next.number = word & 0xFFF;
                all.push_back(next);
                if (next.number >= kNothing) {
                    all.back().time = std::min(next.time, 8);
                }
                next.x = next.y = 0;
                at += 2;
                continue;
            }
            const uint32_t what = word >> 8 & 0x3F;
            if (!kLengths[what]) {
                return {};
            }
            if (what == 1) {
                next.time = std::max<int>(word & 0xFF, 1);
            } else if (what == 3) {
                next.x = static_cast<int16_t>(RomWord(b, at + 2));
                next.y = static_cast<int16_t>(RomWord(b, at + 4));
            } else if (what == 0x16) {
                rounds = static_cast<int>(word & 0xFF);
            } else if (what == 0x1F || (what == 0x17 && !rounds)) {
                return all;
            }
            at += kLengths[what];
        }
        return {};
    }

    // Each of a character's actions, found once: several are the same, shown once, and some are nothing to see
    inline const std::vector<Picture> &Action(const Board &b, int character, int action) {
        static std::vector<std::vector<Picture>> found[32];
        std::vector<std::vector<Picture>> &all = found[character & 31];
        if (all.empty()) {
            all.resize(kActionsMost);
            for (int n = 0; n < kActionsMost; n++) {
                std::vector<Picture> pictures = Read(b, character, n);
                const bool drawn = std::any_of(pictures.begin(), pictures.end(), [&](const Picture &p) { return Seen(b, character, p.number); });
                while (drawn && !Seen(b, character, pictures.back().number)) {
                    pictures.pop_back();
                }
                if (drawn && std::find(all.begin(), all.begin() + n, pictures) == all.begin() + n) {
                    all[static_cast<size_t>(n)] = std::move(pictures);
                }
            }
        }
        return all[static_cast<size_t>(action)];
    }

    // (a frame for the viewer: its action and its place there, and a bit so that it is never 0)
    constexpr uint32_t FrameOf(int action, uint32_t picture) {
        return 0x80000000u | static_cast<uint32_t>(action) << 8 | picture;
    }
    constexpr int ActionOf(uint32_t frame) {
        return static_cast<int>(frame >> 8 & 0xFFFF);
    }
    inline const Picture &PictureOf(const Board &b, int character, uint32_t frame) {
        return Action(b, character, ActionOf(frame))[frame & 0xFF];
    }
    inline uint32_t AnimationAt(const Board &b, int character, int list, int index) {
        const int action = list * 256 + index;
        return action < kActionsMost && !Action(b, character, action).empty() ? FrameOf(action, 0) : 0;
    }
    inline int FrameTime(const Board &b, int character, uint32_t frame) {
        return PictureOf(b, character, frame).time;
    }
    inline uint32_t NextFrame(const Board &b, int character, uint32_t frame) {
        return (frame & 0xFF) + 1 < Action(b, character, ActionOf(frame)).size() ? frame + 1 : 0;
    }

    // A frame's tiles by palette, for the colour editor (colour_parts.h)
    inline void CountTiles(const Board &b, int character, uint32_t frame, colours::Tiles &tiles) {
        const uint32_t number = PictureOf(b, character, frame).number;
        if (number < kNothing && At().pictures) {
            Parts(b, character, number, [&](const auto &word) {
                // (player 1's: from 60 on)
                const uint32_t row = (word(0) >> 8) - 0x60;
                if (row < colours::kRows) {
                    tiles[row] += static_cast<int>((word(2) >> 8) * (word(2) & 0xFF));
                }
                return true;
            });
        }
    }

    // The game's own pause, the picture put where it draws the fighter from
    inline void ShowFrame(Board &b, int character, uint32_t frame) {
        const Places &at = At();
        const uint8_t bits = Byte(b, at.pauseBits);
        const uint32_t one = Block(b, 0);
        if (!frame) {
            // (both at once: with the pause seen to end the task would take away what the game shows meanwhile)
            SetByte(b, at.pauseBits, bits & ~0x08);
            SetByte(b, at.paused, 0);
            if (at.picture) {
                SetByte(b, one + at.frozen, 0);
            }
            return;
        }
        SetByte(b, at.pauseBits, bits | 0x08);
        SetByte(b, at.paused, 1);
        const Picture &p = PictureOf(b, character, frame);
        const uint8_t right = Byte(b, one + at.facingRight);
        SetWord(b, at.drawn, static_cast<uint16_t>(Word(b, one + at.character)));
        SetWord(b, at.drawn + 2, static_cast<uint16_t>(p.number));
        SetWord(b, at.drawn + 4, 0xFFFF);
        SetByte(b, at.drawn + 7, right);
        SetWord(b, one + at.moved, static_cast<uint16_t>(right ? -p.x : p.x));
        SetWord(b, one + at.moved + 2, static_cast<uint16_t>(p.y));
        if (at.picture) {
            SetByte(b, one + at.frozen, 1);
            SetWord(b, one + at.picture, static_cast<uint16_t>(p.number));
            SetByte(b, one + at.atEnd, Byte(b, one + at.atEnd) & ~3);
        }
        SetByte(b, one + at.turned, 0);
        SetByte(b, one + at.turned + 1, 0);
        SetLong(b, one + at.height, 0);
    }

    // The second fighter beside the first (the camera is between the two), stepped by nothing and pushing nobody; no box
    // tested; nor what the two have made (a slash's light, an after-image: they go by a fighter that no longer moves)
    inline void Keep(Board &b, bool) {
        const Places &at = At();
        const uint32_t one = Block(b, 0), two = Block(b, 1);
        SetByte(b, two + at.frozen, 1);
        int x = Word(b, one + at.x) + 2;
        if (at.outOfPlace) {
            // (which way they turn goes by the two added)
            x += Word(b, one + at.outOfPlace) - Word(b, two + at.outOfPlace);
        }
        SetWord(b, two + at.x, static_cast<uint16_t>(x));
        SetLong(b, two + at.height, 0);
        SetByte(b, two + at.push, 0);
        if (const uint32_t test = Word(b, at.boxTest) & 0xFFFF; test && test != 0xFFFF) {
            SetLong(b, 0x100000 | test, at.notTesting);
        }
        const bool shown = Byte(b, at.paused) != 0;
        for (uint32_t object = at.objects; object < kObjectsEnd; object += kObjectSpace) {
            const uint32_t name = Long(b, object + 0x10); // ("OBJ ", "CO-")
            if ((name == 0x4F424A20 || name >> 8 == 0x434F2D) && Long(b, object) != at.ended && (Byte(b, object + at.side) || shown)) {
                SetLong(b, object, at.end);
            }
        }
    }
} // namespace engine

// The stages in other games, and theirs in it (runtime/guest.h), but for the tunes: the stages' palettes are below 60, D0 the
// shadows', 60 to C0 the fighters'
inline guest::Stages TheStages() {
    using namespace engine;
    guest::Stages s;
    s.scenery = [](int, uint8_t palette) { return palette < 0x60; };
    s.fighter = [](int, uint8_t palette) { return palette >= 0x60 && palette <= 0xC0; };
    s.camera = [](const Board &b, guest::Camera &c) { c = {Word(b, At().cameraX), 0, 2 * kMiddle - NeoVideo::kWidth, Word(b, At().cameraY)}; };
    s.aim = [](Board &b, int x, int up) {
        SetWord(b, At().cameraX, static_cast<uint16_t>(x));
        SetWord(b, At().cameraY, static_cast<uint16_t>(up));
        SetWord(b, Block(b, 0) + At().x, static_cast<uint16_t>(x + 130));
        SetWord(b, Block(b, 1) + At().x, static_cast<uint16_t>(x + 190));
    };
    s.floor = kGround;
    return s;
}

// The description but for its names and how the select has chosen (the last asks whether both sides have, their characters
// and their styles: the select screen's own pictures follow the cursors until then)
inline model::Description Describe(const Places &places, bool (*chosen)(const Board &)) {
    using namespace engine;
    At() = places;
    static bool (*const bothChosen)(const Board &) = chosen;
    model::Description m;
    m.lists = 2;
    m.choose = [](Board &b, int character, int stage) {
        if (bothChosen(b)) {
            // (the opponent: nobody sees it)
            const int other = At().stage ? !character : stage;
            for (uint32_t at : {At().characters, At().characters + 4}) {
                SetWord(b, at, static_cast<uint16_t>(character));
                SetWord(b, at + 2, static_cast<uint16_t>(other));
            }
            if (At().stage) {
                SetWord(b, At().stage, static_cast<uint16_t>(stage));
            }
        }
    };
    // (the clock counting: the round begun)
    m.ready = [](const Board &b) { return Word(b, At().clockState) == 2; };
    m.begin = [](Board &b) {
        SetWord(b, Block(b, 0) + At().x, kMiddle);
        SetByte(b, Block(b, 0) + At().facingRight, 1);
        SetWord(b, At().cameraX, kMiddle - NeoVideo::kWidth / 2);
    };
    m.keep = Keep;
    m.animationAt = AnimationAt;
    m.frameTime = FrameTime;
    m.nextFrame = NextFrame;
    m.showFrame = ShowFrame;
    // (player 1's sprites are in palettes 60 to 97, player 2's in 98 to B7 and Kagami's sword in C0; D0 is
    // the shadows', below 50 the stages')
    m.kind = [](uint8_t palette) {
        const bool stage = palette < 0x50 || palette == 0xD0;
        const bool second = (palette >= 0x98 && palette < 0xB8) || palette == 0xC0;
        return stage ? NeoVideo::Parts::Stage : second ? NeoVideo::Parts::Neither : NeoVideo::Parts::Model;
    };
    m.anchor = [](const Board &b, int &x, int &y) {
        const uint32_t at = Block(b, 0);
        x = Word(b, at + At().x) - Word(b, At().cameraX);
        y = kGround - Word(b, at + At().height) + Word(b, At().cameraY);
    };
    return m;
}

} // namespace NEOGECOMP_ONE_GAME
} // namespace neogecomp::lastblade
