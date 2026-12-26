// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// Fatal Fury 2. Addresses checked in two-player RAM traces and against the
// program's tests. Leads: Dammit's Garou hitbox viewer and peon2's training mode.
// The packed word at +88 holds the count and first index in a list of six-byte records.
#include "colour_parts.h"
#include "../../../runtime/fight.h"
#include "../../../runtime/fury2_model.h"
#include "../../../runtime/native68k.h"
#include "../../../runtime/fatfury_wide.h"
#include "../../../runtime/fury_guest.h"
#include "ngcd.h"

#include <algorithm>

namespace neogecomp {
namespace {
    using namespace fight;
    constexpr uint32_t kP1 = 0x100300, kStage = 0x100B00, kCamera = 0x100A32;
    constexpr uint32_t kRound = 0x10AAD9, kPhase = 0x100B89, kClock = 0x10092A;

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
        // Keep the knockout animation in the round. Waiting for the next
        // start signal from the instant of KO can exceed the replay timeout.
        // The fighter's setup and wait routines separate consecutive rounds.
        const auto task = LongAt(b, kP1);
        if (task >= 0x01652C && task <= 0x016A12) return false;
        // The tutorial gives both controllers to the CPU before the numbered rounds.
        return GameRunning(b, kP1) && Byte(b, kPhase) && Byte(b, kRound) &&
               LongAt(b, kP1) && (Byte(b, kP1 + 0x14) == 1 || Byte(b, Block(1) + 0x14) == 2);
    }

    int Signed(const Board &b, uint32_t a) {
        return a < b.program.size() ? static_cast<int8_t>(b.program[a]) : 0;
    }
    void Box(const Board &b, uint32_t obj, uint32_t a, HitBox::Kind kind, std::vector<HitBox> &out) {
        const int scale = Byte(b, obj + 0x63) + 1;
        const bool reverse = (Word(b, obj + 0x7A) < 0) == ((Byte(b, obj + 0x67) & 1) != 0);
        auto extent = [&](int i) { return ((Signed(b, a + i + 1) * scale) >> 8) * 4; };
        const float x = X(b, obj), y = Y(b, obj);
        const float l = x + extent(3) * (reverse ? -1 : 1), r = x + extent(4) * (reverse ? -1 : 1);
        const float t = y - extent(1), bot = y - extent(2);
        out.push_back({std::min(l, r), std::min(t, bot), std::max(l, r), std::max(t, bot), kind,
                       static_cast<uint8_t>(((obj - kP1) >> 8) & 1)});
    }

