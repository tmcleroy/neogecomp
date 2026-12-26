// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// Breakers Revenge: its facts for the training mode (runtime/fight.h).
//
// Where Breakers Revenge keeps its fighters, their life, power and boxes: found in the game's own code and memory as it
// runs here. Life, the power stocks and the game's own debug switches were first pointed to by peon2's
// fbneo-training-mode (games/breakrev: a description of addresses; no code taken from it); the rest is the game's: its
// box test (1F68A, run for both fighters from 1F4CA), its projectiles' test (28112), its own box display (2F762, turned
// on by the debug byte 10007D) and its round loop (1DE6A).
#include "../../../runtime/breakers_model.h"
#include "../../../runtime/breakers_wide.h"
#include "../../../runtime/fight.h"
#include "../../../runtime/native68k.h"
#include "model_facts.h"
#include "songs.h"

namespace neogecomp {

namespace {
    // The two fighters' blocks (the game's a5 is 108000: 108000 - EA4 and - 944), 560 bytes apart
    constexpr uint32_t kPlayer1 = 0x10715C, kSpace = 0x560;
    uint32_t Block(int player) {
        return kPlayer1 + static_cast<uint32_t>(player) * kSpace;
    }
    // In a fighter's block: its place (whole pixels, the word before a fraction), which way it faces (FF left), life
    // (full 1E00), the power gauge (300 a stock) and its stocks (3 at most), where it may be hit and where its attack
    // is (a list, below), the body that pushes (four words: top, bottom, left, right), its state bits and what it may do
    constexpr uint32_t kX = 0x20E, kY = 0x212, kFacing = 0x208, kLife = 0x1F2, kGauge = 0x202, kStocks = 0x204;
    constexpr uint32_t kBoxList = 0x2DC, kPushBox = 0x238;
    constexpr uint32_t kHeld = 0x249;    // 08 reeling (thrown or knocked down too: 10, 40), 04 guarding
    constexpr uint32_t kLocked = 0x24A;  // what it may not start: each bit a kind of move (FF nothing)
    constexpr uint32_t kAttack = 0x24C;  // 08 its attack is out, 80 it has landed (tested no more)
    constexpr uint32_t kOff = 0x278;     // the box bits not tested this frame
    // The camera (the screen's top left in the stage), the floor
    constexpr uint32_t kCameraX = 0x103A2A, kCameraY = 0x103A26, kFloor = 0x103A22;
    // The round's clock: seconds (99 at the start), then frames of the second counted down (20 while it waits)
    constexpr uint32_t kClock = 0x107C26, kClockFrames = 0x107C28;
    // The round: what the round loop is at (a routine of its: its intro from 21BBC, the fight 21E40, after a KO
    // 22582, left there after the match), the round decided (KO or time), the match over; and the BIOS's mode
    // (BIOS_USER_MODE: 2 a game, 1 its title and demo)
    constexpr uint32_t kPhase = 0x107C34, kDecided = 0x107C20, kMatchOver = 0x107C21, kUserMode = 0x10FDAF;
    constexpr uint32_t kRoundOver = 0x22582;
    // Projectiles: 16 objects, A4 bytes each; an object's side (FF player 2), neutral (not either's), place, which way
    // it faces, and its attack box (four words: top, bottom, left, right; 0 none, or its attack landed)
    constexpr uint32_t kObjects = 0x107CD6, kObjectSpace = 0xA4;
    constexpr uint32_t kObjectSide = 0x24, kObjectNeutral = 0x25, kObjectX = 0x2E, kObjectY = 0x32, kObjectFlip = 0x2C,
                       kObjectBox = 0x9C;

    uint32_t Long(const Board &b, uint32_t address) {
        return static_cast<uint32_t>(fight::Word(b, address) & 0xFFFF) << 16 | static_cast<uint32_t>(fight::Word(b, address + 2) & 0xFFFF);
    }
    // A byte where the game's box data is: its program (the first megabyte, or the bank seen at 200000) or work RAM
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

    bool Fighting(const Board &b) {
        if (!fight::GameRunning(b, kPlayer1) || fight::Byte(b, kUserMode) != 2) {
            return false;
        }
        const uint32_t phase = Long(b, kPhase);
        // (the select screens after a match: the round loop's last routine left there, the round no longer decided)
        return phase && !fight::Byte(b, kMatchOver) && (phase != kRoundOver || fight::Byte(b, kDecided));
    }

    void Add(std::vector<HitBox> &out, HitBox::Kind kind, int owner, int x0, int y0, int x1, int y1) {
        HitBox box{static_cast<float>(x0), static_cast<float>(y0), static_cast<float>(x1), static_cast<float>(y1), kind};
        box.owner = static_cast<uint8_t>(owner);
        out.push_back(box);
    }

