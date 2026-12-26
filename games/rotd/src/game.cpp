// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// Rage of the Dragons: its facts for the training mode (runtime/fight.h).
//
// A tag fighter with an engine of its own: each side has a pair, and the fighter in play is always in the side's first
// block (1023D2, 10225A; 178 bytes each), the one waiting in its second (1026C2, 10254A): a change swaps what they hold.
// After them come the projectiles' blocks, laid out the same. All found from the game's own code and checked in its
// memory as it runs here.
#include "../../../runtime/fight.h"
#include "../../../runtime/native68k.h"
#include "../../../runtime/noise_guest.h"
#include "../../../runtime/noise_wide.h"
#include "model_facts.h"
#include "songs.h"

namespace neogecomp {

namespace {
    constexpr uint32_t kPlayer1 = 0x1023D2, kPlayer2 = 0x10225A, kPartner1 = 0x1026C2, kPartner2 = 0x10254A;
    constexpr uint32_t kShots = 0x10283A, kShotsEnd = 0x10310A, kSpace = 0x178;
    uint32_t Block(int player) {
        return player ? kPlayer2 : kPlayer1;
    }
    // (the round's clock: its seconds, then the fraction of one that is left)
    constexpr uint32_t kClock = 0x106B10;
    // (the fight's state for each side, 106B22 and 106B23: bit 1 while nobody may move, before GO and once it is decided;
    // bit 3 from the knock out, bit 2 once the result is in)
    constexpr uint32_t kState = 0x106B22;
    // (the rounds fought of this match, from 1; a round ends with each fighter knocked out, the match with a pair)
    constexpr uint32_t kRounds = 0x106B4E;
    // (where the picture is in the stage, as the fighters are drawn, 0184D0: the stage's height, the picture's left edge and
    // its top, and how far a blow shakes it)
    constexpr uint32_t kStageHeight = 0x106B9A, kLeft = 0x106BA4, kTop = 0x106BA8, kShakeX = 0x106BAC, kShakeY = 0x106BAE;
    int ScreenX(const Board &b, int x) {
        return x - fight::Word(b, kLeft) + fight::Word(b, kShakeX);
    }
    int ScreenY(const Board &b, int up) {
        return fight::Word(b, kStageHeight) - 0x24 - fight::Word(b, kTop) + fight::Word(b, kShakeY) - up;
    }
    // (each side's two fighters as picked: FF once they are)
    constexpr uint32_t kPicks = 0x106BE2, kPickSpace = 0x0E;
    constexpr int kLife = 180, kGauge = 216;

    // (the box lists are in the program's banks, read in the one the test reads)
    int RomWord(const Board &b, uint32_t address) {
        const size_t at = address < 0x100000 ? address : address < 0x300000 ? b.l.bankBase + (address & 0xFFFFF) : b.program.size();
        return at + 1 < b.program.size() ? static_cast<int16_t>(b.program[at] << 8 | b.program[at + 1]) : 0;
    }

