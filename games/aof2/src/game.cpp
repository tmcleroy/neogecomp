// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// Art of Fighting 2: its facts for the training mode (runtime/fight.h).
//
// Each address here was found in the game's own 68000 code by the routine that uses it, and checked in its RAM as it plays.
//
// Work RAM base (a5) is 108000.
//   108402           the rounds of the match decided so far (a word); 108405 the most a match has (0 before a fight)
//   108406           the round's clock: seconds in BCD, then ticks from 3C
//   108421           what runs: bits 0-3 0 a fight, 1 How to play, 2 the select screen; bit 4 two players
//   1090E0, 1091E0   who plays each side: 60 a person, 01 the computer
//   109280, 109380   the fighters: 10 x in the stage, 18 height off the ground, 40 (a byte) what it is doing, 60 its
//                    flags (bit 14 hit or guarding), 6C life; and for each side at 1094A2 (and 1095A2)
//                    an eighth of the round's full life, 1094A4 its spirit
//   109000..109F00   player 1's objects, a block of 100 each, 10A000..10AF00 player 2's: 00 (a word) its routine's number, 0
//                    none; 5E bit 0 facing right (each side's first is its fighter's body); 6A what
//                    it can hit, 6B what can hit it, 70 its box on (0 none, bit 7 hit already), 76 and 78 its left and
//                    right, 7C and 7A its bottom and top (the stage's x; heights from the ground)
//   109790, 109794   the camera's x and y; 10979A and 1097B4 the picture's shakes; 1097E4 the zoom (100 full size)
//   109EBE, 109FBE   1 once each side's character is chosen at the select screen (00C7F4)
#include "../../../runtime/fight.h"
#include "../../../runtime/edges_wide.h"
#include "../../../runtime/samsho_wide.h"
#include "../../../runtime/aof_guest.h"
#include "../../../runtime/aof_model.h"
#include "../../../runtime/native68k.h"
#include "colour_parts.h"
#include "songs.h"

namespace neogecomp {

namespace {
    constexpr uint32_t kRounds = 0x108402, kMostRounds = 0x108405, kClock = 0x108406, kRunning = 0x108421;
    constexpr uint32_t kPlayedBy = 0x1090E0, kFighters = 0x109280, kSide = 0x100;
    constexpr uint32_t kEighth = 0x1094A2, kSpirit = 0x1094A4, kChosen = 0x109EBE, kUserMode = 0x10FDAF;
    constexpr uint32_t kObjects[2] = {0x109000, 0x10A000}, kObjectSize = 0x100, kObjectCount = 16;
    constexpr uint32_t kCameraX = 0x109790, kCameraY = 0x109794, kShakeY = 0x10979A, kShake = 0x1097B4, kZoom = 0x1097E4;
    // In a fighter's block, and an object's
    constexpr uint32_t kX = 0x10, kY = 0x14, kHeight = 0x18, kDoing = 0x40, kFacing = 0x5E, kFlags = 0x60, kCharacter = 0x62, kLife = 0x6C;
    constexpr uint32_t kHits = 0x6A, kHitBy = 0x6B, kBoxOn = 0x70, kLeft = 0x76, kRight = 0x78, kTop = 0x7A, kBottom = 0x7C;
    constexpr int kLines = 240; // (where its heights count from: 16 lines under the picture)

    uint32_t Fighter(int player) {
        return kFighters + kSide * static_cast<uint32_t>(player);
    }
    bool Fighting(const Board &b) {
        return fight::Byte(b, kUserMode) == 2 && (fight::Byte(b, kRunning) & 0x0F) == 0 && fight::Byte(b, kMostRounds) != 0 &&
               fight::Word(b, Fighter(0)) != 0 && fight::Word(b, Fighter(1)) != 0;
    }

