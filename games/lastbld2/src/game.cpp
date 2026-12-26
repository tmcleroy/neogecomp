// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// The Last Blade 2: its facts for the training mode (runtime/fight.h).
//
// Where Last Blade 2 keeps its fighters, their life, power, state and boxes: found in the game's own memory and code as
// it runs here. peon2's fbneo-training-mode (games/lastbld2) gave the starting points, a description of where the
// fighters' blocks, life, power, facing and the timer are (no code taken); the box format, the box test, the fighters'
// states and the projectiles were found in the game's code.
//
// The game's work RAM base (its a5) is 108000. What it keeps:
//   10E344, 10E348   each fighter's block (a long each: 105C00 and 105E00 in a round). In a block (and in every
//                    object the box test takes, a projectile too): 10 its name ("PLAYER  ", "CO-SHOT "), 40 its side,
//                    41 facing right, 60 the character, 72 what it is doing (a move's class), 80 x (16.16, the stage's),
//                    88 height over the ground (16.16, up), F2..FC the push box, 100 eight boxes of 10 bytes, 150 its
//                    stance, 152 what its controls may do, 157 hits its attack may still make, 17D power (40 full),
//                    17E life (word: 100 full, below 0 knocked out), 180 its most life, 195 its power being spent
//   10E472           the box test (a task: its code 37762 while boxes are tested, 36EA8 while they are not; at +40 the
//                    count of objects it tests, at +42 a long for each)
//   10E568, 10E56A   the point of the screen the zoom leaves where it is (x, then y in the game's own screen units)
//   10E572, 10E576   the camera: x (16.16) and y (how far it has risen)
//   10E57A, 10E57B   the zoom across and down (FF full size, CC zoomed out the most)
//   10E57F           the match's rounds before this one (0 in its first)
//   10E594, 10E596   the round's clock (seconds in BCD, 60 at the start) and its state (1 stopped, 2 counting)
#include "../../../runtime/fight.h"
#include "../../../runtime/lastblade_model.h"
#include "../../../runtime/native68k.h"
#include "model_facts.h"
#include "ps2.h"
#include "songs.h"

namespace neogecomp {

namespace {
    constexpr uint32_t kBlocks = 0x10E344, kBoxTest = 0x10E472;
    constexpr uint32_t kCameraX = 0x10E572, kCameraY = 0x10E576;
    constexpr uint32_t kClock = 0x10E594, kClockState = 0x10E596;
    // (the box test's code while it runs, and while it is set aside)
    constexpr uint32_t kTesting = 0x037762, kNotTesting = 0x036EA8;
    // (the screen's line a fighter on the ground stands on, the camera down)
    constexpr int kGround = 202;
    // (the zoom: its scale across and down (a byte each), and the point of the screen it leaves where it is)
    constexpr uint32_t kZoom = 0x10E57A, kZoomAnchorX = 0x10E568, kZoomAnchorY = 0x10E56A;
    constexpr int kZoomAnchorDown = 14;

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
    int RomWord(const Board &b, uint32_t address) {
        return RomByte(b, address) << 8 | RomByte(b, address + 1);
    }
    uint32_t RomLong(const Board &b, uint32_t address) {
        return static_cast<uint32_t>(RomWord(b, address)) << 16 | static_cast<uint32_t>(RomWord(b, address + 2));
    }

    // What a box id is, as the game looks it up (its routine at 23726): a word of bits for each id, the ids A0..BF each
    // character's own. Bit 0: a box to be hit (else an attack); bit 1 or 3: a deflecting box (an attack meeting it is
    // turned away)
    int BoxBits(const Board &b, int character, uint8_t id) {
        int bits = RomWord(b, 0x070270 + 2u * id);
        if (bits & 0x100) {
            bits = RomWord(b, RomLong(b, 0x0701F0 + 4u * static_cast<uint32_t>(character & 0x1F)) + 2u * (id - 0xA0u));
        }
        return bits;
    }
    // What a move's class is (its routine at 2376E: bits for each class, by character): bit 3 lying down or getting up,
    // bit 4 a hit taken (counted in the combo), bit 5 a guard
    uint32_t ClassBits(const Board &b, int character, int moveClass) {
        const uint32_t c = static_cast<uint32_t>(moveClass) & 0x1FF;
        const uint32_t at = (c >> 2) & 0x7C;
        const uint32_t mask = static_cast<uint32_t>(RomWord(b, 0x0708B0 + at)), part = static_cast<uint32_t>(RomWord(b, 0x0708B2 + at));
        const uint32_t list = RomLong(b, 0x070930 + static_cast<uint32_t>(character & 0x1F) * 16 + part);
        return RomLong(b, list + (c & mask) * 4);
    }

