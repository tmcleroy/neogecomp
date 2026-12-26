// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// World Heroes: its facts for the training mode (runtime/fight.h).
//
// Each address was found in the game's own 68000 code by the routine that uses it, and checked in its RAM as it plays.
//
// Work RAM base (a6) is 108000. The two fighters are the objects at 100000 and 100100 (80 bytes each), and what is only a
// fighter's is 6000 past them (106000, 106100):
//   +00, +02         y (up) and x, words of 1/128 pixel, the camera's place already taken off: on the picture x - 128 across
//                    and 352 - y down
//   +04              its routine (0194C0 from a round's start to the next's)
//   +08              its picture: a place in the table at 093000, whose long points to its boxes
//   +21              bit 7 facing left; +22 and +24 its middle, from its x and y; +26 and +27 its scale down and across (FF: full)
//   +28              nonzero while the object is there
//   +600A            its life (68 full, below 0 out)
//   +602E            its life as drawn
//   +602A            not 0 the computer's
//   +60D4            what it is doing: 01 standing, crouching or landing, 02 walking or jumping, 04 attacking (08, 10: a strong
//                    or special one), 20 guarding, 40 hit
//   +60D5            bit 3: it cannot be hit (062BD8)
//   +60D6            bits: 3 its attack is out, 0 it cannot be hit
//   +60F8            its attack's number, for its box (the table at 096000)
// Projectiles: eleven blocks of 80 from 100480: +28 nonzero while there, +2E 2, +52 whose it is (0 or 2) (01FE66).
//   10B008           the round's clock (BCD)
//   10C102           the ground's height, in the fighters' own units
//   10C128           not 0 while no round is fought; 10C129 the round
// The character select: a cursor each, the objects at 100C80 and 100C00, whose routine (+04) is 0142B2 while its side still
// chooses. The mode after it (Normal or Death match) is player 1's to choose
#include "colour_parts.h"
#include "../../../runtime/fight.h"
#include "../../../runtime/native68k.h"
#include "../../../runtime/adk_model.h"
#include "../../../runtime/adk_guest.h"
#include "../../../runtime/adk_wide.h"
#include "songs.h"

#include <algorithm>

namespace neogecomp {

namespace {
    constexpr uint32_t kFighters = 0x100000, kFighterSpace = 0x100, kFighterRoutine = 0x0194C0, kNothing = 0x079406;
    constexpr uint32_t kProjectiles = 0x100480, kProjectileSpace = 0x80, kProjectileCount = 11, kShotMoves = 0x01FE66;
    constexpr uint32_t kGround = 0x10C102, kClock = 0x10B008, kNoRound = 0x10C128, kRound = 0x10C129;
    constexpr uint32_t kCursors[] = {0x100C80, 0x100C00}, kCursorRoutine = 0x0142B2;
    constexpr uint32_t kStage = 0x10B005, kChoosing = 0x10C200, kUserMode = 0x10FDAF; // (a chooser's bit 7: chosen)
    // In a fighter
    constexpr uint32_t kY = 0x00, kX = 0x02, kRoutine = 0x04, kPicture = 0x08, kFacing = 0x21, kMiddle = 0x22, kMiddleDown = 0x24, kScaleDown = 0x26, kScaleAcross = 0x27, kThere = 0x28;
    constexpr uint32_t kCharacter = 0x600C, kLife = 0x600A, kLifeShown = 0x602E, kComputer = 0x602A, kDoing = 0x60D4,
                       kSafe = 0x60D5, kFlags = 0x60D6, kAttack = 0x60F8;
    // In a projectile
    constexpr uint32_t kShotKind = 0x2E, kShotSide = 0x52;
    // The program's tables: a picture's boxes and an attack's
    constexpr uint32_t kBodies = 0x093000, kAttacks = 0x096000;
    // (the picture's left edge and the line y 0 is on, in pixels)
    constexpr float kLeft = 128, kBottom = 352;