    void Boxes(const Board &b, std::vector<HitBox> &out) {
        const int ground = kLines - (fight::Word(b, Fighter(0) + kY) - fight::Word(b, kCameraY) - fight::Word(b, kShakeY) - fight::Word(b, kShake));
        for (int p = 0; p < 2; p++) {
            for (uint32_t n = 0; n < kObjectCount; n++) {
                const uint32_t at = kObjects[p] + kObjectSize * n;
                const uint8_t on = fight::Byte(b, at + kBoxOn), hits = fight::Byte(b, at + kHits), by = fight::Byte(b, at + kHitBy);
                if (fight::Word(b, at) <= 0 || !on || (on & 0x80)) {
                    continue;
                }
                // (F6B52 tries each of player 1's against each of player 2's: +6A of the one and +6B of the other share a
                // bit. A body's +6A is F0 or E0, an attack's +6B 30; the low bits are the other way about)
                const bool attack = (hits & 0x0F) != 0, body = (by & 0x0F) != 0;
                if (!attack && !body) {
                    continue;
                }
                const int cam = fight::Word(b, kCameraX);
                HitBox box{static_cast<float>(fight::Word(b, at + kLeft) - cam), static_cast<float>(ground - fight::Word(b, at + kTop)),
                           static_cast<float>(fight::Word(b, at + kRight) - cam), static_cast<float>(ground - fight::Word(b, at + kBottom)),
                           body ? HitBox::Hurt : n >= 9 ? HitBox::ShotAttack : HitBox::Attack};
                box.owner = static_cast<uint8_t>(p);
                out.push_back(box);
            }
        }
    }

    // --- the model viewer (runtime/aof_model.h) ---
    // The states whose routines (at 01B70E) do nothing (01B83E) and wait for an animation to be over (01B850); a piece's
    // routine by its number (009348): D a shadow's, 4 none, 12, 16 and 1A what is thrown. A character's number is one more than here
    fight::AofModel Animations() {
        fight::AofModel m;
        m.number = 0x54, m.time = 0x56, m.speed = 0x58, m.frame = 0x5A, m.flags = 0x5F, m.facing = 0x5E, m.request = 0x42, m.moves = 0x5B;
        m.x = kX, m.height = kHeight, m.speeds = 0x20;
        m.fine = true;
        m.state = kDoing, m.over = 0xA69;
        m.still = 0x09, m.waits = 0x1A;
        m.shadow = 0x500;
        m.boxOn = kBoxOn, m.boxTop = kTop;
        m.shadowDrawn = 0x0D, m.nothing = 0x04;
        m.thrown = {0x12, 0x16, 0x1A};
        m.cameraX = kCameraX, m.zoom = kZoom, m.zooming = 0x1097C0;
        // (80 numbers each, one character after another)
        m.numbers = [](const Board &, int character) {
            std::vector<uint32_t> list;
            for (uint32_t n = 0; n < 0x80; n++) {
                list.push_back(0x100u + 0x80u * static_cast<uint32_t>(character) + n);
            }
            return list;
        };
        return m;
    }
    const model::Description &Model() {
        static const model::Description description = [] {
            model::Description m = fight::AofDescription(Animations());
            m.characters = {"Ryo", "Robert", "Eiji", "Jack", "Lee", "King", "Mickey", "John", "Mr. Big", "Takuma", "Yuri", "Temjin", "Geese"};
            m.stages = {"Ryo: stable", "Robert: mansion", "Eiji: airport", "Jack: bar", "Lee: tram street", "King: fairground", "Mickey: boxing gym",
                        "John: hangar", "Mr. Big: garage", "Takuma: dojo", "Yuri: gym", "Temjin: docks", "Geese: office"};
            // (the characters as the select screen leaves them: the match is on player 2's stage)
            m.choose = [](Board &b, int character, int stage) {
                fight::SetWord(b, Fighter(0) + kCharacter, static_cast<uint16_t>(character + 1));
                fight::SetWord(b, Fighter(1) + kCharacter, static_cast<uint16_t>(stage + 1));
            };
            m.ready = [](const Board &b) { return Fighting(b) && fight::Word(b, kClock) != 0x603C; };
            m.kind = [](uint8_t palette) {
                return palette >= 0x80 && palette < 0x90 ? NeoVideo::Parts::Model : NeoVideo::Parts::Stage;
            };
            m.largeLift = 72;
            m.anchor = [](const Board &b, int &x, int &y) {
                x = fight::Word(b, Fighter(0) + kX) - fight::Word(b, kCameraX);
                y = kLines - (fight::Word(b, Fighter(0) + kY) - fight::Word(b, kCameraY) - fight::Word(b, kShakeY) - fight::Word(b, kShake));
            };
            return m;
        }();
        return description;
    }

