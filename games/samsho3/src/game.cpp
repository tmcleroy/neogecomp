// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// Samurai Shodown III: Blades of Blood: its facts for the training mode (runtime/fight.h). WORK IN PROGRESS, NOT COMPILED
//
// Samurai Shodown IV (games/samsho4) grew out of this game: the same objects, their fields moved. Each address here was
// found in this game's own 68000 code by the routine that uses it, and checked in its RAM as it plays.
#include "../../../runtime/fight.h"
#include "../../../runtime/native68k.h"
#include "../../../runtime/samsho_guest.h"
#include "../../../runtime/samsho_model.h"
#include "songs.h"

#include <algorithm>

namespace neogecomp {

namespace {
    constexpr uint32_t kRoundOn = 0x10849C, kPeople = 0x10846E; // (FF for a side a person plays)
    constexpr uint32_t kPeopleSeen = 0x1081C0; // (the same as the match began (0115A4): one more since is a challenger)
    // (the objects: 128 blocks of 100 from 100000, each run by the routine in its first long; 0121EC ends the one that runs it)
    constexpr uint32_t kObjectSpace = 0x100, kEndObject = 0x0121EC;
    constexpr uint32_t kBlocks = 0x108474;
    constexpr uint32_t kClock = 0x10849E, kRoundsDecided = 0x1084A1;
    constexpr uint32_t kInfo1 = 0x108542, kInfoStride = 0x100;
    constexpr uint32_t kCameraLeft = 0x10906A, kCameraY = 0x10906E;
    constexpr uint32_t kZoomX = 0x109080, kZoomY = 0x109082, kZoomCentre = 0x109084;
    constexpr uint32_t kBoxObjCount = 0x10B582, kBoxObjList = 0x10B584;
    constexpr uint32_t kUserMode = 0x10FDAF;
    constexpr uint32_t kBoxTestHook = 0x01746A;
    // In a fighter / projectile object block
    constexpr uint32_t kFlagsF = 0x0F, kTag = 0x10, kSide = 0x1C, kChar = 0x1E, kState = 0x20;
    constexpr uint32_t kX = 0x24, kHeight = 0x28, kDepth = 0x2C, kScaleX = 0x30, kScaleY = 0x32;
    constexpr uint32_t kBoxCount = 0x72, kBoxPtr = 0x74, kOwnerInfo = 0xBE;
    constexpr uint32_t kNoAttacks = 0x0C, kNoHits = 0x0E, kLanded = 0x84;
    // In a player info block (108412 / 108612)
    constexpr uint32_t kCtrlFlags = 0x0B;
    constexpr uint32_t kLife = 0x30, kRageLeft = 0x0C, kRage = 0x3A, kStateFlags = 0x59, kDamage = 0x42;
    // Each character's rage time (021FDC: a word each, times 256)
    constexpr uint32_t kRageTimes = 0x03276A;

    uint32_t Long(const Board &b, uint32_t address) {
        return static_cast<uint32_t>(fight::Word(b, address) & 0xFFFF) << 16 |
               static_cast<uint32_t>(fight::Word(b, address + 2) & 0xFFFF);
    }
    void SetLong(Board &b, uint32_t address, uint32_t value) {
        fight::SetWord(b, address, static_cast<uint16_t>(value >> 16));
        fight::SetWord(b, address + 2, static_cast<uint16_t>(value));
    }
    bool InRam(uint32_t address) {
        return address >= 0x100000 && address < 0x10F000;
    }
    uint32_t Block(const Board &b, int player) {
        return Long(b, kBlocks + 4u * static_cast<uint32_t>(player));
    }
    uint32_t Info(int player) {
        return kInfo1 + kInfoStride * static_cast<uint32_t>(player);
    }
    uint8_t RomByte(const Board &b, uint32_t address) {
        return address < b.program.size() ? b.program[address] : 0;
    }
    bool IsFighterTag(const Board &b, uint32_t at) {
        return Long(b, at + kTag) == 0x46494748u && Long(b, at + kTag + 4) == 0x54455220u; // "FIGHTER "
    }

