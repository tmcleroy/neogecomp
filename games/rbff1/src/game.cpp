// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// Real Bout Fatal Fury. Addresses checked in two-player RAM traces and against the
// program's tests. Leads: Dammit's Garou hitbox viewer and peon2's training mode.
// CA84 compares five-byte records in the first bank, from each object's list.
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
    constexpr uint32_t kP1 = 0x100400, kStage = 0x100B00, kCamera = 0x100A4C, kCameraEnd = 0x10967E, kSelect = 0x106A24;
    constexpr uint32_t kRound = 0x106A39, kPhase = 0x106AA2, kClock = 0x106AA8;
    constexpr uint32_t kPush = 0x6C244;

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

    // 06BE98 selects the standing, crouching or one of two airborne bodies.
    void Push(const Board &b, uint32_t obj, std::vector<HitBox> &out) {
        const int id = Word(b, obj + 0x10);
        if (id < 1 || id > 16) return;
        uint32_t table = LongAt(b, obj + 0xBE) & 0x1C000044 ? 0x6C2CC : kPush;
        if (LongAt(b, obj + 0x28)) table = Word(b, obj + 0xC6) ? 0x6C464 : 0x6C354;
        Box(b, obj, table + id * 8, HitBox::Push, out);
    }

    void Object(const Board &b, uint32_t obj, bool shot, std::vector<HitBox> &out) {
        const uint32_t list = LongAt(b, obj + 0x7A);
        uint32_t a = list & 0xFFFFFF;
        if (a >= 0x200000 && a < 0x300000) a -= 0x100000;
        const unsigned count = std::min(16u, list >> 24);
        for (unsigned i = 0; i < count && a + 4 < b.program.size(); ++i, a += 5) {
            const int id = b.program[a];
            // 06BCBC checks a projectile, 06BCE6 the other player.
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
        if (c.pc == 0x709AE) {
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
            // D4 holds the range for this pair of fighters after 06CB54.
            const int reach = (c.pc == 0x6CB58 ? c.d[4] : c.d[7]) & 0xFFFF;
            if (reach <= 0 || reach > 320) return false;
            right += side * reach;
        }
        tests[p][(b.frame + 1) % 3] = {&b, b.frame + 1,
            {std::min(left, right), std::min(top, bottom), std::max(left, right), std::max(top, bottom),
             HitBox::Throw, static_cast<uint8_t>(p)}};
        return false;
    }

    // The model viewer (runtime/fury_model.h). The two sides' characters are at 106A24 and 106A26; the match's place at
    // 106A32, 1 to 13, three to a stage (the stage at 106A2E, which of its three at 106A30: worked out at A034)
    const model::Description &Model() {
        static const model::Description d = [] {
            fight::FuryModel k;
            k.rows = 0xC490;
            k.times = 0xC4E8;
            k.places = 0xC66E;
            k.stand = 0x2A0C2;
            k.step = 0x26B4A;
            k.nothing = 0x107E;
            k.follows = 0x106A1C;
            k.stage = kStage;
            k.ownPalettes = 0x90;
            k.shadow = 0xD6;
            k.shadowOff = true;
            model::Description m = fight::FuryDescription(k);
            m.characters = {"Terry Bogard", "Andy Bogard", "Joe Higashi", "Mai Shiranui", "Geese Howard", "Sokaku Mochizuki", "Bob Wilson",
                            "Hon-Fu", "Blue Mary", "Franco Bash", "Ryuji Yamazaki", "Jin Chonshu", "Jin Chonrei", "Duck King",
                            "Kim Kaphwan", "Billy Kane"};
            m.stages = {"The pier, evening", "The pier, dusk", "The pier, night", "The subway, day", "The subway, evening", "The subway, night",
                        "The park, day", "The park, evening", "The park, night", "Under the bridge, evening", "Under the bridge, dusk",
                        "Under the bridge, night", "Geese Tower"};
            m.choose = [](Board &b, int character, int stage) {
                SetWord(b, 0x106A24, static_cast<uint16_t>(character + 1));
                SetWord(b, 0x106A26, static_cast<uint16_t>(character ? 1 : 2));
                SetWord(b, 0x106A2C, 0x0001); // (their colours, a byte each: player 1 the first)
                SetWord(b, 0x106A32, static_cast<uint16_t>(stage + 1));
                SetWord(b, 0x106A2E, static_cast<uint16_t>((stage + 3) / 3));
                SetWord(b, 0x106A30, static_cast<uint16_t>((stage + 3) % 3));
            };
            m.ready = [](const Board &b) { return FightingNow(b) && Byte(b, kPhase) == 0x44; };
            return m;
        }();
        return d;
    }

    fight::Facts GameFacts() {
        fight::Facts f;
        f.model = &Model();
        // The characters' colours: all on the board all the time, four for each fighter from 10 on and from 70 on (the first two of them used,
        // by side), and what they throw
        static const colours::Description colours = colours::Standing<rbff1::kColourParts,
            [](uint8_t palette, [[maybe_unused]] int set) { return static_cast<uint8_t>(palette + (palette < 0x44 || (palette >= 0x70 && palette < 0x7C) ? set : 0)); },
            [](uint8_t palette) { return 0x0C0000 + 32u * palette; }>({"Player 1", "Player 2"});
        f.colours = &colours;
        static const guest::Stages stages = [] {
            guest::Stages t = fight::FuryStages<kP1, kStage, kCamera, 112, 208, 0x100A20>();
            // (the stage's palettes are from 90 on; the fighters' below, FF their shadows')
            t.scenery = [](int, uint8_t palette) { return palette >= 0x90 && palette < 0xF0; };
            t.fighter = [](int, uint8_t palette) { return palette >= 0x10 && palette < 0x90; };
            t.camera = [](const Board &b, guest::Camera &c) {
                // (between the walls the fighters break at a stage's two ends, 200 from each; Geese's tower goes round, its end far off:
                // a stage's width about its middle)
                const int end = Word(b, kCameraEnd), middle = end / 2, half = std::min(middle, 480) - 200;
                c = {Word(b, kCamera), middle - half, middle + half, Word(b, kStage + 0x28)};
            };
            t.tunes = {0x26, 0x27, 0x28, 0x29, 0x2A, 0x2B, 0x2C, 0x2D, 0x2E, 0x2F, 0x30, 0x31, 0x32, 0x33, 0x5A, 0x5B, 0x5C};
            return t;
        }();
        f.stages = &stages;
        f.selectAfterJoin = 1590;
        f.selecting = [](const Board &b) { return Byte(b, kPhase) == 0; };
        // 100026 changes only once both have picked. The roster slots start at -1.
        f.selectClock = 0x102D8A;
        f.chosen = [](const Board &b, int p) { return Word(b, kSelect + 2 * p) > 0; };
        f.fighting = FightingNow;
        f.round = [](const Board &b) { return static_cast<int>(Byte(b, kRound)); };
        f.screenX = [](const Board &b, int p) { return X(b, Block(p)); };
        f.airborne = [](const Board &b, int p) { return Word(b, Block(p) + 0x28) > 0; };
        f.facingRight = [](const Board &b, int p) { return !(Byte(b, Block(p) + 0x58) & 0x80); };
        // 029D8A tests half life, 0410D4 tests full power. The adjacent byte
        // mirrors the meter on the HUD and normally catches up over several frames.
        f.lifeFull = 0xC0;
        f.life = [](const Board &b, int p) {
            const int hp = Byte(b, Block(p) + 0x89);
            return hp == 0xFF ? 0 : hp;
        };
        f.setLife = [](Board &b, int p, int hp) { SetByte(b, Block(p) + 0x89, static_cast<uint8_t>(hp)); };
        f.fillPower = [](Board &b, int p) { SetByte(b, Block(p) + 0xBA, 0x3C); };
        f.clockValue = [](const Board &b) { return Word(b, kClock) & 0xFFFF; };
        f.holdClock = [](Board &b) {
            // Let the subsecond counter move for the training reset point.
            if (Byte(b, kClock + 1) == 1) SetByte(b, kClock + 1, 0x30);
        };
        f.act = [](const Board &b, int p) {
            const uint32_t obj = Block(p);
            const int state = Word(b, obj + 0x60);
            // Standing guard can return through the idle dispatcher during block stun.
            if (state >= 0x133 && state <= 0x13A) return Act::Guard;
            if (state >= 0x13B && state < 0x1D0) return Act::Hit;
            if (LongAt(b, obj) == 0x2A0F0 || (state >= 8 && state <= 0x19)) return Act::Free;
            return Act::Busy;
        };
        // 02A624 tests for 3 (CPU); 1 and 2 read the corresponding pad.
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
            AddHook(0x002762, "wide sprites", fight::FurySeen<0x002762>);
            AddHook(0x0163E0, "wide things", fight::FuryListed);
            AddHook(0x00C7C6, "wide left wall", FuryWall<kCamera, false, kCameraEnd>);
            AddHook(0x00C7D2, "wide right wall", FuryWall<kCamera, true, kCameraEnd>);
            AddHook(0x00C7FE, "wide left wall", FuryWall<kCamera, false, kCameraEnd>);
            AddHook(0x00C80A, "wide right wall", FuryWall<kCamera, true, kCameraEnd>);
            AddHook(0x00CA84, "collision test", fight::BoxesTested);
            AddHook(0x06BE16, "object contact", fight::BoxesTested);
            AddHook(0x06CB58, "ground throw", Throw);
            AddHook(0x0709AE, "air throw", Throw);
            AddHook(0x040F0A, "special throw", Throw);
        };
        return f;
    }
} // namespace

const Game &ThisGame() {
    static const Game game = [] {
        Game g = fight::MakeGame(GameFacts());
        // SNK command table at 6D46, indexed from 00. Voice and effect commands
        // consume parameter bytes which may themselves look like song numbers.
        g.soundtrack = {Soundtrack::Driver::SnkTable, 0x6D46, 0x00, 0, 0, 0x20, 0x0A};
        g.cd = GameCdSoundtrack(); // (a custom soundtrack from the Neo Geo CD version's disc)
        g.soundtrack.paramCmds = (1u << 0x0E) | (1u << 0x14) | (1u << 0x15) | 0x7F000000u;
        return g;
    }();
    return game;
}
} // namespace neogecomp
