// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// Fatal Fury 3. Addresses checked in two-player RAM traces and against the
// program's tests. Leads: Dammit's Garou hitbox viewer and peon2's training mode.
// EFFE compares five-byte records in the first bank, from each object's list.
#include "colour_parts.h"
#include "../../../runtime/fight.h"
#include "../../../runtime/fury_model.h"
#include "../../../runtime/native68k.h"
#include "../../../runtime/fatfury_wide.h"
#include "../../../runtime/fury_guest.h"
#include "ngcd.h"

#include <algorithm>

namespace neogecomp {
namespace {
    using namespace fight;
    constexpr uint32_t kP1 = 0x100400, kStage = 0x100B00, kCamera = 0x100A4C, kCameraEnd = fight::kColumns | (kStage + 0x48);
    constexpr uint32_t kRound = 0x10562D, kPhase = 0x10567A, kClock = 0x105680;
    constexpr uint32_t kPush = 0x648EE;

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

    // 064628 selects the body for a grounded stance or airborne move.
    void Push(const Board &b, uint32_t obj, std::vector<HitBox> &out) {
        const int id = Word(b, obj + 0x10);
        if (id < 1 || id > 13) return;
        const auto stance = LongAt(b, obj + 0xBE);
        uint32_t table = kPush;
        if (LongAt(b, obj + 0x28)) {
            table = (LongAt(b, obj + 0xC6) & 0xFFC000) ? 0x64AAE : 0x649CE;
        } else if (stance & 0x1C000044) {
            table = 0x6495E;
        } else if (stance & 0xE000) {
            table = 0x64A3E;
        }
        Box(b, obj, table + id * 8, HitBox::Push, out);
    }