    // The select screens' object, "SEL DIR ", while they are shown: the choices made so far, its word +0A, a bit for each side
    // as it has made each (4 and 8 the character, 40 and 80 the technique, 400 and 800 the level); -1 without it
    int Choices(const Board &b) {
        for (uint32_t at = 0x100200; at < 0x108000; at += kObjectSpace) {
            if (Long(b, at + kTag) == 0x53454C20u && Long(b, at + kTag + 4) == 0x44495220u) {
                return fight::Word(b, at + 0x0A) & 0xFFFF;
            }
        }
        return -1;
    }

    bool Fighting(const Board &b) {
        if (fight::Byte(b, kUserMode) != 2 || fight::Byte(b, kRoundOn) == 0) {
            return false;
        }
        for (int p = 0; p < 2; p++) {
            const uint32_t at = Block(b, p);
            if (!InRam(at) || !fight::GameRunning(b, at) || !IsFighterTag(b, at)) {
                return false;
            }
        }
        return true;
    }

    void AddBox(std::vector<HitBox> &out, HitBox::Kind kind, int owner, int x0, int y0, int x1, int y1) {
        if (x0 > x1) {
            std::swap(x0, x1);
        }
        if (y0 > y1) {
            std::swap(y0, y1);
        }
        if (x0 == x1 || y0 == y1) {
            return;
        }
        HitBox box{static_cast<float>(x0), static_cast<float>(y0), static_cast<float>(x1), static_cast<float>(y1), kind};
        box.owner = static_cast<uint8_t>(owner);
        out.push_back(box);
    }

    // Boxes as the game tests them (01746A): the objects listed for it (01743E: fighters and projectiles), each with up to
    // seven boxes of six bytes in the banked program, their places at full size (the zoom is Facts::zoom's)
    void Boxes(const Board &b, std::vector<HitBox> &out) {
        const uint32_t p1 = Block(b, 0), p2 = Block(b, 1);
        const int camLeft = fight::Word(b, kCameraLeft);
        const int camY = fight::Word(b, kCameraY);
        const int count = std::min<int>(fight::Word(b, kBoxObjCount) & 0xFFFF, 128);
        const int total = count > 0 ? count : 2;
        for (int i = 0; i < total; i++) {
            const uint32_t at =
                count > 0 ? (0x100000u + (static_cast<uint32_t>(fight::Word(b, kBoxObjList + 2u * i)) & 0xFFFFu)) : (i == 0 ? p1 : p2);
            if (!InRam(at)) {
                continue;
            }
            // (the stage's own things that a slash can cut are listed too: no fighter's)
            if (fight::Word(b, at + kSide) & 0x40) {
                continue;
            }
            const int nBoxes = fight::Word(b, at + kBoxCount) & 7;
            if (!nBoxes) {
                continue;
            }
            const uint32_t ptr = Long(b, at + kBoxPtr);
            uint32_t romAt = ptr;
            if (ptr >= 0x200000u) {
                romAt = 0x100000u + (ptr & 0xFFFFFu); // (the test chooses the first bank for itself: 017478)
            }
            if (romAt + static_cast<uint32_t>(nBoxes) * 6u > b.program.size()) {
                continue;
            }
            const bool isFighter = (at == p1 || at == p2);
            // (the attack test's own conditions, 01746A on: an object's attacks are out until one lands (+84 bit 0,
            // cleared for its next hit), not while +0C has 10 or 20; and neither its attacks nor its body while +0E has 40)
            const bool untouched = (fight::Byte(b, at + kNoHits) & 0x40) != 0;
            const bool attacks = !untouched && !(fight::Byte(b, at + kLanded) & 1) && !(fight::Byte(b, at + kNoAttacks) & 0x30);
            const int owner = at == p1 ? 0 : at == p2 ? 1 : ((fight::Word(b, at + kOwnerInfo) & 0xFFFF) == (kInfo1 & 0xFFFF) ? 0 : 1);
            const uint8_t flags = fight::Byte(b, at + kFlagsF);
            const bool flipX = (flags & 2) != 0;
            const bool flipY = (flags & 4) != 0;
            const int sx = fight::Byte(b, at + kScaleX) + 1;
            const int sy = fight::Byte(b, at + kScaleY) + 1;
            const int ox = fight::Word(b, at + kX) - camLeft;
            const int oy = 240 - ((fight::Word(b, at + kDepth) >> 1) + fight::Word(b, at + kHeight) - camY);

            for (int n = 0; n < nBoxes; n++) {
                const uint32_t e = romAt + static_cast<uint32_t>(n) * 6u;
                const uint8_t id = RomByte(b, e);
                // (as 017588 to 017730 sort them: 0 pushes, 01 to 0C a body, 10 and up an attack, 80 the two swords' clash)
                const int type = id & 0x7F;
                HitBox::Kind kind;
                if (id == 0) {
                    kind = HitBox::Push;
                } else if (type >= 0x10) {
                    if (!attacks) {
                        continue;
                    }
                    kind = isFighter ? HitBox::Attack : HitBox::ShotAttack;
                } else if (type > 0 && type < 0x0D) {
                    if (fight::Byte(b, at + kNoHits) & 0x80) {
                        continue;
                    }
                    kind = HitBox::Hurt;
                } else {
                    continue;
                }
                int b2 = static_cast<int8_t>(RomByte(b, e + 2));
                int b3 = static_cast<int8_t>(RomByte(b, e + 3));
                int b4 = static_cast<int8_t>(RomByte(b, e + 4));
                int b5 = static_cast<int8_t>(RomByte(b, e + 5));
                int lx = flipX ? -b3 : b2;
                int rx = flipX ? -b2 : b3;
                int by = flipY ? -b5 : b4;
                int ty = flipY ? -b4 : b5;
                lx = (lx * 4 * sx) >> 8;
                rx = (rx * 4 * sx) >> 8;
                by = (by * 4 * sy) >> 8;
                ty = (ty * 4 * sy) >> 8;
                AddBox(out, kind, owner, ox + lx, oy - ty, ox + rx, oy - by);
            }
        }
    }