    uint32_t At(int player) {
        return kFighters + kFighterSpace * static_cast<uint32_t>(player);
    }
    uint8_t RomByte(const Board &b, uint32_t address) {
        return address < b.program.size() ? b.program[address] : 0;
    }
    int RomWord(const Board &b, uint32_t address) {
        return static_cast<int16_t>(RomByte(b, address) << 8 | RomByte(b, address + 1));
    }
    uint32_t RomLong(const Board &b, uint32_t address) {
        return static_cast<uint32_t>(RomWord(b, address) & 0xFFFF) << 16 | static_cast<uint32_t>(RomWord(b, address + 2) & 0xFFFF);
    }
    uint32_t Long(const Board &b, uint32_t address) {
        return static_cast<uint32_t>(fight::Word(b, address) & 0xFFFF) << 16 | static_cast<uint32_t>(fight::Word(b, address + 2) & 0xFFFF);
    }

    // (or the model viewer's, which does nothing)
    bool InRound(const Board &b, int player) {
        const uint32_t routine = Long(b, At(player) + kRoutine);
        return (routine == kFighterRoutine && fight::Byte(b, At(player) + kThere)) || routine == kNothing;
    }
    // (between matches a person fights a bull alone, with the clock running: both must be there)
    bool Fighting(const Board &b) {
        return fight::Byte(b, kUserMode) == 2 && InRound(b, 0) && InRound(b, 1) && fight::Byte(b, kRound) != 0 &&
               fight::Byte(b, kNoRound) == 0 && fight::GameRunning(b, At(0));
    }

    // One of the game's boxes (0F409E): its top down from the object's y, its height, its near edge ahead of the object's x and
    // its width, in the objects' units, scaled and turned as the object is, about its middle
    void Add(std::vector<HitBox> &out, const Board &b, uint32_t at, HitBox::Kind kind, int owner, int top, int height, int ahead, int width) {
        const float down = static_cast<float>(fight::Byte(b, at + kScaleDown) + 1) / 256.0f / 128.0f;
        const float across = static_cast<float>(fight::Byte(b, at + kScaleAcross) + 1) / 256.0f / 128.0f;
        const int middle = fight::Word(b, at + kMiddle), middleDown = fight::Word(b, at + kMiddleDown);
        const float x = static_cast<float>((fight::Word(b, at + kX) & 0xFFFF) + middle) / 128.0f - kLeft;
        const float y = kBottom - static_cast<float>((fight::Word(b, at + kY) & 0xFFFF) - middleDown) / 128.0f;
        const float y0 = y + static_cast<float>(top - middleDown) * down, y1 = y0 + static_cast<float>(height) * down;
        const float near = static_cast<float>(ahead - middle) * across, far = near + static_cast<float>(width) * across;
        const bool left = (fight::Byte(b, at + kFacing) & 0x80) != 0;
        HitBox box{left ? x - far : x + near, y0, left ? x - near : x + far, y1, kind};
        box.owner = static_cast<uint8_t>(owner);
        out.push_back(box);
    }
    void AddBox(std::vector<HitBox> &out, const Board &b, uint32_t at, HitBox::Kind kind, int owner, uint32_t box) {
        Add(out, b, at, kind, owner, RomWord(b, box), RomWord(b, box + 2) & 0xFFFF, RomWord(b, box + 4), RomWord(b, box + 6) & 0xFFFF);
    }
    // Where a projectile's box is: each kind's routine names it itself (a `lea box(pc),a0` before the `bra` to what they share)
    uint32_t ShotBox(const Board &b, uint32_t routine) {
        for (uint32_t at = routine; at < routine + 0x80; at += 2) {
            if ((RomWord(b, at) & 0xFFFF) == 0x41FA && (RomWord(b, at + 4) & 0xFFFF) == 0x6000 &&
                at + 6 + static_cast<uint32_t>(RomWord(b, at + 6)) == kShotMoves) {
                return at + 2 + static_cast<uint32_t>(RomWord(b, at + 2));
            }
        }
        return 0;
    }

