// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// Art of Fighting: its facts for the training mode (runtime/fight.h).
//
// Each address here was found in the game's own 68000 code by the routine that uses it, and checked in its RAM as it plays.
//
// Work RAM base (a5) is 108000.
//   108402           the rounds of the match decided so far (a word); 108405 the most a match has (0 before a fight)
//   108406           the round's clock: seconds in BCD, then ticks from 3C
//   108420           the sides a person plays (bit 0, bit 1); 108421 what runs: bits 0-3 0 a fight, 1 How to play, 2 the
//                    select screen; bit 4 two players
//   109280, 109380   the fighters: 04 x in the stage, 0C height off the ground, 30 (a byte) what it is doing, 42 (a
//                    word) its character, 50 its flags (bit 15 hit), 4C life; and for each side at 1094A2 (and 1095A2) an
//                    eighth of the round's full life, 1094A4 (a byte) its spirit
//   109000..109F00   player 1's objects, a block of 100 each, 10A000..10AF00 player 2's, 10B000..10EF00 the projectiles: 00
//                    (a word) its routine's number, 0 none; 02 whose it is (bit 4 player 1, bit 5 player 2); 47 bit 0 facing
//                    left (each side's first is its fighter's body); 58 what it can hit, 59 what can hit it, 5A its
//                    box on (0 none, bit 7 hit already), 60 and 62 its left and right, 66 and 64 its bottom and top (the
//                    stage's x; heights from the ground)
//   109784, 109788   the camera's x and y; 10978E the picture's shake; 1097D0 the zoom (100 full size)
//   109EC5, 109EC7   1 once each side's character is chosen at the select screen
#include "colour_parts.h"
#include "../../../runtime/fight.h"
#include "../../../runtime/edges_wide.h"
#include "../../../runtime/aof_guest.h"
#include "../../../runtime/aof_model.h"
#include "../../../runtime/native68k.h"
#include "songs.h"

namespace neogecomp {

namespace {
    constexpr uint32_t kRounds = 0x108402, kMostRounds = 0x108405, kClock = 0x108406, kPersons = 0x108420, kRunning = 0x108421;
    constexpr uint32_t kFighters = 0x109280, kSide = 0x100;
    constexpr uint32_t kEighth = 0x1094A2, kSpirit = 0x1094A4, kChosen = 0x109EC5, kUserMode = 0x10FDAF;
    constexpr uint32_t kObjects = 0x109000, kObjectSize = 0x100, kObjectCount = 0x60, kProjectiles = 0x20;
    constexpr uint32_t kCameraX = 0x109784, kCameraY = 0x109788, kShake = 0x10978E, kZoom = 0x1097D0;
    // In a fighter's block, and an object's
    constexpr uint32_t kX = 0x04, kY = 0x08, kHeight = 0x0C, kDoing = 0x30, kCharacter = 0x42, kFacing = 0x47, kLife = 0x4C, kFlags = 0x50;
    constexpr uint32_t kOwner = 0x02, kHits = 0x58, kHitBy = 0x59, kBoxOn = 0x5A, kLeft = 0x60, kRight = 0x62, kTop = 0x64, kBottom = 0x66;
    constexpr int kLines = 240; // (where its heights count from: 16 lines under the picture)

    uint32_t Fighter(int player) {
        return kFighters + kSide * static_cast<uint32_t>(player);
    }
    uint32_t Body(int player) {
        return kObjects + 0x1000 * static_cast<uint32_t>(player);
    }
    bool Fighting(const Board &b) {
        return fight::Byte(b, kUserMode) == 2 && (fight::Byte(b, kRunning) & 0x0F) == 0 && fight::Byte(b, kMostRounds) != 0 &&
               fight::Word(b, Fighter(0)) != 0 && fight::Word(b, Fighter(1)) != 0;
    }