    void Object(const Board &b, uint32_t obj, bool shot, std::vector<HitBox> &out) {
        const uint32_t list = LongAt(b, obj + 0x7A);
        uint32_t a = list & 0xFFFFFF;
        if (a >= 0x200000 && a < 0x300000) a -= 0x100000;
        const unsigned count = std::min(16u, list >> 24);
        for (unsigned i = 0; i < count && a + 4 < b.program.size(); ++i, a += 5) {
            const int id = b.program[a];
            // 064476 checks a projectile, 06449E the other player.
            if (id == 4 || id == 5) {
                Box(b, obj, a, HitBox::Guard, out);
            } else if (id > 0 && id <= 6 && !Byte(b, obj + 0xAF)) {
                Box(b, obj, a, shot ? HitBox::ShotHurt : HitBox::Hurt, out);
            } else if (id >= 7 && !Byte(b, obj + 0xA8) &&
                       (shot ? static_cast<int8_t>(Byte(b, obj + 0xE5)) <= 0 : Byte(b, obj + 0xB4) != 0)) {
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
        const int side = Byte(b, obj + 0x58) & 0x80 ? -1 : 1;
        float left = x, right = x, top = y - 4, bottom = y + 4;
        if (c.pc == 0x681EC) {
            // The air test consumes four signed offsets backwards from A0.
            const auto a = c.a[0] & 0xFFFFFF;
            if (a < 8 || a > b.program.size()) return false;
            auto offset = [&](int i) {
                return static_cast<int16_t>((b.program[a - i] << 8) | b.program[a - i + 1]);
            };
            left += side * offset(2);
            right += side * offset(4);
            top = y - offset(6);
            bottom = y - offset(8);
        } else {
            // 044EDE compares the horizontal separation with D7.
            const int reach = c.d[7] & 0xFFFF;
            if (reach <= 0 || reach > 320) return false;
            right += side * reach;
        }
        tests[p][(b.frame + 1) % 3] = {&b, b.frame + 1,
            {std::min(left, right), std::min(top, bottom), std::max(left, right), std::max(top, bottom),
             HitBox::Throw, static_cast<uint8_t>(p)}};
        return false;
    }

    // The model viewer (runtime/fury_model.h). The two sides' characters are at 10561C and 10561E, the stage at 105626
    // (the one being shown at 105628), 1 to 15 (15 is 5 again)
    const model::Description &Model() {
        static const model::Description d = [] {
            fight::FuryModel k;
            k.rows = 0xEB30;
            k.times = 0xEB7C;
            k.places = 0xECD2;
            k.stand = 0x31D1A;
            k.step = 0x3077C;
            k.nothing = 0x107A;
            k.stage = kStage;
            k.ownPalettes = 0x70;
            k.fire = 0xFA; // (Mai's)
            k.shadow = 0;
            k.shadowObject = 0x121FE;
            k.apart = 0x50; // (the camera, at 10276, keeps both between 50 and F0 of the picture)
            model::Description m = fight::FuryDescription(k);
            m.characters = {"Terry Bogard", "Andy Bogard", "Joe Higashi", "Mai Shiranui", "Geese Howard", "Sokaku Mochizuki", "Bob Wilson",
                            "Hon-Fu", "Blue Mary", "Franco Bash", "Ryuji Yamazaki", "Jin Chonshu", "Jin Chonrei"};
            m.stages = {"The harbour", "The temple on the water", "The swamp", "The aquarium", "The red ground", "The old town", "The stone face",
                        "The rooftops", "The cathedral", "The hangar", "The railway", "The dragon in the forest", "The waterfall", "The fire"};
            m.choose = [](Board &b, int character, int stage) {
                SetWord(b, 0x10561C, static_cast<uint16_t>(character + 1));
                SetWord(b, 0x10561E, static_cast<uint16_t>(character ? 1 : 2));
                SetWord(b, 0x105624, 0x0001); // (their colours, a byte each: player 1 the first)
                SetWord(b, 0x105626, static_cast<uint16_t>(stage + 1));
                SetWord(b, 0x105628, static_cast<uint16_t>(stage + 1));
            };
            m.ready = [](const Board &b) { return FightingNow(b) && Byte(b, kPhase) == 0x44; };
            return m;
        }();
        return d;
    }

    fight::Facts GameFacts() {
        fight::Facts f;
        f.model = &Model();
        // The characters' colours: all on the board all the time, four for each fighter from 10 on (the first two of them used, by side), then what
        // they throw
        static const colours::Description colours = [] {
            colours::Description c = colours::Standing<fatfury3::kColourParts,
            [](uint8_t palette, [[maybe_unused]] int set) { return static_cast<uint8_t>(palette + (palette < 0x44 ? set : 0)); },
            [](uint8_t palette) { return 0x0D0000 + 32u * palette; }>({"Player 1", "Player 2"});
            // (on the darker stages the two after them)
            c.darkPalette = [](const Board &b, int character, int set, int row, uint16_t out[]) {
                const auto &of = fatfury3::kColourParts[static_cast<size_t>(character)];
                const int palette = row < static_cast<int>(of.size()) ? of[static_cast<size_t>(row)].row : 0xFF;
                const auto dark = static_cast<uint8_t>(palette + 2 + set);
                return palette < 0x44 && colours::InProgram(b, 0x0D0000 + 32u * dark, out) ? dark : uint8_t{0};
            };
            return c;
        }();
        f.colours = &colours;
        static const guest::Stages stages = [] {
            guest::Stages t = fight::FuryStages<kP1, kStage, kCamera, 80, 240, 0x100A20>();
            // (the stage's palettes are 70 to DF; the fighters' below, EA their shadows', ED and EE their dust's)
            t.scenery = [](int, uint8_t palette) { return palette >= 0x70 && palette < 0xE0; };
            t.fighter = [](int, uint8_t palette) { return palette >= 0x10 && palette < 0x70; };
            t.camera = [](const Board &b, guest::Camera &c) {
                c = {Word(b, kCamera), 0, std::max(Word(b, kStage + 0x48) * 16 - NeoVideo::kWidth, 0), Word(b, kStage + 0x28)};
            };
            t.tunes = {0x26, 0x27, 0x28, 0x29, 0x2A, 0x2B, 0x2C, 0x2D, 0x2E, 0x2F, 0x30, 0x31, 0x32, 0x33, 0x4A};
            return t;
        }();
        f.stages = &stages;
        f.selectAfterJoin = 1190;
        f.selecting = [](const Board &b) { return Byte(b, kPhase) == 0; };
        // 01F330 attaches the roster to a dynamically allocated select object.
        // Its mask changes after each pick. 100026 waits for both.
        f.selectClock = 0x103B8A;
        f.chosen = [](const Board &b, int p) {
            for (uint32_t a = 0x100C00; a < 0x105600; a += 0x100) {
                if (LongAt(b, a + 0x82) == 0x1FA6E) return (Byte(b, a + 0x80) & (1 << p)) != 0;
            }
            return false;
        };
        f.fighting = FightingNow;
        f.round = [](const Board &b) { return static_cast<int>(Byte(b, kRound)); };
        f.screenX = [](const Board &b, int p) { return X(b, Block(p)); };
        f.airborne = [](const Board &b, int p) { return Word(b, Block(p) + 0x28) > 0; };
        f.facingRight = [](const Board &b, int p) { return !(Byte(b, Block(p) + 0x58) & 0x80); };
        // Versus life is 120. There is no stock meter. 044A02 checks life
        // directly (31 or less) for desperation moves.
        f.lifeFull = 0x78;
        f.life = [](const Board &b, int p) {
            const int hp = Byte(b, Block(p) + 0x89);
            return hp == 0xFF ? 0 : hp;
        };
        f.setLife = [](Board &b, int p, int hp) { SetByte(b, Block(p) + 0x89, static_cast<uint8_t>(hp)); };
        f.clockValue = [](const Board &b) { return Word(b, kClock) & 0xFFFF; };
        f.holdClock = [](Board &b) {
            // Let the subsecond counter move for the training reset point.
            if (Byte(b, kClock + 1) == 1) SetByte(b, kClock + 1, 0x30);
        };
        f.act = [](const Board &b, int p) {
            const uint32_t obj = Block(p);
            const int state = Word(b, obj + 0x60);
            // Standing guard can return through the idle dispatcher during block stun.
            if (state >= 0xEE && state <= 0xF5) return Act::Guard;
            if (state >= 0xF6 && state < 0x1B0) return Act::Hit;
            if (LongAt(b, obj) == 0x31D3E || (state >= 8 && state <= 0x19)) return Act::Free;
            return Act::Busy;
        };
        // 0320A8 tests for 3 (CPU); 1 and 2 read the corresponding pad.
        f.givenToPerson = [](Board &b, int p) { SetByte(b, Block(p) + 0x12, static_cast<uint8_t>(p + 1)); };
        f.boxes = [](const Board &b, std::vector<HitBox> &out) {
            for (int p = 0; p < 2; ++p) {
                Push(b, Block(p), out);
                Object(b, Block(p), false, out);
                const auto &test = tests[p][b.frame % 3];
                if (test.board == &b && test.frame == b.frame) out.push_back(test.box);
            }
            for (uint32_t a = 0x100600; a < 0x100800; a += 0x100) {
                if (Byte(b, a + 0x7A)) Object(b, a, true, out);
            }
        };
        f.boxKinds = 1u << HitBox::Push | 1u << HitBox::Hurt | 1u << HitBox::Attack | 1u << HitBox::Guard |
                     1u << HitBox::ShotHurt | 1u << HitBox::ShotAttack | 1u << HitBox::Throw;
        f.stageAtPicture = true;
        f.stageColumns = fight::FuryRomStage<kStage, kCamera, kCameraEnd>;
        f.start = [](Board &) {
            static bool added = false;
            if (added) return;
            added = true;
            AddHook(0x00272C, "wide sprites", fight::FurySeen<0x00272C>);
            AddHook(0x0179F4, "wide things", fight::FuryListed);
            AddHook(0x00EDE8, "wide left wall", FuryWall<kCamera, false, kCameraEnd>);
            AddHook(0x00EDFC, "wide right wall", FuryWall<kCamera, true, kCameraEnd>);
            AddHook(0x00EE44, "wide left wall", FuryWall<kCamera, false, kCameraEnd>);
            AddHook(0x00EE58, "wide right wall", FuryWall<kCamera, true, kCameraEnd>);
            AddHook(0x00EFFE, "collision test", fight::BoxesTested);
            AddHook(0x0645B6, "object contact", fight::BoxesTested);
            AddHook(0x0681EC, "air throw", Throw);
            AddHook(0x044EDE, "special throw", Throw);
        };
        return f;
    }
} // namespace

const Game &ThisGame() {
    static const Game game = [] {
        Game g = fight::MakeGame(GameFacts());
        // SNK command table at 7D8E, indexed from 00. Voice and effect commands
        // consume parameter bytes which may themselves look like song numbers.
        g.soundtrack = {Soundtrack::Driver::SnkTable, 0x7D8E, 0x00, 0, 0, 0x20, 0x0A};
        g.cd = GameCdSoundtrack(); // (a custom soundtrack from the Neo Geo CD version's disc)
        g.soundtrack.paramCmds = (1u << 0x0E) | (1u << 0x14) | (1u << 0x15) | 0x7F000000u;
        return g;
    }();
    return game;
}
} // namespace neogecomp