    // A fighter's boxes: five bytes each (bits, then top, bottom, left and right from its place in 2-pixel steps,
    // signed, left and right as for a fighter facing right), up to 8, 0 at the end. Of the bits the frame's own (kOff
    // out): 01 to 08 where it may be hit, 20 to 80 its attack (out while kAttack has 08 and not 80). (The game's box test
    // 1F68A and its box display 2F762 read them so.)
    void FighterBoxes(const Board &b, int p, int cameraX, int cameraY, std::vector<HitBox> &out) {
        const uint32_t at = Block(p);
        const int x = fight::Word(b, at + kX) - cameraX, y = fight::Word(b, at + kY) - cameraY;
        const bool left = (fight::Byte(b, at + kFacing) & 0x80) != 0;
        auto put = [&](HitBox::Kind kind, int top, int bottom, int x0, int x1) {
            if (left) {
                const int t = x0;
                x0 = -x1;
                x1 = -t;
            }
            Add(out, kind, p, x + x0, y + top, x + x1, y + bottom);
        };
        // (the body that pushes)
        put(HitBox::Push, fight::Word(b, at + kPushBox), fight::Word(b, at + kPushBox + 2), fight::Word(b, at + kPushBox + 4),
            fight::Word(b, at + kPushBox + 6));
        const uint32_t list = Long(b, at + kBoxList);
        if (!list) {
            return;
        }
        const uint8_t off = fight::Byte(b, at + kOff), attack = fight::Byte(b, at + kAttack);
        const bool attackOut = (attack & 0x08) && !(attack & 0x80);
        for (uint32_t n = 0, box = list; n < 8; n++, box += 5) {
            const uint8_t bits = DataByte(b, box);
            if (!bits) {
                break;
            }
            const uint8_t on = static_cast<uint8_t>(bits & ~off);
            auto edge = [&](uint32_t k) { return 2 * static_cast<int8_t>(DataByte(b, box + k)); };
            if (on & 0x0F) {
                put(HitBox::Hurt, edge(1), edge(2), edge(3), edge(4));
            }
            if ((on & 0xE0) && attackOut) {
                put(HitBox::Attack, edge(1), edge(2), edge(3), edge(4));
            }
        }
    }

    void Boxes(const Board &b, std::vector<HitBox> &out) {
        const int cameraX = fight::Word(b, kCameraX), cameraY = fight::Word(b, kCameraY);
        for (int p = 0; p < 2; p++) {
            FighterBoxes(b, p, cameraX, cameraY, out);
        }
        // (a projectile's box, as its test 28112 and 2289C read it: about its place, turned with it)
        for (uint32_t n = 0; n < 16; n++) {
            const uint32_t at = kObjects + n * kObjectSpace;
            if (!fight::Word(b, at) || fight::Byte(b, at + kObjectNeutral)) {
                continue;
            }
            const uint32_t box = Long(b, at + kObjectBox);
            if (!box) {
                continue;
            }
            const int x = fight::Word(b, at + kObjectX) - cameraX, y = fight::Word(b, at + kObjectY) - cameraY;
            const int top = DataWord(b, box), bottom = DataWord(b, box + 2);
            int x0 = DataWord(b, box + 4), x1 = DataWord(b, box + 6);
            if (fight::Byte(b, at + kObjectFlip) & 0x80) {
                const int t = x0;
                x0 = -x1;
                x1 = -t;
            }
            Add(out, HitBox::ShotAttack, fight::Byte(b, at + kObjectSide) ? 1 : 0, x + x0, y + top, x + x1, y + bottom);
        }
    }

