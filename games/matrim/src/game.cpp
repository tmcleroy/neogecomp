// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// Power Instinct Matrimelee: its facts for the training mode (runtime/fight.h).
//
// Where Matrimelee keeps its fighters, their life, power and boxes: found in the game's own memory as it runs here and
// read from its program (the routine that tests every attack, the one that pushes the fighters apart, the clock's),
// with peon2's fbneo-training-mode script for the game as a check on the life, power and side addresses (no code taken
// from it).
#include "../../../runtime/fight.h"
#include "../../../runtime/native68k.h"
#include "../../../runtime/noise_guest.h"
#include "../../../runtime/noise_wide.h"
#include "model_facts.h"
#include "songs.h"

#include <algorithm>

namespace neogecomp {

namespace {
    // (a fighter's block, 1CC bytes: player 1's above player 2's; the game's work RAM at 108000 is its a5)
    constexpr uint32_t kPlayer1 = 0x102F56, kPlayer2 = 0x102D8A;
    // (the objects the collision pass tests against the fighters: one kept apart at 1034BA, and the rest listed afresh
    // each frame, a word count at 10B8A8 and then a long for each, those of 103686 on (1CC apart) that are in use and can
    // hit or be hit)
    constexpr uint32_t kOther = 0x1034BA, kShotCount = 0x10B8A8, kShotList = 0x10B8AA;
    // (the fight's own task: the round under way while its step is the fight's main one, at 7889A; the clock: seconds
    // and their fraction, 16.16, and the round's first value after it, 100 for a round without one)
    constexpr uint32_t kFightTask = 0x108210, kFightStep = 0x07889A, kClock = 0x10B90A, kClockStart = 0x10B90E;
    // (the camera, as the sprites are drawn: x at 10B142 and its shake at 10B14A; y at 10B146, the stage's height at
    // 10B138, and its shake at 10B14C)
    constexpr uint32_t kCameraX = 0x10B142, kShakeX = 0x10B14A, kCameraY = 0x10B146, kStageHeight = 0x10B138, kShakeY = 0x10B14C;
    // (the character select: a block for each side, 30 bytes apart, its byte at 10B82C FF once that side has chosen)
    constexpr uint32_t kChosen = 0x10B82C;
    // (each fighter's life is out of its character's own most (140 to 200); counted here in parts of 60000 of a full bar,
    // so a share of the bar is alike for every character)
    constexpr int kLifeFull = 60000;

    uint32_t Block(int player) {
        return player ? kPlayer2 : kPlayer1;
    }
    uint32_t Long(const Board &b, uint32_t address) {
        return static_cast<uint32_t>(fight::Word(b, address)) << 16 | static_cast<uint32_t>(fight::Word(b, address + 2) & 0xFFFF);
    }
    // Data the program points at: its fixed part below 100000, the work RAM, and the bank at 200000 (box lists are there)
    uint8_t DataByte(const Board &b, uint32_t address) {
        address &= 0xFFFFFF;
        if (address >= 0x100000 && address < 0x200000) {
            return fight::Byte(b, address);
        }
        const size_t at = address < 0x100000 ? address : address < 0x300000 ? b.l.bankBase + (address & 0xFFFFF) : b.program.size();
        return at < b.program.size() ? b.program[at] : 0;
    }
    int DataWord(const Board &b, uint32_t address) {
        return static_cast<int16_t>(DataByte(b, address) << 8 | DataByte(b, address + 1));
    }
    uint32_t DataLong(const Board &b, uint32_t address) {
        return static_cast<uint32_t>(DataWord(b, address)) << 16 | static_cast<uint32_t>(DataWord(b, address + 2) & 0xFFFF);
    }
    // (the character's own most life: the first word of its table, which the block's long at 100 points at)
    int MostLife(const Board &b, int p) {
        const int most = DataWord(b, Long(b, Block(p) + 0x100));
        return most > 0 ? most : 150;
    }

