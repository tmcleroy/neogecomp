// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// Breakers and Breakers Revenge for the model viewer (runtime/model.h): Visco's engine, the same in both but for where
// it keeps things (Places, from each game's model_facts.cpp). The places in the comments are Breakers Revenge's.
//
// A fighter's animation is a list (its routine 0227E6): each picture has a word for its time, its number, its boxes'
// number, a byte for its place among the sprites and a byte that says three words follow (how far it is moved across and
// down, and its turns). A word below 0 is something to do instead: 0 on from another list, 1 the last picture held, the
// others (moves, sounds, objects, hits) gone past here by their lengths. A list may have the fighter's boxes and hits set
// in a row (its routine 023384), ended by a 0.
//
// Each character has a routine that sets it up, with its lists' first place, its boxes' table and its own code's place in
// it. The lists have no table: they follow each other, and what begins one has its place, so every place among them that
// the character's own code and lists name is tried, and those that read as a list to its end are its animations.
#pragma once

#include "one_game.h"
#include "colour_parts.h"
#include "fight.h"
#include "model.h"

#include <algorithm>
#include <vector>

namespace neogecomp::breakers {
inline namespace NEOGECOMP_ONE_GAME {

using fight::Byte;
using fight::SetByte;
using fight::SetWord;
using fight::Word;

// Where a game keeps it all
struct Places {
    uint32_t player1 = 0;         // the first fighter's block (the second 560 on)
    uint32_t chosen = 0;          // a byte for each side: 0 once it has its character
    uint32_t phase = 0, fight = 0; // what the round loop is at, and the routine that is the fight itself
    uint32_t objects = 0;         // what the fighters and the round made
    uint32_t stages = 0;          // the matches' stages (a word each)
    uint32_t setUps = 0;          // the characters' routines that set them up (a long each)
    std::vector<uint32_t> firsts; // each character's first picture (they follow each other), and the first after them all
    uint32_t end = 0;             // where the last character's lists are over
};

namespace engine {
    constexpr int kPicturesMost = 0xFF, kMiddle = 320;
    constexpr uint32_t kSpace = 0x560;
    constexpr uint32_t kCameraX = 0x103A2A, kCameraY = 0x103A26, kFloor = 0x103A22;
    constexpr uint32_t kDebug = 0x10007D;
    constexpr uint8_t kDebugStages = 0x20;
    // In a fighter's block: its character, its place, which way it faces (FF left), the body that pushes (four words)
    constexpr uint32_t kCharacter = 0x14, kX = 0x20E, kY = 0x212, kFacing = 0x208, kPushBox = 0x238;
    // (held as a hit holds both fighters: shaking, and the frames left, its list and its own code not gone on with: 01FF20)
    constexpr uint32_t kShaking = 0x2B9, kHeldFor = 0x2BA;
    // (its list: the frames left of its picture, the picture, its boxes, how far it is moved and its turns, and how far it
    // is made smaller)
    constexpr uint32_t kTime = 0x2D4, kPicture = 0x2D8, kBoxes = 0x2DA, kMoved = 0x2E6, kTurns = 0x2EA, kSmaller = 0x2EC;
    // (its place a frame ago, and how far it slid since it last made dust: 020874)
    constexpr uint32_t kLastX = 0x30C, kSlid = 0x1B2;
    // The objects: 16 of A4 bytes, then 86 bytes each; a word that is 0 for a free one, a byte for
    // whose it is (0 player 1's), and one for neither fighter's (027A84, 027B78)
    constexpr uint32_t kSmallObjects = 0xA40, kObjectsEnd = 0x1B00, kSide = 0x24, kNeutral = 0x25;
    constexpr uint32_t kObjectSpace = 0xA4, kSmallObjectSpace = 0x86;
    // (where a set-up puts the character's first list and its own code: move.l #..,x(a4))
    constexpr uint32_t kFirstList = 0x2D0, kOwnCode = 0x1C6;

    // (one game in a program: its places)
    inline Places &At() {
        static Places places;
        return places;
    }
    inline uint32_t Block(int player) {
        return At().player1 + static_cast<uint32_t>(player) * kSpace;
    }
    inline uint32_t RomWord(const Board &b, uint32_t at) {
        return at + 1 < b.program.size() ? static_cast<uint32_t>(b.program[at]) << 8 | b.program[at + 1] : 0;
    }
    inline uint32_t RomLong(const Board &b, uint32_t at) {
        return RomWord(b, at) << 16 | RomWord(b, at + 2);
    }

    // --- The animations ---
    struct Picture {
        uint32_t number = 0;
        int time = 1, x = 0, y = 0;
        uint32_t turns = 0;
        bool operator==(const Picture &o) const = default;
    };
    // The bytes after each thing to do (their routines at 0904EE; 255: none a list has; 16 and 17 have as many as they say)
    constexpr uint8_t kLengths[80] = {6, 0, 2, 2, 2, 2, 2, 4, 8, 4, 4, 4, 4, 6, 4, 2, 0,  0,  6,  4,  4,  6, 6, 6, 8, 0, 4,
                                      6, 6, 0, 4, 8, 0, 0, 0, 0, 0, 0, 2, 4, 0, 0, 2, 2,  0,  4,  4,  4,  4, 4, 6, 0, 0, 255,
                                      4, 4, 4, 2, 2, 4, 2, 0, 4, 6, 6, 4, 2, 2, 2, 2, 2,  4,  4,  6,  8,  12, 16, 12, 8, 6};
    constexpr uint32_t kOn = 0, kHold = 1, kRow = 0x35, kElsewhere = 0x36, kRowOver = 0x4A;

    // The list at a place: its pictures (none: it is not one), and where it is over
    inline std::vector<Picture> Read(const Board &b, uint32_t &at) {
        std::vector<Picture> all;
        bool row = false;
        for (int n = 0; n < 0x800 && all.size() < kPicturesMost; n++) {
            const uint32_t word = RomWord(b, at);
            if (word < 0x8000) {
                if (row && !word) {
                    row = false;
                    at += 2;
                    continue;
                }
                row = false;
                // (a time no list has: not a list)
                if (word > 0x200) {
                    return {};
                }
                Picture p{RomWord(b, at + 2), std::max(static_cast<int>(word), 1)};
                const bool moved = (RomWord(b, at + 6) & 0xFF) != 0;
                if (moved) {
                    p.x = static_cast<int16_t>(RomWord(b, at + 8));
                    p.y = static_cast<int16_t>(RomWord(b, at + 10));
                    p.turns = RomWord(b, at + 12);
                }
                if (p.number >= 0x1600) {
                    return {};
                }
                all.push_back(p);
                at += moved ? 14 : 8;
                continue;
            }
            const uint32_t what = word & 0x7FFF;
            at += 2;
            if (what == kRow) {
                row = true;
                continue;
            }
            row = row && what >= kElsewhere && what < kRowOver;
            if (what >= 80) {
                return {};
            }
            if (what == 16 || what == 17) {
                at += 4 + (RomWord(b, at + 2) + 1) / 2 * 2;
                continue;
            }
            at += kLengths[what];
            if (what == kOn || what == kHold || what == kElsewhere) {
                return all;
            }
        }
        return {};
    }

    // What a character's set-up puts at a place in its block (move.l #value,at(a4), before its rts)
    inline uint32_t SetUp(const Board &b, int character, uint32_t place) {
        uint32_t at = RomLong(b, At().setUps + 4 * static_cast<uint32_t>(character));
        for (int n = 0; n < 0x80 && RomWord(b, at) != 0x4E75; n++, at += 2) {
            if (RomWord(b, at) == 0x297C && RomWord(b, at + 6) == place) {
                return RomLong(b, at + 2);
            }
        }
        return 0;
    }

    // A picture's character (-1: nobody's, an effect's or nothing at all)
    inline int OwnerOf(const Board &b, uint32_t picture) {
        const std::vector<uint32_t> &firsts = At().firsts;
        const auto after = std::upper_bound(firsts.begin(), firsts.end(), picture);
        return after == firsts.begin() || after == firsts.end() ? -1 : static_cast<int>(after - firsts.begin()) - 1;
    }

    // A character's animations, found once: in their order in the program, the same one twice left out, and those of the
    // others as they are thrown, which are among the thrower's
    inline const std::vector<std::vector<Picture>> &Animations(const Board &b, int character) {
        const int characters = static_cast<int>(At().firsts.size()) - 1;
        static std::vector<std::vector<std::vector<Picture>>> found(static_cast<size_t>(characters));
        std::vector<std::vector<Picture>> &all = found[static_cast<size_t>(std::clamp(character, 0, characters - 1))];
        if (all.empty()) {
            const uint32_t first = SetUp(b, character, kFirstList), code = SetUp(b, character, kOwnCode);
            const uint32_t end = character + 1 < characters ? SetUp(b, character + 1, kOwnCode) : At().end;
            std::vector<uint32_t> named{first};
            for (uint32_t at = code; at + 4 <= end; at += 2) {
                const uint32_t place = RomLong(b, at);
                if (place > first && place < end && !(place & 1)) {
                    named.push_back(place);
                }
            }
            std::sort(named.begin(), named.end());
            uint32_t over = 0;
            for (uint32_t place : named) {
                // (a place in the middle of the last one: where it goes round to)
                if (place < over) {
                    continue;
                }
                uint32_t at = place;
                std::vector<Picture> pictures = Read(b, at);
                if (!pictures.empty()) {
                    over = at;
                    bool own = false, others = false;
                    for (const Picture &p : pictures) {
                        const int owner = OwnerOf(b, p.number);
                        own = own || owner == character;
                        others = others || (owner >= 0 && owner != character);
                    }
                    if (own && !others && std::find(all.begin(), all.end(), pictures) == all.end()) {
                        all.push_back(std::move(pictures));
                    }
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
    inline int FrameTime(const Board &b, int character, uint32_t frame) {
        return PictureOf(b, character, frame).time;
    }
    inline uint32_t NextFrame(const Board &b, int character, uint32_t frame) {
        return (frame & 0xFF) + 1 < Animations(b, character)[AnimationOf(frame)].size() ? frame + 1 : 0;
    }

    // (held while it slid, a fighter would go on making dust)
    inline void NoSliding(Board &b, uint32_t at) {
        SetWord(b, at + kLastX, static_cast<uint16_t>(Word(b, at + kX)));
        SetWord(b, at + kSlid, 0);
    }

    // A frame's tiles by palette, for the colour editor (colour_parts.h): a picture is in one, so many on from the fighter's
    // first by its turns' high byte (020BEE), and begins with its rows and its columns
    inline void CountTiles(const Board &b, int character, uint32_t frame, colours::Tiles &tiles) {
        const Picture &p = PictureOf(b, character, frame);
        const uint32_t place = RomWord(b, 0x100000 + 4 * p.number) << 16 | RomWord(b, 0x100002 + 4 * p.number);
        const uint32_t at = place - (place >= 0x200000 ? 0x100000 : 0);
        const uint32_t row = static_cast<uint32_t>(p.turns) >> 8 & 0xFF;
        if (row < colours::kRows && at + 1 < b.program.size()) {
            tiles[row] += b.program[at] * b.program[at + 1];
        }
    }

    // Held as by a hit, with the picture put where its list would have left it
    inline void ShowFrame(Board &b, int character, uint32_t frame) {
        const uint32_t at = Block(0);
        SetByte(b, at + kShaking, 0);
        if (!frame) {
            SetWord(b, at + kHeldFor, 0);
            SetWord(b, at + kTime, 1); // (its own list on from its next picture)
            return;
        }
        const Picture &p = PictureOf(b, character, frame);
        SetWord(b, at + kHeldFor, 2);
        SetWord(b, at + kPicture, static_cast<uint16_t>(p.number));
        SetWord(b, at + kBoxes, 0);
        SetWord(b, at + kMoved, static_cast<uint16_t>(p.x));
        SetWord(b, at + kMoved + 2, static_cast<uint16_t>(p.y));
        SetWord(b, at + kTurns, static_cast<uint16_t>(p.turns));
        SetWord(b, at + kSmaller, 0);
        SetWord(b, at + kY, static_cast<uint16_t>(Word(b, kFloor)));
        NoSliding(b, at);
    }

    // The second fighter beside the first, held, with no boxes (number 0 has none in every character's table) and no body
    inline void Keep(Board &b, bool) {
        const uint32_t one = Block(0), two = Block(1);
        SetByte(b, two + kShaking, 0);
        SetWord(b, two + kHeldFor, 2);
        SetWord(b, two + kBoxes, 0);
        SetWord(b, two + kX, static_cast<uint16_t>(Word(b, one + kX) + 1));
        SetWord(b, two + kY, static_cast<uint16_t>(Word(b, kFloor)));
        NoSliding(b, two);
        for (uint32_t n = 0; n < 8; n += 2) {
            SetWord(b, two + kPushBox + n, 0);
        }
        // (what the second fighter made, dust or a shot, is taken away, and with an animation shown what the first made too;
        // the round's own is left)
        const bool shown = Word(b, one + kHeldFor) > 0;
        const uint32_t objects = At().objects;
        for (uint32_t at = objects; at < objects + kObjectsEnd; at += at < objects + kSmallObjects ? kObjectSpace : kSmallObjectSpace) {
            if (Word(b, at) && !Byte(b, at + kNeutral) && (shown || Byte(b, at + kSide))) {
                SetWord(b, at, 0);
            }
        }
    }
} // namespace engine

// The stages in other games, and theirs in it (runtime/guest.h), but for the tunes: the stages' palettes are below 5F, 5F the
// shadows', 80 to BF the fighters'
inline guest::Stages TheStages() {
    using namespace engine;
    guest::Stages s;
    s.scenery = [](int, uint8_t palette) { return palette < 0x5F; };
    s.fighter = [](int, uint8_t palette) { return palette >= 0x80 && palette < 0xC0; };
    s.camera = [](const Board &b, guest::Camera &c) {
        // (the ground is at a height of the stage's own, and on the picture's line 204 with the camera at rest)
        c = {Word(b, kCameraX), Word(b, kCameraX + 0x14), Word(b, kCameraX + 0x16) - NeoVideo::kWidth, Word(b, kFloor) - 204 - Word(b, kCameraY)};
    };
    s.aim = [](Board &b, int x, int) {
        const guest::Stand at = guest::StandFor(Word(b, kCameraX), x, 90, 222);
        SetWord(b, Block(0) + kX, static_cast<uint16_t>(at.one));
        SetWord(b, Block(1) + kX, static_cast<uint16_t>(at.two));
    };
    s.floor = 204;
    return s;
}

// The description but for its names
inline model::Description Describe(const Places &places) {
    using namespace engine;
    At() = places;
    model::Description m;
    m.lists = 2;
    m.choose = [](Board &b, int character, int stage) {
        // (once both sides have their character)
        if (!Byte(b, At().chosen) && !Byte(b, At().chosen + 1)) {
            SetWord(b, Block(0) + kCharacter, static_cast<uint16_t>(character));
            // (the stage is one of the two characters', by chance; with a bit of the game's own debug settings on it is a list's,
            // the match's number in: 01B096)
            SetByte(b, kDebug, Byte(b, kDebug) | kDebugStages);
            for (uint32_t n = 0; n < 16; n++) {
                SetWord(b, At().stages + 2 * n, static_cast<uint16_t>(stage));
            }
        }
    };
    m.ready = [](const Board &b) {
        return (static_cast<uint32_t>(Word(b, At().phase) & 0xFFFF) << 16 | static_cast<uint32_t>(Word(b, At().phase + 2) & 0xFFFF)) == At().fight;
    };
    m.begin = [](Board &b) {
        SetByte(b, kDebug, Byte(b, kDebug) & ~kDebugStages);
        SetWord(b, Block(0) + kX, kMiddle);
        SetByte(b, Block(0) + kFacing, 0);
        SetWord(b, kCameraX, kMiddle - NeoVideo::kWidth / 2);
    };
    m.keep = Keep;
    m.animationAt = AnimationAt;
    m.frameTime = FrameTime;
    m.nextFrame = NextFrame;
    m.showFrame = ShowFrame;
    // (player 1's sprites are in palettes 80 to 9F, player 2's in A0 to BF; 5F is the shadows', the stages' are below)
    m.kind = [](uint8_t palette) {
        const bool second = palette >= 0xA0 && palette < 0xC0;
        return palette < 0x60 ? NeoVideo::Parts::Stage : second ? NeoVideo::Parts::Neither : NeoVideo::Parts::Model;
    };
    m.anchor = [](const Board &b, int &x, int &y) {
        x = Word(b, Block(0) + kX) - Word(b, kCameraX);
        y = Word(b, Block(0) + kY) - Word(b, kCameraY);
    };
    return m;
}

} // namespace NEOGECOMP_ONE_GAME
} // namespace neogecomp::breakers