    void Boxes(const Board &b, std::vector<HitBox> &out) {
        for (int p = 0; p < 2; p++) {
            const uint32_t at = At(p);
            if (!fight::Byte(b, at + kThere)) {
                continue;
            }
            const uint32_t boxes = RomLong(b, kBodies + static_cast<uint32_t>(fight::Word(b, at + kPicture) & 0xFFFF));
            const uint8_t flags = fight::Byte(b, at + kFlags);
            // (the first is about all the others; the next three can be hit (062E72), and the one after them pushes)
            for (uint32_t n = 1; n < 5 && RomWord(b, boxes + 8 * n); n++) {
                if (n == 4) {
                    AddBox(out, b, at, HitBox::Push, p, boxes + 8 * n);
                } else if (!(flags & 0x01) && !(fight::Byte(b, at + kSafe) & 0x08)) {
                    AddBox(out, b, at, HitBox::Hurt, p, boxes + 8 * n);
                }
            }
            if (flags & 0x08) {
                AddBox(out, b, at, HitBox::Attack, p, RomLong(b, kAttacks + 4u * static_cast<uint32_t>(fight::Word(b, at + kAttack) & 0xFFFF)));
            }
        }
        for (uint32_t n = 0; n < kProjectileCount; n++) {
            const uint32_t at = kProjectiles + kProjectileSpace * n;
            if (fight::Byte(b, at + kThere) && fight::Word(b, at + kShotKind) == 2) {
                if (const uint32_t box = ShotBox(b, Long(b, at + kRoutine))) {
                    AddBox(out, b, at, HitBox::ShotAttack, fight::Byte(b, at + kShotSide) >> 1 & 1, box);
                }
            }
        }
    }

    // The model viewer (runtime/adk_model.h: the action begun at 0795C2, stepped at 07949C). The two shadows are one object's,
    // by turns (01E322: +52 whose is next)
    constexpr uint32_t kObjects = 0x100480, kObjectsEnd = 0x104000, kShadowRoutine = 0x01E322, kShadowWhose = 0x52;
    const model::Description &Model() {
        static const model::Description d = [] {
            fight::AdkModel k;
            k.actions = 0x096800;
            k.pictures = 0x090000;
            k.record = 0;
            k.fighters = 9;
            k.turns = 8; // (Geegus)
            k.firsts = 0x0195B4;
            k.perCharacter = 0x100;
            k.extra = 0x079690;
            k.cycles = 0x07C79E;
            k.falls = 0x07BF6C;
            k.marks = 0x8000;
            k.controls = 0x079B6C;
            k.step = 0x07949C;
            k.fighter = kFighterRoutine;
            k.nothing = kNothing;
            k.standing = 3;
            // (its place is the picture's corner, 128 pixels up; the shadow is put by it, 01E3CC)
            k.above = 0x4000;
            k.beside = 0; // (the view keeps to the middle of the two, 00CC36)
            k.across = 48;
            k.down = 128;
            k.lastPalette = 0x33;
            k.firstFlash = 0x60;
            k.lastFlash = 0x7F;
            model::Description m = fight::AdkDescription(k);
            m.characters = {"Kim Dragon", "Hanzou", "Muscle Power", "J. Carn", "Janne", "Rasputin", "Fuuma", "Brocken", "Geegus"};
            m.stages = {"Circus", "Lantern gate", "Chinese temple", "Cage over the city", "Horsemen's camp", "Clock tower",
                        "Tank factory", "Mount Fuji", "Space station", "Death match: ring", "Death match: electric ropes",
                        "Death match: slippery floor", "Death match: mines", "Death match: fire",
                        "Death match: electric ropes and slippery floor", "Death match: spikes",
                        "Death match: spikes and slippery floor", "Death match: electric ropes and mines"};
            m.choose = [](Board &b, int character, int stage) {
                if (!(fight::Byte(b, kChoosing) & fight::Byte(b, kChoosing + 1) & 0x80)) {
                    return;
                }
                fight::SetByte(b, At(0) + kCharacter, static_cast<uint8_t>(character + 1));
                fight::SetByte(b, At(1) + kCharacter, character == 1 ? 7 : 2);
                fight::SetByte(b, kStage, static_cast<uint8_t>(stage));
            };
            m.ready = Fighting;
            m.keep = [](Board &b, bool shadow) {
                fight::adk_model::Keep(b, shadow);
                // (in the air: the other is not pushed away from it, 063734)
                fight::SetByte(b, At(1) + kSafe, fight::Byte(b, At(1) + kSafe) | 1);
                for (uint32_t at = kObjects; at < kObjectsEnd; at += kProjectileSpace) {
                    if (Long(b, at + kRoutine) == kShadowRoutine) {
                        fight::SetByte(b, at + kShadowWhose, shadow ? 0 : 0xFF);
                    }
                }
            };
            return m;
        }();
        return d;
    }

