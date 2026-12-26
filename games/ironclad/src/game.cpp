// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// Ironclad (1996, Saurus): facts for the shoot-'em-up toolkit (runtime/shmup.h).
//
// Each address was found in the game's own 68000 code by the routine that uses it, and checked in its RAM as it plays.
//
// Work RAM base (a5) is 108000:
//   107400           who plays: 2 the first player, 4 the second, 6 both
//   108004, 108006   the scene (24: a stage is played, 2C: the map, where the next is chosen) and its step
//   1088B8           the stage, times four, in the order of the table at 0A0030: 1A 1B 2A 2B 3A to 6C, as the game's own
//                    names for them go (01EF00). A game goes through six of them, by the map's branches
//   1088CC           a boss's strength at its start, FFFF with none
//   108A00, 108C00   the players: +14 and +16 how far the gun has come (0 to 0C, then the next of 0, 10, 20), +2A the
//                    score (BCD), +AA the most energy (up to 7)
// Objects are E8 bytes in 100000 to 107000, known by their low word: the players' are 01D0 and 1ED0, their guns' 00E8 and
// 1DE8. +0F (top bit) and +25 not to be hit, +12 on its way out, +18 (top bit) a player's, +2E there and not to be met, +66,
// +68 and +6A where it is (across, up and in depth, 128 to a pixel), +AC its strength (a player's energy), +94, +96 and +98
// its boxes (in the table 03002C points to: how far it is from there and its size, in twos of pixels; negative for none): what
// it strikes with, where it is struck and its body. Lists of them, ended by a negative word: 1077AC the players', 1077CE on their
// shots (three each), 107852 the enemies', 1078CC their shots, 107A5C what can be picked up
#include "../../../runtime/native68k.h"
#include "../../../runtime/shmup.h"
#include "songs.h"

namespace neogecomp {

namespace {
    using shmup::Byte;
    using shmup::SetByte;
    using shmup::SetWord;
    using shmup::Word;

    constexpr uint32_t kUserMode = 0x10FDAF, kCountry = 0x10FD83;
    constexpr uint32_t kWho = 0x107400, kScene = 0x108004, kStageNow = 0x1088B8, kBoss = 0x1088CC;
    constexpr uint32_t kPlayers[2] = {0x108A00, 0x108C00}, kShips[2] = {0x1001D0, 0x101ED0};
    constexpr uint32_t kOurs = 0x1077AC, kEnemies = 0x107852, kTheirShots = 0x1078CC, kItems = 0x107A5C;
    constexpr uint32_t kShots[2][3] = {{0x1077CE, 0x1077DC, 0x1077EE}, {0x107810, 0x10781E, 0x107830}};
    constexpr uint16_t kPlayScene = 0x24, kEnd = 0x7000;
    constexpr uint64_t kBooted = 300;
    constexpr float kLeft = 96.0f, kDown = 368.0f; // (the picture's corner, heights counting upwards)
    // In an object
    constexpr uint32_t kGone = 0x12, kTouched = 0x2F, kEnergy = 0xAC, kStrikes = 0x94, kStruck = 0x96, kBody = 0x98;
    // ... and a player
    constexpr uint32_t kGunStep = 0x14, kGunLevel = 0x16, kMostEnergy = 0xAA;

    constexpr uint32_t kSetUpPc = 0x011734;                     // the game's variables are set, once
    constexpr uint32_t kMapPc = 0x01ECAA;                       // the map: is the stage shown chosen?
    constexpr uint32_t kHitPc = 0x002378, kNotHitPc = 0x0023C4; // the object in a3 is hit, and that routine's end
    constexpr uint32_t kTurn1Pc = 0x00997A, kTurn2Pc = 0x009AC2;       // a player's turn: is it touched?

