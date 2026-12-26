// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// Fatal Fury: King of Fighters. Addresses checked in two-player RAM traces and against the
// program's tests. Leads: Dammit's Garou hitbox viewer and peon2's training mode.
// Two human slots and one CPU slot. Each collision list begins with a count.
#include "colour_parts.h"
#include "../../../runtime/fight.h"
#include "../../../runtime/model.h"
#include "../../../runtime/native68k.h"
#include "../../../runtime/fatfury_wide.h"
#include "ngcd.h"

#include <algorithm>

namespace neogecomp {
namespace {
    using namespace fight;
    constexpr uint32_t kP1 = 0x100300, kCPU = 0x100500, kStage = 0x104100, kCamera = 0x104120, kCameraEnd = 315;
    constexpr uint32_t kRound = 0x100025, kPhase = 0x1042D3, kClock = 0x1042F3;

    // In arcade play the human slot on the other side stays empty. Keep following
    // the CPU slot even after replay takeover assigns it to the other pad.
    uint32_t Block(const Board &b, int p) {
        const auto slot = kP1 + p * 0x100;
        return Byte(b, slot + 0x1D) ? slot : kCPU;
    }
    uint32_t LongAt(const Board &b, uint32_t a) {
        return static_cast<uint32_t>(Word(b, a)) << 16 | (Word(b, a + 2) & 0xFFFF);
    }
    int X(const Board &b, uint32_t obj) {
        return Word(b, obj + 0x20) - Word(b, kStage + 0x20);
    }
    int Y(const Board &b, uint32_t obj) {
        return 224 - Word(b, obj + 0x24) - Word(b, obj + 0x28) - Word(b, kStage + 0x28);
    }
    bool FightingNow(const Board &b) {
        return GameRunning(b, kP1) && Byte(b, kPhase) == 8 &&
               (Byte(b, kP1 + 0x1D) == 1 || Byte(b, kP1 + 0x11D) == 2);
    }

