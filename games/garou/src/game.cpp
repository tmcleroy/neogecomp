// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// Garou: Mark of the Wolves: its facts for the training mode (runtime/fight.h).
//
// Where Garou keeps its fighters, their life, power and boxes: found in the game's own memory as it runs here, and
// checked against two public descriptions of it (no code taken from either): Dammit's Garou hit box viewer for MAME-rr
// (the object blocks, how a box is laid out and where its data comes from) and peon2's fbneo-training-mode (life, power,
// the timer and the combo counter). What the game does with them (the routine that tests every attack, the animation
// step that sets a fighter's boxes, the bank each fighter's box data is in) is read from the game's own program.
#include "../../../runtime/fight.h"
#include "../../../runtime/native68k.h"

#include <algorithm>

namespace neogecomp {

namespace {
    // (a fighter's block, 100 bytes apart; the stage's block with the camera; the objects a fighter throws, three each)
    constexpr uint32_t kPlayer1 = 0x100400, kSpace = 0x100, kStage = 0x100E00;
    constexpr uint32_t kShots[2][3] = {{0x100600, 0x100800, 0x100A00}, {0x100700, 0x100900, 0x100B00}};
    // (the round's state, 0 outside one; its clock: seconds in BCD, then the frames of the second)
    constexpr uint32_t kMatch = 0x10748A, kClock = 0x107490;

    uint32_t Block(int player) {
        return kPlayer1 + static_cast<uint32_t>(player) * kSpace;
    }
    uint32_t Long(const Board &b, uint32_t address) {
        return static_cast<uint32_t>(fight::Word(b, address)) << 16 | static_cast<uint32_t>(fight::Word(b, address + 2) & 0xFFFF);
    }
    int ScreenLeft(const Board &b) {
        return fight::Word(b, kStage + 0x20);
    }

    // ---- The program's banks ----
    // The cartridge's program above 200000 is one of its banks, chosen by a word written to 2FFFC0; each character's
    // boxes are in the bank its table (at 11A44, a long for each character) names. As the board's own SMA chip chooses it.
    uint32_t BankBase(uint16_t select) {
        static constexpr uint32_t kOffsets[54] = {
            0x000000, 0x100000, 0x200000, 0x300000, 0x280000, 0x380000, 0x2d0000, 0x3d0000, 0x2f0000, 0x3f0000, 0x400000,
            0x500000, 0x420000, 0x520000, 0x440000, 0x540000, 0x498000, 0x598000, 0x4a0000, 0x5a0000, 0x4a8000, 0x5a8000,
            0x4b0000, 0x5b0000, 0x4b8000, 0x5b8000, 0x4c0000, 0x5c0000, 0x4c8000, 0x5c8000, 0x4d0000, 0x5d0000, 0x458000,
            0x558000, 0x460000, 0x560000, 0x468000, 0x568000, 0x470000, 0x570000, 0x478000, 0x578000, 0x480000, 0x580000,
            0x488000, 0x588000, 0x490000, 0x590000, 0x5d0000, 0x5d8000, 0x5e0000, 0x5e8000, 0x5f0000, 0x5f8000};
        static constexpr int kBits[6] = {12, 14, 6, 7, 9, 5};
        uint32_t index = 0;
        for (int bit : kBits) {
            index = index << 1 | ((select >> bit) & 1u);
        }
        return 0x100000 + (index < 54 ? kOffsets[index] : 0);
    }
    uint8_t ProgramByte(const Board &b, uint32_t address, uint32_t bank) {
        address &= 0xFFFFFF;
        const size_t at = address < 0x100000 ? address : address < 0x200000 ? address : bank + (address & 0xFFFFF);
        return at < b.program.size() ? b.program[at] : 0;
    }
    // (a character's bank: the word at 11A44 + 4 * character)
    uint32_t BankOf(const Board &b, int character) {
        const size_t at = 0x11A44 + 4 * static_cast<size_t>(character & 0x3F);
        return at + 1 < b.program.size() ? BankBase(static_cast<uint16_t>(b.program[at] << 8 | b.program[at + 1])) : 0x100000;
    }