    bool Playing(const Board &b) {
        return b.l.cartVectors && b.frame >= kBooted && Byte(b, kUserMode) == 2 && Word(b, kScene) == kPlayScene;
    }
    bool ShipThere(const Board &b, int p) {
        return Playing(b) && (Word(b, kWho) & (p ? 4 : 2)) != 0 && Byte(b, kShips[p] + kGone) == 0 && Word(b, kShips[p] + kEnergy) - 1u < 7;
    }
    bool InStage(const Board &b) {
        return ShipThere(b, 0) || ShipThere(b, 1);
    }
    int Stage(const Board &b) {
        const int stage = Word(b, kStageNow) / 4;
        return InStage(b) && stage < 16 ? stage : -1;
    }
    bool BossOn(const Board &b) {
        return InStage(b) && Word(b, kBoss) < 0x8000;
    }

    // The game is for Japan, the USA or Europe by the BIOS's country, and dims its picture and drops its Japanese in Europe, which
    // the BIOS here says: the USA's, as bright as Japan's, unless the player chose a country (Region)
    bool SetUp(M68K &c) {
        Board &b = static_cast<Board &>(c.bus);
        if (b.region == Board::Region::Bios) {
            SetByte(b, kCountry, 1);
        }
        return false;
    }
    // The first map shows only the first stage: the one asked for in its place
    bool Map(M68K &c) {
        Board &b = static_cast<Board &>(c.bus);
        const int stage = shmup::TargetStage(b);
        if (stage > 0 && stage < 16 && Word(b, kStageNow) == 0) {
            SetWord(b, kStageNow, static_cast<uint16_t>(4 * stage));
        }
        return false;
    }
    bool Hit(M68K &c) {
        const Board &b = static_cast<Board &>(c.bus);
        const uint32_t object = c.a[3] & 0xFFFF;
        if (!shmup::Protected(b) || (object != (kShips[0] & 0xFFFF) && object != (kShips[1] & 0xFFFF))) {
            return false;
        }
        c.pc = kNotHitPc;
        return true;
    }
    bool Turn(M68K &c) {
        Board &b = static_cast<Board &>(c.bus);
        if (shmup::Protected(b)) {
            SetByte(b, c.a[4] + kTouched, 0);
        }
        return false;
    }

    void InfiniteEnergy(Board &b) {
        for (int p = 0; p < 2; p++) {
            const uint16_t most = Word(b, kPlayers[p] + kMostEnergy);
            if (ShipThere(b, p) && most >= 1 && most <= 7) {
                SetWord(b, kShips[p] + kEnergy, most);
            }
        }
    }
    void MaxPower(Board &b) {
        for (int p = 0; p < 2; p++) {
            if (ShipThere(b, p)) {
                SetWord(b, kPlayers[p] + kGunStep, 0x0C);
                SetWord(b, kPlayers[p] + kGunLevel, 0x20);
            }
        }
    }

    // (a place's top byte counts by twos)
    float Halves(const Board &b, uint32_t address) {
        return static_cast<float>(Word(b, address)) / 128.0f;
    }
    void AddBox(const Board &b, uint32_t object, uint32_t which, HitBox::Kind kind, uint8_t owner, std::vector<HitBox> &out) {
        const uint32_t box = Word(b, object + which), table = 0x03002C;
        if ((box & 0x8000) || table + 4 > b.program.size()) {
            return;
        }
        const uint32_t boxes = static_cast<uint32_t>(b.program[table + 1]) << 16 | static_cast<uint32_t>(b.program[table + 2]) << 8 | b.program[table + 3];
        if (boxes + box + 4 > b.program.size()) {
            return;
        }
        const uint8_t *at = &b.program[boxes + box];
        // (drawn where its height and depth add up to, upwards)
        const float left = Halves(b, object + 0x66) + 2.0f * static_cast<int8_t>(at[0]) - kLeft;
        const float bottom = kDown - Halves(b, object + 0x68) - Halves(b, object + 0x6A) - 2.0f * static_cast<int8_t>(at[1]);
        HitBox made{left, bottom - 2.0f * at[3], left + 2.0f * at[2], bottom, kind};
        made.owner = owner;
        out.push_back(made);
    }
    void ReadBoxes(const Board &b, std::vector<HitBox> &out) {
        if (!Playing(b)) {
            return;
        }
        auto each = [&](uint32_t list, auto &&one) {
            for (uint32_t n = 0; n < 60; n++) {
                const uint16_t object = Word(b, list + 2 * n);
                if (object & 0x8000) {
                    break;
                }
                if (object != 0 && object < kEnd && Byte(b, 0x100000u + object + kGone) == 0) {
                    one(0x100000u + object);
                }
            }
        };
        each(kItems, [&](uint32_t object) { AddBox(b, object, kBody, HitBox::Pickup, 2, out); });
        each(kEnemies, [&](uint32_t object) {
            AddBox(b, object, kStruck, HitBox::Body, 2, out);
            AddBox(b, object, kStrikes, HitBox::Bullet, 2, out);
        });
        each(kTheirShots, [&](uint32_t object) { AddBox(b, object, kStrikes, HitBox::Bullet, 2, out); });
        each(kOurs, [&](uint32_t object) {
            if (object == kShips[0] || object == kShips[1]) {
                AddBox(b, object, kStruck, HitBox::Ship, object == kShips[1] ? 1 : 0, out);
            }
        });
        for (uint8_t side = 0; side < 2; side++) {
            for (uint32_t list : kShots[side]) {
                each(list, [&](uint32_t object) { AddBox(b, object, kStrikes, HitBox::Shot, side, out); });
            }
        }
    }