    int Read(const Board &b, uint32_t a) {
        if (a >= b.program.size() || a + 1 >= b.program.size()) return 0;
        return static_cast<int16_t>((b.program[a] << 8) | b.program[a + 1]);
    }
    void Object(const Board &b, uint32_t obj, int owner, bool shot, std::vector<HitBox> &out) {
        const uint32_t list = LongAt(b, obj + 0xB2) & 0xFFFFFF;
        if (!list || (shot && Read(b, list + 2) == 6)) return; // background obstacle
        const int count = std::min(16, Read(b, list));
        const int scale = Byte(b, obj + 0x4B) + 1;
        const int flip = Byte(b, obj + 0x47) & 1 ? -1 : 1;
        const float x = X(b, obj), y = Y(b, obj);
        for (int i = 0; i < count; ++i) {
            const uint32_t a = list + 2 + 10 * i;
            if (a + 9 >= b.program.size()) break;
            const int id = Read(b, a);
            HitBox::Kind kind;
            if (id == 0) kind = shot ? HitBox::ShotHurt : HitBox::Hurt;
            else if (id == 1 && !shot) kind = HitBox::Push;
            else if (id == 2 || id == 3) kind = HitBox::Guard;
            else if (id >= 4 && (Byte(b, obj + 0x36) & 0x40)) kind = shot ? HitBox::ShotAttack : HitBox::Attack;
            else continue;
            auto offset = [&](int n) { return (Read(b, a + n) * scale) >> 8; };
            const float l = x + flip * offset(2), r = x + flip * offset(4);
            const float t = y - offset(6), bot = y - offset(8);
            out.push_back({std::min(l, r), std::min(t, bot), std::max(l, r), std::max(t, bot),
                           kind, static_cast<uint8_t>(owner)});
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
        if (!FightingNow(b) || (obj != Block(b, 0) && obj != Block(b, 1))) return false;
        const uint32_t sp = c.a[7] & 0xFFFFFF;
        if (sp < 0x100000 || sp > 0x10FFFC || LongAt(b, sp) != 0x755E) return false;
        const int reach = Read(b, c.a[0] & 0xFFFFFF);
        if (reach <= 0 || reach > 320) return false;
        const int p = obj == Block(b, 0) ? 0 : 1;
        const float x = X(b, obj), y = Y(b, obj);
        const float far = x + (Byte(b, obj + 0x47) & 1 ? reach : -reach);
        tests[p][(b.frame + 1) % 3] = {&b, b.frame + 1,
            {std::min(x, far), y - 4, std::max(x, far), y + 4, HitBox::Throw, static_cast<uint8_t>(p)}};
        return false;
    }

    // D0 is where a fighter is on the screen, for the camera, which takes its low 14 bits: left of the screen would be far
    // to the right
    bool CameraSees(M68K &c) {
        if (WideArena(static_cast<Board &>(c.bus)) && (c.d[0] & 0x8000)) {
            c.d[0] &= 0xFFFF0000;
        }
        return false;
    }

    // --- the model viewer (runtime/model.h) ---
    //
    // A fighter's animations are stepped at 5AF6: the action (+54; +56 is the one it has taken up), the number of the frame
    // after the one shown (+58), the time that one has left (+5A), and what it is drawn from, taken in at 5C68: its flags
    // and picture (+36), its size (+42), its colours' place (+3E) and its boxes (+B2). A character (+30) has a table of its
    // actions (6012), a frame of one is 8 bytes (flags, picture, time, boxes; the last with bit 15), and a table of bytes
    // says what the action does after it (60A6: 0 goes round, the rest stay).
    // Player 1's block is written as 5C68 would, for that also moves the fighter with some frames (5B66).
    constexpr uint32_t kActions = 0x6012, kAfters = 0x60A6, kPictures = 0x5CF0, kColours = 0x613A;
    constexpr uint32_t kStand = 0x6F5E, kDraw = 0x6F64, kNothing = 0x442E, kShadow = 0x130F6;
    constexpr int kMostFrames = 0x40;

    uint32_t ProgramWord(const Board &b, uint32_t at) {
        return at + 1 < b.program.size() ? static_cast<uint32_t>(b.program[at]) << 8 | b.program[at + 1] : 0x8000;
    }
    uint32_t ProgramLong(const Board &b, uint32_t at) {
        return ProgramWord(b, at) << 16 | ProgramWord(b, at + 2);
    }
    void SetLongAt(Board &b, uint32_t at, uint32_t value) {
        SetWord(b, at, static_cast<uint16_t>(value >> 16));
        SetWord(b, at + 2, static_cast<uint16_t>(value));
    }
    // (a frame, as the viewer has it: the action, and the frame's number)
    uint32_t ModelFrame(int action, int frame) {
        return 0x1000000u | static_cast<uint32_t>(action) << 8 | static_cast<uint32_t>(frame);
    }
    int ActionOf(uint32_t frame) { return static_cast<int>(frame >> 8 & 0xFFFF); }
    uint32_t ActionAt(const Board &b, int character, int action) {
        return ProgramLong(b, ProgramLong(b, kActions + 4 * static_cast<uint32_t>(character + 1)) + 4 * static_cast<uint32_t>(action));
    }
    uint32_t FrameAt(const Board &b, int character, uint32_t frame) {
        return ActionAt(b, character, ActionOf(frame)) + 8 * (frame & 0xFF);
    }
    uint32_t ModelAnimation(const Board &b, int character, int list, int index) {
        // (the first of the actions' frames follow the table)
        const uint32_t table = ProgramLong(b, kActions + 4 * static_cast<uint32_t>(character + 1));
        const int action = list * 256 + index;
        for (int i = 0; i <= action; i++) {
            const uint32_t at = ActionAt(b, character, i);
            for (int before = 0; before <= action; before++) {
                if (ActionAt(b, character, before) <= table + 4 * static_cast<uint32_t>(action)) {
                    return 0;
                }
            }
            if (i < action && at == ActionAt(b, character, action)) {
                return 0; // (the same one again)
            }
        }
        return ModelFrame(action, 0);
    }
    int ModelTime(const Board &b, int character, uint32_t frame) {
        return static_cast<int>(ProgramWord(b, FrameAt(b, character, frame) + 4) >> 8) + 1;
    }
    uint32_t ModelNext(const Board &b, int character, uint32_t frame) {
        if (!(ProgramWord(b, FrameAt(b, character, frame)) & 0x8000)) {
            return static_cast<int>(frame & 0xFF) + 1 < kMostFrames ? frame + 1 : 0;
        }
        const uint32_t after = ProgramLong(b, kAfters + 4 * static_cast<uint32_t>(character + 1)) + static_cast<uint32_t>(ActionOf(frame));
        return ProgramWord(b, after & ~1u) >> (after & 1 ? 0 : 8) & 0xFF ? 0 : ModelFrame(ActionOf(frame), 0);
    }
    // The opponents, 4 and on, are not for a player to be: player 1's block is given one's number to look at it, standing
    // still with Start. Their colours (3276C, 32 bytes a palette) are put up by the half of the game the match is in, four
    // of either in the same palettes, so the one's is asked for here: the last of the palettes the game changes out of
    // 1073BA, by the list at 1075BA (212BE)
    int modelCharacter = 0;
    void BeOpponent(Board &b, int character) {
        static constexpr struct { uint8_t palette, colours; } kOpponents[] = {
            {0x40, 0x40}, {0x48, 0x48}, {0x41, 0x41}, {0x49, 0x49}, {0x32, 0x32}, {0x48, 0x78},
            {0x41, 0x71}, {0x49, 0x79}, {0x48, 0x48}, {0x49, 0x49}, {0x32, 0x32}, {0x41, 0x71},
        };
        const auto &o = kOpponents[character - 3];
        for (uint32_t i = 0; i < 0x20; i += 4) {
            SetLongAt(b, 0x1073BA + 15 * 0x20 + i, ProgramLong(b, 0x3276Cu + 0x20u * o.colours + i));
        }
        SetWord(b, 0x1075BA + 15 * 8 + 2, o.palette);
        SetByte(b, 0x1075BA + 15 * 8 + 4, 0x80);
        SetWord(b, kP1 + 0x30, static_cast<uint16_t>(character + 1));
    }
    void ModelShow(Board &b, int character, uint32_t frame) {
        if (character >= 3) {
            BeOpponent(b, character);
        }
        if (!frame) {
            SetWord(b, kP1 + 0x54, 9); // (standing)
            SetWord(b, kP1 + 0x56, 0xFFFF);
            SetByte(b, kP1 + 0xF1, 0);
            SetLongAt(b, kP1, character < 3 ? kStand : kDraw);
            SetWord(b, kP1 + 0x5A, 0);
            return;
        }
        const uint32_t at = FrameAt(b, character, frame), id = static_cast<uint32_t>(character + 1);
        const uint32_t wide = ProgramWord(b, kPictures + 8 * id) & 0xFF, high = ProgramWord(b, kPictures + 8 * id + 2) & 0xFF;
        const uint32_t picture = ProgramWord(b, at + 2);
        SetLongAt(b, kP1, kDraw);
        SetLongAt(b, kP1 + 0x28, 0); // (on the ground, and moving nowhere)
        for (uint32_t n : {0x9Au, 0x9Eu, 0xA2u, 0xAAu, 0xAEu}) {
            SetLongAt(b, kP1 + n, 0);
        }
        SetWord(b, kP1 + 0x54, static_cast<uint16_t>(ActionOf(frame)));
        SetWord(b, kP1 + 0x56, static_cast<uint16_t>(ActionOf(frame)));
        SetWord(b, kP1 + 0x58, static_cast<uint16_t>((frame & 0xFF) + 1));
        SetWord(b, kP1 + 0x5A, 0x40); // (held: it never gets to the frame after)
        SetLongAt(b, kP1 + 0xB2, ProgramLong(b, at + 4));
        SetByte(b, kP1 + 0x42, static_cast<uint8_t>(wide));
        SetByte(b, kP1 + 0x43, static_cast<uint8_t>(high));
        SetLongAt(b, kP1 + 0x36, (ProgramLong(b, kPictures + 8 * id + 4) + picture * wide * high * 2) | ProgramWord(b, at) << 16);
        SetLongAt(b, kP1 + 0x3E, ProgramLong(b, ProgramLong(b, kColours + 4 * id) + 4 * picture));
    }
    // Player 2 doing nothing and not drawn, to the right of player 1 (which faces it) and as near as the camera, which
    // follows both, keeps still for; and each one's shadow, an object of its own that knows whose it is
    void ModelKeep(Board &b, bool shadow) {
        if (modelCharacter >= 3 && Word(b, kP1 + 0x30) != modelCharacter + 1) {
            ModelShow(b, modelCharacter, 0);
        }
        SetLongAt(b, kP1 + 0x100, kNothing);
        SetWord(b, kP1 + 0x120, static_cast<uint16_t>(Word(b, kP1 + 0x20) + 0x50));
        SetLongAt(b, kP1 + 0x1B2, 0);
        for (uint32_t at = 0x100500; at < 0x104000; at += 0x100) {
            const uint32_t now = LongAt(b, at);
            const int of = Word(b, at + 0xA);
            if ((now == kShadow || now == kNothing) && Word(b, at + 0x30) == 0x15 && (of == 0x200 || of == 0x300)) {
                SetLongAt(b, at, shadow && of == 0x200 ? kShadow : kNothing);
            }
        }
    }
    const model::Description &Model() {
        static const model::Description d = [] {
            model::Description m;
            m.characters = {"Terry Bogard", "Andy Bogard", "Joe Higashi", "Duck King", "Richard Meyer", "Michael Max",
                            "Tung Fu Rue", "Hwa Jai", "Raiden", "Billy Kane", "Geese Howard", "Richard Meyer, on his hands",
                            "Tung Fu Rue, grown", "Hwa Jai, after his drink", "Billy Kane, without his stick"};
            m.stages = {"West Subway", "Pao Pao Cafe", "Sound Beach", "Howard Arena", "South Town Village", "Dream Amusement Park", "The bridge",
                        "Geese Tower"};
            // (the characters chosen are the low bytes at 10A02C and 10A02E, the place the match is in at 100020)
            m.choose = [](Board &b, int character, int stage) {
                modelCharacter = character;
                SetByte(b, 0x10A02D, static_cast<uint8_t>(character < 3 ? character : 0));
                SetByte(b, 0x10A02F, static_cast<uint8_t>(character ? 0 : 1));
                SetWord(b, 0x100020, static_cast<uint16_t>(stage));
            };
            m.ready = FightingNow;
            m.begin = [](Board &b) { SetWord(b, kP1 + 0x20, static_cast<uint16_t>(Word(b, kStage + 0x20) + NeoVideo::kWidth / 2)); };
            m.keep = ModelKeep;
            m.lists = 1;
            m.animationAt = ModelAnimation;
            m.frameTime = ModelTime;
            m.nextFrame = ModelNext;
            m.showFrame = ModelShow;
            m.kind = [](uint8_t palette) {
                return (palette >= 0x30 && palette < 0x40) || palette == 0x40 || palette == 0x41 || palette == 0x48 || palette == 0x49 ? NeoVideo::Parts::Model : NeoVideo::Parts::Stage;
            };
            m.anchor = [](const Board &b, int &x, int &y) {
                x = X(b, kP1);
                y = Y(b, kP1) + Word(b, kP1 + 0x28);
            };
            return m;
        }();
        return d;
    }

    fight::Facts GameFacts() {
        fight::Facts f;
        f.model = &Model();
        // The characters' colours: all on the board all the time, the same on both sides
        static const colours::Description colours = [] {
            colours::Description c = colours::Standing<fatfury1::kColourParts,
            [](uint8_t palette, [[maybe_unused]] int set) { return palette; },
            [](uint8_t palette) { return 0x03276C + 32u * palette; }>({"Colours"});
            // (the places of the computer's fighters are shared: Raiden's, Billy's and Geese's are put there from 600 further on)
            c.palette = [](const Board &b, int character, int, int row, uint16_t out[]) {
                const auto &of = fatfury1::kColourParts[static_cast<size_t>(character)];
                const bool further = character == 8 || character == 9 || character == 10 || character == 14;
                return row < static_cast<int>(of.size()) && colours::InProgram(b, 0x03276C + (further ? 0x600u : 0u) + 32u * of[static_cast<size_t>(row)].row, out);
            };
            return c;
        }();
        f.colours = &colours;
        static const guest::Stages stages = [] {
            guest::Stages t;
            // (the stage's planes are the sprites up to 160; its people after them are of palettes from 4A on, the fighters of 30 to
            // 41, 48 and 49, the marks of rounds won of 43)
            t.scenery = [](int sprite, uint8_t palette) { return sprite <= 160 || palette >= 0x4A; };
            t.panel = [](int, uint8_t palette) { return palette == 0x43; };
            t.fighter = [](int sprite, uint8_t palette) { return sprite > 160 && palette >= 0x30 && palette < 0x4A && palette != 0x43; };
            t.camera = [](const Board &b, guest::Camera &c) { c = {Word(b, kCamera), 0, kCameraEnd, -8 - Word(b, kStage + 0x28)}; };
            t.aim = [](Board &b, int x, int up) {
                SetWord(b, kCamera, static_cast<uint16_t>(x));
                SetWord(b, kStage + 0x28, static_cast<uint16_t>(-8 - up));
                SetWord(b, Block(b, 0) + 0x20, static_cast<uint16_t>(x + 130));
                SetWord(b, Block(b, 1) + 0x20, static_cast<uint16_t>(x + 190));
            };
            t.floor = 216;
            t.tunes = {0x30, 0x32, 0x34, 0x36, 0x37, 0x38, 0x3A, 0x3C, 0x3F};
            return t;
        }();
        f.stages = &stages;
        f.selectAfterJoin = 290;
        f.selecting = [](const Board &b) { return Byte(b, kPhase) == 4; };
        f.selectClock = 0x10A015;
        f.chosen = [](const Board &b, int p) { return (Byte(b, 0x10A02C + 2 * p) & 0x80) != 0; };
        f.fighting = FightingNow;
        f.round = [](const Board &b) { return 1 + Byte(b, kRound); };
        f.screenX = [](const Board &b, int p) { return X(b, Block(b, p)); };
        f.airborne = [](const Board &b, int p) { return Word(b, Block(b, p) + 0x28) > 0; };
        f.facingRight = [](const Board &b, int p) { return (Byte(b, Block(b, p) + 0x47) & 1) != 0; };
        f.lifeFull = 0x60;
        f.life = [](const Board &b, int p) {
            const int hp = Byte(b, Block(b, p) + 0xB9);
            return hp == 0xFF ? 0 : hp;
        };
        f.setLife = [](Board &b, int p, int hp) {
            // B9 is the target. B8 is the life bar that counts down to it.
            SetByte(b, Block(b, p) + 0xB8, static_cast<uint8_t>(hp));
            SetByte(b, Block(b, p) + 0xB9, static_cast<uint8_t>(hp));
        };
        f.clockValue = [](const Board &b) { return Word(b, kClock) & 0xFFFF; };
        f.holdClock = [](Board &b) {
            // Let the subsecond counter move for the training reset point.
            if (Byte(b, kClock + 1) == 1) SetByte(b, kClock + 1, 0x1E);
        };
        f.act = [](const Board &b, int p) {
            const uint32_t obj = Block(b, p);
            const auto task = LongAt(b, obj);
            if (task == 0x6F74) return Act::Free;
            if (task == 0x978E || (task == 0x87BE && Byte(b, obj + 0xBB))) return Act::Guard;
            if (task == 0x44EA || (task >= 0x87BE && task < 0x8FB4)) return Act::Hit;
            return Act::Busy;
        };
        f.givenToPerson = [](Board &b, int p) {
            SetByte(b, Block(b, p) + 0x1D, static_cast<uint8_t>(p + 1));
        };
        f.boxes = [](const Board &b, std::vector<HitBox> &out) {
            for (int p = 0; p < 2; ++p) {
                Object(b, Block(b, p), p, false, out);
                const auto &test = tests[p][b.frame % 3];
                if (test.board == &b && test.frame == b.frame) out.push_back(test.box);
            }
            uint32_t obj = kCPU;
            for (int i = 0; i < 32; ++i) {
                obj = 0x100100 + (Word(b, obj + 4) & 0xFFFF);
                if (obj < 0x100600 || obj > 0x104000) break;
                Object(b, obj, Byte(b, obj + 0x1D) == 2, true, out);
            }
        };
        f.boxKinds = 1u << HitBox::Push | 1u << HitBox::Hurt | 1u << HitBox::Attack | 1u << HitBox::Guard |
                     1u << HitBox::ShotHurt | 1u << HitBox::ShotAttack | 1u << HitBox::Throw;
        f.stageAtPicture = true;
        f.stageColumns = fight::FuryFirstStage<kStage, kCamera, kCameraEnd>;
        f.start = [](Board &) {
            static bool added = false;
            if (added) return;
            added = true;
            // A side's cursor passes over the other's (D4: the other is there; D1 its place). In a training session player 2's
            // stands on Andy and nobody moves it until player 1 has chosen: player 1's goes there, and player 2's makes room
            AddHook(0x01A80A, "select pass", [](M68K &c) {
                if (fight::ChoosingFor(static_cast<Board &>(c.bus)) == 1) {
                    c.d[4] &= 0xFFFFFF00;
                }
                return false;
            });
            AddHook(0x01A6BC, "select room", [](M68K &c) {
                auto &b = static_cast<Board &>(c.bus);
                const int one = fight::Word(b, 0x10A02C) & 3, two = fight::Word(b, 0x10A02E), was = fight::Word(b, 0x10A030) & 3;
                if (fight::ChoosingFor(b) == 1 && !(two & 0x8000) && (two & 3) == one) {
                    fight::SetWord(b, 0x10A02E, static_cast<uint16_t>((two & ~3) | (was != one ? was : (one + 1) % 3)));
                }
                return false;
            });
            AddHook(0x003FBC, "wide left wall", fight::FuryWall<kCamera, false, kCameraEnd, 1, 1>);
            AddHook(0x003FD6, "wide right wall", fight::FuryWall<kCamera, true, kCameraEnd, 1, 1>);
            AddHook(0x005F72, "wide left wall", fight::FuryWall<kCamera, false, kCameraEnd, 1>);
            AddHook(0x005FAC, "wide camera", CameraSees);
            AddHook(0x005F90, "wide right wall", fight::FuryWall<kCamera, true, kCameraEnd, 1>);
            AddHook(0x003ABE, "object contact", fight::BoxesTested);
            AddHook(0x009A9A, "throw reach", Throw);
        };
        return f;
    }
} // namespace

const Game &ThisGame() {
    static const Game game = [] {
        Game g = fight::MakeGame(GameFacts());
        // SNK command table at 52A6, indexed from 00. Voice and effect commands
        // consume parameter bytes which may themselves look like song numbers.
        g.soundtrack = {Soundtrack::Driver::SnkTable, 0x52A6, 0x00, 0, 0, 0x20, 0x0A};
        g.cd = GameCdSoundtrack(); // (a custom soundtrack from the Neo Geo CD version's disc)
        g.soundtrack.paramCmds = (1u << 0x0E) | (1u << 0x14) | (1u << 0x15) | 0x7F000000u;
        return g;
    }();
    return game;
}
} // namespace neogecomp
