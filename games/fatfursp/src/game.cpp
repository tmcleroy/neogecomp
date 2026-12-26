// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// Fatal Fury Special. Addresses checked in two-player RAM traces and against the
// program's tests. Leads: Dammit's Garou hitbox viewer and peon2's training mode.
// 018028 reads the count and pointer together. The push body is record type zero.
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
    constexpr uint32_t kP1 = 0x100400, kStage = 0x100B00, kCamera = 0x100A32;
    constexpr uint32_t kRound = 0x100A63, kStageId = 0x100A62, kClock = 0x10092A;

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
        if (task == 0x0049D6 || task == 0x023A20 || task == 0x0246D4 || task == 0x024888) return false;
        // The tutorial runs two CPU fighters with both controller slots cleared.
        return GameRunning(b, kP1) && Byte(b, kStageId) != 0 &&
               Byte(b, kP1 + 0x12) && LongAt(b, kP1);
    }

    int Signed(const Board &b, uint32_t a) {
        return a < b.program.size() ? static_cast<int8_t>(b.program[a]) : 0;
    }
    void Box(const Board &b, uint32_t obj, uint32_t a, HitBox::Kind kind, std::vector<HitBox> &out) {
        const int scale = Byte(b, obj + 0x65) + 1;
        // (turned as the contact test turns them: 0183B2 to 0183CC)
        const bool reverse = (Word(b, obj + 0x7C) < 0) != ((Byte(b, obj + 0x69) & 1) != 0);
        auto extent = [&](int i) { return ((Signed(b, a + i) * scale) >> 8) * 4; };
        const float x = X(b, obj), y = Y(b, obj);
        const float l = x + extent(3) * (reverse ? -1 : 1), r = x + extent(4) * (reverse ? -1 : 1);
        const float t = y - extent(1), bot = y - extent(2);
        out.push_back({std::min(l, r), std::min(t, bot), std::max(l, r), std::max(t, bot), kind,
                       static_cast<uint8_t>((obj >> 8) & 1)});
    }

    void Object(const Board &b, uint32_t obj, bool shot, std::vector<HitBox> &out) {
        const uint32_t list = LongAt(b, obj + 0x8A);
        uint32_t a = list & 0xFFFFFF;
        const unsigned count = std::min(16u, list >> 24);
        for (unsigned i = 0; i < count && a + 4 < b.program.size(); ++i, a += 5) {
            const int id = b.program[a];
            if (id == 0 && !shot) {
                Box(b, obj, a, HitBox::Push, out);
            } else if (id == 3 || id == 4 || id == 9) {
                Box(b, obj, a, HitBox::Guard, out);
            } else if (id == 1 || id == 2 || id == 16) {
                Box(b, obj, a, shot ? HitBox::ShotHurt : HitBox::Hurt, out);
            } else if (((id >= 5 && id <= 8) || id == 15 || id > 16) && (Byte(b, obj + 0x7C) & 0x20)) {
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
        const int side = Byte(b, obj + 0x62) & 0x80 ? -1 : 1;
        const int id = Word(b, obj + 0x5C), opponent = Word(b, Block(1 - p) + 0x5C);
        if (id < 1 || id > 16 || opponent < 1 || opponent > 16) return false;
        auto word = [&](uint32_t a) {
            if (a >= b.program.size() || a + 1 >= b.program.size()) return 0;
            return (b.program[a] << 8) | b.program[a + 1];
        };
        auto table = [&](uint32_t address) {
            const uint32_t a = address + 4 * id;
            return (static_cast<uint32_t>(word(a)) << 16) | word(a + 2);
        };
        // Read the actual dispatch target after the selection of button and direction.
        const auto move = c.a[0] & 0xFFFFFF;
        float left = x, right = x, top = y - 4, bottom = y + 4;
        if (c.pc == 0x25ACC) {
            if (move != 0x2C210 && move != 0x2C354 && move != 0x2C4C4 && move != 0x2C624) return false;
            const auto a = table(0x6491A) + opponent * 24;
            top = y + static_cast<int16_t>(word(a - 6));
            bottom = y + static_cast<int16_t>(word(a - 8));
            left += side * static_cast<int16_t>(word(a - 2));
        } else {
            if (c.pc == 0x249E4 && (c.a[1] < 0x2720C || c.a[1] > 0x27224)) return false;
            const unsigned tier = c.pc == 0x24210 ? c.d[0] & 255 : 0;
            if (tier > 4) return false;
            const int reach = word(table(0x64892) + 10 * (opponent - 1) + 2 * tier);
            if (reach <= 0 || reach > 320) return false;
            right += side * reach;
        }
        tests[p][(b.frame + 1) % 3] = {&b, b.frame + 1,
            {std::min(left, right), std::min(top, bottom), std::max(left, right), std::max(top, bottom),
             HitBox::Throw, static_cast<uint8_t>(p)}};
        return false;
    }

    // The model viewer (runtime/fury2_model.h). The two sides' characters are at 10419A and 10419C, their colours at 1041A2
    // and 1041A3, the match's stage at 10B2EC: a character's own, by the same numbers
    const model::Description &Model() {
        static const model::Description d = [] {
            fight::Fury2Model k;
            k.rows = 0x6994;
            k.times = 0x69E4;
            k.places = 0x81800;
            k.list = 0x84BD4;
            k.laterPlaces = 0x80000;
            k.laterList = 0x807BC;
            k.later = 0x12;
            k.stand = 0x24898;
            k.step = 0x246A4;
            k.nothing = 0x18584;
            k.shadow = 0x1032C;
            k.shadow1 = k.shadow2 = 0x5100;
            k.shadowPalette = 0x22;
            model::Description m = fight::Fury2Description(k);
            m.characters = {"Terry Bogard", "Andy Bogard", "Joe Higashi", "Big Bear", "Jubei Yamada", "Cheng Sinzan", "Kim Kaphwan",
                            "Mai Shiranui", "Duck King", "Tung Fu Rue", "Billy Kane", "Axel Hawk", "Laurence Blood", "Geese Howard",
                            "Wolfgang Krauser", "Ryo Sakazaki"};
            m.stages = {"The railway, America", "The canal, Italy", "The river, Thailand", "The truck, Australia", "The hall, Japan",
                        "Sea Palace, Hong Kong", "The palace gate, Korea", "The rafts, Japan", "The show, America", "The gorge, China",
                        "Tower Bridge, England", "The ring, America", "The bullring, Spain", "The shrine on the water, Japan",
                        "The castle, Germany", "The garden, Japan"};
            m.choose = [](Board &b, int character, int stage) {
                SetWord(b, 0x10419A, static_cast<uint16_t>(character + 1));
                SetWord(b, 0x10419C, static_cast<uint16_t>(character ? 1 : 2));
                SetWord(b, 0x1041A2, 0x0040);
                SetWord(b, 0x10B2EC, static_cast<uint16_t>(stage + 1));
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
        static const colours::Description colours = colours::Standing<fatfursp::kColourParts,
            [](uint8_t palette, [[maybe_unused]] int set) { return static_cast<uint8_t>(palette + (palette < 0x20 ? 0x40 * set : 0)); },
            [](uint8_t palette) { return 0x040000 + 32u * palette; }>({"Player 1", "Player 2"});
        f.colours = &colours;
        static const guest::Stages stages = [] {
            guest::Stages t = fight::FuryStages<kP1, kStage, kCamera, 80, 240>();
            // (the stage's palettes are from 60 on; the fighters' and what they throw below, 22 their shadows')
            t.scenery = [](int, uint8_t palette) { return palette >= 0x60; };
            t.fighter = [](int, uint8_t palette) { return palette >= 0x10 && palette < 0x60 && palette != 0x22; };
            t.camera = [](const Board &b, guest::Camera &c) {
                c = {Word(b, kCamera), 0, 320, Word(b, kStage + 0x28)};
            };
            t.tunes = {0x30, 0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39, 0x3A, 0x3B, 0x3D, 0x42, 0x43, 0x44, 0x45};
            return t;
        }();
        f.stages = &stages;
        f.selectAfterJoin = 1550;
        f.selecting = [](const Board &b) { return Byte(b, kStageId) == 0; };
        f.selectClock = 0x10389C;
        f.chosen = [](const Board &b, int p) { return (Byte(b, 0x100037) & (1 << p)) != 0; };
        f.fighting = FightingNow;
        f.round = [](const Board &b) { return 1 + Byte(b, kRound); };
        f.screenX = [](const Board &b, int p) { return X(b, Block(p)); };
        f.airborne = [](const Board &b, int p) { return Word(b, Block(p) + 0x28) > 0; };
        f.facingRight = [](const Board &b, int p) { return !(Byte(b, Block(p) + 0x62) & 0x80); };
        f.lifeFull = 0x60;
        f.life = [](const Board &b, int p) {
            const int hp = Byte(b, Block(p) + 0x9A);
            // The final hit can leave a negative life total.
            return hp >= 0x80 ? 0 : hp;
        };
        f.setLife = [](Board &b, int p, int hp) { SetByte(b, Block(p) + 0x9A, static_cast<uint8_t>(hp)); };
        f.clockValue = [](const Board &b) { return Word(b, kClock) & 0xFFFF; };
        f.holdClock = [](Board &b) {
            // Let the subsecond counter move for the training reset point.
            if (Byte(b, kClock + 1) == 1) SetByte(b, kClock + 1, 0x30);
        };
        f.act = [](const Board &b, int p) {
            const uint32_t obj = Block(p);
            const auto task = LongAt(b, obj);
            if (task >= 0x2ACBA && task < 0x2AF00) return Act::Guard;
            if (Byte(b, obj + 0xA0) || (Byte(b, obj + 0xFD) & 0x3F)) return Act::Hit;
            if (task == 0x248D6) return Act::Free;
            return Act::Busy;
        };
        // 024978 tests for 3 (CPU); 1 and 2 read the corresponding pad.
        f.givenToPerson = [](Board &b, int p) { SetByte(b, Block(p) + 0x12, static_cast<uint8_t>(p + 1)); };
        f.boxes = [](const Board &b, std::vector<HitBox> &out) {
            for (int p = 0; p < 2; ++p) {
                Object(b, Block(p), false, out);
                const auto &test = tests[p][b.frame % 3];
                if (test.board == &b && test.frame == b.frame) out.push_back(test.box);
            }
            for (int p = 0; p < 2; ++p) {
                const auto a = LongAt(b, Block(p) + 0xAC);
                if (a >= 0x100600 && a < 0x100800 && Byte(b, a + 0x8A)) Object(b, a, true, out);
            }
        };
        f.boxKinds = 1u << HitBox::Push | 1u << HitBox::Hurt | 1u << HitBox::Attack | 1u << HitBox::Guard |
                     1u << HitBox::ShotHurt | 1u << HitBox::ShotAttack | 1u << HitBox::Throw;
        f.secretHooks = true;
        f.stageAtPicture = true;
        f.stageColumns = fight::FuryStage<kStage, kCamera>;
        f.start = [](Board &) {
            static bool added = false;
            if (added) return;
            added = true;
            // Each fighter is kept from 28 to 118 across the picture: once walking, once pushed
            AddHook(0x01B834, "wide sprites", fight::FurySeen<>);
            AddHook(0x00674C, "wide left wall", FuryWall<kCamera, false>);
            AddHook(0x006760, "wide right wall", FuryWall<kCamera, true>);
            AddHook(0x0067EE, "wide left wall", FuryWall<kCamera, false>);
            AddHook(0x006802, "wide right wall", FuryWall<kCamera, true>);
            // Secret characters: Ryo is the select screen's sixteenth place, there only on a home console (the BIOS's 10FD82)
            // that has had his code (10E063). The two places that ask: the cursor's turn at the row's end, the faces put up
            AddHook(0x02094A, "the cursor's row", [](M68K &c) {
                if (!fight::SecretOn()) return false;
                c.pc = 0x020998;
                return true;
            });
            AddHook(0x020BCE, "the faces", [](M68K &c) {
                if (!fight::SecretOn()) return false;
                c.pc = 0x020BDA;
                return true;
            });
            AddHook(0x01803C, "collision test", fight::BoxesTested);
            AddHook(0x0182F8, "object contact", fight::BoxesTested);
            AddHook(0x0249E4, "ground throw", Throw);
            AddHook(0x025ACC, "air throw", Throw);
            AddHook(0x024210, "special throw", Throw);
        };
        return f;
    }
} // namespace

const Game &ThisGame() {
    static const Game game = [] {
        Game g = fight::MakeGame(GameFacts());
        // SNK command table at 74E2, indexed from 00. Voice and effect commands
        // consume parameter bytes which may themselves look like song numbers.
        g.soundtrack = {Soundtrack::Driver::SnkTable, 0x74E2, 0x00, 0, 0, 0x20, 0x0A};
        g.cd = GameCdSoundtrack(); // (a custom soundtrack from the Neo Geo CD version's disc)
        g.soundtrack.paramCmds = (1u << 0x0E) | (1u << 0x14) | (1u << 0x15) | 0x7F000000u;
        return g;
    }();
    return game;
}
} // namespace neogecomp
