// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// World Heroes 2: its facts for the training mode (runtime/fight.h).
//
// Each address was found in the game's own 68000 code by the routine that uses it, and checked in its RAM as it plays.
//
// Work RAM base (a6) is 108000. The two fighters are the objects at 100000 and 100100 (100 bytes each), and what is only a
// fighter's is 6000 past them (106000, 106100):
//   +00, +02         y (up) and x, words of 1/128 pixel, the camera's place already taken off: on the picture x - 128 across
//                    and 352 - y down
//   +04              its routine (01F0D6 from a round's start to the next's)
//   +08              its picture: a place in the table at 260000 (in the banked program), whose long points to its boxes
//   +21              bit 7 facing left; +26 and +27 its scale down and across (FF: full)
//   +28              nonzero while the object is there
//   +64              its picture's number in the movement +60DA is from
//   +600A, +600B     FF a person's; not 0 the computer's
//   +600C, +600D     its life (60 full, below 0 out), and as drawn
//   +605D            its attacks are not tested while it is not 0
//   +60D4            what it is doing: 01 standing, crouching or landing, 02 walking or jumping, 04 attacking (08: a strong or
//                    special one), 20 guarding, 40 hit
//   +60D5            bit 3: with +60DA - +64 from B0 to BF, its body is not pushed (036278)
//   +60D6            bits: 3 its attack is out, 0 it cannot be hit
//   +60F8            its attack's number, for its boxes (the table at 084000)
// Projectiles: twelve blocks of 80 from 100900: +28 nonzero while there, +2E 2, +4C a pointer to its box, +52 whose it is
// (035EDC).
//   10C102           the ground's height, in the fighters' own units (03606E)
//   10C109           the round's clock (BCD); 10C120 not 0 while no round is fought; 10C121 the round
//   10C542, 10C543   1 once 1P, 2P has chosen its fighter (019582, 019788)
// The mode select after it (Normal game or Death match): a cursor each, the objects at 100380 and 100400, whose routine
// (+04) is 042B6A or 042C4C while its side still chooses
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
    constexpr uint32_t kFighters = 0x100000, kFighterSpace = 0x100, kFighterRoutine = 0x01F0D6, kNothing = 0x01EF2C;
    constexpr uint32_t kProjectiles = 0x100900, kProjectileSpace = 0x80, kProjectileCount = 12;
    constexpr uint32_t kChosen = 0x10C542, kGround = 0x10C102, kClock = 0x10C109, kNoRound = 0x10C120, kRound = 0x10C121;
    constexpr uint32_t kCursors = 0x100380, kCursorSpace = 0x80, kCursorRoutine[] = {0x042B6A, 0x042C4C};
    constexpr uint32_t kStage = 0x10B005, kUserMode = 0x10FDAF;
    // In a fighter
    constexpr uint32_t kY = 0x00, kX = 0x02, kRoutine = 0x04, kPicture = 0x08, kFacing = 0x21, kScaleDown = 0x26, kScaleAcross = 0x27, kThere = 0x28,
                       kStep = 0x64;
    constexpr uint32_t kCharacter = 0x6004, kPerson = 0x600A, kComputer = 0x600B, kLife = 0x600C, kLifeShown = 0x600D, kUntested = 0x605D, kDoing = 0x60D4,
                       kPushed = 0x60D5, kFlags = 0x60D6, kMovement = 0x60DA, kAttack = 0x60F8;
    // In a projectile
    constexpr uint32_t kShotKind = 0x2E, kShotBox = 0x4C, kShotSide = 0x52;
    // The program's tables: a picture's boxes and an attack's
    constexpr uint32_t kBodies = 0x260000, kAttacks = 0x084000;
    // (the picture's left edge and the line y 0 is on, in pixels)
    constexpr float kLeft = 128, kBottom = 352;

    uint32_t At(int player) {
        return kFighters + kFighterSpace * static_cast<uint32_t>(player);
    }
    // (200000 to 2FFFFF: the program's second MB, the only bank there is)
    uint8_t RomByte(const Board &b, uint32_t address) {
        if (address >= 0x200000 && address < 0x300000) {
            address -= 0x100000;
        }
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
        return fight::Byte(b, kUserMode) == 2 && InRound(b, 0) && InRound(b, 1) &&
               fight::Byte(b, kRound) != 0 && fight::Byte(b, kNoRound) == 0 && fight::GameRunning(b, At(0));
    }

    // One of the game's boxes (2041FE): its top down from the object's y, its height, its near edge ahead of the object's x and
    // its width, in the objects' units, scaled as the object is
    void Add(std::vector<HitBox> &out, const Board &b, uint32_t at, HitBox::Kind kind, int owner, int top, int height, int ahead, int width) {
        const float down = static_cast<float>(fight::Byte(b, at + kScaleDown) + 1) / 256.0f / 128.0f;
        const float across = static_cast<float>(fight::Byte(b, at + kScaleAcross) + 1) / 256.0f / 128.0f;
        const float x = static_cast<float>(fight::Word(b, at + kX) & 0xFFFF) / 128.0f - kLeft;
        const float y = kBottom - static_cast<float>(fight::Word(b, at + kY) & 0xFFFF) / 128.0f;
        const float y0 = y + static_cast<float>(top) * down, y1 = y0 + static_cast<float>(height) * down;
        const float near = static_cast<float>(ahead) * across, far = static_cast<float>(ahead + width) * across;
        const bool left = (fight::Byte(b, at + kFacing) & 0x80) != 0;
        HitBox box{left ? x - far : x + near, y0, left ? x - near : x + far, y1, kind};
        box.owner = static_cast<uint8_t>(owner);
        out.push_back(box);
    }
    void AddBox(std::vector<HitBox> &out, const Board &b, uint32_t at, HitBox::Kind kind, int owner, uint32_t box) {
        Add(out, b, at, kind, owner, RomWord(b, box), RomWord(b, box + 2) & 0xFFFF, RomWord(b, box + 4), RomWord(b, box + 6) & 0xFFFF);
    }
    // (036278)
    bool Unpushed(const Board &b, uint32_t at) {
        const int movement = (fight::Word(b, at + kMovement) - fight::Word(b, at + kStep)) & 0xFFFF;
        return movement >= 0xB0 && movement < 0xC0 && (fight::Byte(b, at + kPushed) & 0x08);
    }

    void Boxes(const Board &b, std::vector<HitBox> &out) {
        const bool pushing = !Unpushed(b, At(0)) && !Unpushed(b, At(1));
        for (int p = 0; p < 2; p++) {
            const uint32_t at = At(p);
            if (!fight::Byte(b, at + kThere)) {
                continue;
            }
            const uint32_t boxes = RomLong(b, kBodies + static_cast<uint32_t>(fight::Word(b, at + kPicture) & 0xFFFF));
            const uint8_t flags = fight::Byte(b, at + kFlags);
            // (the first is about all the others: an attack that meets it is tested against each of those: 2043C2)
            auto there = [&](uint32_t box) { return RomLong(b, box) || RomLong(b, box + 4); };
            if (!(flags & 0x01) && there(boxes)) {
                if (!RomWord(b, boxes + 8)) {
                    AddBox(out, b, at, HitBox::Hurt, p, boxes);
                }
                for (uint32_t n = 1; n < 16 && RomWord(b, boxes + 8 * n); n++) {
                    AddBox(out, b, at, HitBox::Hurt, p, boxes + 8 * n);
                }
            }
            // (what pushes is the box before them: 2041AC with -1)
            if (pushing && there(boxes - 8)) {
                AddBox(out, b, at, HitBox::Push, p, boxes - 8);
            }
            if ((flags & 0x08) && !fight::Byte(b, at + kUntested)) {
                uint32_t box = RomLong(b, kAttacks + 4u * static_cast<uint32_t>(fight::Word(b, at + kAttack) & 0xFFFF));
                for (int n = 0; n < 8 && RomWord(b, box); n++, box += 8) {
                    AddBox(out, b, at, HitBox::Attack, p, box);
                }
            }
        }
        for (uint32_t n = 0; n < kProjectileCount; n++) {
            const uint32_t at = kProjectiles + kProjectileSpace * n;
            if (fight::Byte(b, at + kThere) && fight::Word(b, at + kShotKind) == 2) {
                AddBox(out, b, at, HitBox::ShotAttack, fight::Byte(b, at + kShotSide) & 1, Long(b, at + kShotBox));
            }
        }
    }

    const model::Description &Model() {
        static const model::Description d = [] {
            fight::AdkModel k;
            k.actions = 0x080000;
            k.pictures = 0x295000;
            k.fighters = 16;
            k.firsts = 0x01F1D8;
            k.perCharacter = 0x100;
            k.extra = 0x00F36E;
            k.cycles = 0x085EF0;
            k.falls = 0x085000;
            k.marks = 0x8000;
            k.controls = 0x05227C;
            k.step = 0x00F46C;
            k.fighter = kFighterRoutine;
            k.nothing = kNothing;
            k.shadows[0] = 0x100600;
            k.shadows[1] = 0x100680;
            k.shadow = 0x00BD62;
            k.faces = {300, 301, 330, 331};
            k.lastPalette = 0x36;
            // (the flashes of a move; no stage has these)
            k.firstFlash = 0x38;
            k.lastFlash = 0x7F;
            model::Description m = fight::AdkDescription(k);
            m.characters = {"Kim Dragon", "Hanzou", "Muscle Power", "J. Carn", "Janne", "Rasputin", "Fuuma", "Brocken",
                            "Shura", "Ryoko", "Captain Kidd", "Mudman", "Erick", "Johnny Maximum", "Dio", "Neo Geegus"};
            // (by the places they show; the numbers left out are of no stage, or the same place again)
            static constexpr uint8_t kStages[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 20, 21, 28};
            m.stages = {"Bus stop in Seoul", "Bamboo grove", "Building site", "Chinese palace", "French castle", "Red Square",
                        "Temple gate", "Tank yard", "Thai temple", "Castle in blossom", "Pirates' cave", "Jungle village",
                        "Viking ship", "Back alley", "Ruined colosseum", "Colosseum", "Ring", "Exploding spike ring",
                        "Metal mesh ring"};
            // (each side's fighter, once both have chosen theirs; the stage, once the game has: 3F while there is none)
            m.choose = [](Board &b, int character, int stage) {
                if (!fight::Byte(b, kChosen) || !fight::Byte(b, kChosen + 1)) {
                    return;
                }
                fight::SetByte(b, At(0) + kCharacter, static_cast<uint8_t>(character + 1));
                fight::SetByte(b, At(1) + kCharacter, character == 1 ? 7 : 2);
                if (fight::Byte(b, kStage) < 0x3E) {
                    fight::SetByte(b, kStage, kStages[stage]);
                }
            };
            m.ready = Fighting;
            return m;
        }();
        return d;
    }

    fight::Facts Facts() {
        fight::Facts f;
        f.fighting = Fighting;
        // (its How to play, then the character select, shown 2130 frames after both players joined, nothing pressed)
        f.selectAfterJoin = 2210;
        // (its fighter, then the mode)
        f.selectClock = 0x10C22D;
        f.selectClockFirst = 1;
        f.chosen = [](const Board &b, int p) { return fight::Byte(b, kChosen + static_cast<uint32_t>(p)) != 0; };
        f.laterBegun = [](const Board &b) { return fight::Byte(b, kChosen) && fight::Byte(b, kChosen + 1); };
        f.laterChosen = [](const Board &b, int p) { 
            // (they come in for a moment first, not choosing yet: player 1's controls are player 1's then too)
            return Long(b, kCursors + kCursorSpace * static_cast<uint32_t>(p) + kRoutine) != kCursorRoutine[p];
        };
        f.round = [](const Board &b) { return static_cast<int>(fight::Byte(b, kRound)); };
        f.screenX = [](const Board &b, int p) { return (fight::Word(b, At(p) + kX) & 0xFFFF) / 128 - static_cast<int>(kLeft); };
        f.airborne = [](const Board &b, int p) { return (fight::Word(b, At(p) + kY) & 0xFFFF) > (fight::Word(b, kGround) & 0xFFFF); };
        f.facingRight = [](const Board &b, int p) { return !(fight::Byte(b, At(p) + kFacing) & 0x80); };
        f.life = [](const Board &b, int p) {
            const int life = fight::Byte(b, At(p) + kLife);
            return life > 0x60 ? 0 : life;
        };
        f.setLife = [](Board &b, int p, int life) {
            fight::SetByte(b, At(p) + kLife, static_cast<uint8_t>(life));
            fight::SetByte(b, At(p) + kLifeShown, static_cast<uint8_t>(life));
        };
        f.lifeFull = 0x60;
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
            return doing & 0x0C ? fight::Act::Busy : doing & 0x03 ? fight::Act::Free : fight::Act::Busy;
        };
        // (as the game has a new player join: 02D6EA)
        f.givenToPerson = [](Board &b, int p) {
            fight::SetByte(b, At(p) + kComputer, 0);
            fight::SetByte(b, At(p) + kPerson, 0xFF);
        };
        f.model = &Model();
        // The characters' colours: all on the board all the time, the same on both sides
        static const colours::Description colours = colours::Standing<wh2::kColourParts,
            [](uint8_t palette, [[maybe_unused]] int set) { return palette; },
            [](uint8_t palette) { return (palette < 0x80 ? 0x001000 : 0x003000) + 32u * palette; }>({"Colours"});
        f.colours = &colours;
        static const guest::Stages stages = [] {
            guest::Stages t = fight::AdkStages<0x10821A, -160, 160, 0x010740, 0x01079C>();
            // (in the cage of the last stage the camera stays where it is)
            t.camera = [](const Board &b, guest::Camera &c) {
                const int most = fight::Byte(b, kStage) == 28 ? 0 : 160;
                c = {fight::Word(b, 0x10821A), -most, most, 0};
            };
            t.tunes = {0x04, 0x0F, 0x11, 0x13, 0x14, 0x16, 0x18, 0x20, 0x21, 0x22, 0x26, 0x27, 0x29, 0x2A, 0x2F, 0x4E, 0x4F, 0x50};
            return t;
        }();
        f.stages = &stages;
        f.boxes = Boxes;
        f.boxKinds = 1u << HitBox::Hurt | 1u << HitBox::Attack | 1u << HitBox::Push | 1u << HitBox::ShotAttack;
        // (where the game tests them: projectiles, then the fighters' attacks)
        f.strip.fixedFrom = 330; // (the portraits)
        f.stageAtPicture = true;
        f.stageColumns = fight::AdkStage<0x10821A, -160, 160>;
        f.start = [](Board &) {
            static bool added = false;
            if (!added) {
                added = true;
                AddHook(0x03621C, "wide walls", fight::AdkWalls<0x10C104, 0x5400, 0xCC00, 0x10821A, -160, 160>);
                AddHook(0x035E26, "boxes tested", fight::BoxesTested);
            }
        };
        return f;
    }
} // namespace

const Game &ThisGame() {
    static const Game game = [] {
        Game g = fight::MakeGame(Facts());
        g.soundtrack = {Soundtrack::Driver::Adk, 0x680A, 0, 0, 0, 0xFF, 0};
        g.songs = GameSongs();
        return g;
    }();
    return game;
}

} // namespace neogecomp