    // A block's boxes: counts and places of the lists (each box four words: from the fighter's place, x ahead of it and y
    // down, its width and its height). Those that attack and those that can be hit are tested from a copy made just before
    // (+134 to +14B), the fighters' push box from the block itself (069712, 06994E, 06A382)
    void List(const Board &b, uint32_t at, uint32_t list, int count, HitBox::Kind kind, std::vector<HitBox> &out) {
        const int x = ScreenX(b, fight::Word(b, at + 0x16));
        const int y = ScreenY(b, fight::Word(b, at + 0x1A));
        const bool left = (fight::Byte(b, at + 0x55) & 1) != 0;
        const uint8_t owner = fight::Byte(b, at + 0x78) & 1;
        for (int n = 0; n < count && n < 8; n++) {
            const uint32_t box = list + 8 * static_cast<uint32_t>(n);
            auto word = [&](uint32_t o) { return RomWord(b, box + o); };
            const int bx = word(0), by = word(2), w = word(4), h = word(6);
            if (w > 0 && h > 0) {
                const int x0 = left ? x - bx - w : x + bx;
                out.push_back({static_cast<float>(x0), static_cast<float>(y + by), static_cast<float>(x0 + w),
                               static_cast<float>(y + by + h), kind, owner});
            }
        }
    }
    uint32_t Long(const Board &b, uint32_t at) {
        return static_cast<uint32_t>(fight::Word(b, at)) << 16 | (static_cast<uint32_t>(fight::Word(b, at + 2)) & 0xFFFF);
    }
    void ReadObject(const Board &b, uint32_t at, bool shot, bool push, std::vector<HitBox> &out) {
        if (!fight::Byte(b, at)) {
            return;
        }
        const uint8_t does = fight::Byte(b, at + 0x12B);
        if (push) {
            // (the pose's own, or the fighter's first pose's)
            uint32_t list = Long(b, at + 0x64);
            if (!fight::Byte(b, at + 0x5C)) {
                const uint32_t first = Long(b, at + 0x60);
                list = (static_cast<uint32_t>(RomWord(b, first)) << 16 | (static_cast<uint32_t>(RomWord(b, first + 2)) & 0xFFFF)) + 4;
            }
            List(b, at, list, 1, HitBox::Push, out);
        }
        // (hit only while bit 0 says it can be)
        if (does & 1) {
            List(b, at, Long(b, at + 0x144), fight::Byte(b, at + 0x134), shot ? HitBox::ShotHurt : HitBox::Hurt, out);
        }
        // (bit 1 and the attack it stands for, which goes once it has landed; a fighter whose attack also stops others' has
        // bits 1 or 2 of +12C: its box is what they meet)
        const int count = fight::Byte(b, at + 0x135);
        if ((does & 2) && Long(b, at + 0x74)) {
            List(b, at, Long(b, at + 0x148), count, shot ? HitBox::ShotAttack : HitBox::Attack, out);
        } else if (fight::Byte(b, at + 0x12C) & 6) {
            List(b, at, Long(b, at + 0x148), count, HitBox::Guard, out);
        }
    }
    void Boxes(const Board &b, std::vector<HitBox> &out) {
        ReadObject(b, kPlayer1, false, true, out);
        ReadObject(b, kPlayer2, false, true, out);
        ReadObject(b, kPartner1, false, false, out);
        ReadObject(b, kPartner2, false, false, out);
        for (uint32_t at = kShots; at < kShotsEnd; at += kSpace) {
            ReadObject(b, at, true, false, out);
        }
    }

