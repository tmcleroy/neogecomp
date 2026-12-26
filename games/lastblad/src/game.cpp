// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// The Last Blade: its facts for the training mode (runtime/fight.h).
//
// Where The Last Blade keeps its fighters, their life, power, state and boxes: found in the game's own memory and code as
// it runs here, with its sequel's (games/lastbld2) as the guide: the same engine a year younger, most of it at other
// places, its boxes 8 bytes each and their kinds a byte each.
//
// The game's work RAM base (its a5) is 108000. What it keeps:
//   100000..107FFF   its objects, 200 each, made wherever there is room: a block's first long is its routine, its word at 8
//                    its number
//   10AC1C, 10AC1E   the point of the screen the zoom leaves where it is (x, then y in the game's own screen units)
//   10AC20, 10AC24   the camera: x and y (how far it has risen)
//   10AC28, 10AC29   the zoom across and down (FF full size, CC zoomed out the most)
//   10AC3C, 10AC3E   the stage's x at the picture's left and right
//   10AC98, 10AC9C   each fighter's block (a long each)
//   10E292           the box test's object ("HIT SYS ", the low word of its place; FFFF none): its code 49F42 while boxes are
//                    tested, 49D3C while they are not; at +92 the objects it tests, the low word of each, FFFF at the end
//   10E29E           the match's rounds before this one (0 in its first; it changes as the next begins)
//   10E32A, 10E32E   the round's clock (seconds in BCD, 60 at the start) and its state (1 stopped, 2 counting)
// The player select's own object (number 6000, its routine 0697FA to 069BC3): F0, F1 1 once the side has its character, F4,
// F5 once it has its Power or Speed.
// In a fighter's block (and in every object the box test takes, a projectile and the stage's signboards too):
//   10 its name ("PLAYER  ", "CO-SHOT ", "KANBAN  "), 18 x (the stage's), 20 height over the ground, 8E, 8F what its power
//   gauge is doing (2, 0: draining), 90 the character, 94 what it is doing (a move's class), E0 its side, E3 facing right,
//   E4..EE the push box (on, its shift, then x from and to and heights from and to), 100 eight boxes of 8 bytes, 142 what
//   its controls may do, 15A hits its attack may still make (1B3 another count of them), 180 life (word: 100 full, below 0
//   knocked out), 18D power (40 full), 1A6 the computer plays it
#include "../../../runtime/fight.h"
#include "../../../runtime/native68k.h"
#include "../../../runtime/lastblade_model.h"
#include "model_facts.h"
#include "ps2.h"
#include "songs.h"

#include <algorithm>

namespace neogecomp {

namespace {
    constexpr uint32_t kBlocks = 0x10AC98, kBoxTest = 0x10E292;
    constexpr uint32_t kCameraX = 0x10AC20, kCameraY = 0x10AC24;
    constexpr uint32_t kScreenLeft = 0x10AC3C, kScreenRight = 0x10AC3E;
    constexpr uint32_t kClock = 0x10E32A, kClockState = 0x10E32E, kRound = 0x10E29E;
    // (the rounds' judge: its number, its routine once the match is over, and an ended object's)
    constexpr int kJudgeNumber = 0x8500;
    constexpr uint32_t kMatchOver = 0x04B9A4, kEnded = 0x0015DA;
    // (the player select's object: its number, its routine's first and last places, and the one that fades it out)
    constexpr int kSelectNumber = 0x6000;
    constexpr uint32_t kSelectFrom = 0x0697FA, kSelectBelow = 0x069BC4, kSelectLeaving = 0x06FA3A;
    constexpr uint32_t kCharacterChosen = 0xF0, kStyleChosen = 0xF4;
    // (the box test's code while it runs, and while it is set aside)
    constexpr uint32_t kTesting = 0x049F42, kNotTesting = 0x049D3C;
    // (the screen's line a fighter on the ground stands on, the camera down)
    constexpr int kGround = 202;
    // (the zoom: its scale across and down (a byte each), and the point of the screen it leaves where it is)
    constexpr uint32_t kZoom = 0x10AC28, kZoomAnchorX = 0x10AC1C, kZoomAnchorY = 0x10AC1E;
    constexpr int kZoomAnchorDown = 14;
    // In a block
    constexpr uint32_t kName = 0x10, kX = 0x18, kHeight = 0x20, kGauge = 0x8E, kCharacter = 0x90, kDoing = 0x94, kSide = 0xE0;
    constexpr uint32_t kFacingRight = 0xE3, kPush = 0xE4, kBoxes = 0x100, kControls = 0x142, kHits = 0x15A, kMoreHits = 0x1B3;
    constexpr uint32_t kLife = 0x180, kPower = 0x18D, kComputer = 0x1A6;
    constexpr uint32_t kPlayerName = 0x504C4159; // ("PLAY")
    constexpr int kFighterNumber = 0x4000;       // (a round's fighters' number)

