// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// World Heroes Perfect: its facts for the training mode (runtime/fight.h).
//
// Each address was found in the game's own 68000 code by the routine that uses it, and checked in its RAM as it plays.
//
// Work RAM base (a6) is 108000. The two fighters are the objects at 100000 and 100100 (100 bytes each), and what is only a
// fighter's is 6000 past them (106000, 106100):
//   +00, +02         y (up) and x, words of 1/128 pixel, the camera's place already taken off: on the picture x - 128 across
//                    and 352 - y down
//   +04              its routine (02CF90 from a round's start to the next's)
//   +08              its picture: a place in the table at 242800, whose long points to its boxes
//   +21              bit 7 facing left; +26 and +27 its scale down and across (FF: full)
//   +28              nonzero while the object is there
//   +600A, +600B     FF a person's; not 0 the computer's
//   +600C, +600D     its life (C0 full, below 0 out), and as drawn
//   +605D            its attacks are not tested while it is not 0
//   +60D4            what it is doing: 01 standing, crouching or landing, 02 walking or jumping, 04 attacking (08: a strong or
//                    special one), 20 guarding, 40 hit
//   +60D5            bit 3: its body is no longer pushed
//   +60D6            bits: 3 its attack is out, 0 it cannot be hit
//   +60F8            its attack's number, for its boxes (the table at 200074) and its kind (2000B4)
//   +6A13            FF once its HERO gauge is full; +6A16 the gauge (DF full), +6A18 as drawn, a step a frame after it (02D176)
// Projectiles: twelve blocks of 80 from 100E00: +28 nonzero while there, +2E 2, +40 its attack's number, +44 the hits it has
// left, +52 bit 0 whose it is (04DA26).
//   10B073           at the select screen, a bit a side as it chooses (046BA0 clears them)
//   10C102           the ground's height, in the fighters' own units (04D01E)
//   10C109           the round's clock (BCD); 10C120 not 0 while no round is fought; 10C121 the round; 10C148 as +605D, for both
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
    constexpr uint32_t kFighters = 0x100000, kFighterSpace = 0x100, kFighterRoutine = 0x02CF90, kNothing = 0x02CC76;
    constexpr uint32_t kProjectiles = 0x100E00, kProjectileSpace = 0x80, kProjectileCount = 12;
    constexpr uint32_t kChosen = 0x10B073, kGround = 0x10C102, kClock = 0x10C109, kNoRound = 0x10C120, kRound = 0x10C121, kNoAttacks = 0x10C148;
    constexpr uint32_t kStage = 0x10B005, kUserMode = 0x10FDAF;
    // In a fighter
    constexpr uint32_t kY = 0x00, kX = 0x02, kRoutine = 0x04, kPicture = 0x08, kFacing = 0x21, kScaleDown = 0x26, kScaleAcross = 0x27, kThere = 0x28;
    constexpr uint32_t kCharacter = 0x6004, kPerson = 0x600A, kComputer = 0x600B, kLife = 0x600C, kLifeShown = 0x600D, kUntested = 0x605D, kDoing = 0x60D4, kPushed = 0x60D5,
                       kFlags = 0x60D6, kAttack = 0x60F8, kHero = 0x6A13, kGauge = 0x6A16;
    constexpr int kGaugeFull = 0xDF;
    // In a projectile
    constexpr uint32_t kShotKind = 0x2E, kShotAttack = 0x40, kShotHits = 0x44, kShotSide = 0x52;
    // The program's tables: a picture's boxes, an attack's (through a pointer), and an attack's kind (5 hits no fighter)
    constexpr uint32_t kBodies = 0x242800, kAttacks = 0x200074, kKinds = 0x2000B4;
    // (the picture's left edge and the line y 0 is on, in pixels)
    constexpr float kLeft = 128, kBottom = 352;

    uint32_t At(int player) {
        return kFighters + kFighterSpace * static_cast<uint32_t>(player);
    }
    // The program as the 68000 sees it (the megabyte at 200000 its second: the game never changes it)
    uint8_t RomByte(const Board &b, uint32_t address) {
        const uint32_t at = address >= 0x200000 ? address - 0x100000 : address;
        return at < b.program.size() ? b.program[at] : 0;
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
        return routine == kFighterRoutine || routine == kNothing;
    }
    bool Fighting(const Board &b) {
        return fight::Byte(b, kUserMode) == 2 && fight::Byte(b, kRound) != 0 && fight::Byte(b, kNoRound) == 0 &&
               InRound(b, 0) && InRound(b, 1) && fight::GameRunning(b, At(0));
    }

    // One of the game's boxes (00AC80): its top down from the object's y, its height, its near edge ahead of the object's x and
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
    // (a body's, four bytes of 256 units each)
    void AddBody(std::vector<HitBox> &out, const Board &b, uint32_t at, HitBox::Kind kind, int owner, uint32_t box) {
        auto edge = [&](uint32_t n) { return 256 * static_cast<int8_t>(RomByte(b, box + n)); };
        Add(out, b, at, kind, owner, edge(0), 256 * RomByte(b, box + 1), edge(2), 256 * RomByte(b, box + 3));
    }
    void AddAttack(std::vector<HitBox> &out, const Board &b, uint32_t at, HitBox::Kind kind, int owner, int attack) {
        uint32_t box = RomLong(b, RomLong(b, kAttacks) + 4u * static_cast<uint32_t>(attack));
        for (int n = 0; n < 8 && RomWord(b, box); n++, box += 8) {
            Add(out, b, at, kind, owner, RomWord(b, box), RomWord(b, box + 2) & 0xFFFF, RomWord(b, box + 4), RomWord(b, box + 6) & 0xFFFF);
        }
    }
    // (04C9E0: a table of up to 32 pages of 128 words)
    int AttackKind(const Board &b, int attack) {
        const uint32_t page = RomLong(b, RomLong(b, kKinds) + 4u * (static_cast<uint32_t>(attack) >> 7 & 0x1F));
        return RomWord(b, page + 2u * (static_cast<uint32_t>(attack) & 0x7F));
    }

    void Boxes(const Board &b, std::vector<HitBox> &out) {
        // (the bodies push while neither has bit 3 of +60D5: 04D160)
        const bool pushing = !((fight::Byte(b, At(0) + kPushed) | fight::Byte(b, At(1) + kPushed)) & 0x08);
        for (int p = 0; p < 2; p++) {
            const uint32_t at = At(p);
            if (!fight::Byte(b, at + kThere)) {
                continue;
            }
            const uint32_t boxes = RomLong(b, kBodies + static_cast<uint32_t>(fight::Word(b, at + kPicture) & 0xFFFF));
            const uint8_t flags = fight::Byte(b, at + kFlags);
            // (the first is about all the others: an attack that meets it is tested against each of those: 00B020)
            if (!(flags & 0x01) && RomByte(b, boxes)) {
                if (!RomByte(b, boxes + 4)) {
                    AddBody(out, b, at, HitBox::Hurt, p, boxes);
                }
                for (uint32_t n = 1; n < 16 && RomByte(b, boxes + 4 * n); n++) {
                    AddBody(out, b, at, HitBox::Hurt, p, boxes + 4 * n);
                }
            }
            // (what pushes is the box before them: 00B2EC with -1)
            if (pushing && RomByte(b, boxes - 4)) {
                AddBody(out, b, at, HitBox::Push, p, boxes - 4);
            }
            const int attack = fight::Word(b, at + kAttack) & 0xFFFF;
            if ((flags & 0x08) && !fight::Byte(b, at + kUntested) && !fight::Byte(b, kNoAttacks) && AttackKind(b, attack) != 5) {
                AddAttack(out, b, at, HitBox::Attack, p, attack);
            }
        }
        for (uint32_t n = 0; n < kProjectileCount; n++) {
            const uint32_t at = kProjectiles + kProjectileSpace * n;
            if (fight::Byte(b, at + kThere) && fight::Word(b, at + kShotKind) == 2 && fight::Byte(b, at + kShotHits)) {
                AddAttack(out, b, at, HitBox::ShotAttack, fight::Byte(b, at + kShotSide) & 1, fight::Word(b, at + kShotAttack) & 0xFFFF);
            }
        }
    }

    const model::Description &Model() {
        static const model::Description d = [] {
            fight::AdkModel k;
            k.actions = 0x05D52C;
            k.pictures = 0x262800;
            k.fighters = 19;
            k.firsts = 0x02D100;
            k.extra = 0x015552;
            k.cycles = 0x065BFA;
            k.falls = 0x06472C;
            k.drawnAs = 188;
            k.kinds = 0x059C84;
            k.controls = 0x059B84;
            k.step = 0x015650;
            k.fighter = kFighterRoutine;
            k.nothing = kNothing;
            k.shadows[0] = 0x100200;
            k.shadows[1] = 0x100280;
            k.shadow = 0x011906;
            k.faces = {300, 301, 302, 303};
            model::Description m = fight::AdkDescription(k);
            m.characters = {"Kim Dragon", "Hanzou", "Muscle Power", "J. Carn", "Janne", "Rasputin", "Fuuma", "Brocken", "Shura", "Ryoko",
                            "Captain Kidd", "Mudman", "Erick", "Johnny Maximum", "Jack", "Ryofu", "Zeus", "Neo Dio", "Son Goku"};
            // (by the places they show; the numbers between them are of screens that are no stage)
            static constexpr uint8_t kStages[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 14, 16, 17};
            m.stages = {"Volcano", "Jungle", "Ice field", "Cave", "Pyramids", "Old street at night", "Mountain teahouse", "Railway station",
                        "Submarine dock", "Shibuya", "Castle hall with lions", "Red wasteland", "Purple mist", "Castle hall",
                        "Red wasteland with a dinosaur"};
            // (each side's fighter, once it has chosen one; the stage, once the game has chosen it: 1F before)
            m.choose = [](Board &b, int character, int stage) {
                if ((fight::Byte(b, kChosen) & 3) != 3) {
                    return;
                }
                fight::SetByte(b, At(0) + kCharacter, static_cast<uint8_t>(character + 1));
                fight::SetByte(b, At(1) + kCharacter, character == 1 ? 7 : 2);
                if (fight::Byte(b, kStage) < 0x1F) {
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
        // (its How to play, then the character select, shown 2750 frames after both players joined, nothing pressed)
        f.selectAfterJoin = 2830;
        f.selectClock = 0x10B077;
        f.selectClockFirst = 1;
        f.chosen = [](const Board &b, int p) { return (fight::Byte(b, kChosen) >> p & 1) != 0; };
        f.round = [](const Board &b) { return static_cast<int>(fight::Byte(b, kRound)); };
        f.screenX = [](const Board &b, int p) { return (fight::Word(b, At(p) + kX) & 0xFFFF) / 128 - static_cast<int>(kLeft); };
        f.airborne = [](const Board &b, int p) { return (fight::Word(b, At(p) + kY) & 0xFFFF) > (fight::Word(b, kGround) & 0xFFFF); };
        f.facingRight = [](const Board &b, int p) { return !(fight::Byte(b, At(p) + kFacing) & 0x80); };
        f.life = [](const Board &b, int p) {
            const int life = fight::Byte(b, At(p) + kLife);
            return life > 0xC0 ? 0 : life;
        };
        f.setLife = [](Board &b, int p, int life) {
            fight::SetByte(b, At(p) + kLife, static_cast<uint8_t>(life));
            fight::SetByte(b, At(p) + kLifeShown, static_cast<uint8_t>(life));
        };
        f.lifeFull = 0xC0;
        // (the HERO gauge: filled, the game draws it up to there and marks it full itself: 02D176)
        f.fillPower = [](Board &b, int p) {
            if (!fight::Byte(b, At(p) + kHero) && fight::Word(b, At(p) + kGauge) < kGaugeFull) {
                fight::SetWord(b, At(p) + kGauge, kGaugeFull);
            }
        };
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
        // (as the game has a new player join: 0466CC)
        f.givenToPerson = [](Board &b, int p) {
            fight::SetByte(b, At(p) + kComputer, 0);
            fight::SetByte(b, At(p) + kPerson, 0xFF);
        };
        f.model = &Model();
        // The characters' colours: all on the board all the time, the same on both sides: two for each fighter, by the button
        static const colours::Description colours = colours::Standing<whp::kColourParts,
            [](uint8_t palette, [[maybe_unused]] int set) { return static_cast<uint8_t>(palette + (palette < 0x40 ? set : 0)); },
            [](uint8_t palette) { return 0x001000 + 32u * palette; }>({"A", "D"});
        f.colours = &colours;
        static const guest::Stages stages = [] {
            guest::Stages t = fight::AdkStages<0x10821A, 64, 384, 0x016A90, 0x016B00, 0xC0>();
            // (one stage is further left in its map than the others)
            t.camera = [](const Board &b, guest::Camera &c) {
                const int left = fight::Byte(b, kStage) == 14 ? -160 : 64;
                c = {fight::Word(b, 0x10821A), left, left + 320, 0};
            };
            t.tunes = {0x04, 0x06, 0x07, 0x09, 0x0C, 0x0D, 0x0E, 0x20, 0x21, 0x24, 0x25, 0x32};
            return t;
        }();
        f.stages = &stages;
        f.boxes = Boxes;
        f.boxKinds = 1u << HitBox::Hurt | 1u << HitBox::Attack | 1u << HitBox::Push | 1u << HitBox::ShotAttack;
        // (where the game tests them: projectiles, then the fighters' attacks)
        f.strip.fixedFrom = 300; // (the portraits)
        f.stageAtPicture = true;
        f.stageColumns = fight::AdkStage<0x10821A, 64, 384>;
        f.start = [](Board &) {
            static bool added = false;
            if (!added) {
                added = true;
                AddHook(0x04D144, "wide walls", fight::AdkWalls<0x10C104, 0x5400, 0xCC00, 0x10821A, 64, 384>);
                AddHook(0x04CE14, "boxes tested", fight::BoxesTested);
            }
        };
        return f;
    }
} // namespace

const Game &ThisGame() {
    static const Game game = [] {
        Game g = fight::MakeGame(Facts());
        g.soundtrack = {Soundtrack::Driver::Adk, 0x68AA, 0, 0, 0, 0xFF, 0};
        g.songs = GameSongs();
        return g;
    }();
    return game;
}

} // namespace neogecomp