    fight::Facts Facts() {
        fight::Facts f;
        // (Start training: the How to play, then the select screen, some 2140 frames after both players joined)
        f.selectAfterJoin = 2200;
        f.selectClock = 0x106BDE;
        f.chosen = [](const Board &b, int p) {
            const uint32_t at = kPicks + static_cast<uint32_t>(p) * kPickSpace;
            return fight::Byte(b, at) == 0xFF && fight::Byte(b, at + 4) == 0xFF;
        };
        // (+7A: 1 while the computer plays the fighter; its partner's too. +CE: the controls it reads, a block nothing
        // writes for the computer's: 029CC0)
        f.givenToPerson = [](Board &b, int p) {
            fight::SetByte(b, Block(p) + 0x7A, 0);
            fight::SetByte(b, p ? kPartner2 + 0x7A : kPartner1 + 0x7A, 0);
            fight::SetWord(b, Block(p) + 0xCE, 0x10);
            fight::SetWord(b, Block(p) + 0xD0, p ? 0x00CC : 0x00C8);
        };
        // (from GO until a fighter is knocked out or the time is up)
        f.fighting = [](const Board &b) {
            return fight::GameRunning(b, kPlayer1) && fight::Byte(b, kPlayer1) && fight::Byte(b, kPlayer2) && fight::Word(b, kRounds) > 0 &&
                   !(fight::Byte(b, kState) & 0x0E) && !(fight::Byte(b, kState + 1) & 0x0E);
        };
        f.round = [](const Board &b) { return fight::Word(b, kRounds); };
        f.screenX = [](const Board &b, int p) { return ScreenX(b, fight::Word(b, Block(p) + 0x16)); };
        f.airborne = [](const Board &b, int p) { return fight::Word(b, Block(p) + 0x1A) > 0; };
        f.facingRight = [](const Board &b, int p) { return (fight::Byte(b, Block(p) + 0x55) & 1) == 0; };
        f.life = [](const Board &b, int p) { return fight::Word(b, Block(p) + 0xFC); };
        // (+100: how far a fighter waiting its turn gets back)
        f.setLife = [](Board &b, int p, int life) {
            fight::SetWord(b, Block(p) + 0xFC, static_cast<uint16_t>(life));
            fight::SetWord(b, Block(p) + 0xFE, 0);
            if (fight::Word(b, Block(p) + 0x100) < life) {
                fight::SetWord(b, Block(p) + 0x100, static_cast<uint16_t>(life));
            }
        };
        f.lifeFull = kLife;
        // (three levels of 72)
        f.fillPower = [](Board &b, int p) { fight::SetWord(b, Block(p) + 0x110, kGauge); };
        f.clockValue = [](const Board &b) { return fight::Word(b, kClock + 2) & 0xFFFF; };
        f.holdClock = [](Board &b) {
            const int seconds = fight::Word(b, kClock);
            if (seconds > 0 && seconds < 60) {
                fight::SetWord(b, kClock, 60);
            }
        };
        f.act = [](const Board &b, int p) {
            const uint32_t at = Block(p);
            // (+80: bit 4 held in its guard, bit 2 reeling, thrown or down; +83 what it may start now, the high four bits its
            // four buttons' attacks)
            const uint8_t held = fight::Byte(b, at + 0x80);
            if (held & 0x10) {
                return fight::Act::Guard;
            }
            if (held & 0x04) {
                return fight::Act::Hit;
            }
            return (fight::Byte(b, at + 0x83) & 0xF0) == 0xF0 ? fight::Act::Free : fight::Act::Busy;
        };
        f.boxes = Boxes;
        f.boxKinds = 1u << HitBox::Hurt | 1u << HitBox::Attack | 1u << HitBox::Guard | 1u << HitBox::Push | 1u << HitBox::ShotHurt |
                     1u << HitBox::ShotAttack;
        // (the routine that tests every attack against every fighter and shot)
        f.stageColumns = fight::NoiseStage<0x106B98, 0x101FEE, 8>;
        f.start = [](Board &) {
            static bool added = false;
            if (!added) {
                added = true;
                AddHook(0x0684E6, "wide left wall", fight::NoiseWall<0x106B98, false>);
                AddHook(0x0684EE, "wide right wall", fight::NoiseWall<0x106B98, true>);
                AddHook(0x069712, "boxes tested", fight::BoxesTested);
            }
        };
        f.model = &rotd::Model();
        f.colours = &rotd::Colours();
        static const guest::Stages stages = [] {
            guest::Stages t = fight::NoiseStages<0x106B98, 0x106BA4, 0x1023E8, 0x102270>();
            // (between the walls of most of its stages, 128 and 512, the camera has only 64 pixels to go, though all 640 are drawn:
            // a guest's go as far out as in the others)
            t.aim = [](Board &b, int x, int up) {
                fight::SetWord(b, 0x106BB0, 8);
                fight::SetWord(b, 0x106BB2, static_cast<uint16_t>(fight::Word(b, 0x106B98) - 8));
                fight::NoiseStages<0x106B98, 0x106BA4, 0x1023E8, 0x102270>().aim(b, x, up);
            };
            t.tunes = {0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x28, 0x29};
            return t;
        }();
        f.stages = &stages;
        return f;
    }
} // namespace

const Game &ThisGame() {
    static const Game game = [] {
        Game g = fight::MakeGame(Facts());
        // (the sound driver is Metal Slug 4's and Matrimelee's, its table of the commands' kinds at the same place)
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
