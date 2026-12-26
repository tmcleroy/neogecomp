// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// Real Bout Fatal Fury Special. Addresses checked in two-player RAM traces and against the
// program's tests. Leads: Dammit's Garou hitbox viewer and peon2's training mode.
// D8A6 selects one of the first two banks per object before reading its records.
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
    constexpr uint32_t kP1 = 0x100400, kStage = 0x100E00, kCamera = 0x100E4C, kCameraEnd = 0x10A014, kSelect = 0x106A24;
    constexpr uint32_t kRound = 0x106A37, kPhase = 0x106AAE, kClock = 0x106AB4;
    constexpr uint32_t kPush = 0x72F7A;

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
        // The tutorial runs two CPU fighters with both controller slots cleared.
        return GameRunning(b, kP1) && Byte(b, kRound) && Byte(b, kPhase) &&
               Byte(b, kP1 + 0x12) && LongAt(b, kP1);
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

    // 00378C indexes 21 eight-byte records per stance. Its airborne mask is zero.
    void Push(const Board &b, uint32_t obj, std::vector<HitBox> &out) {
        const int id = Word(b, obj + 0x10);
        if (id < 0 || id >= 21) return;
        const uint32_t table = LongAt(b, obj + 0x28) ? 0x730CA :
                               (LongAt(b, obj + 0xC0) & 0x14000044) ? 0x73022 : kPush;
        Box(b, obj, table + id * 8, HitBox::Push, out);
    }

    void Object(const Board &b, uint32_t obj, bool shot, std::vector<HitBox> &out) {
        const uint32_t list = LongAt(b, obj + 0x7A);
        uint32_t a = list & 0xFFFFFF;
        if (a >= 0x200000 && a < 0x300000) a = (a & 0xFFFFF) + ((1u + (Byte(b, obj + 0x81) >> 7)) << 20);
        const unsigned count = std::min(16u, list >> 24);
        for (unsigned i = 0; i < count && a + 4 < b.program.size(); ++i, a += 5) {
            const int id = b.program[a];
            // 07298E rejects invulnerable defenders, spent attacks and inactive moves.
            if (id > 0 && id <= 6 && !Byte(b, obj + 0xB1)) {
                Box(b, obj, a, shot ? HitBox::ShotHurt : HitBox::Hurt, out);
            } else if (id >= 0x10 && id < 0x20) {
                Box(b, obj, a, HitBox::Guard, out);
            } else if (id >= 0x20 && (Byte(b, obj + 0x6A) & 8) && !Byte(b, obj + 0xAA) &&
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
        if (c.pc == 0x73E74) {
            const int front = 3 + (Byte(b, obj + 0x58) == Byte(b, other + 0x58));
            reach = (c.d[4] & 255) + 4 * (std::abs(Signed(b, kPush + Word(b, other + 0x10) * 8 + front)) -
                                           Signed(b, kPush + Word(b, obj + 0x10) * 8 + 3));
        } else if (c.pc == 0x45660) {
            reach = c.d[7] & 0xFFFF;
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

    // The model viewer (runtime/fury_model.h). The two sides' characters are at 106A24 and 106A26, the match's stage at
    // 106A30, 1 to 10 (a character's own from the table at AA59), named as the game's own test menu has them (A705)
    const model::Description &Model() {
        static const model::Description d = [] {
            fight::FuryModel k;
            k.rows = 0xCD68;
            k.times = 0xCDCC;
            k.records = 0xCA40;
            k.recordSpace = 18;
            k.banks = 0xCA3E;
            k.bankSpace = 18;
            k.stand = 0x2BAAC;
            k.step = 0x28660;
            k.nothing = 0x107E;
            k.follows = 0x106A1C;
            model::Description m = fight::FuryDescription(k);
            m.characters = {"Terry Bogard", "Andy Bogard", "Joe Higashi", "Mai Shiranui", "Geese Howard", "Sokaku Mochizuki", "Bob Wilson",
                            "Hon-Fu", "Blue Mary", "Franco Bash", "Ryuji Yamazaki", "Jin Chonshu", "Jin Chonrei", "Duck King",
                            "Kim Kaphwan", "Billy Kane", "Cheng Sinzan", "Tung Fu Rue", "Laurence Blood", "Wolfgang Krauser"};
            m.stages = {"Japan", "Korea", "Brazil", "China", "Hong Kong", "America", "South Town, the stage", "Germany, day", "Germany, night",
                        "South Town, the hall"};
            m.choose = [](Board &b, int character, int stage) {
                SetWord(b, 0x106A24, static_cast<uint16_t>(character + 1));
                SetWord(b, 0x106A26, static_cast<uint16_t>(character ? 1 : 2));
                SetWord(b, 0x106A30, static_cast<uint16_t>(stage + 1));
                SetWord(b, 0x106A32, static_cast<uint16_t>(stage + 1));
            };
            m.ready = [](const Board &b) { return FightingNow(b) && Byte(b, kPhase) == 0x44; };
            return m;
        }();
        return d;
    }

    fight::Facts GameFacts() {
        fight::Facts f;
        f.model = &Model();
        static const colours::Description colours = fight::FuryColours<Model, 0x0D2000, 0x106A24, 0x01BB10>(rbffspec::kColourParts);
        f.colours = &colours;
        static const guest::Stages stages = [] {
            guest::Stages t = fight::FuryStages<kP1, kStage, kCamera, 112, 208, kStage + 0x20>();
            // (the stage's palettes are from 80 on; the fighters' below, FF their shadows')
            t.scenery = [](int, uint8_t palette) { return palette >= 0x80 && palette < 0xF0; };
            t.fighter = [](int, uint8_t palette) { return palette >= 0x10 && palette < 0x80; };
            t.camera = [](const Board &b, guest::Camera &c) {
                c = {Word(b, kCamera), 0, Word(b, kCameraEnd), Word(b, kStage + 0x28)};
            };
            t.tunes = {0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x28, 0x29, 0x2A, 0x2B, 0x2C, 0x2D, 0x2E, 0x2F, 0x30, 0x31, 0x32, 0x33, 0x34};
            return t;
        }();
        f.stages = &stages;
        f.selectAfterJoin = 1590;
        f.selecting = [](const Board &b) { return Byte(b, kPhase) == 0; };
        // 100026 changes only once both have picked. The roster slots start at -1.
        f.selectClock = 0x102788; // (each side its own)
        f.selectClockSpace = 0x200;
        f.chosen = [](const Board &b, int p) { return Word(b, kSelect + 2 * p) > 0; };
        f.fighting = FightingNow;
        f.round = [](const Board &b) { return static_cast<int>(Byte(b, kRound)); };
        f.screenX = [](const Board &b, int p) { return X(b, Block(p)); };
        f.airborne = [](const Board &b, int p) { return Word(b, Block(p) + 0x28) > 0; };
        f.facingRight = [](const Board &b, int p) { return !(Byte(b, Block(p) + 0x58) & 0x80); };
        // 04524C tests half life, 0457A4 tests full power. The adjacent byte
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
            // Standing guard can return through the idle dispatcher during block stun.
            if (state >= 0x13A && state <= 0x141) return Act::Guard;
            if (state >= 0x142 && state < 0x200) return Act::Hit;
            if (LongAt(b, obj) == 0x2BAF6 || (state >= 8 && state <= 0x19)) return Act::Free;
            return Act::Busy;
        };
        // 02C028 tests for 3 (CPU); 1 and 2 read the corresponding pad.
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
        f.stageColumns = fight::FuryRomStage<kStage + 0x100, kCamera, kCameraEnd, 2>;
        f.start = [](Board &) {
            static bool added = false;
            if (added) return;
            added = true;
            AddHook(0x00D16A, "wide left wall", fight::FuryWall<kCamera, false, kCameraEnd>);
            AddHook(0x00D176, "wide right wall", fight::FuryWall<kCamera, true, kCameraEnd>);
            AddHook(0x00D1AE, "wide left wall", fight::FuryWall<kCamera, false, kCameraEnd>);
            AddHook(0x00D1BA, "wide right wall", fight::FuryWall<kCamera, true, kCameraEnd>);
            AddHook(0x0030C4, "wide sprites", fight::FurySeen<0x0030C4>);
            AddHook(0x0113A0, "wide things", fight::FuryListed);
            AddHook(0x07298E, "collision test", fight::BoxesTested);
            AddHook(0x00D838, "object contact", fight::BoxesTested);
            AddHook(0x073E74, "ground throw", Throw);
            AddHook(0x076CFE, "air throw", Throw);
            AddHook(0x045660, "special throw", Throw);
        };
        return f;
    }
} // namespace

const Game &ThisGame() {
    static const Game game = [] {
        Game g = fight::MakeGame(GameFacts());
        // SNK command table at 2FB0, indexed from 20. Voice and effect commands
        // consume parameter bytes which may themselves look like song numbers.
        g.soundtrack = {Soundtrack::Driver::SnkTable, 0x2FB0, 0x20, 0, 0, 0x20, 0x0A};
        g.soundtrack.paramCmds = (1u << 0x0E) | 0x7F000000u;
        g.soundtrack.twoParamCmds = 1u << 0x14 | 1u << 0x15;
        return g;
    }();
    return game;
}
} // namespace neogecomp