    void Object(const Board &b, uint32_t obj, bool shot, std::vector<HitBox> &out) {
        const unsigned list = Word(b, obj + 0x88) & 0xFFFF;
        const uint32_t base = LongAt(b, obj + 0x8A);
        if (base >= b.program.size()) return;
        uint32_t a = base + 6 * (list & 0xFFF);
        for (unsigned i = 0; i < (list >> 12) && a + 5 < b.program.size(); ++i, a += 6) {
            const int id = b.program[a + 1] & 15;
            if (id == 0 && !shot) {
                Box(b, obj, a, HitBox::Push, out);
            } else if (id == 3 || id == 4 || id == 9) {
                Box(b, obj, a, HitBox::Guard, out);
            } else if (id == 1 || id == 2) {
                Box(b, obj, a, shot ? HitBox::ShotHurt : HitBox::Hurt, out);
            } else if (((id >= 5 && id <= 8) || id == 15) && (Byte(b, obj + 0x7A) & 0x20)) {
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
        const float x = X(b, obj), y = Y(b, obj);
        const int side = Byte(b, obj + 0x67) & 1 ? 1 : -1;
        const uint32_t a = c.a[0] & 0xFFFFFF;
        if (a + 7 >= b.program.size()) return false;
        auto offset = [&](int i) {
            return static_cast<int16_t>((b.program[a + i] << 8) | b.program[a + i + 1]);
        };
        // These distance tests are also used by ordinary attacks. The saved return
        // address identifies the commands that actually attempt a throw.
        const uint32_t sp = c.a[7] & 0xFFFFFF;
        if (sp < 0x100000 || sp > 0x10FFF4) return false;
        float left = x, right = x, top = y - 4, bottom = y + 4;
        if (c.pc == 0x13EFE) {
            if (LongAt(b, sp) != 0x199B8 || Word(b, obj + 0x28) <= 0) return false;
            top = y + offset(0);
            bottom = y + offset(2);
            left -= side * offset(4);
            right -= side * offset(6);
        } else {
            int tier = 0;
            switch (LongAt(b, sp + 8)) {
            case 0x26320: case 0x274DC: case 0x1F368: case 0x1D154: case 0x1D416: break;
            case 0x1D6E0: case 0x1DA7A: case 0x1DC10: tier = 2; break;
            default: return false;
            }
            right += side * offset(tier);
        }
        tests[p][(b.frame + 1) % 3] = {&b, b.frame + 1,
            {std::min(left, right), std::min(top, bottom), std::max(left, right), std::max(top, bottom),
             HitBox::Throw, static_cast<uint8_t>(p)}};
        return false;
    }

    // The model viewer (runtime/fury2_model.h). The two sides' characters are at 10419A and 10419C, their colours at 1041A2
    // and 1041A3, the match's stage at 10AAD4: a character's own, by the same numbers
    const model::Description &Model() {
        static const model::Description d = [] {
            fight::Fury2Model k;
            k.rows = 0x8A00;
            k.times = 0x8A40;
            k.places = 0xE2000;
            k.list = 0xD8000;
            k.laterPlaces = 0xE7C00;
            k.laterList = 0xE6000;
            k.later = 0xE;
            k.perPlace = 16;
            k.stand = 0x16A3A;
            k.step = 0x16A22;
            k.nothing = 0x2A6A;
            k.earlier = 2;
            k.over = 0;
            k.moved = 0x96;
            k.player1 = 0x100300;
            k.player2 = 0x100400;
            k.shadow = 0x1A24C;
            k.shadow1 = 0x1040;
            k.shadow2 = 0x1050;
            k.shadowPalette = 0x52;
            model::Description m = fight::Fury2Description(k);
            m.characters = {"Terry Bogard", "Andy Bogard", "Joe Higashi", "Big Bear", "Jubei Yamada", "Cheng Sinzan", "Kim Kaphwan",
                            "Mai Shiranui", "Billy Kane", "Axel Hawk", "Laurence Blood", "Wolfgang Krauser"};
            m.stages = {"The railway, America", "The canal, Italy", "The river, Thailand", "The truck, Australia", "The hall, Japan",
                        "Sea Palace, Hong Kong", "The palace gate, Korea", "The rafts, Japan", "Tower Bridge, England",
                        "The ring, America", "The bullring, Spain", "The castle, Germany"};
            m.choose = [](Board &b, int character, int stage) {
                SetWord(b, 0x10419A, static_cast<uint16_t>(character + 1));
                SetWord(b, 0x10419C, static_cast<uint16_t>(character ? 1 : 2));
                SetWord(b, 0x1041A2, 0x0040);
                SetWord(b, 0x10AAD4, static_cast<uint16_t>(stage + 1));
            };
            m.ready = [](const Board &b) { return FightingNow(b) && Byte(b, 0x1041A7) == 0x45; };
            return m;
        }();
        return d;
    }

    fight::Facts GameFacts() {
        fight::Facts f;
        f.model = &Model();
        // The characters' colours: all on the board all the time; player 2's are 40 after player 1's
        // (what they throw or hold is the same for both)
        static const colours::Description colours = colours::Standing<fatfury2::kColourParts,
            [](uint8_t palette, [[maybe_unused]] int set) { return static_cast<uint8_t>(palette + (palette < 0x4C ? 0x40 * set : 0)); },
            [](uint8_t palette) { return 0x038000 + 32u * palette; }>({"Player 1", "Player 2"});
        f.colours = &colours;
        static const guest::Stages stages = [] {
            guest::Stages t = fight::FuryStages<kP1, kStage, kCamera, 80, 240>();
            // (the stage's palettes are 60 to 7F, its barrels' and passers-by's 58 to 5F and 4F; the fighters' 40 on and 80 on, 52 their shadows')
            t.scenery = [](int, uint8_t palette) { return palette == 0x4F || (palette >= 0x58 && palette < 0x80); };
            t.fighter = [](int, uint8_t palette) { return (palette >= 0x40 && palette < 0x4F) || (palette >= 0x80 && palette < 0x90); };
            t.camera = [](const Board &b, guest::Camera &c) {
                c = {Word(b, kCamera), 0, 320, Word(b, kStage + 0x28)};
            };
            t.tunes = {0x30, 0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39, 0x3A, 0x3B};
            return t;
        }();
        f.stages = &stages;
        f.selectAfterJoin = 1550;
        f.selecting = [](const Board &b) { return Byte(b, kPhase) == 0; };
        f.selectClock = 0x103F9C;
        f.chosen = [](const Board &b, int p) { return (Byte(b, 0x100037) & (1 << p)) != 0; };
        f.fighting = FightingNow;
        f.round = [](const Board &b) { return static_cast<int>(Byte(b, kRound)); };
        f.screenX = [](const Board &b, int p) { return X(b, Block(p)); };
        f.airborne = [](const Board &b, int p) { return Word(b, Block(p) + 0x28) > 0; };
        f.facingRight = [](const Board &b, int p) { return (Byte(b, Block(p) + 0x67) & 1) != 0; };
        f.lifeFull = 0x60;
        f.life = [](const Board &b, int p) {
            const int hp = Byte(b, Block(p) + 0xCB);
            // The final hit can leave a negative life total.
            return hp >= 0x80 ? 0 : hp;
        };
        f.setLife = [](Board &b, int p, int hp) { SetByte(b, Block(p) + 0xCB, static_cast<uint8_t>(hp)); };
        f.clockValue = [](const Board &b) { return Word(b, kClock) & 0xFFFF; };
        f.holdClock = [](Board &b) {
            // Let the subsecond counter move for the training reset point.
            if (Byte(b, kClock + 1) == 1) SetByte(b, kClock + 1, 0x20);
        };
        f.act = [](const Board &b, int p) {
            const uint32_t obj = Block(p);
            const auto task = LongAt(b, obj);
            if (task == 0x16A40) return Act::Free;
            if (task == 0x29F94 || task == 0x2B4AA || task == 0x2BF2C || task == 0x2C030)
                return Act::Guard;
            if (task >= 0x28E00 && task < 0x2C100) return Act::Hit;
            return Act::Busy;
        };
        // Change both the active selector and its saved copy for the next round.
        f.givenToPerson = [](Board &b, int p) {
            SetByte(b, Block(p) + 0x14, static_cast<uint8_t>(p + 1));
            SetByte(b, Block(p) + 0x15, static_cast<uint8_t>(p + 1));
        };
        f.boxes = [](const Board &b, std::vector<HitBox> &out) {
            for (int p = 0; p < 2; ++p) {
                Object(b, Block(p), false, out);
                const auto &test = tests[p][b.frame % 3];
                if (test.board == &b && test.frame == b.frame) out.push_back(test.box);
            }
            for (int p = 0; p < 2; ++p) {
                const auto a = LongAt(b, Block(p) + 0xBA);
                if (a >= 0x100500 && a < 0x100700 && Byte(b, a + 0x88)) Object(b, a, true, out);
            }
        };
        f.boxKinds = 1u << HitBox::Push | 1u << HitBox::Hurt | 1u << HitBox::Attack | 1u << HitBox::Guard |
                     1u << HitBox::ShotHurt | 1u << HitBox::ShotAttack | 1u << HitBox::Throw;
        f.stageAtPicture = true;
        f.stageColumns = fight::FuryStage<kStage, kCamera, 0x64, 0x74>;
        f.start = [](Board &) {
            static bool added = false;
            if (added) return;
            added = true;
            AddHook(0x007BB8, "wide sprites", fight::FurySeen<>);
            AddHook(0x018FF0, "wide left wall", fight::FuryWall<kCamera, false, 320, 1>);
            AddHook(0x01901A, "wide right wall", fight::FuryWall<kCamera, true, 320, 1>);
            AddHook(0x028904, "collision test", fight::BoxesTested);
            AddHook(0x013E14, "ground throw", Throw);
            AddHook(0x013EFE, "air throw", Throw);
        };
        return f;
    }
} // namespace

const Game &ThisGame() {
    static const Game game = [] {
        Game g = fight::MakeGame(GameFacts());
        // SNK command table at 756D, indexed from 00. Voice and effect commands
        // consume parameter bytes which may themselves look like song numbers.
        g.soundtrack = {Soundtrack::Driver::SnkTable, 0x756D, 0x00, 0, 0, 0x20, 0x0A};
        g.cd = GameCdSoundtrack(); // (a custom soundtrack from the Neo Geo CD version's disc)
        g.soundtrack.paramCmds = (1u << 0x0E) | (1u << 0x14) | (1u << 0x15) | 0x7F000000u;
        return g;
    }();
    return game;
}
} // namespace neogecomp
