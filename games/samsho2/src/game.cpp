// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// Samurai Shodown II: its facts for the training mode (runtime/fight.h).
//
// Where Samurai Shodown II keeps its fighters, their life, POW, state and boxes: found in the game's own memory and code
// as it runs here. peon2's fbneo-training-mode (games/samsho2, after games/samsho) gave the starting points, a
// description of where the fighters' blocks, life, the POW gauge, facing, the clock and the fighters' states are (no
// code taken); the box format, the box test, the camera and zoom, the select screen, the computer's side and the rage
// were found in the game's code.
//
// The game's work RAM base (its a5) is 108000. Every object (a fighter, a projectile, the computer's player) is a block
// whose first long is its routine (3052: the game's own "end this object") and whose next 8 bytes are its name. What it
// keeps:
//   100A46, 100A4A   each fighter's block (a long each; made anew every round, its routine 25314 while it lives). In a
//                    block (and in a projectile's): 26 the attack boxes and 3A the body's (below), 4E x and 50 y (the
//                    stage's; the ground is E0), 64 the character, 7F facing left, B8 the rage left (frames), BA life (80
//                    full), BC life still to be taken (it drains a point a frame), E6 what it is doing (a word: its class,
//                    then the state; below), E9 and EB its controls, EF its side, F0 the POW gauge (20 full), F4 unarmed,
//                    FC crouching, FF the state's flags, 114 POW still to be given (or, below 0, to be taken)
//   100A9E, 100AA2   the computer's player of each side, while the computer plays it (an object, "ENE-SEQ-"), else 0
//   100AA6..100AC5   the projectiles: four longs for player 1's, four for player 2's (0 none)
//   100AC6           the round's clock (a word: the seconds in BCD, 99 at the start, then 40 ticks a second)
//   100AD5           the round decided (KO, time, both down)
//   100ADD           the rounds of the match decided so far
//   100AED           who plays each side: bit 0 player 1, bit 1 player 2 (else the computer)
//   100D0E, 100D1E   each side's character chosen at the select screen (1)
//   106906, 106908   the camera: the middle of the screen across (in the stage, halved) and its height (120 on the ground)
//   10690C           the zoom out (the word over 16: 0 full size, 50 at most)
#include <algorithm>

#include "../../../runtime/fight.h"
#include "../../../runtime/guest.h"
#include "../../../runtime/native68k.h"
#include "../../../runtime/samsho_wide.h"
#include "model_facts.h"
#include "songs.h"
#include "ngcd.h"

namespace neogecomp {

namespace {
    constexpr uint32_t kBlocks = 0x100A46, kComputer = 0x100A9E, kProjectiles = 0x100AA6;
    constexpr uint32_t kClock = 0x100AC6, kDecided = 0x100AD5, kRoundsDecided = 0x100ADD, kPeople = 0x100AED;
    constexpr uint32_t kChosen = 0x100D0E, kChosenSpace = 0x10;
    constexpr uint32_t kCameraX = 0x106906, kCameraY = 0x106908, kZoom = 0x10690C;
    constexpr uint32_t kUserMode = 0x10FDAF;
    // (the fighter's routine while it lives, and the one an object is given to end it)
    constexpr uint32_t kFighterRoutine = 0x025314, kEndObject = 0x003052;
    // In a block
    constexpr uint32_t kAttackBoxes = 0x26, kBodyBoxes = 0x3A, kX = 0x4E, kY = 0x50, kCharacter = 0x64, kFacingLeft = 0x7F;
    constexpr uint32_t kRageLeft = 0xB8, kLife = 0xBA, kLifeToTake = 0xBC, kState = 0xE6, kUnarmed = 0xF4, kCrouching = 0xFC,
                       kStateFlags = 0xFF, kPow = 0xF0, kPowToGive = 0x114;
    // (the ground's y in the stage, and the screen's first line in the game's own screen units: the board shows lines 16
    // to 239 of them)
    constexpr int kGround = 0xE0, kFirstLine = 16;

