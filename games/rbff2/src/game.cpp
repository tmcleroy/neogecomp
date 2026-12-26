// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// Real Bout Fatal Fury 2. Addresses checked in two-player RAM traces and against the
// program's tests. Leads: Dammit's Garou hitbox viewer and peon2's training mode.
// The display reads the same five-byte records as 012C42, in the bank selected by
// the upper two bits of +67 (012C0A). Each object has its own bank.
#include "colour_parts.h"
#include "../../../runtime/fight.h"
#include "../../../runtime/native68k.h"
#include "../../../runtime/fatfury_wide.h"
#include "../../../runtime/fury_guest.h"
#include "../../../runtime/fury_model.h"

#include <algorithm>
#include <cstdlib>

namespace neogecomp {
namespace {
    using namespace fight;
    constexpr uint32_t kP1 = 0x100400, kStage = 0x100E00, kCamera = 0x100E4C, kCameraEnd = 0x10B1A4, kSelect = 0x100026;
    constexpr uint32_t kRound = 0x107BB9, kPhase = 0x107C22, kClock = 0x107C28;
    constexpr uint32_t kPush = 0x5C99C;

    uint32_t Block(int p) { return kP1 + 0x100 * p; }
    uint32_t LongAt(const Board &b, uint32_t a) {
        return static_cast<uint32_t>(Word(b, a)) << 16 | (Word(b, a + 2) & 0xFFFF);
    }
    int X(const Board &b, uint32_t obj) {
        return Word(b, obj + 0x20) - Word(b, kStage + 0x20);
    }
    int Y(const Board &b, uint32_t obj) {
        return 224 - Word(b, obj + 0x24) - Word(b, obj + 0x28) + Word(b, kStage + 0x28);
    }
    bool FightingNow(const Board &b) {
        // The tutorial runs two CPU fighters before the first numbered round.
        return GameRunning(b, kP1) && Byte(b, kRound) && Byte(b, kPhase) && LongAt(b, kP1);
    }

    int Signed(const Board &b, uint32_t a) {
        return a < b.program.size() ? static_cast<int8_t>(b.program[a]) : 0;
    }
    void Box(const Board &b, uint32_t obj, uint32_t a, HitBox::Kind kind, std::vector<HitBox> &out) {
        const int scale = Byte(b, obj + 0x73) + 1;
        const bool reverse = (Word(b, obj + 0x6A) < 0) != ((Byte(b, obj + 0x71) & 1) != 0);
        auto extent = [&](int i) { return ((Signed(b, a + i) * scale) >> 8) * 4; };
        const float x = X(b, obj), y = Y(b, obj);
        const float l = x + extent(3) * (reverse ? -1 : 1), r = x + extent(4) * (reverse ? -1 : 1);
        const float t = y - extent(1), bot = y - extent(2);
        out.push_back({std::min(l, r), std::min(t, bot), std::max(l, r), std::max(t, bot), kind,
                       static_cast<uint8_t>((obj >> 8) & 1)});
    }

    // 05C6B0 selects one of four lists of 24 bodies by posture, jump and character.
    void Push(const Board &b, uint32_t obj, std::vector<HitBox> &out) {
        const int id = Word(b, obj + 0x10);
        if (id < 0 || id >= 24) return;
        const auto stance = LongAt(b, obj + 0xC0), move = LongAt(b, obj + 0xC8);
        uint32_t table = stance & 0x14000046 ? 0x5CA5C : kPush;
        if (id == 5 && (move & 0x8000)) {
            table = kPush;
        } else if (!(stance & 2) && LongAt(b, obj + 0x28)) {
            const auto at = 0x5C708 + 4 * id;
            uint32_t mask = 0;
            for (int j = 0; j < 4; ++j) mask = mask << 8 | (Signed(b, at + j) & 255);
            table = (move & mask) || !(move >> 16) ? 0x5CB1C : 0x5CBDC;
        }
        Box(b, obj, table + id * 8, HitBox::Push, out);
    }