    void Boxes(const Board &b, std::vector<HitBox> &out) {
        const int ground = kLines - (fight::Word(b, Fighter(0) + kY) - fight::Word(b, kCameraY) - fight::Word(b, kShake));
        const int cam = fight::Word(b, kCameraX);
        for (uint32_t n = 0; n < kObjectCount; n++) {
            const uint32_t at = kObjects + kObjectSize * n;
            const uint8_t on = fight::Byte(b, at + kBoxOn), hits = fight::Byte(b, at + kHits), by = fight::Byte(b, at + kHitBy);
            if (fight::Word(b, at) <= 0 || !on || (on & 0x80) || !((hits | by) & 3)) {
                continue;
            }
            // (010C58 tries each of player 1's against each of player 2's, and both against the projectiles: +58 of the one
            // and +59 of the other share a bit. A body's are 2 and 1, an attack's 1 and 2)
            HitBox box{static_cast<float>(fight::Word(b, at + kLeft) - cam), static_cast<float>(ground - fight::Word(b, at + kTop)),
                       static_cast<float>(fight::Word(b, at + kRight) - cam), static_cast<float>(ground - fight::Word(b, at + kBottom)),
                       !(hits & 1) ? HitBox::Hurt : n >= kProjectiles ? HitBox::ShotAttack : HitBox::Attack};
            box.owner = (fight::Byte(b, at + kOwner) & 0x20) != 0;
            out.push_back(box);
        }
    }

    // --- the model viewer (runtime/aof_model.h) ---
    // The states whose routines (at 01250A) do nothing (012654) and wait for an animation to be over (012666); a piece's
    // routine by its number (006D5E): D the shadow's, 1 an `rts`
    constexpr uint32_t kAnimations = 0x26000; // (the table whose address is at FC)
    uint32_t AnimationAt(const Board &b, uint32_t number) {
        return fight::aof_model::ProgramLong(b, kAnimations + 4 * number) & 0xFFFFFF;
    }
    // Each character has 40 numbers from 80 on, and its data is together; a few numbers more are of it, among another's or
    // after them all, and some of its own are filled up with an empty one (0275DE) or are another's
    std::vector<uint32_t> Numbers(const Board &b, int character) {
        constexpr uint32_t kFirst = 0x80, kEach = 0x40, kAll = 0x34A, kEmpty = 0x0275DE, kEnd = 0x0389E6;
        constexpr uint32_t kUncoloured = 0x174; // (and the one after: Todo's, of a palette the match does not fill)
        constexpr uint32_t kBroken = 0x204; // (its pictures' data is another's list of frames: the game would crash on it)
        const uint32_t own = kFirst + kEach * static_cast<uint32_t>(character);
        // (Todo's second is before his first)
        const auto begins = [&](uint32_t first) { return std::min(AnimationAt(b, first), AnimationAt(b, first + 1)); };
        const uint32_t from = begins(own), to = character < 9 ? begins(own + kEach) : kEnd;
        std::vector<uint32_t> list;
        for (uint32_t n = own; n < own + kEach; n++) {
            const uint32_t at = AnimationAt(b, n);
            if (at != kEmpty && n != kBroken && ((at >= from && at < to) || at >= kEnd)) {
                list.push_back(n);
            }
        }
        for (uint32_t n = 1; n < kAll; n++) {
            const uint32_t at = AnimationAt(b, n);
            if (n != kUncoloured && n != kUncoloured + 1 && (n < own || n >= own + kEach) && at >= from && at < to) {
                list.push_back(n);
            }
        }
        return list;
    }
    fight::AofModel Animations() {
        fight::AofModel m;
        m.number = 0x4A, m.time = 0x45, m.speed = 0x46, m.frame = 0x48, m.flags = 0x49, m.facing = 0x47;
        m.x = kX, m.height = kHeight, m.speeds = 0x14;
        m.state = kDoing;
        m.still = 0x14, m.waits = 0x17;
        m.shadow = 0x400, m.portrait = 0x700;
        m.leftSet = m.carries = true;
        m.boxOn = kBoxOn, m.boxTop = kTop;
        m.shadowDrawn = 0x0D, m.nothing = 0x01;
        m.cameraX = kCameraX, m.zoom = kZoom, m.zooming = 0x1097B0;
        m.numbers = Numbers;
        return m;
    }
    const model::Description &Model() {
        static const model::Description description = [] {
            model::Description m = fight::AofDescription(Animations());
            m.characters = {"Ryo", "Robert", "Todo", "Jack", "Lee", "King", "Micky", "John", "Mr. Big", "Mr. Karate"};
            // (from Todo's on: Ryo and Robert have none of their own)
            m.stages = {"Todo: garden", "Jack: bar", "Lee: Chinatown", "King: restaurant", "Micky: alley", "John: air base",
                        "Mr. Big: factory", "Mr. Karate: dojo"};
            // (the match is on the stage of the one of the two characters whose number is higher, taken as it leaves the
            // select screen: both are the stage's until then. A moment later the characters' pictures are made)
            m.choose = [](Board &b, int character, int stage) {
                const uint8_t running = fight::Byte(b, kRunning);
                const bool begun = (running & 0x0F) == 0 && ((running & 0x80) || fight::Word(b, kClock) != 0);
                fight::SetWord(b, Fighter(0) + kCharacter, static_cast<uint16_t>(begun ? character : stage + 2));
                fight::SetWord(b, Fighter(1) + kCharacter, static_cast<uint16_t>(stage + 2));
            };
            m.ready = [](const Board &b) { return Fighting(b) && fight::Word(b, kClock) != 0x603C; };
            // (6 or 16 palettes a character: Ryo's from 80, Robert's from 90, Todo's from A0, and so on; D0 a shadow's, those
            // after it flames' and sparks')
            m.kind = [](uint8_t palette) {
                return palette >= 0x80 && palette < 0xE0 && palette != 0xD0 ? NeoVideo::Parts::Model : NeoVideo::Parts::Stage;
            };
            m.largeLift = 72;
            m.anchor = [](const Board &b, int &x, int &y) {
                x = fight::Word(b, Fighter(0) + kX) - fight::Word(b, kCameraX);
                y = kLines - (fight::Word(b, Fighter(0) + kY) - fight::Word(b, kCameraY) - fight::Word(b, kShake));
            };
            return m;
        }();
        return description;
    }