    // The stage is 40 columns, 640 pixels; some go round, twice over, and the camera from -320 to 960 (the scroll task's
    // own flag, 016A90)
    constexpr uint32_t kGoesRound = 0x1005B0;
    int StageLeft(const Board &b) { return fight::Word(b, kGoesRound) ? -320 : 0; }
    int StageRight(const Board &b) { return fight::Word(b, kGoesRound) ? 960 : 640; }

    // D1: the picture's edge in the stage, as the camera and the fighters are held to it
    template<bool right> bool Wall(M68K &c) {
        const auto &b = static_cast<Board &>(c.bus);
        if (fight::WideArena(b)) {
            const int margin = NeoVideo::kMargin * 256 / (fight::Byte(b, kZoomX) + 1), edge = static_cast<int16_t>(c.d[1]);
            const int out = right ? std::clamp(StageRight(b) - edge, 0, margin) : -std::clamp(edge - StageLeft(b), 0, margin);
            c.d[1] = (c.d[1] & 0xFFFF0000u) | ((c.d[1] + out) & 0xFFFF);
        }
        return false;
    }

    // An object's columns past the board's edges (the blossoms hanging before the stage) are given no height as the frame's
    // sprites are listed (016212: D5 the sprite's place in VRAM over its X, D0 its height and Y, D7 one less than its columns,
    // A3 their zoom), their tiles in VRAM all the same: noted here, nothing changed. Two frames' lists, as the one shown is
    // behind the one made.
    struct Column {
        int sprite, x, yRows, zoom;
        bool shown;
    };
    std::vector<Column> g_columns[2];
    bool NewColumns(M68K &) {
        std::swap(g_columns[0], g_columns[1]);
        g_columns[0].clear();
        return false;
    }
    bool NoteColumns(M68K &c) {
        const auto &b = static_cast<Board &>(c.bus);
        if (b.video.widePicture.empty()) {
            return false;
        }
        const int sprite = static_cast<int>(c.d[5] >> 16) - 0x8400, count = static_cast<int>(c.d[7] & 63) + 1;
        int x = static_cast<int16_t>(c.d[5]);
        for (int i = 0; i < count && sprite > 40 && sprite + i <= 380; ++i) {
            const int zoom = fight::Word(b, c.a[3] + static_cast<uint32_t>(i) * 2) & 0xFFFF;
            g_columns[0].push_back({sprite + i, x, static_cast<int>(c.d[0] & 0xFFFF), zoom, x >= 0 && x < 320});
            x += (zoom >> 8 & 15) + 1;
        }
        return false;
    }
    void ColumnsBeyond(NeoVideo &video) {
        const auto &v = video.s.vram;
        // The list that is shown: the one more of whose columns are where VRAM has them
        const auto fits = [&](const std::vector<Column> &list) {
            int score = 0;
            for (const Column &c : list) {
                if (c.shown && !(v[0x8200 + c.sprite] & 64)) {
                    score += v[0x8400 + c.sprite] >> 7 == c.x && v[0x8200 + c.sprite] == c.yRows ? 1 : -1;
                }
            }
            return score;
        };
        auto list = fits(g_columns[1]) >= fits(g_columns[0]) ? g_columns[1] : g_columns[0];
        std::stable_sort(list.begin(), list.end(), [](const Column &p, const Column &q) { return p.sprite < q.sprite; });
        for (const Column &c : list) {
            if (!c.shown && c.x > -NeoVideo::kMargin * 2 - 16 && c.x < 320 + NeoVideo::kMargin * 2) {
                video.layers.push_back({c.sprite, 1, c.x, (512 - (c.yRows >> 7)) & 511, c.yRows & 63, ((c.zoom >> 8 & 15) + 1) * 16, c.zoom & 255});
            }
        }
    }