    void Object(const Board &b, uint32_t obj, bool shot, std::vector<HitBox> &out) {
        const uint32_t list = LongAt(b, obj + 0x7A);
        uint32_t a = list & 0xFFFFFF;
        if (a >= 0x200000 && a < 0x300000) a = (a & 0xFFFFF) + ((1u + (Byte(b, obj + 0x67) >> 6)) << 20);
        const unsigned count = std::min(16u, list >> 24);
        for (unsigned i = 0; i < count && a + 4 < b.program.size(); ++i, a += 5) {
            const int id = b.program[a];
            // 05C2DA rejects invulnerable defenders, spent attacks and inactive moves.
            if (id > 0 && id <= 6 && !Byte(b, obj + 0xB1)) {
                Box(b, obj, a, shot ? HitBox::ShotHurt : HitBox::Hurt, out);
            } else if (id >= 0x10 && id < 0x20) {
                Box(b, obj, a, HitBox::Guard, out);
            } else if (id >= 0x20 && !Byte(b, obj + 0xAA) &&
                       (shot ? !Byte(b, obj + 0xE7) : Byte(b, obj + 0xB6) != 0)) {
                Box(b, obj, a, shot ? HitBox::ShotAttack : HitBox::Attack, out);
            }
        }
    }

    // Only the frames on which the move checks a throw. Keep the test with the
    // picture it belongs to, even when a successful throw changes the animation.
    struct ThrowTest {
        const Board *board = nullptr;
        uint64_t frame = 0;
        HitBox box{};
    };
    ThrowTest tests[2][3];

    bool Throw(M68K &c) {
        auto &b = static_cast<Board &>(c.bus);
        const uint32_t obj = c.a[4];
        if (!FightingNow(b) || (obj != kP1 && obj != Block(1))) return false;
        const int p = obj == kP1 ? 0 : 1;
        const auto other = Block(1 - p);
        int reach = 0, height = 0;
        if (c.pc == 0x5D804) {
            const int front = 3 + (Byte(b, obj + 0x58) == Byte(b, other + 0x58));
            reach = (c.d[4] & 255) + 4 * (std::abs(Signed(b, kPush + Word(b, other + 0x10) * 8 + front)) -
                                           Signed(b, kPush + Word(b, obj + 0x10) * 8 + 3));
        } else {
            const uint32_t a = c.a[0] & 0xFFFFFF;
            if (a + 3 >= b.program.size()) return false;
            reach = b.program[a] * 256 + b.program[a + 1];
            height = b.program[a + 2] * 256 + b.program[a + 3];
        }
        if (reach <= 0 || reach > 320) return false;
        const float x = X(b, obj), y = Y(b, obj);
        const float far = x + (Byte(b, obj + 0x58) & 0x80 ? -reach : reach);
        const float h = height > 0 && height <= 224 ? height : 4;
        tests[p][(b.frame + 1) % 3] = {&b, b.frame + 1, {std::min(x, far), y - h, std::max(x, far), y + h,
                                                           HitBox::Throw, static_cast<uint8_t>(p)}};
        return false;
    }