    fight::Facts Facts() {
        fight::Facts f;
        // (Start training: already at the character select: its How to play is shown before player 2 can join, frames after both players joined, nothing pressed)
        f.selectAfterJoin = 5;
        // (the character select: each side's byte at 107066 and 107067 is 255 while it chooses and 0 once it has)
        f.selectClock = 0x101B3B;
        f.selectClockFirst = 90;
        f.chosen = [](const Board &b, int p) { return fight::Byte(b, 0x107066 + static_cast<uint32_t>(p)) == 0; };
        f.fighting = Fighting;
        // (the round's number, the byte at 1070D3: 1 the first of a match, counted on as each is decided)
        f.round = [](const Board &b) { return static_cast<int>(fight::Byte(b, 0x1070D3)); };
        f.screenX = [](const Board &b, int p) { return fight::Word(b, Block(p) + kX) - fight::Word(b, kCameraX); };
        f.airborne = [](const Board &b, int p) { return fight::Word(b, Block(p) + kY) < fight::Word(b, kFloor); };
        f.facingRight = [](const Board &b, int p) { return !(fight::Byte(b, Block(p) + kFacing) & 0x80); };
        f.life = [](const Board &b, int p) { return fight::Word(b, Block(p) + kLife); };
        f.setLife = [](Board &b, int p, int life) { fight::SetWord(b, Block(p) + kLife, static_cast<uint16_t>(life)); };
        f.lifeFull = 0x1E00;
        f.fillPower = [](Board &b, int p) {
            // (three stocks, the gauge empty: as the game keeps them once the third is full)
            if (fight::Word(b, Block(p) + kStocks) < 3) {
                fight::SetWord(b, Block(p) + kStocks, 3);
                fight::SetWord(b, Block(p) + kGauge, 0);
            }
        };
        f.clockValue = [](const Board &b) { return fight::Word(b, kClock) << 8 | (fight::Word(b, kClockFrames) & 0xFF); };
        f.holdClock = [](Board &b) {
            if (fight::Word(b, kClock) < 99) {
                fight::SetWord(b, kClock, 99);
            }
        };
        f.act = [](const Board &b, int p) {
            const uint32_t at = Block(p);
            // (free: nothing locked but walking (04) and 01, as pressing a button frame by frame after a move, a guard
            // and a hit shows: an attack comes out with its usual delay from the first frame only those are left)
            if (!(fight::Byte(b, at + kLocked) & 0xFA)) {
                return fight::Act::Free;
            }
            const uint8_t held = fight::Byte(b, at + kHeld);
            if (held & 0x04) {
                return fight::Act::Guard;
            }
            if (held) {
                return fight::Act::Hit;
            }
            return fight::Act::Busy;
        };
        // (the bytes at +1 and +2 of a fighter's block are FF and 2 for a person, 0 and 4 while the computer plays it)
        f.givenToPerson = [](Board &b, int p) {
            fight::SetByte(b, Block(p) + 1, 0xFF);
            fight::SetByte(b, Block(p) + 2, 2);
        };
        f.boxes = Boxes;
        f.boxKinds = 1u << HitBox::Hurt | 1u << HitBox::Attack | 1u << HitBox::Push | 1u << HitBox::ShotAttack;
        // (where the game tests the fighters' attacks against each other (1F4CA, both ways) and a projectile's against a
        // fighter (28112): an attack that lands is marked there (80 in kAttack, a projectile's box cleared), so after
        // the frame it is gone)
        f.stageColumns = fight::BreakersStage;
        f.start = [](Board &) {
            static bool added = false;
            if (!added) {
                added = true;
                AddHook(0x0042C4, "wide sprite right", fight::BreakersRight);
                AddHook(0x0042D6, "wide sprite left", fight::BreakersLeft);
                AddHook(0x004442, "wide sprite right", fight::BreakersRight);
                AddHook(0x00445C, "wide sprite left", fight::BreakersLeft);
                AddHook(0x00497A, "wide sprite right", fight::BreakersRight);
                AddHook(0x004994, "wide sprite left", fight::BreakersLeft);
                AddHook(0x009CA8, "wide separation", fight::BreakersDistance);
                AddHook(0x009CB8, "wide half width", fight::BreakersHalfWidth);
                AddHook(0x01F4CA, "boxes tested", fight::BoxesTested);
                AddHook(0x028112, "projectile boxes tested", fight::BoxesTested);
            }
        };
        f.model = &breakrev::Model();
        f.colours = &breakrev::Colours();
        static const guest::Stages stages = [] {
            guest::Stages s = breakers::TheStages();
            s.tunes = {0x28, 0x29, 0x2A, 0x2B, 0x2C, 0x2D, 0x2E, 0x2F, 0x30, 0x37};
            return s;
        }();
        f.stages = &stages;
        return f;
    }
} // namespace

const Game &ThisGame() {
    static const Game game = [] {
        Game g = fight::MakeGame(Facts());
        g.soundtrack = {Soundtrack::Driver::SnkTable, 0x63E5, 0x00, 0, 0, 0x20, 0x0A};
        // (the driver takes the byte after each of these as a voice's or a sound's number or a setting, not as music)
        g.soundtrack.paramCmds = 1u << 0x0E | 1u << 0x14 | 1u << 0x15 | 1u << 0x18 | 1u << 0x19 | 1u << 0x1A | 1u << 0x1B | 1u << 0x1C;
        g.songs = GameSongs();
        return g;
    }();
    return game;
}

} // namespace neogecomp