    uint32_t Long(const Board &b, uint32_t address) {
        return static_cast<uint32_t>(fight::Word(b, address) & 0xFFFF) << 16 | (fight::Word(b, address + 2) & 0xFFFF);
    }
    bool InRam(uint32_t address) {
        return address >= 0x100000 && address < 0x10FE00;
    }
    uint32_t Block(const Board &b, int player) {
        return Long(b, kBlocks + 4 * static_cast<uint32_t>(player));
    }
    // The program's own tables (its first megabyte)
    uint8_t RomByte(const Board &b, uint32_t address) {
        return address < b.program.size() ? b.program[address] : 0;
    }
    uint32_t RomLong(const Board &b, uint32_t address) {
        return static_cast<uint32_t>(RomByte(b, address)) << 24 | static_cast<uint32_t>(RomByte(b, address + 1)) << 16 |
               static_cast<uint32_t>(RomByte(b, address + 2)) << 8 | RomByte(b, address + 3);
    }

    // One of the game's objects by its number and where its routine may be, or 0
    template <typename Runs> uint32_t Object(const Board &b, int number, Runs runs) {
        for (uint32_t object = 0x100000; object < 0x108000; object += 0x200) {
            if ((fight::Word(b, object + 8) & 0xFFFF) == number && runs(Long(b, object))) {
                return object;
            }
        }
        return 0;
    }
    // The player select's object, or 0 away from the select
    uint32_t Select(const Board &b) {
        return Object(b, kSelectNumber, [](uint32_t code) {
            return (code >= kSelectFrom && code < kSelectBelow) || code == kSelectLeaving;
        });
    }
    // Whether the rounds' judge ("JUDGE") is at work: from a match's start, until it has the match decided and its winner
    // shown (the next frame both fighters' life is made whole, and they stay a moment more: no round any longer)
    bool Judged(const Board &b) {
        return Object(b, kJudgeNumber, [](uint32_t code) { return code != kEnded && code != kMatchOver; }) != 0;
    }
    bool Selected(const Board &b, uint32_t at, int p) {
        const uint32_t select = Select(b);
        return select && fight::Byte(b, select + at + static_cast<uint32_t>(p)) != 0;
    }

    // The box test's object, or 0 with none
    uint32_t BoxTest(const Board &b) {
        const int low = fight::Word(b, kBoxTest) & 0xFFFF;
        return low == 0xFFFF || low == 0 ? 0 : 0x100000u | static_cast<uint32_t>(low);
    }

    // What a box id is, as the game looks it up (its routine at 47180): a byte of bits for each id. Bit 3: a box to be hit
    // (else an attack); bit 4 too: a deflecting box (an attack meeting it is turned away)
    uint8_t BoxBits(const Board &b, uint8_t id) {
        return RomByte(b, 0x078058u + id);
    }
    // What a move's class is (its routine at 470DE: bits for each class, by character): bit 4 a hit taken (reeling, thrown,
    // knocked down), bit 5 a guard
    uint32_t ClassBits(const Board &b, int character, int moveClass) {
        const uint32_t c = static_cast<uint32_t>(moveClass) & 0x1FF;
        const uint32_t at = 0x075048 + ((c >> 5) & 0xE);
        const uint32_t mask = RomByte(b, at), part = RomByte(b, at + 1) & 0xFu;
        const uint32_t list = RomLong(b, 0x075058 + static_cast<uint32_t>(character & 0xF) * 16 + part);
        return RomLong(b, list + (c & mask) * 4);
    }

    bool Fighting(const Board &b) {
        if (!fight::GameRunning(b, kBlocks)) {
            return false;
        }
        const uint32_t test = BoxTest(b);
        if (!test) {
            return false;
        }
        const uint32_t code = Long(b, test);
        if (code != kTesting && code != kNotTesting) {
            return false;
        }
        for (int p = 0; p < 2; p++) {
            const uint32_t block = Block(b, p);
            // (How to play's fighters are objects of another number, 8100: no round)
            if (!InRam(block) || Long(b, block + kName) != kPlayerName || fight::Word(b, block + 8) != kFighterNumber) {
                return false;
            }
        }
        return Judged(b);
    }