    // Start, then button A through what comes before the stage
    int UnseenTo(Board &b, int /*stage*/, bool toBoss) {
        if (b.frame >= (toBoss ? 30000 : 6000)) {
            return -1;
        }
        if (InStage(b)) {
            return !toBoss || BossOn(b) ? -1 : 0;
        }
        if (b.frame < kBooted) {
            return 0;
        }
        const uint64_t t = (b.frame - kBooted) % 40;
        if (Byte(b, kUserMode) != 2 || Word(b, kWho) == 0) {
            return t < 4 ? static_cast<int>(kUnseenStart) : 0;
        }
        return t < 4 ? static_cast<int>(kInButton1) : 0;
    }

    shmup::Facts Facts() {
        shmup::Facts f;
        f.stages = {"1A Town A", "1B Town B", "2A Forest", "2B Cavern", "3A Naval port", "3B Frontier guard", "3C Front line", "4A Forest and ash", "4B Underground dock",
                    "4C Thundercloud", "5A Arena", "5B City in the clouds", "5C Battleship", "6A Base", "6B Castle", "6C High speed"};
        f.start = [](Board &) {
            static bool added = false;
            if (!added) {
                added = true;
                AddHook(kSetUpPc, "set up", SetUp);
                AddHook(kMapPc, "map", Map);
                AddHook(kHitPc, "ship hit", Hit);
                AddHook(kTurn1Pc, "player 1's turn", Turn);
                AddHook(kTurn2Pc, "player 2's turn", Turn);
            }
        };
        f.stage = Stage;
        f.inStage = InStage;
        f.bossOn = BossOn;
        f.unseenTo = UnseenTo;
        f.invincible = [](Board &, bool) {}; // (Hit and Turn, above, ask for themselves)
        f.infiniteShips = InfiniteEnergy;
        f.shipsLabel = "Infinite energy";
        f.shipsHelp = "The energy bar is filled again after each hit.";
        f.maxPower = MaxPower;
        f.boxes = ReadBoxes;
        f.boxKinds = (1u << HitBox::Ship) | (1u << HitBox::Bullet) | (1u << HitBox::Body) | (1u << HitBox::Shot) | (1u << HitBox::Pickup);
        return f;
    }
} // namespace

const Game &ThisGame() {
    static const Game game = [] {
        Game g = shmup::MakeGame(Facts());
        g.soundtrack = {Soundtrack::Driver::SnkTable, 0x5E0A, 0x00, 0, 0, 0x20, 0x0A};
        g.soundtrack.paramCmds = 1u << 0x0E | 1u << 0x14 | 1u << 0x15 | 1u << 0x18 | 1u << 0x19 | 1u << 0x1A | 1u << 0x1B | 1u << 0x1C;
        g.songs = GameSongs();
        return g;
    }();
    return game;
}

} // namespace neogecomp