    // ---- The boxes ----
    // A box is four words: its x from the object's place (toward the way it faces), its y (negative: up from its feet),
    // its width and its height. The object turned (bit 0 of its byte at 15A, as the boxes were made this frame): the box
    // is to the left of its place, else to the right. Up is the object's height (its word at 1C) and more.
    void PutBox(const Board &b, uint32_t block, uint32_t at, HitBox::Kind kind, uint8_t owner, std::vector<HitBox> &out) {
        const int dx = DataWord(b, at), dy = DataWord(b, at + 2), width = DataWord(b, at + 4), height = DataWord(b, at + 6);
        const int x = fight::Word(b, block + 0x18) - (fight::Word(b, kCameraX) + fight::Word(b, kShakeX));
        const int ground = fight::Word(b, kStageHeight) - 36 - fight::Word(b, kCameraY) + fight::Word(b, kShakeY);
        const int up = fight::Word(b, block + 0x1C);
        const bool turned = (fight::Byte(b, block + 0x15A) & 1) != 0;
        const int left = turned ? x - dx - width : x + dx, top = ground - (up - dy);
        HitBox box{static_cast<float>(left), static_cast<float>(top), static_cast<float>(left + width), static_cast<float>(top + height), kind};
        box.owner = owner;
        out.push_back(box);
    }
    // An object's boxes as the collision pass tests them: where it is hit (its list at 17A, the count at 169) while bit 0 of
    // its byte at 15C is set and bit 2 of 15F is not; its attack (the list at 17E, the count at 16A) while bit 1 of 15C is
    // set and the attack has not landed (its long at 88 cleared as it does)
    void ReadObject(const Board &b, uint32_t block, uint8_t owner, bool shot, std::vector<HitBox> &out) {
        const uint8_t made = fight::Byte(b, block + 0x15C);
        if ((made & 1) && !(fight::Byte(b, block + 0x15F) & 4)) {
            const uint32_t list = Long(b, block + 0x17A);
            const unsigned count = std::min<unsigned>(fight::Byte(b, block + 0x169), 8);
            for (unsigned n = 0; list && n < count; n++) {
                PutBox(b, block, list + 8 * n, shot ? HitBox::ShotHurt : HitBox::Hurt, owner, out);
            }
        }
        if ((made & 2) && Long(b, block + 0x88) != 0) {
            const uint32_t list = Long(b, block + 0x17E);
            const unsigned count = std::min<unsigned>(fight::Byte(b, block + 0x16A), 8);
            for (unsigned n = 0; list && n < count; n++) {
                PutBox(b, block, list + 8 * n, shot ? HitBox::ShotAttack : HitBox::Attack, owner, out);
            }
        }
    }
    // The body that pushes the other fighter (the routine at 7AD52): the box its long at 74 points at while its byte at
    // 70 is set, else the first of its animation frame's (the long at 48 points at the frame, whose first long points at
    // its boxes, the push box 4 bytes on). Not there while bit 4 of its byte at 15B is set.
    void ReadPush(const Board &b, uint32_t block, uint8_t owner, std::vector<HitBox> &out) {
        if (fight::Byte(b, block + 0x15B) & 0x10) {
            return;
        }
        const uint32_t at = fight::Byte(b, block + 0x70) ? Long(b, block + 0x74) : DataLong(b, Long(b, block + 0x48)) + 4;
        if (at > 4) {
            PutBox(b, block, at, HitBox::Push, owner, out);
        }
    }