    // ---- The boxes ----
    // A box is five bytes: its id, then its top, bottom, left and right from the object's place in 4-pixel steps (signed,
    // right and left as for an object that faces left, scaled by the object's size). What an id is: 0 the body that pushes,
    // 1 to 6 where the object is hit, 10 to 1F where an attack is guarded (the proximity guard), 20 and more an attack.
    // (7 to F: not seen in use)
    HitBox::Kind KindOf(int id, bool &known) {
        known = true;
        if (id == 0) {
            return HitBox::Push;
        }
        if (id <= 6) {
            return HitBox::Hurt;
        }
        if (id >= 0x10 && id < 0x20) {
            return HitBox::Guard;
        }
        if (id >= 0x20) {
            return HitBox::Attack;
        }
        known = false;
        return HitBox::Hurt;
    }
    // Whether the object faces right (its sprite is turned: the sign of its word at 6A, against the low bit of its byte at 71)
    bool Flipped(const Board &b, uint32_t block) {
        return (fight::Word(b, block + 0x6A) < 0) != ((fight::Byte(b, block + 0x71) & 1) != 0);
    }
    void PutBox(const Board &b, uint32_t block, int top, int bottom, int left, int right, HitBox::Kind kind, uint8_t owner,
                std::vector<HitBox> &out) {
        const int scale = static_cast<int>(fight::Byte(b, block + 0x73)) + 1;
        const int flip = Flipped(b, block) ? 1 : -1;
        const int x = fight::Word(b, block + 0x20) - ScreenLeft(b);
        const int y = 224 - fight::Word(b, block + 0x28) - fight::Word(b, block + 0x24) + fight::Word(b, kStage + 0x28) - 4;
        auto s = [&](int v) { return ((v * scale) >> 8) * 4; };
        // (a positive left is behind an object that faces right)
        const int xl = x - s(left) * flip, xr = x - s(right) * flip;
        const int yt = y - s(top), yb = y - s(bottom);
        HitBox box{static_cast<float>(std::min(xl, xr)), static_cast<float>(std::min(yt, yb)), static_cast<float>(std::max(xl, xr)),
                   static_cast<float>(std::max(yt, yb)), kind};
        box.owner = owner;
        out.push_back(box);
    }
    // Whether the object's attack can still land this frame: not once it has (its 0xAC byte is set when it does, for
    // the rest of the move), and not while its projectile is held
    bool CanHit(const Board &b, uint32_t block, bool shot) {
        if (fight::Byte(b, block + 0xAC)) {
            return false;
        }
        return !shot || static_cast<int8_t>(fight::Byte(b, block + 0xE9)) <= 0;
    }
    void ReadObject(const Board &b, uint32_t block, uint8_t owner, bool shot, std::vector<HitBox> &out) {
        const uint32_t list = Long(b, block + 0x7A);
        const unsigned count = std::min<unsigned>(list >> 24, 16);
        const uint32_t bank = BankOf(b, fight::Word(b, block + 0x10));
        // (an object the game cannot be hit at, in its dash back and its few frames of waking: its hurt boxes are not there)
        const bool hittable = fight::Byte(b, block + 0xB3) == 0;
        for (unsigned n = 0; n < count; n++) {
            const uint32_t at = (list & 0xFFFFFF) + 5 * n;
            const int id = ProgramByte(b, at, bank);
            bool known;
            HitBox::Kind kind = KindOf(id, known);
            if (!known || (kind == HitBox::Push)) {
                continue; // (the pushing body is kept elsewhere: see ReadPush)
            }
            if (kind == HitBox::Hurt && !hittable) {
                continue;
            }
            if (kind == HitBox::Attack && !CanHit(b, block, shot)) {
                continue;
            }
            if (shot) {
                kind = kind == HitBox::Attack ? HitBox::ShotAttack : kind == HitBox::Hurt ? HitBox::ShotHurt : kind;
            }
            const int top = static_cast<int8_t>(ProgramByte(b, at + 1, bank)), bottom = static_cast<int8_t>(ProgramByte(b, at + 2, bank));
            const int left = static_cast<int8_t>(ProgramByte(b, at + 3, bank)), right = static_cast<int8_t>(ProgramByte(b, at + 4, bank));
            PutBox(b, block, top, bottom, left, right, kind, owner, out);
        }
    }
    // The body that pushes the other fighter: its box is in one of four tables in the program's fixed part (8 bytes for
    // each character), the one chosen by what the fighter is doing, as the routine at 355C6 chooses
    void ReadPush(const Board &b, uint32_t block, uint8_t owner, std::vector<HitBox> &out) {
        uint32_t table = 0x359B0;
        if (!(Long(b, block + 0xC2) & 2)) {
            table = 0x35AB0;
            if (Long(b, block + 0x28)) {
                // (in the air: the routine at 3561A's answer is "equal" unless the fighter is in one of its states)
                bool equal;
                if (Long(b, block + 0xC6) != 0 || (Long(b, block + 0xCA) & 0xFFFFFFDE) != 0) {
                    equal = (fight::Byte(b, block + 0xBB) & 0x10) == 0;
                } else {
                    equal = true;
                }
                if (equal && (Long(b, block + 0xCA) & 0xFFFFE01E) != 0) {
                    table = 0x35BB0;
                }
            } else {
                table = (Long(b, block + 0xC2) & 0x14000046) != 0 ? 0x359B0 : 0x358B0;
            }
        }
        const uint32_t at = table + 8 * static_cast<uint32_t>(fight::Word(b, block + 0x10) & 0xFFFF);
        PutBox(b, block, static_cast<int8_t>(ProgramByte(b, at + 1, 0)), static_cast<int8_t>(ProgramByte(b, at + 2, 0)),
               static_cast<int8_t>(ProgramByte(b, at + 3, 0)), static_cast<int8_t>(ProgramByte(b, at + 4, 0)), HitBox::Push, owner, out);
    }