    bool Fighting(const Board &b) {
        if (!fight::GameRunning(b, kBlocks)) {
            return false;
        }
        const uint32_t test = Long(b, kBoxTest);
        if (!InRam(test)) {
            return false;
        }
        const uint32_t code = Long(b, test);
        if (code != kTesting && code != kNotTesting) {
            return false;
        }
        for (int p = 0; p < 2; p++) {
            const uint32_t block = Block(b, p);
            if (!InRam(block) || Long(b, block + 0x10) != 0x504C4159) { // ("PLAY")
                return false;
            }
        }
        return true;
    }

    fight::Act ActOf(const Board &b, int p) {
        const uint32_t at = Block(b, p);
        // (what the controls may do, as the game's input code has it (30C40): 1 anything; 2, 4 and 6 only what the move
        // itself allows, 3 a cancel once its attack has landed, 5 the guard's own, 0 nothing. A button pressed frame by
        // frame shows a normal attack coming out from the first frame it is 1, and not before: not in a guarded attack's
        // recoil, which is 6)
        const uint8_t controls = fight::Byte(b, at + 0x152);
        if (controls == 1) {
            return fight::Act::Free;
        }
        // (the move's class: a guard's, a hit's (reeling, thrown, knocked down), or the getting up after a fall (bit 3,
        // classes 15..1E); else a move of its own, the recoil of an attack guarded too)
        const int moveClass = fight::Word(b, at + 0x72) & 0x1FF;
        const uint32_t bits = ClassBits(b, fight::Word(b, at + 0x60), moveClass);
        if (controls == 5 || (bits & 0x20)) {
            return fight::Act::Guard;
        }
        if ((bits & 0x10) || ((bits & 0x08) && (moveClass < 0x20 || moveClass >= 0x100))) {
            return fight::Act::Hit;
        }
        return fight::Act::Busy;
    }

    // Every object's boxes, as the box test (37762) takes them: its objects' eight boxes each (an id the test reads, the
    // animation's id, a shift, then x from and to (for an object facing left) and heights from and to, each shifted), in
    // the stage's place made the screen's
    void Boxes(const Board &b, std::vector<HitBox> &out) {
        const uint32_t test = Long(b, kBoxTest);
        if (!InRam(test)) {
            return;
        }
        const int cameraX = fight::Word(b, kCameraX), cameraY = fight::Word(b, kCameraY);
        const int count = fight::Word(b, test + 0x40) & 0xF;
        for (int n = 0; n < count && n < 14; n++) {
            const uint32_t object = Long(b, test + 0x42 + 4 * static_cast<uint32_t>(n));
            if (!InRam(object)) {
                break;
            }
            const bool fighter = Long(b, object + 0x10) == 0x504C4159;
            const uint8_t owner = static_cast<uint8_t>(fight::Byte(b, object + 0x40) & 1);
            const int character = fight::Word(b, object + 0x60);
            const int x = fight::Word(b, object + 0x80), height = fight::Word(b, object + 0x88);
            const bool right = (fight::Byte(b, object + 0x41) & 1) != 0;
            // (an attack still to land: the count of hits it may make, and none from a fighter knocked out)
            const bool canHit = fight::Byte(b, object + 0x157) != 0 && !(fighter && fight::Word(b, object + 0x17E) < 0);
            auto add = [&](int x0, int x1, int top, int bottom, HitBox::Kind kind) {
                if (right) {
                    const int t = x0;
                    x0 = -x1;
                    x1 = -t;
                }
                HitBox box{static_cast<float>(x + x0 - cameraX), static_cast<float>(kGround - (height + top) + cameraY),
                           static_cast<float>(x + x1 + 1 - cameraX), static_cast<float>(kGround - (height + bottom) + cameraY + 1), kind};
                box.owner = owner;
                out.push_back(box);
            };
            for (uint32_t i = 0; i < 8; i++) {
                const uint32_t at = object + 0x100 + 10 * i;
                const uint8_t id = fight::Byte(b, at + 1);
                // (the test reads the id kept at +0 and takes the animation's at +1 into it, unless that one is 0: off)
                if (!id || !fight::Byte(b, at)) {
                    continue;
                }
                const uint8_t shift = fight::Byte(b, at + 2);
                if (shift >= 8) {
                    continue; // (a box placed by code of its own: none of the fighters' or their projectiles' seen)
                }
                const int bits = BoxBits(b, character, id);
                HitBox::Kind kind;
                if (!(bits & 1)) {
                    if (!canHit) {
                        continue;
                    }
                    kind = fighter ? HitBox::Attack : HitBox::ShotAttack;
                } else if (bits & 0x0A) {
                    kind = HitBox::Guard; // (a deflecting box: the D button's)
                } else {
                    kind = fighter ? HitBox::Hurt : HitBox::ShotHurt;
                }
                auto part = [&](uint32_t offset) { return static_cast<int8_t>(fight::Byte(b, at + offset)) * (1 << (shift & 7)); };
                // (heights are given down, from the fighter's place)
                add(part(3), part(4), -part(5), -part(6), kind);
            }
            // (the fighters' push box, while it pushes: off in the air)
            if (fighter && fight::Byte(b, object + 0xF2)) {
                const int shift = fight::Word(b, object + 0xF4) & 7;
                auto word = [&](uint32_t offset) { return fight::Word(b, object + offset) * (1 << shift); };
                add(word(0xF6), word(0xF8), -word(0xFA), -word(0xFC), HitBox::Push);
            }
        }
    }