    void StageColumns(Board &b) {
        auto &video = b.video;
        const auto &v = video.s.vram;
        // (behind some stages a low plane that goes round, 30 columns of sprites before the stage's own)
        // (told by the sprites themselves: the object that draws it takes whichever block is free)
        int before = 0;
        for (int n = 1; n <= 30; ++n) {
            const int rows = v[0x8200 + n] & 63;
            before = !(v[0x8200 + n] & 64) && rows && rows < 14 ? 30 : before;
        }
        for (int n = 1; n <= before; ++n) {
            const int pos = v[0x8200 + n];
            if ((pos & 64) || !(pos & 63)) {
                continue;
            }
            const int x = ((v[0x8400 + n] >> 7) + 128) % 512 - 128, scale = (v[0x8000 + n] & 255) + 1;
            for (int i = -2; i <= 2; ++i) {
                video.layers.push_back({1, before, x - (n - 1) * scale / 16 + i * before * scale / 16, (512 - (pos >> 7)) & 511, pos & 63, scale, scale - 1, true});
            }
            break;
        }
        for (int n = before + 1; n <= before + 40; ++n) {
            const int pos = v[0x8200 + n], rows = pos & 63;
            if (rows < 14 || (pos & 64)) {
                continue;
            }
            const int x = ((v[0x8400 + n] >> 7) + 128) % 512 - 128;
            const int scale = (v[0x8000 + n] & 255) + 1, width = 40 * scale / 16;
            const int origin = x - (n - 1 - before) * scale / 16;
            const bool round = StageLeft(b) < 0;
            for (int i = round ? -2 : 0; i <= (round ? 2 : 0); ++i) {
                video.layers.push_back({before + 1, 40, origin + i * width, (512 - (pos >> 7)) & 511, rows, scale, scale - 1, round});
            }
            // (as the game places a fighter: 014546)
            auto shown = [&](int at) {
                return at + ((fight::Word(b, kZoomCentre) - at) * (256 - scale) >> 8) - fight::Word(b, kCameraLeft);
            };
            const int left = shown(StageLeft(b)), right = shown(StageRight(b));
            if (right - left >= NeoVideo::kWideWidth) {
                video.viewLeft = std::clamp(-NeoVideo::kMargin, left, right - NeoVideo::kWideWidth);
            }
            break;
        }
        ColumnsBeyond(video);
    }