    fight::Facts Facts() {
        fight::Facts f;
        f.fighting = Fighting;
        // (its How to play, then the character select, shown 2345 frames after both players joined, nothing pressed)
        f.selectAfterJoin = 2420;
        f.model = &Model();
        // The characters' colours: all on the board all the time, the same on both sides
        static const colours::Description colours = colours::Standing<wh1::kColourParts,
            [](uint8_t palette, [[maybe_unused]] int set) { return palette; },
            [](uint8_t palette) { return (palette < 0x80 ? 0x001000 : 0x003000) + 32u * palette; }>({"Colours"});
        f.colours = &colours;
        static const guest::Stages stages = [] {
            guest::Stages t = fight::AdkStages<0x10821A, -96, 96, 0x00C966, 0x00C9EC, 0x80, true>();
            t.tunes = {0x04, 0x05, 0x06, 0x0A, 0x0B, 0x0C, 0x0F, 0x10, 0x11, 0x12};
            return t;
        }();
        f.stages = &stages;
        f.selectClock = 0x10C209;
        f.selectClockFirst = 1;
        f.chosen = [](const Board &b, int p) { return Long(b, kCursors[p] + kRoutine) != kCursorRoutine; };
        f.round = [](const Board &b) { return static_cast<int>(fight::Byte(b, kRound)); };
        f.screenX = [](const Board &b, int p) { 
            return ((fight::Word(b, At(p) + kX) & 0xFFFF) + fight::Word(b, At(p) + kMiddle)) / 128 - static_cast<int>(kLeft);
         };
        f.airborne = [](const Board &b, int p) { return (fight::Word(b, At(p) + kY) & 0xFFFF) > (fight::Word(b, kGround) & 0xFFFF); };
        f.facingRight = [](const Board &b, int p) { return !(fight::Byte(b, At(p) + kFacing) & 0x80); };
        f.life = [](const Board &b, int p) {
            const int life = fight::Byte(b, At(p) + kLife);
            return life > 0x68 ? 0 : life;
        };
        f.setLife = [](Board &b, int p, int life) {
            fight::SetByte(b, At(p) + kLife, static_cast<uint8_t>(life));
            fight::SetByte(b, At(p) + kLifeShown, static_cast<uint8_t>(life));
        };
        f.lifeFull = 0x68;
        f.clockValue = [](const Board &b) { return static_cast<int>(fight::Byte(b, kClock)); };
        f.holdClock = [](Board &b) { fight::SetByte(b, kClock, 0x99); };
        f.act = [](const Board &b, int p) {
            const uint8_t doing = fight::Byte(b, At(p) + kDoing);
            if (doing & 0x40) {
                return fight::Act::Hit;
            }
            if (doing & 0x20) {
                return fight::Act::Guard;
            }
            return doing & 0x1C ? fight::Act::Busy : doing & 0x03 ? fight::Act::Free : fight::Act::Busy;
        };
        f.givenToPerson = [](Board &b, int p) { fight::SetByte(b, At(p) + kComputer, 0); };
        f.boxes = Boxes;
        f.boxKinds = 1u << HitBox::Hurt | 1u << HitBox::Attack | 1u << HitBox::Push | 1u << HitBox::ShotAttack;
        // (where the game tests a fighter's attack)
        f.stageAtPicture = true;
        f.stageColumns = fight::AdkStage<0x10821A, -96, 96>;
        f.start = [](Board &) {
            static bool added = false;
            if (!added) {
                added = true;
                AddHook(0x019C90, "wide walls", fight::AdkWalls<0x10C104, 0x4000, 0xB000, 0x10821A, -96, 96>);
                AddHook(0x062BA6, "boxes tested", fight::BoxesTested);
            }
        };
        return f;
    }
} // namespace

const Game &ThisGame() {
    static const Game game = [] {
        Game g = fight::MakeGame(Facts());
        // (this older one of ADK's drivers takes a song's number as it is, 04 to 23)
        g.soundtrack = {Soundtrack::Driver::Range, 0, 0, 0x04, 0x24, 0xFF, 0};
        g.soundtrack.noopCmd = 0xFE;
        g.songs = GameSongs();
        return g;
    }();
    return game;
}

} // namespace neogecomp