    // The model viewer (runtime/fury_model.h). The two sides' characters are at 107BA4 and 107BA6; the match's stage at
    // 107BB0 and which part of it at 107BB6 (from the character's own at F2D8), the names as the game's own test menu has
    // them (EEBA)
    const model::Description &Model() {
        static const model::Description d = [] {
            fight::FuryModel k;
            k.rows = 0x11C0E;
            k.times = 0x11C7A;
            k.records = 0x1159E;
            k.recordSpace = 16;
            k.banks = 0x1174E;
            k.bankSpace = 4;
            k.stand = 0x26172;
            k.step = 0x2233A;
            k.nothing = 0x1104;
            k.follows = 0x107B9C;
            model::Description m = fight::FuryDescription(k);
            m.characters = {"Terry Bogard", "Andy Bogard", "Joe Higashi", "Mai Shiranui", "Geese Howard", "Sokaku Mochizuki", "Bob Wilson",
                            "Hon-Fu", "Blue Mary", "Franco Bash", "Ryuji Yamazaki", "Jin Chonshu", "Jin Chonrei", "Duck King",
                            "Kim Kaphwan", "Billy Kane", "Cheng Sinzan", "Tung Fu Rue", "Laurence Blood", "Wolfgang Krauser",
                            "Rick Strowd", "Li Xiangfei", "Alfred"};
            // (each stage and the parts it has: 1 to 10, 0 to 2)
            static constexpr uint8_t kStages[][2] = {{1, 0}, {1, 1}, {1, 2}, {2, 0}, {2, 1}, {3, 0}, {3, 1}, {4, 0}, {4, 1}, {5, 0}, {5, 1}, {6, 0},
                                                     {6, 1}, {7, 0}, {7, 1}, {7, 2}, {8, 0}, {8, 1}, {8, 2}, {9, 0}, {9, 1}, {10, 0}, {10, 1}};
            m.stages = {"Japan, day", "Japan, night", "Japan, dusk", "Hong Kong, red neon", "Hong Kong, blue neon", "Korea, day",
                        "Korea, evening", "South Town, red", "South Town, green", "Germany, night", "Germany, sunset", "USA, street at night",
                        "USA, street at dawn", "USA, truck stop", "USA, truck stop at sunset", "USA, crashed plane", "Thailand, day",
                        "Thailand, sunset", "Thailand, night", "Hong Kong, gold dragon", "Hong Kong, blue dragon", "Chinatown, day",
                        "Chinatown, evening"};
            m.choose = [](Board &b, int character, int stage) {
                SetWord(b, 0x107BA4, static_cast<uint16_t>(character + 1));
                SetWord(b, 0x107BA6, static_cast<uint16_t>(character ? 1 : 2));
                SetWord(b, 0x107BB0, kStages[stage][0]);
                SetWord(b, 0x107BB6, kStages[stage][1]);
            };
            m.ready = [](const Board &b) { return FightingNow(b) && Byte(b, kPhase) == 0x44; };
            return m;
        }();
        return d;
    }