    fight::Facts Facts() {
        fight::Facts f;
        f.model = &Model();
        // The characters' colours: a set is sixteen palettes, to 80 on for player 1 and 90 on for player 2, its second eight for the
        // second of two alike. Fifteen colours a palette, a byte each for red, green and blue (twice the board's) and three
        // bytes unused; A064 says where each character's are, with A and with D, in triplets from 68000 on
        static const colours::Description colours = [] {
            colours::Description c;
            c.sets = {"A", "A, second", "D", "D, second"};
            c.palette = [](const Board &b, int character, int set, int row, uint16_t out[]) {
                const auto byte = [&](uint32_t at) -> int { return at < b.program.size() ? b.program[at] : 0; };
                const uint32_t place = 0xA064 + 4 * static_cast<uint32_t>(character) + 2 * static_cast<uint32_t>(set >> 1);
                const uint32_t first = static_cast<uint32_t>(byte(place) << 8 | byte(place + 1));
                uint32_t at = 0x068000 + 3 * (first + 16 * static_cast<uint32_t>(8 * (set & 1) + row));
                if (at + 48 > b.program.size()) {
                    return false;
                }
                out[0] = 0;
                for (int i = 1; i < 16; i++) {
                    at += 3;
                    out[i] = colours::Word(byte(at) / 2, byte(at + 1) / 2, byte(at + 2) / 2);
                }
                return true;
            };
            c.who = [](const Board &b, int side, int, int &character) {
                character = fight::Word(b, Fighter(side) + kCharacter) - 1;
                return character >= 0 && character < static_cast<int>(Model().characters.size());
            };
            c.places = 2;
            c.placeSize = 8;
            c.rows = 0xFF;
            c.firstPalette[0] = 0x80;
            c.firstPalette[1] = 0x90;
            c.parts = [](const Board &b, int character) { return colours::PartsOf(aof2::kColourParts, 0xFF, b, character); };
            return c;
        }();
        f.colours = &colours;
        static const guest::Stages stages = [] {
            guest::Stages t = fight::AofStages<0x10, 0x109790, 0x109794, 0x1097E4, 56>();
            // (the shadows have the stage's first palette; the planes are before them)
            t.scenery = [](int sprite, uint8_t palette) { return (palette < 0x80 && !(palette == 0x20 && sprite >= 129)) || palette == 0xF2; };
            t.fighter = [](int sprite, uint8_t palette) { return (palette >= 0x80 && palette != 0xF2) || (palette == 0x20 && sprite >= 129); };
            t.tunes = {0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x28, 0x30, 0x31, 0x50, 0x51, 0x52};
            return t;
        }();
        f.stages = &stages;
        f.fighting = Fighting;
        f.selectAfterJoin = 75; // (player 2 comes in only as the How to play ends, and the select screen follows)
        f.selecting = [](const Board &b) { return fight::Byte(b, kUserMode) == 2 && (fight::Byte(b, kRunning) & 0x0F) == 2; };
        f.selectClock = 0x109EC4;
        f.chosen = [](const Board &b, int p) { return fight::Byte(b, kChosen + kSide * static_cast<uint32_t>(p)) != 0; };
        f.round = [](const Board &b) { return fight::Word(b, kRounds) + 1; };
        f.screenX = [](const Board &b, int p) { return (fight::Word(b, Fighter(p) + kX) - fight::Word(b, kCameraX)) * fight::Word(b, kZoom) / 256; };
        f.airborne = [](const Board &b, int p) { return fight::Word(b, Fighter(p) + kHeight) > 0; };
        f.facingRight = [](const Board &b, int p) { return (fight::Byte(b, kObjects[p] + kFacing) & 1) != 0; };
        f.life = [](const Board &b, int p) { return std::max(0, fight::Word(b, Fighter(p) + kLife)); };
        f.setLife = [](Board &b, int p, int life) { fight::SetWord(b, Fighter(p) + kLife, static_cast<uint16_t>(life)); };
        f.lifeFull = 0x80; // (two players'; against the computer a match may begin with less)
        f.fillPower = [](Board &b, int p) {
            const uint32_t side = kSide * static_cast<uint32_t>(p);
            fight::SetWord(b, kSpirit + side, static_cast<uint16_t>(8 * fight::Byte(b, kEighth + side)));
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
            if (doing == 0x06 || doing == 0x07 || doing == 0x12 || doing == 0x1B || (fight::Byte(b, at + kFlags) & 0x40)) {
                return fight::Act::Hit;
            }
            const bool free = doing == 0x0E || doing == 0x01 || doing == 0x02 || doing == 0x04 || doing == 0x05 || doing == 0x0A || doing == 0x0B;
            return free ? fight::Act::Free : fight::Act::Busy;
        };
        f.givenToPerson = [](Board &b, int p) { fight::SetByte(b, kPlayedBy + kSide * static_cast<uint32_t>(p), 0x60); };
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
        f.stageColumns = [](Board &b) {
            // Two planes of 48 columns: the back's from sprite 1, and the floor's from the first free after what stands before
            // the back, which differs by stage: its chain is as far along as the camera is
            auto &video = b.video;
            const auto &v = video.s.vram;
            fight::ViewOn(video, fight::WholePlane<1, 48>(video));
            for (int n = 49; n + 20 < 381; ++n) {
                const int pos = v[0x8200 + n], scale = (v[0x8000 + n] & 255) + 1;
                if ((pos & 127) != 32 || !(v[0x8201 + n] & 64) || !(v[0x8213 + n] & 64)) {
                    continue;
                }
                const int x = ((v[0x8400 + n] >> 7) + 128) % 512 - 128, camera = fight::Word(b, kCameraX) * scale / 256;
                const int first = n - ((x + camera) * 16 + scale / 2) / scale, left = x - (n - first) * scale / 16;
                if (first >= 49 && first + 48 <= 381) {
                    video.layers.push_back({first, 48, left, (512 - (pos >> 7)) & 511, 32, scale, scale - 1});
                    fight::ViewOn(video, {left, 48 * scale / 16});
                }
                break;
            }
        };
        f.start = [](Board &) {
            static bool added = false;
            if (!added) {
                added = true;
                AddHook(0x00B38C, "wide walls", fight::WideWalls<0x1097F0, 0x1097E4, 768>);
                // What stands in the stage has its columns past the picture's sides taken off (D1 its left, D6 its columns, +B0
                // its size, of 256): not on the wider one, where all of it can be told from the other side's (512 pixels round)
                AddHook(0x005672, "wide sprites", [](M68K &c) {
                    const auto &b = static_cast<Board &>(c.bus);
                    if (!fight::WideShown(b)) {
                        return false;
                    }
                    const int size = fight::Word(b, 0x1080B0), left = static_cast<int16_t>(c.d[1]), from = b.video.viewLeft;
                    const int right = left + static_cast<int>(c.d[6] & 0xFF) * 16 * (size ? size : 256) / 256;
                    if (right <= from || left >= from + NeoVideo::kWideWidth || right > from + 512 || left < from + NeoVideo::kWideWidth - 512) {
                        return false;
                    }
                    c.pc = 0x005690;
                    return true;
                });
                AddHook(0x0F6B48, "boxes tested", fight::BoxesTested);
            }
        };
        return f;
    }
} // namespace

const Game &ThisGame() {
    static const Game game = [] {
        Game g = fight::MakeGame(Facts());
        g.soundtrack = {Soundtrack::Driver::SnkTable, 0x6993, 0x00, 0, 0, 0x20, 0x0A};
        // (the driver takes the byte after each of these as a voice's or a sound's number or a setting, not as music)
        g.soundtrack.paramCmds = 1u << 0x0E | 1u << 0x14 | 1u << 0x15 | 1u << 0x18 | 1u << 0x19 | 1u << 0x1A | 1u << 0x1B | 1u << 0x1C;
        g.songs = GameSongs();
        return g;
    }();
    return game;
}

} // namespace neogecomp