    // The test of an object's picture against the edges, moved out by the margins (D0, in the stage)
    template<int margins> bool Seen(M68K &c) {
        const auto &b = static_cast<Board &>(c.bus);
        if (fight::WideShown(b)) {
            c.d[0] += margins * (NeoVideo::kMargin * 256 / (fight::Byte(b, kZoomX) + 1));
        }
        return false;
    }

    // --- The model viewer (runtime/samsho_model.h) ---
    // (129D8 finds an animation by 89F06, its list 0 at 98000; 1352E goes past a frame's movement by 13590)
    const model::Description &Model() {
        static const model::Description d = [] {
            fight::SamshoModel k;
            k.third = true;
            k.words = 0x089F06;
            k.places = 0x098000;
            k.movements = 0x013590;
            k.numbers = 0x40F;
            k.stand = 0x0271D0;
            k.shadow = 0x06F3DE;
            k.otherShadows = 0x23;
            k.step = 0x0030B4;
            k.nothing = 0x012262;
            k.blocks = kBlocks;
            k.characters = 0x108470;
            k.characterBits = 0x0F;
            k.chosen = [](const Board &b) { return Choices(b) < 0 || (Choices(b) & 0x0C) == 0x0C; };
            k.people = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 13}; // (12 has a stance and no more)
            k.stage = 0x109068;
            k.cameraLeft = kCameraLeft;
            k.cameraY = kCameraY;
            k.clock = kClock;
            k.clockFull = 0x9900;
            return fight::SamshoDescription(
                k,
                {"Haohmaru", "Nakoruru", "Rimururu", "Hanzo", "Galford", "Kyoshiro", "Ukyo", "Genjuro", "Basara", "Shizumaru", "Gaira",
                 "Amakusa", "Zankuro"},
                {"Cherry trees", "Red maples", "Snow", "Rocks", "Waterfall", "Theatre", "Lake", "Village", "Ruined house", "Bamboo",
                 "Temple steps", "Standing stones", "Dojo", "Temple of statues", "Temple of statues, burning"});
        }();
        return d;
    }