    fight::Facts GameFacts() {
        fight::Facts f;
        f.model = &Model();
        static const colours::Description colours = fight::FuryColours<Model, 0x0D0000, 0x107BA4>(rbff2::kColourParts);
        f.colours = &colours;
        static const guest::Stages stages = [] {
            guest::Stages t = fight::FuryStages<kP1, kStage, kCamera, 112, 208, kStage + 0x20>();
            // (the stage's palettes are from 80 on; the fighters' below, FF their shadows')
            // (first in the list on one stage: what the wet ground shows of them)
            t.scenery = [](int, uint8_t palette) { return palette >= 0x80 && palette < 0xF0; };
            t.onlyThere = [](int sprite, uint8_t palette) { return palette < 0x80 && (sprite - 1) % 190 < 20; };
            t.fighter = [](int sprite, uint8_t palette) { return palette >= 0x10 && palette < 0x80 && (sprite - 1) % 190 >= 20; };
            t.camera = [](const Board &b, guest::Camera &c) {
                c = {Word(b, kCamera), 0, Word(b, kCameraEnd), Word(b, kStage + 0x28)};
            };
            t.tunes = {0x30, 0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39, 0x3A, 0x3B, 0x3C, 0x3D, 0x3E, 0x3F, 0x40, 0x41, 0x42, 0x43, 0x44, 0x45};
            return t;
        }();
        f.stages = &stages;
        f.selectAfterJoin = 1260;
        f.selectClock = 0x1022B2;
        f.chosen = [](const Board &b, int p) { return (Byte(b, kSelect) & (1 << p)) != 0; };
        f.fighting = FightingNow;
        f.round = [](const Board &b) { return static_cast<int>(Byte(b, kRound)); };
        f.screenX = [](const Board &b, int p) { return X(b, Block(p)); };
        f.airborne = [](const Board &b, int p) { return Word(b, Block(p) + 0x28) > 0; };
        f.facingRight = [](const Board &b, int p) { return !(Byte(b, Block(p) + 0x58) & 0x80); };
        // 039902 tests half life, 039FF8 tests full power. The adjacent byte
        // mirrors the meter on the HUD and normally catches up over several frames.
        f.lifeFull = 0xC0;
        f.life = [](const Board &b, int p) {
            const int hp = Byte(b, Block(p) + 0x8B);
            return hp == 0xFF ? 0 : hp;
        };
        f.setLife = [](Board &b, int p, int hp) { SetByte(b, Block(p) + 0x8B, static_cast<uint8_t>(hp)); };
        f.fillPower = [](Board &b, int p) { SetByte(b, Block(p) + 0xBC, 0x3C); };
        f.clockValue = [](const Board &b) { return Word(b, kClock) & 0xFFFF; };
        f.holdClock = [](Board &b) {
            // Let the subsecond counter move for the training reset point.
            if (Byte(b, kClock + 1) == 1) SetByte(b, kClock + 1, 0x30);
        };
        f.act = [](const Board &b, int p) {
            const uint32_t obj = Block(p);
            const int state = Word(b, obj + 0x60);
            // 0261A0 dispatches free movement. +90 counts up AFTER hit stun
            // (05C996), so it cannot by itself distinguish a guard from a hit.
            if (LongAt(b, obj) == 0x261A0 || (state >= 8 && state <= 0x19)) return Act::Free;
            if (state >= 0x118 && state <= 0x11F) return Act::Guard;
            if (state >= 0x120 && state < 0x200) return Act::Hit;
            return Act::Busy;
        };
        // 026658 tests for 3 (CPU); 1 and 2 read the corresponding pad.
        f.givenToPerson = [](Board &b, int p) { SetByte(b, Block(p) + 0x12, static_cast<uint8_t>(p + 1)); };
        f.boxes = [](const Board &b, std::vector<HitBox> &out) {
            for (int p = 0; p < 2; ++p) {
                Push(b, Block(p), out);
                Object(b, Block(p), false, out);
                const auto &test = tests[p][b.frame % 3];
                if (test.board == &b && test.frame == b.frame) out.push_back(test.box);
            }
            for (uint32_t a = 0x100600; a < 0x100C00; a += 0x100) {
                if (Byte(b, a + 0x7A)) Object(b, a, true, out);
            }
        };
        f.boxKinds = 1u << HitBox::Push | 1u << HitBox::Hurt | 1u << HitBox::Attack | 1u << HitBox::Guard |
                     1u << HitBox::ShotHurt | 1u << HitBox::ShotAttack | 1u << HitBox::Throw;
        f.stageAtPicture = true;
        f.stageColumns = fight::FuryRomStage<kStage + 0x100, kCamera, kCameraEnd>;
        f.start = [](Board &) {
            static bool added = false;
            if (added) return;
            added = true;
            AddHook(0x012030, "wide left wall", fight::FuryWall<kCamera, false, kCameraEnd>);
            AddHook(0x01203C, "wide right wall", fight::FuryWall<kCamera, true, kCameraEnd>);
            AddHook(0x012074, "wide left wall", fight::FuryWall<kCamera, false, kCameraEnd>);
            AddHook(0x012080, "wide right wall", fight::FuryWall<kCamera, true, kCameraEnd>);
            AddHook(0x0042F8, "wide sprites", fight::FurySeen<0x0042F8>);
            AddHook(0x017580, "wide things", fight::FuryListed);
            AddHook(0x05C2DA, "collision test", fight::BoxesTested);
            AddHook(0x012B9E, "object contact", fight::BoxesTested);
            AddHook(0x05D804, "ground throw", Throw);
            AddHook(0x060428, "air throw", Throw);
            AddHook(0x039F2A, "special throw", Throw);
        };
        return f;
    }
} // namespace

const Game &ThisGame() {
    static const Game game = [] {
        Game g = fight::MakeGame(GameFacts());
        // SNK command table at 3038, indexed from 20. Voice and effect commands
        // consume parameter bytes which may themselves look like song numbers.
        g.soundtrack = {Soundtrack::Driver::SnkTable, 0x3038, 0x20, 0, 0, 0x20, 0x0A};
        g.soundtrack.paramCmds = (1u << 0x0E) | 0x7FE00000u;
        g.soundtrack.twoParamCmds = 1u << 0x14;
        return g;
    }();
    return game;
}
} // namespace neogecomp