    fight::Act ActOf(const Board &b, int p) {
        const uint32_t at = Block(b, p);
        // (what the controls may do, as the game's input code has it (0311F6): 1 anything; 2, 4 and 6 only what the move
        // itself allows, 3 a cancel as its attack comes out, 5 the guard's own, 0 nothing. Holding back before an attack
        // has come is a guard's class with 1 here: free still)
        const uint8_t controls = fight::Byte(b, at + kControls);
        if (controls == 1) {
            return fight::Act::Free;
        }
        // (the move's class: a guard's, a hit's, or the getting up after a fall (classes 1E to 24); else a move of its own,
        // the recoil of an attack guarded or deflected too)
        const int moveClass = fight::Word(b, at + kDoing) & 0x1FF;
        const uint32_t bits = ClassBits(b, fight::Word(b, at + kCharacter), moveClass);
        if (controls == 5 || (bits & 0x20)) {
            return fight::Act::Guard;
        }
        if ((bits & 0x10) || (moveClass >= 0x1E && moveClass <= 0x24)) {
            return fight::Act::Hit;
        }
        return fight::Act::Busy;
    }

    // Every object's boxes, as the box test (49F42) takes them: its objects' eight boxes each (on, the id, a shift, then x
    // from and to (for an object facing left) and heights from and to, each shifted: 4AC2A), in the stage's place made the
    // screen's
    void Boxes(const Board &b, std::vector<HitBox> &out) {
        const uint32_t test = BoxTest(b);
        if (!test) {
            return;
        }
        const int cameraX = fight::Word(b, kCameraX), cameraY = fight::Word(b, kCameraY);
        for (uint32_t n = 0; n < 16; n++) {
            const int low = fight::Word(b, test + 0x92 + 2 * n) & 0xFFFF;
            if (low == 0xFFFF) {
                break;
            }
            const uint32_t object = 0x100000u | static_cast<uint32_t>(low);
            if (!InRam(object)) {
                break;
            }
            const bool fighter = Long(b, object + kName) == kPlayerName;
            const uint8_t owner = static_cast<uint8_t>(fight::Byte(b, object + kSide) & 1);
            const int x = fight::Word(b, object + kX), height = fight::Word(b, object + kHeight);
            const bool right = fight::Byte(b, object + kFacingRight) != 0;
            // (an attack still to land: the hits it may make (4A088), and none from a fighter knocked out)
            const bool canHit = (fight::Byte(b, object + kHits) != 0 || fight::Byte(b, object + kMoreHits) != 0) &&
                                !(fighter && fight::Word(b, object + kLife) < 0);
            auto add = [&](int left, int far, int top, int bottom, HitBox::Kind kind) {
                HitBox box{static_cast<float>(left - cameraX), static_cast<float>(kGround - top + cameraY),
                           static_cast<float>(far + 1 - cameraX), static_cast<float>(kGround - bottom + cameraY + 1), kind};
                box.owner = owner;
                out.push_back(box);
            };
            // (from the object's place, x as for one facing left, heights given down)
            auto around = [&](int x0, int x1, int top, int bottom, HitBox::Kind kind) {
                if (right) {
                    const int t = x0;
                    x0 = -x1;
                    x1 = -t;
                }
                add(x + x0, x + x1, height - top, height - bottom, kind);
            };
            for (uint32_t i = 0; i < 8; i++) {
                const uint32_t at = object + kBoxes + 8 * i;
                if (!fight::Byte(b, at)) {
                    continue;
                }
                const uint8_t bits = BoxBits(b, fight::Byte(b, at + 1));
                HitBox::Kind kind;
                if (!(bits & 0x08)) {
                    if (!canHit) {
                        continue;
                    }
                    kind = fighter ? HitBox::Attack : HitBox::ShotAttack;
                } else if (bits & 0x10) {
                    kind = HitBox::Guard; // (a deflecting box: the D button's)
                } else {
                    kind = fighter ? HitBox::Hurt : HitBox::ShotHurt; // (a projectile's, or a signboard's)
                }
                const uint8_t shift = fight::Byte(b, at + 2);
                if (shift >= 8) {
                    // (a box placed by code of its own (the table at 7898C): the ground from edge to edge of the picture, or
                    // the picture's left or right edge all the way up; the others are outside the picture, or none)
                    const int left = fight::Word(b, kScreenLeft), far = fight::Word(b, kScreenRight);
                    switch (shift & 7) {
                    case 0: add(left, far, 1, 0, kind); break;
                    case 1: add(left, left + 1, 0x100, 0, kind); break;
                    case 2: add(far - 1, far, 0x100, 0, kind); break;
                    default: break;
                    }
                    continue;
                }
                auto part = [&](uint32_t offset) { return static_cast<int8_t>(fight::Byte(b, at + offset)) * (1 << shift); };
                around(part(3), part(4), part(5), part(6), kind);
            }
            // (the fighters' push box, while it pushes: 4AFDE)
            if (fighter && fight::Byte(b, object + kPush)) {
                const int shift = fight::Word(b, object + kPush + 2) & 7;
                auto word = [&](uint32_t offset) { return fight::Word(b, object + kPush + offset) * (1 << shift); };
                around(word(4), word(6), word(8), word(10), HitBox::Push);
            }
        }
        // (the attacks last, over the rest: a projectile's attack and the box it can be hit in are the same rectangle)
        std::stable_partition(out.begin(), out.end(), [](const HitBox &box) {
            return box.kind != HitBox::Attack && box.kind != HitBox::ShotAttack;
        });
    }