    fight::Facts Facts() {
        fight::Facts f;
        // (its How to play, then the character select, shown 820 frames after both players joined, nothing pressed)
        f.selectAfterJoin = 830;
        f.fighting = Fighting;
        f.selecting = [](const Board &b) { return Choices(b) >= 0; };
        f.selectClock = 0x107BCA;
        f.chosen = [](const Board &b, int p) { return (Choices(b) & 0x04 << p) != 0; };
        // (then each side's technique, Slash or Bust, and its level, both sides at once)
        f.laterBegun = [](const Board &b) { return (Choices(b) & 0x0C) == 0x0C; };
        f.laterChosen = [](const Board &b, int p) {
            const int made = Choices(b);
            return (made & ((made & 0xC0) == 0xC0 ? 0x400 : 0x40) << p) != 0;
        };
        // (the rounds decided so far: 1 in the first)
        f.round = [](const Board &b) { return static_cast<int>(fight::Byte(b, kRoundsDecided)) + 1; };
        f.screenX = [](const Board &b, int p) {
            return fight::Word(b, Block(b, p) + kX) - fight::Word(b, kCameraLeft);
        };
        f.airborne = [](const Board &b, int p) {
            return fight::Word(b, Block(b, p) + kHeight) > 0;
        };
        f.facingRight = [](const Board &b, int p) {
            return (fight::Byte(b, Block(b, p) + kFlagsF) & 2) == 0;
        };
        f.life = [](const Board &b, int p) {
            const uint32_t info = Info(p);
            return std::max(0, fight::Word(b, info + kLife) + fight::Word(b, info + kDamage));
        };
        f.setLife = [](Board &b, int p, int life) {
            const uint32_t info = Info(p);
            const uint16_t v = static_cast<uint16_t>(std::clamp(life, 0, 0x80));
            fight::SetWord(b, info + kLife, v);
            fight::SetWord(b, info + kDamage, 0);
        };
        f.lifeFull = 0x80;
        f.fillPower = [](Board &b, int p) {
            const uint32_t info = Info(p);
            fight::SetWord(b, info + kRage, 0x4000);
            // (the rage under way kept from running out : it would end for a frame and begin again)
            if (Long(b, info + kRageLeft) != 0) {
                const uint32_t entry = kRageTimes + 2u * static_cast<uint32_t>(fight::Word(b, Block(b, p) + kChar) & 0x0F);
                const uint32_t full = static_cast<uint32_t>(RomByte(b, entry) << 8 | RomByte(b, entry + 1)) << 8;
                fight::SetWord(b, info + kRageLeft, static_cast<uint16_t>(full >> 16));
                fight::SetWord(b, info + kRageLeft + 2, static_cast<uint16_t>(full));
            }
        };
        f.clockValue = [](const Board &b) {
            return fight::Word(b, kClock) & 0xFFFF;
        };
        f.holdClock = [](Board &b) {
            const int clk = fight::Word(b, kClock) & 0xFFFF;
            if (clk > 0 && clk < 0x6000) {
                fight::SetWord(b, kClock, 0x6000);
            }
        };
        f.act = [](const Board &b, int p) {
            const uint32_t at = Block(b, p);
            const uint8_t cls = fight::Byte(b, at + kState);
            const uint8_t st = fight::Byte(b, at + kState + 1);
            if (cls == 3) {
                // (three each, by the slash's weight: guarded standing 0C, crouching 0F, in the air 12)
                return (st >= 0x0C && st <= 0x14) ? fight::Act::Guard : fight::Act::Hit;
            }
            if (cls == 5) {
                return fight::Act::Hit;
            }
            // (the state's flags, which the game takes from its table as the state begins (023A76): of the class 0 states,
            // those the fighter may act from have one of the low three bits (standing, walking, running, crouching, the
            // guard held before an attack comes, jumping, landing); the recoil of an attacker whose slash was guarded
            // (1E) and the win and intro poses have none)
            if (cls == 0 && (fight::Byte(b, Info(p) + kStateFlags) & 7)) {
                return fight::Act::Free;
            }
            return fight::Act::Busy;
        };
        // (a side the computer plays has an object of its own, "ENE COM " (023E24), that writes the side's controls; it is
        // ended as the game ends an object, the side marked a person's, and the fighter and its "COMMAND " object made a
        // person's: the computer's bit of their side word (4 and 8) changed for the person's (1 and 2), and the flag made
        // of it (021F44) cleared)
        f.givenToPerson = [](Board &b, int p) {
            const uint16_t person = static_cast<uint16_t>(1u << p), computer = static_cast<uint16_t>(4u << p);
            for (uint32_t at = 0x100000; at < 0x108000; at += kObjectSpace) {
                const uint32_t name = Long(b, at + kTag), more = Long(b, at + kTag + 4);
                const uint16_t side = static_cast<uint16_t>(fight::Word(b, at + kSide));
                if (name == 0x454E4520u && more == 0x434F4D20u && side == computer) { // "ENE COM "
                    SetLong(b, at, kEndObject);
                } else if (((name == 0x46494748u && more == 0x54455220u) || (name == 0x434F4D4Du && more == 0x414E4420u)) &&
                           side == computer) { // "FIGHTER ", "COMMAND "
                    fight::SetWord(b, at + kSide, person);
                }
            }
            fight::SetByte(b, kPeople + static_cast<uint32_t>(p), 0xFF);
            fight::SetByte(b, kPeopleSeen + static_cast<uint32_t>(p), 0xFF);
            const uint32_t info = Info(p);
            fight::SetByte(b, info + kCtrlFlags, static_cast<uint8_t>(fight::Byte(b, info + kCtrlFlags) & ~0x10u));
        };
        f.boxes = Boxes;
        f.boxKinds = 1u << HitBox::Hurt | 1u << HitBox::Attack | 1u << HitBox::Push | 1u << HitBox::ShotAttack;
        f.zoom = [](const Board &b, fight::Facts::Zoom &z) {
            const int zx = fight::Byte(b, kZoomX);
            const int zy = fight::Byte(b, kZoomY);
            if (zx == 0xFF && zy == 0xFF) {
                return false;
            }
            z.scale = static_cast<float>(zx + 1) / 256.0f;
            z.scaleY = static_cast<float>(zy + 1) / 256.0f;
            // (about a place in the stage, not the middle of the screen: 01610A)
            z.x = static_cast<float>(fight::Word(b, kZoomCentre) - fight::Word(b, kCameraLeft));
            z.y = 208.0f;
            return true;
        };
        f.stageColumns = StageColumns;
        f.start = [](Board &) {
            static bool added = false;
            if (!added) {
                added = true;
                // The camera is pulled to keep each fighter inside the picture, and each is stopped at its edges: the same
                // two sums at every place
                AddHook(0x016ACE, "wide left wall", Wall<false>);
                AddHook(0x016B16, "wide left wall", Wall<false>);
                AddHook(0x02948A, "wide left wall", Wall<false>);
                AddHook(0x0294FC, "wide left wall", Wall<false>);
                AddHook(0x016AEE, "wide right wall", Wall<true>);
                AddHook(0x016B36, "wide right wall", Wall<true>);
                AddHook(0x0294BE, "wide right wall", Wall<true>);
                AddHook(0x029530, "wide right wall", Wall<true>);
                // An object's picture is left out once it is past the board's edges, D0 its near and then its far side
                AddHook(0x013C6C, "wide picture, left", Seen<1>);
                AddHook(0x013C7E, "wide picture, right", Seen<-2>);
                AddHook(0x013C92, "wide picture, right", Seen<-1>);
                AddHook(0x013CA4, "wide picture, left", Seen<2>);
                AddHook(0x01601E, "wide columns, a new list", NewColumns);
                AddHook(0x016212, "wide columns", NoteColumns);
                AddHook(kBoxTestHook, "boxes tested", fight::BoxesTested);
            }
        };
        f.model = &Model();
        // (the characters' colours: a technique's, then its other ones, which B chooses)
        static const colours::Description colours = fight::SamshoColours<Model>(0x201000, {"Slash", "Slash 2", "Bust", "Bust 2"});
        f.colours = &colours;
        static const guest::Stages stages = [] {
            guest::Stages s = fight::SamshoStages<kBlocks, kCameraLeft, kCameraY, kZoomX, kX, true>();
            // (as the camera moves out the stage shrinks around a place of its own: 014546)
            s.camera = [](const Board &b, guest::Camera &c) {
                const int scale = fight::Byte(b, kZoomX) + 1, left = StageLeft(b), right = StageRight(b) - 320;
                const int middle = (160 + fight::Word(b, kCameraLeft)) * 256 - fight::Word(b, kZoomCentre) * (256 - scale);
                c = {std::clamp(middle / scale - 160, left, right), left, right, std::max(0, fight::Word(b, kCameraY))};
            };
            s.tunes = {0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x28, 0x29, 0x2A, 0x2B, 0x2D, 0x2E, 0x2F};
            return s;
        }();
        f.stages = &stages;
        return f;
    }
} // namespace

const Game &ThisGame() {
    static const Game game = [] {
        Game g = fight::MakeGame(Facts());
        g.soundtrack = {Soundtrack::Driver::SnkTable, 0x60F7, 0x00, 0, 0, 0x20, 0x0A};
        // (the driver takes the byte after each of these as a voice's or a sound's number or a setting, not as music)
        g.soundtrack.paramCmds = 1u << 0x0E | 1u << 0x15 | 1u << 0x18 | 1u << 0x19 | 1u << 0x1A | 1u << 0x1B | 1u << 0x1C | 1u << 0x1D | 1u << 0x1E;
        g.soundtrack.noopCmd = 0x41; // (the table's first of type 0)
        g.soundtrack.twoParamCmds = 1u << 0x14; // (a bank's command and its voice: 0C21; 15 takes the voice alone: 0C8F)
        g.songs = GameSongs();
        return g;
    }();
    return game;
}

} // namespace neogecomp