    // ---- The facts ----
    fight::Facts Facts() {
        fight::Facts f;
        // (Start training: its How to play, then the character select's opening, frames after both players joined,
        // nothing pressed: a button held from frame 3019 on is the first the select takes)
        f.selectAfterJoin = 3020;
        f.selectClock = 0x10B9E0;
        f.chosen = [](const Board &b, int p) { return fight::Byte(b, kChosen + 0x30 * static_cast<uint32_t>(p)) == 0xFF; };
        // (the round's number, the byte at 10B845: 1 the first of a match, set as the next round's intro begins and back
        // to 1 with the next match's)
        f.round = [](const Board &b) { return static_cast<int>(fight::Byte(b, 0x10B845)); };
        f.fighting = [](const Board &b) {
            return fight::GameRunning(b, kPlayer1) && Long(b, kFightTask) == kFightStep && fight::Byte(b, kPlayer1) == 0x50 &&
                   fight::Byte(b, kPlayer2) == 0x51;
        };
        // (a fighter's block says who plays it with two things: its byte at +8E (1 for the computer, whose routine the fight's
        // step, at 012E8C, then calls; 0 for a person) and its long at +EC, which points at the input list the fighter reads:
        // the pad's own, at 10AE8A for player 1 and 10AE92 for player 2, or the computer's, at 10BB4C)
        f.givenToPerson = [](Board &b, int p) {
            fight::SetByte(b, Block(p) + 0x8E, 0);
            fight::SetWord(b, Block(p) + 0xEC, 0x0010);
            fight::SetWord(b, Block(p) + 0xEE, static_cast<uint16_t>(0xAE8A + 8 * p));
        };
        f.screenX = [](const Board &b, int p) {
            return fight::Word(b, Block(p) + 0x18) - (fight::Word(b, kCameraX) + fight::Word(b, kShakeX));
        };
        f.airborne = [](const Board &b, int p) { return fight::Word(b, Block(p) + 0x1C) > 0; };
        // (the side: its byte at EB set for a fighter that faces left)
        f.facingRight = [](const Board &b, int p) { return fight::Byte(b, Block(p) + 0xEB) == 0; };
        // (the life: 16.16 at 114, the bar's red part after it at 118, and what the bar shows at 112)
        f.life = [](const Board &b, int p) {
            const int life = std::max(0, static_cast<int>(fight::Word(b, Block(p) + 0x114)));
            return std::min(kLifeFull, life * kLifeFull / MostLife(b, p));
        };
        f.setLife = [](Board &b, int p, int life) {
            const int most = MostLife(b, p);
            const int points = std::clamp((life * most + kLifeFull - 1) / kLifeFull, 1, most);
            const uint32_t at = Block(p);
            fight::SetWord(b, at + 0x114, static_cast<uint16_t>(points));
            fight::SetWord(b, at + 0x116, 0);
            if (fight::Word(b, at + 0x118) < points) {
                fight::SetWord(b, at + 0x118, static_cast<uint16_t>(points));
                fight::SetWord(b, at + 0x11A, 0);
            }
        };
        f.lifeFull = kLifeFull;
        // (the power gauge: its word at 126, filled to its most, the word at 124: three levels of 80. The word at 128 is
        // the gauge as the game last saw it: a level more than it (the routine at 13132) and the fighter stops to flash
        // with the level gained, its blast hitting all about; given the same, the refill goes by unseen)
        f.fillPower = [](Board &b, int p) {
            const uint16_t most = static_cast<uint16_t>(fight::Word(b, Block(p) + 0x124));
            fight::SetWord(b, Block(p) + 0x126, most);
            fight::SetWord(b, Block(p) + 0x128, most);
        };
        f.clockValue = [](const Board &b) { return fight::Word(b, kClock) & 0xFFFF; };
        // (held at the round's first value; a round without a clock (100) left alone)
        f.holdClock = [](Board &b) {
            if (fight::Word(b, kClockStart) != 100 && Long(b, kClock) < Long(b, kClockStart)) {
                fight::SetWord(b, kClock, static_cast<uint16_t>(fight::Word(b, kClockStart)));
                fight::SetWord(b, kClock + 2, static_cast<uint16_t>(fight::Word(b, kClockStart + 2)));
            }
        };
        // What a fighter is doing, from its state bits at 14D (bit 2 in a hit, bit 4 held in a guard) and at 152, whose
        // bit 7 is set while the game lets it begin a move (standing, walking, crouching, jumping, and the guard's stance
        // without an attack to hold off: what the moves' table at F8 needs of an attack)
        f.act = [](const Board &b, int p) {
            const uint8_t state = fight::Byte(b, Block(p) + 0x14D);
            if (state & 0x04) {
                return fight::Act::Hit;
            }
            if (state & 0x10) {
                return fight::Act::Guard;
            }
            return (fight::Byte(b, Block(p) + 0x152) & 0x80) ? fight::Act::Free : fight::Act::Busy;
        };
        f.boxes = [](const Board &b, std::vector<HitBox> &out) {
            for (int p = 0; p < 2; p++) {
                ReadObject(b, Block(p), static_cast<uint8_t>(p), false, out);
                ReadPush(b, Block(p), static_cast<uint8_t>(p), out);
            }
            if (fight::Byte(b, kOther)) {
                ReadObject(b, kOther, fight::Byte(b, kOther + 0x8C) & 1, true, out);
            }
            const unsigned count = std::min<unsigned>(static_cast<unsigned>(fight::Word(b, kShotCount)) & 0xFFFF, 24);
            for (unsigned n = 0; n < count; n++) {
                const uint32_t block = Long(b, kShotList + 4 * n) & 0xFFFFFF;
                if (block >= 0x100000 && block < 0x110000 && fight::Byte(b, block)) {
                    ReadObject(b, block, fight::Byte(b, block + 0x8C) & 1, true, out);
                }
            }
        };
        f.boxKinds = 1u << HitBox::Hurt | 1u << HitBox::Attack | 1u << HitBox::Push | 1u << HitBox::ShotHurt | 1u << HitBox::ShotAttack;
        // (the routine that tests every attack against every fighter and object: an attack that lands is taken in there,
        // its long at 88 cleared, so after the frame it is gone)
        f.stageColumns = fight::NoiseStage<0x10B136, 0x102A8A, 10>;
        f.start = [](Board &) {
            static bool added = false;
            if (!added) {
                added = true;
                // The video screen is a separate animated object. Stop
                // scrolling before the game drops it at the old edge.
                AddHook(0x00CA22, "wide camera", [](M68K &c) {
                    const auto &b = static_cast<Board &>(c.bus);
                    if (fight::WideArena(b)) {
                        const int lo = fight::Word(b, 0x10B14E) + NeoVideo::kMargin;
                        const int hi = fight::Word(b, 0x10B150) - 320 - NeoVideo::kMargin;
                        if (lo <= hi) {
                            const int target = static_cast<int16_t>(c.d[0]);
                            c.d[0] += std::clamp(target, lo, hi) - target;
                        }
                    }
                    return false;
                });
                AddHook(0x078992, "wide left wall", fight::NoiseWall<0x10B136, false>);
                AddHook(0x07899A, "wide right wall", fight::NoiseWall<0x10B136, true>);
                AddHook(0x079DA2, "boxes tested", fight::BoxesTested);
            }
        };
        f.model = &matrim::Model();
        f.colours = &matrim::Colours();
        static const guest::Stages stages = [] {
            guest::Stages t = fight::NoiseStages<0x10B136, 0x10B142, 0x102F6E, 0x102DA2>();
            t.tunes = {0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x28, 0x29, 0x2A, 0x2B, 0x2D, 0x2E, 0x2F};
            return t;
        }();
        f.stages = &stages;
        return f;
    }
} // namespace

const Game &ThisGame() {
    static const Game game = [] {
        Game g = fight::MakeGame(Facts());
        g.soundtrack = {Soundtrack::Driver::SnkTable, 0x3038, 0x20, 0, 0, 0x20, 0x0A};
        // (the driver takes the byte after each of these as a voice's or a sound's number or a setting, not as music)
        g.soundtrack.paramCmds = 1u << 0x0E | 1u << 0x15 | 1u << 0x16 | 1u << 0x17 | 1u << 0x18 | 1u << 0x19 | 1u << 0x1A | 1u << 0x1B | 1u << 0x1C | 1u << 0x1D | 1u << 0x1E;
        g.soundtrack.twoParamCmds = 1u << 0x14; // (a bank's command and its voice, both)
        g.songs = GameSongs();
        return g;
    }();
    return game;
}

} // namespace neogecomp