    fight::Facts Facts() {
        fight::Facts f;
        // (Start training: its How to play, then the character select, frames after both players joined, nothing pressed)
        f.selectAfterJoin = 2030;
        // (the player select: a byte each, at 107CF0 and 107CF1, 1 once the side has chosen)
        f.selectClock = 0x107D00;
        f.chosen = [](const Board &b, int p) { return fight::Byte(b, 0x107CF0 + static_cast<uint32_t>(p)) != 0; };
        // (then the style, Power or Speed, both sides at once once both have their character: a byte each at 107CF4 and
        // 107CF5, 1 once the side has chosen)
        f.laterBegun = [](const Board &b) { return fight::Byte(b, 0x107CF0) != 0 && fight::Byte(b, 0x107CF1) != 0; };
        f.laterChosen = [](const Board &b, int p) { return fight::Byte(b, 0x107CF4 + static_cast<uint32_t>(p)) != 0; };
        // (the zoom out when the fighters part, as the game draws it (its objects placed by the routine at 00E354, the
        // layers' offsets made at 00A678 and 00A5B8): the bytes at 10E57A and 10E57B are the zoom across and down, FF at
        // full size, CC at the most (the hardware's (z + 1) / 256), about a point of the screen the camera routine at 058052
        // sets from the camera: across, the word at 10E568 (the camera's x times 2/3: the stage's left edge stays at the
        // screen's left, its right at the right); down, the word at 10E56A ((96 - the camera's height) times 2.4) less 14,
        // as measured against the fighters' shadows at every zoom (tools/check_zoom_boxes.py: within a pixel's rounding))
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
        f.strip = {2, 51};
        // The layer builder at A678 clips each plane independently. Its
        // uncropped origin and complete SCB1 range survive that clipping.
        f.stageColumns = [](Board &b) {
            const int enabled = fight::Word(b, 0x108560);
            for (int i = 2; i < 16; ++i) {
                if (!(enabled & (1 << i)) || fight::Byte(b, 0x108566 + i) != 2) {
                    continue;
                }
                const int first = fight::Word(b, 0x108576 + 2 * i);
                const int count = fight::Word(b, 0x108F24 + 2 * i);
                const int rows = fight::Word(b, 0x1090C4 + 2 * i);
                if (first < 1 || count < 1 || count > 64 || first + count > 381 || rows < 1 || rows > 32) {
                    continue;
                }
                const int x = fight::Word(b, 0x1090E4 + 4 * i);
                const int y = -fight::Word(b, 0x109086 + 4 * i);
                const int sx = fight::Byte(b, 0x108F4C + 16 * i) + 1;
                const int sy = fight::Byte(b, 0x108F4D + 16 * i);
                b.video.layers.push_back({first, count, x, y, rows, sx, sy});
            }
        };
        f.fighting = Fighting;
        f.round = [](const Board &b) { return static_cast<int>(fight::Byte(b, 0x10E57F)) + 1; };
        f.screenX = [](const Board &b, int p) { return fight::Word(b, Block(b, p) + 0x80) - fight::Word(b, kCameraX); };
        f.airborne = [](const Board &b, int p) { return fight::Word(b, Block(b, p) + 0x88) > 0; };
        f.facingRight = [](const Board &b, int p) { return (fight::Byte(b, Block(b, p) + 0x41) & 1) != 0; };
        f.life = [](const Board &b, int p) { return fight::Word(b, Block(b, p) + 0x17E); };
        f.setLife = [](Board &b, int p, int life) { fight::SetWord(b, Block(b, p) + 0x17E, static_cast<uint16_t>(life)); };
        f.lifeFull = 0x100;
        f.fillPower = [](Board &b, int p) {
            // (not while it is being spent: its power-up runs its course, and the gauge fills once it is over)
            const uint32_t at = Block(b, p);
            if (!fight::Byte(b, at + 0x195) && fight::Byte(b, at + 0x17D) < 0x40) {
                fight::SetByte(b, at + 0x17D, 0x40);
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
        // (the bytes at +BD, +17A, +1A2 and +1A4 of a fighter's block are 1 while the computer plays it (the fighter's script of
        // moves, at 02CA88, makes its controls) and 0 for a person)
        f.givenToPerson = [](Board &b, int p) {
            const uint32_t block = Block(b, p);
            if (InRam(block) && InRam(block + 0x1A4)) {
                for (uint32_t at : {0xBDu, 0x17Au, 0x1A2u, 0x1A4u}) {
                    fight::SetByte(b, block + at, 0);
                }
            }
        };
        f.boxes = Boxes;
        f.boxKinds = 1u << HitBox::Hurt | 1u << HitBox::Attack | 1u << HitBox::Guard | 1u << HitBox::Push | 1u << HitBox::ShotHurt |
                     1u << HitBox::ShotAttack;
        // (the box test, a task run once a frame: an attack that lands is taken in there, its count of hits lowered to 0,
        // so after the frame it is gone)
        f.start = [](Board &) {
            static bool added = false;
            if (!added) {
                added = true;
                // Each frame the camera calculates the walls in world space.
                // D6 is its horizontal scale in 256ths. Keep the stage's
                // physical ends (32 pixels in from either end of its 800).
                AddHook(0x0580BC, "wide left wall", [](M68K &c) {
                    const int zoom = c.d[6] & 0xffff;
                    if (zoom && fight::WideArena(static_cast<Board &>(c.bus))) {
                        const int left = static_cast<int16_t>(c.d[0]) - NeoVideo::kMargin * 256 / zoom;
                        c.d[0] = (c.d[0] & 0xffff0000) | static_cast<uint16_t>(left < 32 ? 32 : left);
                    }
                    return false;
                });
                AddHook(0x0580D0, "wide right wall", [](M68K &c) {
                    const int zoom = c.d[6] & 0xffff;
                    if (zoom && fight::WideArena(static_cast<Board &>(c.bus))) {
                        const int right = static_cast<int16_t>(c.d[1]) + NeoVideo::kMargin * 256 / zoom;
                        c.d[1] = (c.d[1] & 0xffff0000) | static_cast<uint16_t>(right > 768 ? 768 : right);
                    }
                    return false;
                });
                AddHook(0x037762, "boxes tested", fight::BoxesTested);
            }
        };
        f.model = &lastbld2::Model();
        f.colours = &lastbld2::Colours();
        static const guest::Stages stages = [] {
            guest::Stages s = lastblade::TheStages();
            s.tunes = {0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x28, 0x29, 0x2A, 0x2D, 0x34, 0x35, 0x36, 0x37, 0x39, 0x3A};
            return s;
        }();
        f.stages = &stages;
        return f;
    }
} // namespace

const Game &ThisGame() {
    static const Game game = [] {
        Game g = fight::MakeGame(Facts());
        g.soundtrack = {Soundtrack::Driver::SnkTable, 0x3038, 0x20, 0, 0, 0x20, 0x0A};
        // (the driver takes the byte after each of these as a voice's or a sound's number or a setting, not as music)
        g.soundtrack.paramCmds = 1u << 0x0E | 1u << 0x15 | 1u << 0x16 | 1u << 0x17 | 1u << 0x18 | 1u << 0x19 | 1u << 0x1A | 1u << 0x1B | 1u << 0x1C | 1u << 0x1D | 1u << 0x1E;
        g.soundtrack.twoParamCmds = 1u << 0x14; // (a bank's command and its voice, both)
        g.songs = GameSongs();
        g.ps2 = GamePs2Soundtrack(); // (a custom soundtrack from the PlayStation 2 version's disc)
        return g;
    }();
    return game;
}

} // namespace neogecomp