    fight::Facts Facts() {
        fight::Facts f;
        // (Start training: its How to play, then the character select, frames after both players joined, nothing pressed)
        f.selectAfterJoin = 1740;
        // (the player select: both sides' characters (its routine waits at 069A1E for them), then Power or Speed, both sides
        // at once (at 069B14))
        f.selecting = [](const Board &b) { return Select(b) != 0; };
        f.selectClock = 0x106900;
        f.chosen = [](const Board &b, int p) { return Selected(b, kCharacterChosen, p); };
        f.laterBegun = [](const Board &b) { return Selected(b, kCharacterChosen, 0) && Selected(b, kCharacterChosen, 1); };
        f.laterChosen = [](const Board &b, int p) { return Selected(b, kStyleChosen, p); };
        // (the zoom out when the fighters part, the hardware's (z + 1) / 256 across and down, about a point of the screen the
        // camera routine at 00E4CE sets from the camera, as the sequel's: across, the camera's x times 2/3; down, (96 - the
        // camera's height) times 2.4, less 14. The game places its sprites by them at 00CBA2. Measured against the fighters'
        // shadows at every zoom: tools/check_zoom_boxes.py)
        f.zoom = [](const Board &b, fight::Facts::Zoom &z) {
            const int across = fight::Byte(b, kZoom), down = fight::Byte(b, kZoom + 1);
            if (across < 0x80 || down < 0x80 || (across == 0xFF && down == 0xFF)) {
                return false;
            }
            z.scale = static_cast<float>(across + 1) / 256.0f;
            z.scaleY = static_cast<float>(down + 1) / 256.0f;
            z.x = static_cast<float>(fight::Word(b, kZoomAnchorX));
            z.y = static_cast<float>(fight::Word(b, kZoomAnchorY) - kZoomAnchorDown);
            return true;
        };
        // The arena is an 800-pixel strip. Only columns crossing the
        // original viewport are enabled in SCB3.
        f.stageColumns = [](Board &b) {
            // (the layers' first sprites and how many columns each has: the stage's plane is the one of 50)
            for (uint32_t layer = 0; layer < 16; ++layer) {
                const int first = fight::Word(b, 0x109E14 + 2 * layer);
                if (fight::Word(b, 0x10A75E + 2 * layer) == 50 && first > 0 && first + 49 < 381) {
                    b.video.strip = {first, first + 49};
                    break;
                }
            }
        };
        f.fighting = Fighting;
        f.round = [](const Board &b) { return static_cast<int>(fight::Byte(b, kRound)) + 1; };
        f.screenX = [](const Board &b, int p) { return fight::Word(b, Block(b, p) + kX) - fight::Word(b, kCameraX); };
        f.airborne = [](const Board &b, int p) { return fight::Word(b, Block(b, p) + kHeight) > 0; };
        f.facingRight = [](const Board &b, int p) { return fight::Byte(b, Block(b, p) + kFacingRight) != 0; };
        f.life = [](const Board &b, int p) { return fight::Word(b, Block(b, p) + kLife); };
        f.setLife = [](Board &b, int p, int life) { fight::SetWord(b, Block(b, p) + kLife, static_cast<uint16_t>(life)); };
        f.lifeFull = 0x100;
        f.fillPower = [](Board &b, int p) {
            // (not while it drains (02CB6E): it runs its course, and the gauge fills once it is over)
            const uint32_t at = Block(b, p);
            if (fight::Byte(b, at + kGauge) != 2 && fight::Byte(b, at + kPower) < 0x40) {
                fight::SetByte(b, at + kPower, 0x40);
            }
        };
        // (its state too: it turns from stopped to counting the moment the round begins)
        f.clockValue = [](const Board &b) { return (fight::Word(b, kClockState) & 0xFF) << 16 | (fight::Word(b, kClock) & 0xFFFF); };
        f.holdClock = [](Board &b) {
            if (fight::Word(b, kClockState) == 2 && fight::Word(b, kClock) < 0x60) {
                fight::SetWord(b, kClock, 0x60);
            }
        };
        f.act = ActOf;
        // (1 while the computer plays the fighter, 0 for a person: set as the fighter is made (02C6C8), and turned over by the
        // game's own test code (02D17C))
        f.givenToPerson = [](Board &b, int p) {
            const uint32_t block = Block(b, p);
            if (InRam(block) && InRam(block + kComputer)) {
                fight::SetByte(b, block + kComputer, 0);
            }
        };
        f.boxes = Boxes;
        f.boxKinds = 1u << HitBox::Hurt | 1u << HitBox::Attack | 1u << HitBox::Guard | 1u << HitBox::Push | 1u << HitBox::ShotHurt |
                     1u << HitBox::ShotAttack;
        // (the box test, run once a frame: an attack that lands is taken in there, its count of hits lowered to 0, so after the
        // frame it is gone)
        f.start = [](Board &) {
            static bool added = false;
            if (!added) {
                added = true;
                // The camera computes the world-space walls at 10AC3C/E.
                // D1 is the horizontal scale in 256ths at both stores.
                AddHook(0x00E546, "wide left wall", [](M68K &c) {
                    const int zoom = c.d[1] & 0xffff;
                    if (zoom && fight::WideArena(static_cast<Board &>(c.bus))) {
                        const int left = static_cast<int16_t>(c.d[0]) - NeoVideo::kMargin * 256 / zoom;
                        c.d[0] = (c.d[0] & 0xffff0000) | static_cast<uint16_t>(left < 32 ? 32 : left);
                    }
                    return false;
                });
                AddHook(0x00E570, "wide right wall", [](M68K &c) {
                    const int zoom = c.d[1] & 0xffff;
                    if (zoom && fight::WideArena(static_cast<Board &>(c.bus))) {
                        const int right = static_cast<int16_t>(c.d[0]) + NeoVideo::kMargin * 256 / zoom;
                        c.d[0] = (c.d[0] & 0xffff0000) | static_cast<uint16_t>(right > 768 ? 768 : right);
                    }
                    return false;
                });
                AddHook(0x049F42, "boxes tested", fight::BoxesTested);
            }
        };
        // (its choices taken as the select ends, and the characters written again until then: their places held after it too)
        f.model = &lastblad::Model([](const Board &b) {
            return !Select(b) || (Selected(b, kCharacterChosen, 0) && Selected(b, kCharacterChosen, 1) && Selected(b, kStyleChosen, 0) &&
                                  Selected(b, kStyleChosen, 1));
        });
        f.colours = &lastblad::Colours();
        static const guest::Stages stages = [] {
            guest::Stages s = lastblade::TheStages();
            // (a fight's music, and the sounds of its stage's place that go with it)
            s.tunes = {0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x28, 0x29, 0x2A, 0x2B, 0x2C, 0x2D, 0x2E, 0x2F, 0x30, 0x31, 0x32, 0x33, 0x46, 0x50, 0x53};
            return s;
        }();
        f.stages = &stages;
        return f;
    }
} // namespace

const Game &ThisGame() {
    static const Game game = [] {
        Game g = fight::MakeGame(Facts());
        g.soundtrack = {Soundtrack::Driver::SnkTable, 0x2FF4, 0x20, 0, 0, 0x20, 0x0A};
        // (the driver takes the byte after each of these as a voice's or a sound's number or a setting, not as music)
        g.soundtrack.paramCmds = 1u << 0x0E | 1u << 0x17 | 1u << 0x18 | 1u << 0x19 | 1u << 0x1A | 1u << 0x1B | 1u << 0x1C | 1u << 0x1D | 1u << 0x1E;
        g.soundtrack.twoParamCmds = 1u << 0x14 | 1u << 0x15; // (a bank's command and its voice, both)
        g.songs = GameSongs();
        g.ps2 = GamePs2Soundtrack(); // (a custom soundtrack from the PlayStation 2 version's disc)
        return g;
    }();
    return game;
}

} // namespace neogecomp