    // ---- The facts ----
    fight::Facts Facts() {
        fight::Facts f;
        // (Start training: its How to play, then the character select, frames after both players joined, nothing pressed)
        f.selectAfterJoin = 2740;
        // (the player select: the byte at 100026 has a bit for each side that has chosen, 1 for player 1 and 2 for player 2)
        f.chosen = [](const Board &b, int p) { return (fight::Byte(b, 0x100026) >> p & 1) != 0; };
        // (then the T.O.P. set, both sides at once once both have their character: the byte at 10AB8E has a bit for each
        // side that has set it, as 100026's)
        f.laterBegun = [](const Board &b) { return fight::Byte(b, 0x100026) == 3; };
        f.laterChosen = [](const Board &b, int p) { return (fight::Byte(b, 0x10AB8E) >> p & 1) != 0; };
        f.fighting = [](const Board &b) {
            return fight::GameRunning(b, kPlayer1) && fight::Byte(b, kMatch) != 0 && Long(b, kPlayer1) != 0;
        };
        // (the round's number, 1 the first of a match: counted on as a round is won, set to 1 for the next match's)
        f.round = [](const Board &b) { return static_cast<int>(fight::Byte(b, 0x10743D)); };
        f.screenX = [](const Board &b, int p) { return fight::Word(b, Block(p) + 0x20) - ScreenLeft(b); };
        f.airborne = [](const Board &b, int p) { return fight::Word(b, Block(p) + 0x28) > 0; };
        // (the game's own side: bit 7 of the byte at 58 set, it faces left. The boxes are turned by what the sprite shows
        // instead, which differs for the frames of a turn)
        f.facingRight = [](const Board &b, int p) { return (fight::Byte(b, Block(p) + 0x58) & 0x80) == 0; };
        // (the byte is the life less one: 0 is one point left, FF (what a knock out leaves) none)
        f.life = [](const Board &b, int p) { return static_cast<int>(static_cast<int8_t>(fight::Byte(b, Block(p) + 0x8E))) + 1; };
        f.setLife = [](Board &b, int p, int life) { fight::SetByte(b, Block(p) + 0x8E, static_cast<uint8_t>(std::max(life, 1) - 1)); };
        f.lifeFull = 0x79;
        f.fillPower = [](Board &b, int p) { fight::SetByte(b, Block(p) + 0xBE, 0x80); };
        f.clockValue = [](const Board &b) { return fight::Word(b, kClock) & 0xFFFF; };
        f.holdClock = [](Board &b) {
            if (fight::Byte(b, kClock) < 0x60) {
                fight::SetByte(b, kClock, 0x60);
            }
        };
        f.act = [](const Board &b, int p) {
            const uint32_t at = Block(p);
            const unsigned state = static_cast<unsigned>(fight::Word(b, at + 0x60)) & 0xFFFF;
            // (its stun: 1 reeling from a hit, 2 held in a guard)
            const uint8_t stun = fight::Byte(b, at + 0x90);
            if (stun == 1) {
                return fight::Act::Hit;
            }
            if (stun == 2) {
                return fight::Act::Guard;
            }
            // (the routine that runs a fighter who may begin any move: standing, walking, crouching, and the end of a guard
            // or a hit that lets an attack out at once, whatever the animation still shows. As pressing a button frame by
            // frame shows: the first frame it runs is the first an attack comes out at the usual delay of 3 frames)
            if (Long(b, at) == 0x00021FDC) {
                return fight::Act::Free;
            }
            // (jumping, hopping and dashing: an attack comes out at once from each, not from a dash back)
            if (state >= 0x08 && state <= 0x19) {
                return fight::Act::Free;
            }
            if ((state >= 0x196 && state < 0x200) || state >= 0x235) {
                return fight::Act::Hit;
            }
            return fight::Act::Busy;
        };
        // (the byte at +12 of a fighter's block is 3 while the computer plays it, and the player's number (1, 2) for a person: the game then reads the
        // pad's words and not its own moves; the test is at 020CA0)
        f.givenToPerson = [](Board &b, int p) { fight::SetByte(b, Block(p) + 0x12, static_cast<uint8_t>(p + 1)); };
        f.boxes = [](const Board &b, std::vector<HitBox> &out) {
            for (int p = 0; p < 2; p++) {
                ReadObject(b, Block(p), static_cast<uint8_t>(p), false, out);
                ReadPush(b, Block(p), static_cast<uint8_t>(p), out);
            }
            for (int p = 0; p < 2; p++) {
                const uint8_t active = fight::Byte(b, Block(p) + 0xA4);
                for (int n = 0; n < 3; n++) {
                    if (active & (1u << n)) {
                        ReadObject(b, kShots[p][n], static_cast<uint8_t>(p), true, out);
                    }
                }
            }
        };
        f.boxKinds = 1u << HitBox::Hurt | 1u << HitBox::Attack | 1u << HitBox::Guard | 1u << HitBox::Push |
                     1u << HitBox::ShotHurt | 1u << HitBox::ShotAttack;
        // (the routine that tests every attack against every fighter: an attack that lands is taken in there, its 0xAC
        // byte set, so after the frame it is gone)
        f.start = [](Board &) {
            static bool added = false;
            if (!added) {
                added = true;
                AddHook(0x035190, "boxes tested", fight::BoxesTested);
            }
        };
        return f;
    }
} // namespace

const Game &ThisGame() {
    static const Game game = [] {
        Game g = fight::MakeGame(Facts());
        g.soundtrack = {Soundtrack::Driver::SnkTable, 0x3038, 0x20, 0, 0, 0x20, 0x0A};
        return g;
    }();
    return game;
}

} // namespace neogecomp
