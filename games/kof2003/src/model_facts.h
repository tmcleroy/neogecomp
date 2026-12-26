// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// The King of Fighters 2003: its facts for the model viewer (runtime/model.h). Read from the game's own program: the
// routine that steps an object's animation (10542), begins one (10734), loads a frame (109F4) and goes past one (108A8).
//
// An action is a number up to 3FF (+22 of the object). A character's table of words (its address at B8C90) gives its
// list, and the lists are in the program ROMs at 280000 as the board's bank chip counts them: a long for each character,
// then a word for each list, how many words on it is; the word for list 0 is how many there are as well. A frame's record
// is its time, the boxes tested, four bytes, then a picture and where it goes (four bytes, and one more four after a
// picture's word with bit 11 set, three pictures at most), and two bytes of flags. The first: bits 0 to 3 a box of six
// bytes each, bit 5 where the action goes round to, 6 it goes round after this frame, 7 it ends. The second: bit 7 a
// sound's word, and what else is done, whose length is in a table at 109B4.
#pragma once

#include "../../../runtime/colour_parts.h"
#include "../../../runtime/fight.h"
#include "../../../runtime/kof_model.h"
#include "../../../runtime/model.h"

#include <algorithm>
#include <cstring>

namespace neogecomp::kof2003 {

using fight::Byte;
using fight::SetByte;
using fight::SetWord;
using fight::Word;

// (the side's fighter now on, as Facts has it)
inline uint32_t (*g_fighter)(const Board &b, int player) = nullptr;

constexpr uint32_t kCameraAcross = 0x1087BC, kCameraUp = 0x1087C0, kStageNumber = 0x1087BA;
constexpr uint32_t kTeamPicks = 0x107D0C, kTeamOrder = 0x107D12;
constexpr uint32_t kFirstObject = 0x100000, kObjectBytes = 0x180, kObjectCount = 0x50;
constexpr int kActions = 0x400, kFrames = 0x100;
// (what an object's block begins with the address of: the fighter's standing, as it is begun; stepping its action,
// pushing and being drawn, nothing else; an `rts`; and a fighter's shadow)
constexpr uint32_t kStand = 0x02580A, kStep = 0x026FA4, kNothing = 0x001768, kShadow = 0x0412A8;
constexpr uint8_t kEnds = 0x80, kGoesRound = 0x40, kRoundToHere = 0x20;

inline uint8_t RomByte(const Board &b, uint32_t at) {
    // (from 100000 on, as the bank chip counts: the ROMs after the first)
    const size_t place = at < 0x100000 ? at : 0x100000 + static_cast<size_t>(at & 0x7FFFFF);
    return place < b.program.size() ? b.program[place] : 0xFF;
}
inline uint32_t RomWord(const Board &b, uint32_t at) {
    return static_cast<uint32_t>(RomByte(b, at)) << 8 | RomByte(b, at + 1);
}
inline uint32_t RomLong(const Board &b, uint32_t at) {
    return RomWord(b, at) << 16 | RomWord(b, at + 2);
}
inline uint32_t RamLong(const Board &b, uint32_t at) {
    return static_cast<uint32_t>(Word(b, at) & 0xFFFF) << 16 | static_cast<uint32_t>(Word(b, at + 2) & 0xFFFF);
}
inline void SetLong(Board &b, uint32_t at, uint32_t value) {
    SetWord(b, at, static_cast<uint16_t>(value >> 16));
    SetWord(b, at + 2, static_cast<uint16_t>(value));
}

// (a frame of an action, as the viewer has it: never 0, a later one of the same action larger)
inline uint32_t FrameOf(int action, int frame) {
    return 0x1000000u | static_cast<uint32_t>(action) << 8 | static_cast<uint32_t>(frame);
}
inline int ActionOf(uint32_t frame) {
    return static_cast<int>(frame >> 8 & 0xFFFF);
}
inline uint32_t ListNumber(const Board &b, int character, int action) {
    return RomWord(b, RomLong(b, 0x0B8C90 + 4 * static_cast<uint32_t>(character)) + 2 * static_cast<uint32_t>(action));
}
// (where a list's first record is; 0: the character has no such list)
inline uint32_t ListAt(const Board &b, int character, uint32_t list) {
    const uint32_t base = 0x280000 + RomLong(b, 0x280000 + 4 * static_cast<uint32_t>(character));
    return list < RomWord(b, base) ? base + 2 * RomWord(b, base + 2 * list) : 0;
}
struct Record {
    uint8_t time = 0, flags = 0;
    uint32_t after = 0; // (where the next one is)
};
inline Record ReadRecord(const Board &b, uint32_t at) {
    Record r;
    r.time = RomByte(b, at);
    at += 6;
    for (int n = 0; n < 3; n++) {
        const uint32_t picture = RomWord(b, at);
        at += 4;
        if (!(picture & 0x800)) {
            break;
        }
    }
    r.flags = RomByte(b, at);
    const uint8_t done = RomByte(b, at + 1);
    at += 2;
    for (int n = 0; n < 4; n++) {
        at += r.flags >> n & 1 ? 6 : 0;
    }
    at += (done & 0x80 ? 2 : 0) + RomByte(b, 0x0109B4 + (done & 0x3F));
    r.after = at;
    return r;
}
// (the frame's record; `flagged`: the last one before it, or it, that the action goes round to)
inline uint32_t RecordAt(const Board &b, int character, uint32_t frame, int *flagged = nullptr) {
    uint32_t at = ListAt(b, character, ListNumber(b, character, ActionOf(frame)));
    const int number = static_cast<int>(frame & 0xFF);
    for (int n = 0; n <= number; n++) {
        const Record r = ReadRecord(b, at);
        if (flagged && (r.flags & kRoundToHere)) {
            *flagged = n;
        }
        if (n == number) {
            break;
        }
        at = r.after;
    }
    return at;
}

// The character's own palettes: its first sixteen, and from 80 on its effects' (the stages' are from C0 on, and 7F)
inline bool OwnPalette(uint8_t palette) {
    return (palette >= 0x10 && palette <= 0x1F) || (palette >= 0x80 && palette <= 0xBF);
}
// Where the data of a picture's piece is (0: there is none). The picture's number (its low ten bits) is into the
// character's pieces, at 100000 as the bank chip counts (loaded at 10AF8): a long for each character, then a word for each
// piece, how many words on it is, the first how many there are
inline uint32_t PieceAt(const Board &b, int character, uint32_t picture) {
    const uint32_t pieces = 0x100000 + RomLong(b, 0x100000 + 4 * static_cast<uint32_t>(character));
    picture &= 0x3FF;
    return picture < RomWord(b, pieces) ? pieces + 2 * RomWord(b, pieces + 2 * picture) : 0;
}
// Each picture of an action's list from the record `at` on: `each(where it is in the record, its piece's data)`
template <class Each> void ForPictures(const Board &b, int character, uint32_t at, const Each &each) {
    for (int n = 0; n < kFrames; n++) {
        const Record r = ReadRecord(b, at);
        for (uint32_t picture = at + 6, m = 0; m < 3; m++, picture += 4) {
            if (const uint32_t piece = PieceAt(b, character, RomWord(b, picture))) {
                each(picture, piece);
            }
            if (!(RomWord(b, picture) & 0x800)) {
                break;
            }
        }
        if (r.flags & (kEnds | kGoesRound)) {
            break;
        }
        at = r.after;
    }
}
// Whether an action draws anything of the character
inline bool Drawn(const Board &b, int character, uint32_t at) {
    bool drawn = false;
    ForPictures(b, character, at, [&](uint32_t, uint32_t piece) {
        const auto byte = [&](uint32_t place) { return RomByte(b, piece + place); };
        drawn = drawn || (OwnPalette(byte(0)) && !fight::kof_model::NoTiles(b, byte));
    });
    return drawn;
}
// How far up an action is put. One the game has in the air may have all its pictures' places below the ground, and where
// the character stands the game's test of what is on the screen (158E8, which does not know a picture turned over) then has
// it not drawn at all: up by as much as has them all pass (a picture's fourth byte is half its top's height)
inline int Lift(const Board &b, int character, uint32_t at) {
    int highest = -0x200, lowest = 0;
    ForPictures(b, character, at, [&](uint32_t picture, uint32_t piece) {
        if (RomByte(b, piece + 3)) { // (it has rows)
            const int top = 2 * static_cast<int8_t>(RomByte(b, picture + 3));
            highest = std::max(highest, top);
            lowest = std::min(lowest, top);
        }
    });
    return highest <= -16 ? -lowest : 0;
}

inline uint32_t AnimationAt(const Board &b, int character, int list, int index) {
    const int action = list * 256 + index;
    if (action >= kActions) {
        return 0;
    }
    const uint32_t number = ListNumber(b, character, action), at = ListAt(b, character, number);
    if (!at || !RomByte(b, at)) {
        return 0;
    }
    // (several actions are the same list: shown once)
    for (int before = 0; before < action; before++) {
        if (ListAt(b, character, ListNumber(b, character, before)) == at) {
            return 0;
        }
    }
    // (nor one with nothing drawn from its beginning to its end)
    return Drawn(b, character, at) ? FrameOf(action, 0) : 0;
}
inline int FrameTime(const Board &b, int character, uint32_t frame) {
    return std::max<int>(1, RomByte(b, RecordAt(b, character, frame)));
}
inline uint32_t NextFrame(const Board &b, int character, uint32_t frame) {
    int round = 0;
    const Record r = ReadRecord(b, RecordAt(b, character, frame, &round));
    if (r.flags & kGoesRound) {
        return FrameOf(ActionOf(frame), round);
    }
    return (r.flags & kEnds) || static_cast<int>(frame & 0xFF) + 1 >= kFrames ? 0 : frame + 1;
}

// The frame wanted (the viewer's), and the board's frame it was asked for in
inline uint32_t g_wanted = 0;
inline uint64_t g_wantedAt = 0;
inline uint16_t g_across = 0; // (where it stood as the animations began, and stays)
// Only the routine is changed here, as the board's frame begins: the game is in the middle of its own then, and may be
// reading the rest. That is done at the step routine itself (ModelStep)
inline void ShowFrame(Board &b, int, uint32_t frame) {
    const uint32_t at = g_fighter(b, 0);
    if (!g_wanted || b.frame - g_wantedAt > 1) {
        g_across = static_cast<uint16_t>(Word(b, at + 0x24));
    }
    g_wanted = frame;
    g_wantedAt = b.frame;
    if (!frame) {
        SetLong(b, at + 0x28, 0);
        SetByte(b, at + 0x0E, Byte(b, at + 0x0E) & ~0x0C);
    }
    SetLong(b, at, frame ? kStep : kStand);
}
// The frame's record given to the step routine as the action's next, which it then takes in itself; once it has, its time
// held, so that it never gets to the one after
inline void Give(Board &b, uint32_t at, uint32_t frame) {
    const int character = Word(b, at + 0x1E) & 0xFF;
    // (its frames' sounds and dust not made: bits 2 and 3; neither begun again nor held, 0 and 1)
    SetByte(b, at + 0x0E, static_cast<uint8_t>((Byte(b, at + 0x0E) & ~0x03) | 0x0C));
    // (on the ground, moving nowhere: an action's frames may move it)
    SetLong(b, at + 0x24, static_cast<uint32_t>(g_across) << 16);
    SetLong(b, at + 0x28, static_cast<uint32_t>(Lift(b, character, ListAt(b, character, ListNumber(b, character, ActionOf(frame))))) << 16);
    for (uint32_t n = 0x34; n < 0x44; n += 4) {
        SetLong(b, at + n, 0);
    }
    const uint32_t record = RecordAt(b, character, frame);
    const uint8_t number = static_cast<uint8_t>(frame);
    const bool there = Word(b, at + 0x22) == ActionOf(frame) && Byte(b, at + 0x4A) == number &&
                       RamLong(b, at + 0x44) == ReadRecord(b, record).after;
    SetByte(b, at + 0x4D, 0);
    SetByte(b, at + 0x4E, there ? 0x7F : 1);
    SetByte(b, at + 0x54, 0);
    if (!there) {
        SetWord(b, at + 0x22, static_cast<uint16_t>(ActionOf(frame)));
        SetWord(b, at + 0x48, static_cast<uint16_t>(ListNumber(b, character, ActionOf(frame))));
        SetLong(b, at + 0x44, record);
        SetByte(b, at + 0x4A, number);
        SetByte(b, at + 0x4B, 0);
        SetByte(b, at + 0x4C, 0);
    }
}

// (the hook at kStep)
inline bool ModelStep(M68K &c) {
    Board &b = static_cast<Board &>(c.bus);
    const uint32_t at = c.a[4] & 0xFFFFFF;
    if (g_wanted && b.frame - g_wantedAt <= 1 && at == g_fighter(b, 0)) {
        Give(b, at, g_wanted);
    }
    return false;
}

inline bool Is(const Board &b, uint32_t at, const char *name) {
    return !std::memcmp(&b.ram[(at & 0xFFFF) + 0x10], name, 8);
}
// Of the fighters and their shadows (each its own at +13E), only player 1's: the others neither stepped nor drawn, the
// other side's beside it, for the camera goes by the two of them
inline void Keep(Board &b, bool shadow) {
    const uint32_t one = g_fighter(b, 0), two = g_fighter(b, 1);
    for (uint32_t n = 0; n < kObjectCount; n++) {
        const uint32_t at = kFirstObject + n * kObjectBytes;
        if (Is(b, at, "FIGHTER ") && at != one) {
            SetLong(b, at, kNothing);
        } else if (Is(b, at, "SHADOW  ")) {
            const bool mine = static_cast<uint32_t>(Word(b, at + 0x13E) & 0xFFFF) == (one & 0xFFFF);
            SetLong(b, at, mine && shadow ? kShadow : kNothing);
        }
    }
    SetLong(b, two + 0x24, static_cast<uint32_t>(Word(b, one + 0x24) + 2) << 16);
    SetLong(b, two + 0x28, 0);
    for (uint32_t n = 0xA0; n < 0xC4; n++) {
        SetByte(b, two + n, 0); // (its boxes, the one that pushes the other away among them)
    }
}

inline const model::Description &Model(uint32_t (*fighter)(const Board &b, int player)) {
    g_fighter = fighter;
    static const model::Description d = [] {
        model::Description m;
        m.characters = {"Ash Crimson", "Duo Lon", "Shen Woo", "Terry Bogard", "Joe Higashi", "Tizoc", "Ryo Sakazaki",
                        "Robert Garcia", "Yuri Sakazaki", "Kim Kaphwan", "Chang Koehan", "Jhun Hoon", "Leona", "Ralf",
                        "Clark", "Gato", "Billy Kane", "Ryuji Yamazaki", "King", "Mai Shiranui", "Blue Mary",
                        "Benimaru Nikaido", "Shingo Yabuki", "Goro Daimon", "Athena Asamiya", "Hinako Shijou", "Malin",
                        "K'", "Maxima", "Whip", "Kyo Kusanagi", "Iori Yagami", "Chizuru Kagura", "Kusanagi", "Adelheid",
                        "Mukai", "Maki Kagura"};
        m.stages = {"Temple, autumn", "Railway", "Clock square", "Clock square, dark", "Egypt, night", "Shanghai",
                    "City at night", "Ruins", "Airship", "Stone hall", "Red cavern", "Egypt, dusk",
                    "Shanghai, evening", "City at night, green", "Ruins, mist"};
        m.walk = kWalkSelect;
        m.choose = [](Board &b, int character, int stage) {
            // (once the player has picked all three: FF is none yet)
            for (uint32_t at : {kTeamPicks, kTeamOrder}) {
                for (uint32_t side = 0; side < 2; side++) {
                    const uint8_t whose = static_cast<uint8_t>(side == 0 ? character : character ? 0 : 1);
                    for (uint32_t n = 0; n < 3 && Byte(b, at + 3 * side + 2) != 0xFF; n++) {
                        SetByte(b, at + 3 * side + n, static_cast<uint8_t>((Byte(b, at + 3 * side + n) & 0xC0) | whose)); // (the colour's bits kept)
                    }
                }
            }
            SetWord(b, kStageNumber, static_cast<uint16_t>(stage));
        };
        m.ready = [](const Board &b) { return Word(b, 0x10791C) == 3 && Byte(b, 0x107D5E) != 0; };
        m.begin = [](Board &b) {
            const uint32_t at = g_fighter(b, 0);
            g_across = static_cast<uint16_t>(Word(b, kCameraAcross) + NeoVideo::kWidth / 2);
            SetLong(b, at + 0x24, static_cast<uint32_t>(g_across) << 16);
            SetByte(b, at + 0x0F, Byte(b, at + 0x0F) | 2); // (facing right)
        };
        m.keep = Keep;
        m.lists = 4;
        m.animationAt = AnimationAt;
        m.frameTime = FrameTime;
        m.nextFrame = NextFrame;
        m.showFrame = ShowFrame;
        m.kind = [](uint8_t palette) {
            return OwnPalette(palette) ? NeoVideo::Parts::Model : NeoVideo::Parts::Stage;
        };
        m.anchor = [](const Board &b, int &x, int &y) {
            const uint32_t at = g_fighter(b, 0);
            x = Word(b, at + 0x24) - Word(b, kCameraAcross);
            y = 239 + Word(b, kCameraUp) - Word(b, at + 0x28) - (Word(b, at + 0x2C) >> 1);
        };
        return m;
    }();
    return d;
}

// The characters' colours: sixteen palettes a set, four sets a character, one after another from 102000 on. Each side's three
// are all loaded: 10, 20 and 30 on for player 1's, 40, 50 and 60 on for player 2's
inline const colours::Description &Colours() {
    static const colours::Description d = [] {
        constexpr uint32_t kFirst = 0x102000;
        colours::Description c;
        c.sets = {"A", "B", "C", "D"};
        c.palette = [](const Board &b, int character, int set, int row, uint16_t out[]) {
            return colours::InProgram(b, kFirst + 32 * static_cast<uint32_t>(16 * (4 * character + set) + row), out);
        };
        c.who = [](const Board &b, int side, int place, int &character) {
            character = Byte(b, kTeamOrder + static_cast<uint32_t>(3 * side + place)) & 0x3F; // (the other two bits: the colour)
            return character < static_cast<int>(Model(g_fighter).characters.size());
        };
        c.places = 3;
        c.placeSize = 0x10;
        c.firstPalette[0] = 0x10;
        c.firstPalette[1] = 0x40;
        c.parts = [](const Board &b, int character) {
            return colours::PartsOf(Model(g_fighter), 0xFFFF, b, character, [](const Board &board, int who, uint32_t frame, colours::Tiles &tiles) {
                uint32_t picture = RecordAt(board, who, frame) + 6;
                for (int n = 0; n < 3; n++, picture += 4) {
                    const uint32_t piece = PieceAt(board, who, RomWord(board, picture)), palette = piece ? RomByte(board, piece) : 0;
                    if (palette >= 0x10 && palette < 0x20) {
                        tiles[palette - 0x10] += RomByte(board, piece + 2) * RomByte(board, piece + 3);
                    }
                    if (!(RomWord(board, picture) & 0x800)) {
                        break;
                    }
                }
            });
        };
        return c;
    }();
    return d;
}

} // namespace neogecomp::kof2003