    fight::Facts Facts() {
        fight::Facts f;
        f.model = &Model();
        // The characters' colours: all on the board all the time, 16 for Ryo and Robert and 6 for the others: the first
        // three, and three more for the second of two alike
        static const colours::Description colours = colours::Standing<aof::kColourParts,
            [](uint8_t palette, [[maybe_unused]] int set) { return static_cast<uint8_t>(palette + (set && palette < 0xD0 && (palette < 0xA0 ? palette & 15 : (palette - 0xA0) % 6) < 3 ? 3 : 0)); },
            [](uint8_t palette) { return 0x046000 + 32u * palette; }>({"First", "Second"});
        f.colours = &colours;
        static const guest::Stages stages = [] {
            guest::Stages t = fight::AofStages<0x04, 0x109784, 0x109788, 0x1097D0, 48>();
            t.tunes = {0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x28};
            return t;
        }();
        f.stages = &stages;
        f.fighting = Fighting;
        f.selectClock = 0x109EB4;
        f.selectAfterJoin = 60; // (player 2 comes in during the How to play, which gives way to the select screen)
        f.selecting = [](const Board &b) { return fight::Byte(b, kUserMode) == 2 && (fight::Byte(b, kRunning) & 0x0F) == 2; };
        f.chosen = [](const Board &b, int p) { return fight::Byte(b, kChosen + 2 * static_cast<uint32_t>(p)) != 0; };
        f.round = [](const Board &b) { return fight::Word(b, kRounds) + 1; };
        f.screenX = [](const Board &b, int p) { return (fight::Word(b, Fighter(p) + kX) - fight::Word(b, kCameraX)) * fight::Word(b, kZoom) / 256; };
        f.airborne = [](const Board &b, int p) { return fight::Word(b, Fighter(p) + kHeight) > 0; };
        f.facingRight = [](const Board &b, int p) { return (fight::Byte(b, Body(p) + kFacing) & 1) == 0; };
        f.life = [](const Board &b, int p) { return std::max(0, fight::Word(b, Fighter(p) + kLife)); };
        f.setLife = [](Board &b, int p, int life) { fight::SetWord(b, Fighter(p) + kLife, static_cast<uint16_t>(life)); };
        f.lifeFull = 0x80; // (two players'; against the computer a match may begin with less)
        f.fillPower = [](Board &b, int p) {
            const uint32_t side = kSide * static_cast<uint32_t>(p);
            fight::SetByte(b, kSpirit + side, static_cast<uint8_t>(8 * fight::Byte(b, kEighth + side)));
        };
        f.clockValue = [](const Board &b) { return fight::Word(b, kClock) & 0xFFFF; };
        f.holdClock = [](Board &b) { fight::SetWord(b, kClock, 0x603C); };
        f.act = [](const Board &b, int p) {
            const uint32_t at = Fighter(p);
            const uint8_t doing = fight::Byte(b, at + kDoing);
            // (0E standing, 01 and 02 walking, 04 a jump, 0A 05 0B crouching; 0F a guard; 06 and 07 a hit, 12 thrown, 1B up again)
            if (doing == 0x0F) {
                return fight::Act::Guard;
            }
            if (doing == 0x06 || doing == 0x07 || doing == 0x12 || doing == 0x1B || (fight::Byte(b, at + kFlags) & 0x80)) {
                return fight::Act::Hit;
            }
            const bool free = doing == 0x0E || doing == 0x01 || doing == 0x02 || doing == 0x04 || doing == 0x05 || doing == 0x0A || doing == 0x0B;
            return free ? fight::Act::Free : fight::Act::Busy;
        };
        f.givenToPerson = [](Board &b, int p) { fight::SetByte(b, kPersons, static_cast<uint8_t>(fight::Byte(b, kPersons) | 1 << p)); };
        f.boxes = Boxes;
        f.boxKinds = 1u << HitBox::Hurt | 1u << HitBox::Attack | 1u << HitBox::ShotAttack;
        f.zoom = [](const Board &b, fight::Facts::Zoom &z) {
            const int zoom = fight::Word(b, kZoom);
            if (zoom <= 0 || zoom == 0x100) {
                return false;
            }
            z.scale = static_cast<float>(zoom) / 256.0f;
            z.x = 0;
            z.y = kLines;
            return true;
        };
        f.strip = {1, 48, 333}; // (the portraits)
        f.start = [](Board &) {
            static bool added = false;
            if (!added) {
                added = true;
                AddHook(0x0096A4, "wide walls", fight::WideWalls<0x1097C0, 0x1097D0, 768>);
                AddHook(0x010C4E, "boxes tested", fight::BoxesTested);
            }
        };
        return f;
    }
} // namespace

const Game &ThisGame() {
    static const Game game = [] {
        Game g = fight::MakeGame(Facts());
        g.soundtrack = {Soundtrack::Driver::SnkTable, 0x565C, 0x00, 0, 0, 0x20, 0x0A};
        // (the driver takes the byte after each of these as a voice's or a sound's number or a setting, not as music)
        g.soundtrack.paramCmds = 1u << 0x0E | 1u << 0x14 | 1u << 0x15 | 1u << 0x18 | 1u << 0x19 | 1u << 0x1A | 1u << 0x1B;
        g.songs = GameSongs();
        return g;
    }();
    return game;
}

} // namespace neogecomp