    uint32_t Long(const Board &b, uint32_t address) {
        return static_cast<uint32_t>(fight::Word(b, address) & 0xFFFF) << 16 | static_cast<uint32_t>(fight::Word(b, address + 2) & 0xFFFF);
    }
    void SetLong(Board &b, uint32_t address, uint32_t value) {
        fight::SetWord(b, address, static_cast<uint16_t>(value >> 16));
        fight::SetWord(b, address + 2, static_cast<uint16_t>(value));
    }
    bool InRam(uint32_t address) {
        return address >= 0x100000 && address < 0x10F000;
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

    bool Fighting(const Board &b) {
        // (and not once the round is decided (07202): the fighters stay until the next round's are made, the loser's
        // life gone)
        if (fight::Byte(b, kUserMode) != 2 || fight::Byte(b, kDecided)) {
            return false;
        }
        for (int p = 0; p < 2; p++) {
            const uint32_t at = Block(b, p);
            if (!InRam(at) || !fight::GameRunning(b, at) || (Long(b, at) != kFighterRoutine && !samsho2::ViewerRoutine(Long(b, at)))) {
                return false;
            }
        }
        return true;
    }

    // The flags of the state a fighter is in, as the game looks them up as the state begins (its routine at 278F2, by the
    // state's class: 27958, 27980 for attacks and specials, which add the button's strength (F3), 279AC for being
    // thrown, which reads the thrower's character): eight bytes a state in the table at 28310, the flags the fifth. Bit 5:
    // the fighter may act (stand, walk, crouch, jump, dash); the game's own copy (FF) follows a frame late
    uint8_t StateFlags(const Board &b, int p) {
        const uint32_t at = Block(b, p);
        const uint32_t stateClass = fight::Byte(b, at + kState), state = fight::Byte(b, at + kState + 1);
        uint32_t whose = at;
        if (stateClass == 5) {
            whose = Block(b, 1 - p);
        }
        uint32_t index = (static_cast<uint32_t>(fight::Word(b, whose + kCharacter) & 0xFF) * 2 + fight::Byte(b, whose + kUnarmed)) * 8 + stateClass;
        if (stateClass == 1 || stateClass == 2) {
            index += fight::Byte(b, at + 0xF3);
        }
        return RomByte(b, RomLong(b, 0x028310 + 4 * (index & 0x3FF)) + state * 8 + 4);
    }

    void Add(std::vector<HitBox> &out, HitBox::Kind kind, int owner, int x0, int y0, int x1, int y1) {
        HitBox box{static_cast<float>(x0), static_cast<float>(y0), static_cast<float>(x1), static_cast<float>(y1), kind};
        box.owner = static_cast<uint8_t>(owner);
        out.push_back(box);
    }
    // A list of boxes (the box test 0B9F6 and its routines 0BA8E, 0BAB8, 0B92C read them so): six bytes each, ending at
    // a word FFFF: an id, its bits, then the left edge, the width, the top and the height from the object's place, each a
    // signed byte of 4 pixels, as for one facing right (facing left, its left edge is at -(left + width)). Of an attack
    // list, a box with any of bits 0..4 hits (the rest only meet the other's sword: a clash)
    void List(const Board &b, uint32_t at, uint32_t list, HitBox::Kind kind, int owner, bool attacking, int cameraX, int rise,
              std::vector<HitBox> &out) {
        const int x = fight::Word(b, at + kX) - cameraX, y = fight::Word(b, at + kY) + rise - kFirstLine;
        const bool left = fight::Byte(b, at + kFacingLeft) != 0;
        auto edge = [&](uint32_t k) { return 4 * static_cast<int8_t>(fight::Byte(b, k)); };
        for (uint32_t n = 0, box = at + list; n < 16 && fight::Word(b, box) != -1; n++, box += 6) {
            if (attacking && !(fight::Byte(b, box + 1) & 0x1F)) {
                continue;
            }
            int left0 = edge(box + 2);
            const int width = edge(box + 3), top = edge(box + 4), height = edge(box + 5);
            if (left) {
                left0 = -(left0 + width);
            }
            Add(out, kind, owner, x + left0, y + top, x + left0 + width, y + top + height);
        }
    }

    // The body that pushes (its routine at 0CC14, the table at 0CD38 by 0CCEE): four bytes for each character's
    // standing, crouching, unarmed and jumping bodies: the width (2 pixels), the left edge (2 pixels below 0), the height
    // and the top the same way, from the fighter's place moved by its words at 60 and 62
    void PushBox(const Board &b, int p, int cameraX, int rise, std::vector<HitBox> &out) {
        const uint32_t at = Block(b, p);
        uint32_t entry = 0x00CD38 + 16u * static_cast<uint32_t>(fight::Word(b, at + kCharacter) & 0x1F);
        if (fight::Byte(b, at + 0xEE)) {
            entry += 8;
        } else if (fight::Byte(b, at + kCrouching)) {
            entry += 4;
        } else if (fight::Byte(b, at + kStateFlags) & 0x40) {
            entry += 12;
        }
        const int width = 2 * RomByte(b, entry), left0 = 2 * (RomByte(b, entry + 1) - 256);
        const int height = 2 * RomByte(b, entry + 2), top = 2 * (RomByte(b, entry + 3) - 256);
        const bool left = fight::Byte(b, at + kFacingLeft) != 0;
        // (the word at 60 is turned with the box and then again with it, as 0CC70 and 0B92C do: it moves the box across the
        // stage whichever way the fighter faces)
        const int x = fight::Word(b, at + kX) + fight::Word(b, at + 0x60) - cameraX;
        const int y = fight::Word(b, at + kY) + fight::Word(b, at + 0x62) + rise - kFirstLine;
        const int x0 = left ? -(left0 + width) : left0;
        Add(out, HitBox::Push, p, x + x0, y + top, x + x0 + width, y + top + height);
    }

    void Boxes(const Board &b, std::vector<HitBox> &out) {
        const int cameraX = fight::Word(b, kCameraX), rise = 0x120 - fight::Word(b, kCameraY);
        for (int p = 0; p < 2; p++) {
            const uint32_t at = Block(b, p);
            List(b, at, kBodyBoxes, HitBox::Hurt, p, false, cameraX, rise, out);
            List(b, at, kAttackBoxes, HitBox::Attack, p, true, cameraX, rise, out);
            // (the push box only while the game pushes: neither fighter's state flags with bit 7, as 0CC14 tests)
            if (!(fight::Byte(b, at + kStateFlags) & 0x80) && !(fight::Byte(b, Block(b, 1 - p) + kStateFlags) & 0x80)) {
                PushBox(b, p, cameraX, rise, out);
            }
        }
        // (the projectiles, as their test 0C5C4 takes them: player 1's four, then player 2's; their attack boxes the same
        // way as a fighter's)
        for (uint32_t n = 0; n < 8; n++) {
            const uint32_t at = Long(b, kProjectiles + 4 * n);
            if (InRam(at)) {
                List(b, at, kAttackBoxes, HitBox::ShotAttack, n < 4 ? 0 : 1, true, cameraX, rise, out);
            }
        }
    }

    fight::Facts Facts() {
        fight::Facts f;
        // (Start training: its How to play, then the character select, frames after both players joined, nothing pressed)
        f.selectAfterJoin = 2750;
        f.fighting = Fighting;
        // (the character select: each side's byte, 1 once it has chosen)
        f.selectClock = 0x103D65;
        f.selectClockSpace = 0xFC0;
        f.selectClockFirst = 1;
        f.chosen = [](const Board &b, int p) { return fight::Byte(b, kChosen + kChosenSpace * static_cast<uint32_t>(p)) != 0; };
        // (the rounds decided so far, counted on as each is (the routine at 071C0): 1 in the first)
        f.round = [](const Board &b) { return static_cast<int>(fight::Byte(b, kRoundsDecided)) + 1; };
        f.screenX = [](const Board &b, int p) { return fight::Word(b, Block(b, p) + kX) - fight::Word(b, kCameraX); };
        f.airborne = [](const Board &b, int p) { return fight::Word(b, Block(b, p) + kY) < kGround; };
        f.facingRight = [](const Board &b, int p) { return fight::Byte(b, Block(b, p) + kFacingLeft) == 0; };
        // (life less what is still to drain: the game's own test of a knockout (071C0) adds them)
        f.life = [](const Board &b, int p) {
            const uint32_t at = Block(b, p);
            return std::max(0, fight::Word(b, at + kLife) + fight::Word(b, at + kLifeToTake));
        };
        f.setLife = [](Board &b, int p, int life) {
            const uint32_t at = Block(b, p);
            fight::SetWord(b, at + kLife, static_cast<uint16_t>(life));
            fight::SetWord(b, at + kLifeToTake, 0);
        };
        f.lifeFull = 0x80;
        // (the POW gauge full is the game's rage: filled by the game's own way (POW to give), it starts its rage there
        // (25CD2: the rage's frames from the table at 6C7CA by character, the rage pose once), and the rage is kept from
        // running out)
        f.fillPower = [](Board &b, int p) {
            const uint32_t at = Block(b, p);
            if (fight::Word(b, at + kRageLeft) > 0) {
                fight::SetWord(b, at + kRageLeft, static_cast<uint16_t>(RomWord(b, 0x06C7CA + 2u * (fight::Word(b, at + kCharacter) & 0x1F))));
            } else if (fight::Byte(b, at + kPow) < 0x20 && fight::Byte(b, at + kPowToGive) == 0) {
                fight::SetByte(b, at + kPowToGive, 0x20);
            }
        };
        f.clockValue = [](const Board &b) { return fight::Word(b, kClock) & 0xFFFF; };
        // (once the round has set it, 9902 as it begins (07136): held at 99 00, which it shows as 98. Any higher and the
        // game holds both fighters' controls (07180), its round's start; at 99 00 its ticks (15578) take it to 98 27 a
        // frame later, and it is held again)
        f.holdClock = [](Board &b) {
            const int clock = fight::Word(b, kClock) & 0xFFFF;
            if (!fight::Byte(b, kDecided) && clock < 0x9900) {
                fight::SetWord(b, kClock, 0x9900);
            }
        };
        f.act = [](const Board &b, int p) {
            const uint32_t at = Block(b, p);
            const int stateClass = fight::Byte(b, at + kState), state = fight::Byte(b, at + kState + 1);
            if (StateFlags(b, p) & 0x20) {
                return fight::Act::Free;
            }
            // (class 3, a hit's effects: 0D..12 guarding, standing and crouching; class 5 thrown; the guard as an attack
            // comes near (class 0: 0E..11, 1F..22))
            if (stateClass == 3) {
                return state >= 0x0D && state <= 0x12 ? fight::Act::Guard : fight::Act::Hit;
            }
            if (stateClass == 5) {
                return fight::Act::Hit;
            }
            if (stateClass == 0 && ((state >= 0x0E && state <= 0x11) || (state >= 0x1F && state <= 0x22))) {
                return fight::Act::Guard;
            }
            return fight::Act::Busy;
        };
        // (the computer's player of the side ended as the game ends an object, the side marked a person's: its controls
        // are then the side's own (07154))
        f.givenToPerson = [](Board &b, int p) {
            const uint32_t at = kComputer + 4 * static_cast<uint32_t>(p), player = Long(b, at);
            if (InRam(player)) {
                SetLong(b, player, kEndObject);
            }
            SetLong(b, at, 0);
            fight::SetByte(b, kPeople, static_cast<uint8_t>(fight::Byte(b, kPeople) | (1u << p)));
        };
        f.boxes = Boxes;
        f.boxKinds = 1u << HitBox::Hurt | 1u << HitBox::Attack | 1u << HitBox::Push | 1u << HitBox::ShotAttack;
        // (the picture zooms out as the fighters part (the game's own place on the screen: 0385C): the scale 1 less the
        // zoom out over 256, about the camera's middle across and the ground's line down, the camera's rise added)
        f.zoom = [](const Board &b, fight::Facts::Zoom &z) {
            const int out = (fight::Word(b, kZoom) >> 4) & 0xFF;
            if (!out) {
                return false;
            }
            z.scale = static_cast<float>(256 - out) / 256.0f;
            z.x = static_cast<float>(fight::Word(b, kCameraX));
            z.y = static_cast<float>(kGround + 0x120 - fight::Word(b, kCameraY) - kFirstLine);
            return true;
        };
        // (where the game tests every box (0BAE2, a task of its own run after the fighters'): projectiles against each
        // other (0C52C) and the fighters (0C5C4), each fighter's attack against the other (0BE1E), the swords' clash
        // (0C020). An attack that lands is marked there, so after the frame it is gone)
        // Two strips, one at half scroll and one covering the 640-pixel
        // arena. The game leaves every tile in SCB1 but enables only a
        // window in each strip, with different zoom on the two planes.
        f.stageColumns = [](Board &b) {
            auto &video = b.video;
            const auto &v = video.s.vram;
            for (int first : {1, 41}) {
                const int count = first == 1 ? 30 : 40;
                for (int i = 0; i < count; ++i) {
                    const int n = first + i, pos = v[0x8200 + n], rows = pos & 63;
                    if (!rows || (pos & 64) || !(v[0x8201 + n] & 64)) {
                        continue;
                    }
                    const int x = ((v[0x8400 + n] >> 7) + 128) % 512 - 128;
                    const int scale = (v[0x8000 + n] & 255) + 1;
                    const int origin = x - i * scale / 16;
                    video.layers.push_back({first, count, origin, (512 - (pos >> 7)) & 511, rows, scale, scale - 1});
                    if (first == 41 && count * scale / 16 >= NeoVideo::kWideWidth) {
                        video.viewLeft = std::clamp(-NeoVideo::kMargin, origin, origin + count * scale / 16 - NeoVideo::kWideWidth);
                    }
                    break;
                }
            }
        };
        f.start = [](Board &) {
            static bool added = false;
            if (!added) {
                added = true;
                AddHook(0x025E6A, "wide walls", fight::SamshoPivotWall<kCameraX, kZoom>);
                AddHook(0x00BAE2, "boxes tested", fight::BoxesTested);
            }
        };
        f.model = &samsho2::Model();
        f.colours = &samsho2::Colours();
        static const guest::Stages stages = [] {
            guest::Stages t;
            // (the stage's palettes are from A0 on and the first few; the fighters', what is theirs and the referee's from 10, their shadows 22 and 9E)
            t.scenery = [](int, uint8_t palette) { return palette < 0x10 || palette >= 0xA0; };
            t.fighter = [](int, uint8_t palette) { return palette >= 0x10 && palette < 0xA0 && palette != 0x22 && palette != 0x9E; };
            // (the camera's place as the picture's middle has it: it moves out around its own)
            t.camera = [](const Board &b, guest::Camera &c) {
                const int left = fight::Word(b, kCameraX), around = left, scale = 256 - (fight::Word(b, kZoom) >> 4 & 255);
                c = {std::clamp(left + around + (160 - around) * 256 / scale - 160, 0, 320), 0, 320, std::max(0, 0x120 - fight::Word(b, kCameraY))};
            };
            t.aim = [](Board &b, int x, int) {
                const guest::Stand at = guest::StandFor(fight::Word(b, kCameraX), x, 80, 240);
                for (int p = 0; p < 2; p++) {
                    const uint32_t block = Block(b, p);
                    if (block >= 0x100000 && block < 0x10F000) {
                        fight::SetWord(b, block + kX, static_cast<uint16_t>(p ? at.two : at.one));
                    }
                }
            };
            t.allTheWay = true;
            t.floor = kGround - kFirstLine;
            t.tunes = {0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x28, 0x29, 0x2A, 0x2B, 0x2C, 0x30, 0x31, 0x32, 0x33, 0x34, 0x39, 0x3A, 0x3D, 0x40, 0x41};
            return t;
        }();
        f.stages = &stages;
        return f;
    }
} // namespace

const Game &ThisGame() {
    static const Game game = [] {
        Game g = fight::MakeGame(Facts());
        g.soundtrack = {Soundtrack::Driver::SnkTable, 0x6C4A, 0x00, 0, 0, 0x20, 0x0A};
        g.cd = GameCdSoundtrack(); // (a custom soundtrack from the Neo Geo CD version's disc)
        // (the driver takes the byte after each of these as a voice's or a sound's number or a setting, not as music)
        g.soundtrack.paramCmds = 1u << 0x0E | 1u << 0x14 | 1u << 0x15 | 1u << 0x18 | 1u << 0x19 | 1u << 0x1A | 1u << 0x1B | 1u << 0x1C | 1u << 0x1D | 1u << 0x1E;
        g.songs = GameSongs();
        return g;
    }();
    return game;
}

} // namespace neogecomp
