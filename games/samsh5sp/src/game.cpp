// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// Samurai Shodown V Special: its facts for the training mode (runtime/fight.h).
//
// Where Samurai Shodown V Special keeps its fighters, life, rage/sword/concentration gauges, camera/zoom, state and
// hitboxes: found in the game's memory and 68000 code (work/samsh5sp/program.lst). peon2's fbneo-training-mode
// (games/samsh5sp) gave initial pointers for health, rage/sword/time-slow gauges, clock and fighter blocks (no code
// taken); the box test (0301BE), 6-byte ROM-banked box format (0304CC/0307D2/0308E6), camera/zoom (004B9E/004C4A),
// select screen flags and who plays each side were found in the game's code and RAM dumps.
//
// Work RAM base (a5) is 108000:
//   108317           FF while a round is fought: set as the round's task begins (02EA20, its intro included), cleared as
//                    the round is decided (02ED66). (108311 looks like it, but drops to 0 for frames within a round)
//   108332, 108336   each fighter's object block (a long each; 0xFFFFFFFF outside a round, +0x10 = "FIGHTER ")
//   10836A           round clock word (high byte BCD seconds 60..00, low byte sub-second ticks 3C..00)
//   10836D           the rounds of the match decided so far (0 in the first; counted on at 010E10, cleared at 019480)
//   108414, 108624   each player's info block (stride 0x210): +06/+07 its controls, +0B bit 4 played by
//                    the computer, +14 display life, +30 life (0x7D full), +59 its state's flags (0450CE),
//                    +3A rage gauge word (0x4000 full), +0C the rage's time left (a long, from the table at 05D0D6 by
//                    character as the rage begins: 043C6C), +42 pending damage, +1E4 sword gauge (0x7800), +1EA time slow (0x7D00)
//   108320, 108321   each side a person's (FF), else the computer's or nobody's
//   108322, 108323   each side's character: FF at the select screen until the side has chosen (01B6C6, 01B774; player 2's
//                    at 01B7F2, 01B8A2)
//   108B50, 108B54   camera left X and camera Y offset
//   108B5C, 108B5E   zoom bytes (0xFF unzoomed; scale = (byte + 1) / 256 about x = 0, y = 208)
//   10923A, 10923C   active collidable objects list (count word, then 16-bit offsets into 100000; cleared at end of 0301BE)
#include "../../../runtime/fight.h"
#include "../../../runtime/native68k.h"
#include "../../../runtime/places.h"
#include "../../../runtime/samsho_guest.h"
#include "../../../runtime/samsho_model.h"
#include "../../../runtime/samsho_wide.h"
#include "songs.h"

#include <algorithm>

namespace neogecomp {

namespace {
    constexpr uint32_t kRoundOn = 0x108317, kPeople = 0x108320;
    // (the objects: 128 blocks of 100 from 100000; the routine that ends one, its first long)
    constexpr uint32_t kObjectSpace = 0x100, kEndObject = At(0x0122F8);
    constexpr uint32_t kBlocks = 0x108332;
    constexpr uint32_t kClock = 0x10836A, kRoundsDecided = 0x10836D;
    constexpr uint32_t kInfo1 = 0x108414, kInfoStride = 0x210;
    constexpr uint32_t kCharacters = 0x108322;
    constexpr uint32_t kCameraLeft = 0x108B50, kCameraY = 0x108B54;
    constexpr uint32_t kZoomX = 0x108B5C, kZoomY = 0x108B5E;
    constexpr uint32_t kBoxObjCount = 0x10923A, kBoxObjList = 0x10923C;
    constexpr uint32_t kUserMode = 0x10FDAF;
    constexpr uint32_t kBoxTestHook = At(0x0301BE);
    // In a fighter / projectile object block
    constexpr uint32_t kFlagsF = 0x0F, kTag = 0x10, kSide = 0x1C, kChar = 0x1E, kState = 0x20;
    constexpr uint32_t kX = 0x2E, kHeight = 0x32, kDepth = 0x36, kScaleX = 0x3A, kScaleY = 0x3C;
    constexpr uint32_t kBank = 0x4E, kBoxCount = 0x7C, kBoxPtr = 0x7E, kOwnerInfo = 0xBE;
    constexpr uint32_t kNoAttacks = 0x0C, kNoHits = 0x0E, kLanded = 0x8E;
    // In a player info block (108414 / 108624)
    constexpr uint32_t kCtrlFlags = 0x0B;
    constexpr uint32_t kLifeDisp = 0x14, kLife = 0x30, kRageLeft = 0x0C, kRage = 0x3A, kStateFlags = 0x59, kDamage = 0x42;
    constexpr uint32_t kSword = 0x1E4, kSwordMax = 0x1E6, kTimeSlow = 0x1EA;
    // Box type tables in fixed ROM: each type as the one testing (0304DA) and as the one tested against (030518), and
    // each character's own for types E0 on (0304FC)
    constexpr uint32_t kTypeTable = 0x0AEEE2, kTargetTable = 0x0AF2E2, kCharTypeTable = 0x0AF6E2;
    // Each character's rage time (043C6C: a word each, times 256)
    constexpr uint32_t kRageTimes = At(0x05D0D6);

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
    uint32_t RomLong(const Board &b, uint32_t address) {
        if (address + 3 >= b.program.size()) {
            return 0;
        }
        return static_cast<uint32_t>(b.program[address]) << 24 | static_cast<uint32_t>(b.program[address + 1]) << 16 |
               static_cast<uint32_t>(b.program[address + 2]) << 8 | static_cast<uint32_t>(b.program[address + 3]);
    }
    bool IsFighterTag(const Board &b, uint32_t at) {
        return Long(b, at + kTag) == 0x46494748u && Long(b, at + kTag + 4) == 0x54455220u; // "FIGHTER "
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

    // Boxes as the game tests them at 0301BE: iterates all active objects in 10923C (fighters and projectiles), reads
    // each object's 6-byte box list from banked ROM (03038E..030498), classifies by 0AEEE2/0AF6E2, and projects with
    // the unzoomed camera formula of 004B9E/004C4A (zoom is applied by Facts::zoom).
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
            const int nBoxes = fight::Word(b, at + kBoxCount) & 7;
            if (!nBoxes) {
                continue;
            }
            const uint32_t ptr = Long(b, at + kBoxPtr);
            uint32_t romAt = ptr;
            if (ptr >= 0x200000u) {
                const uint8_t bankSel = fight::Byte(b, at + kBank);
                const uint32_t bankNum = bankSel == 0 ? 1u : bankSel == 1 ? 2u : bankSel == 2 ? 3u : 4u;
                romAt = (bankNum + 1u) * 0x100000u + (ptr & 0xFFFFFu);
            }
            if (romAt + static_cast<uint32_t>(nBoxes) * 6u > b.program.size()) {
                continue;
            }
            const bool isFighter = (at == p1 || at == p2);
            // (the attack test's own conditions, 03056E to 030592: an object's attacks are out until one lands (+8E bit 0,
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
            const int oy = 208 - ((fight::Word(b, at + kDepth) >> 1) + fight::Word(b, at + kHeight) + camY);
            const uint32_t ch = static_cast<uint32_t>(fight::Word(b, at + kChar)) & 0x3Fu;

            for (int n = 0; n < nBoxes; n++) {
                const uint32_t e = romAt + static_cast<uint32_t>(n) * 6u;
                const uint8_t id = RomByte(b, e);
                uint32_t mask = RomLong(b, kTypeTable + 4u * id);
                if ((mask & 0xC0000000u) == 0xC0000000u) {
                    const uint32_t charTbl = RomLong(b, kCharTypeTable + 4u * ch);
                    mask = RomLong(b, charTbl + (mask & 0xFFFFu));
                }
                HitBox::Kind kind;
                const uint32_t top = mask & 0xC0000000u;
                if (top == 0x40000000u) {
                    // (what may hit it is in the other table, the box as the one tested against (030518): types 04 to 06
                    // have none, a body nothing can hit)
                    if (untouched || !(RomLong(b, kTargetTable + 4u * id) & 0x0FFFFFFFu)) {
                        continue;
                    }
                    kind = HitBox::Hurt;
                } else if (top == 0x80000000u) {
                    // (type 80's one bit, 20, is in no body's list: it meets only the other fighter's 80, the two swords
                    // drawn back at once, and is out through a slash's whole startup)
                    if (!attacks || !(mask & 0x0FFFFFDFu)) {
                        continue;
                    }
                    kind = isFighter ? HitBox::Attack : HitBox::ShotAttack;
                } else if (top == 0x00000000u && (mask & 0x0FFFFFFFu)) {
                    kind = HitBox::Push;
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

    // --- The model viewer (runtime/samsho_model.h) ---
    // (02DB0 finds an animation by 2F76, 040E2 goes past a frame's movement by 4142)
    const model::Description &Model() {
        static const model::Description d = [] {
            fight::SamshoModel k;
            k.places = 0x002F76;
            k.movements = 0x004142;
            k.blank = 0xD000;
            k.stages = {0, 1, 2, 3, 4, 5, 8, 9, 10, 11, 12, 13, 14, 18, 19}; // (the others have no picture, or part of one)
            k.stand = At(0x04A07A);
            k.shadow = At(0x02D594);
            k.step = At(0x015E84);
            k.nothing = At(0x01235C);
            k.shadowPalette = 0x30;
            k.blocks = kBlocks;
            k.characters = kCharacters;
            k.stage = 0x108B4C;
            k.cameraLeft = kCameraLeft;
            k.cameraY = kCameraY;
            k.cameraMiddle = 0x109998;
            k.clock = kClock;
            return fight::SamshoDescription(k, {"Haohmaru", "Nakoruru", "Rimururu", "Hanzo Hattori", "Galford", "Kyoshiro Senryo", "Ukyo Tachibana",
                                                "Genjuro Kibagami", "Basara", "Shizumaru Hisame", "Gaira Kafuin", "Shiro Tokisada Amakusa", "Jubei Yagyu",
                                                "Zankuro Minazuki", "Charlotte", "Tam Tam", "Kazuki Kazama", "Sogetsu Kazama", "Rasetsumaru", "Rera", "Enja",
                                                "Suija", "Yoshitora Tokugawa", "Liu Yunfei", "Mina Majikina", "Kusaregedo", "Gaoh Kyogoku Hinowanokami",
                                                "Mizuki Rashojin"},
                                            {"Shrine gates on the sea", "Shrine gates at night", "Bridge below the castle", "Bridge at sunset", "Dojo by day",
                                                "Dojo at night", "Rocks", "Hall of statues", "Castle ruins", "Castle room in winter", "Stone arch",
                                                "Red palace in the evening", "Swamp under a red sky", "Battlefield after the battle", "Golden shrine"});
        }();
        return d;
    }

    // The characters' colours: 32 palettes a set, 32 bytes each from D4000 on, told by number: each character's four are
    // words at 24FA (0246A loads player 1's to 80 on, 0249C player 2's to A0 on), by the button's number at 10832A
    const colours::Description &Colours() {
        static const colours::Description d = [] {
            constexpr uint32_t kPalettes = 0xD4000, kSets = 0x0024FA, kColour = 0x10832A;
            colours::Description c;
            c.sets = {"A", "B", "C", "D"};
            c.palette = [](const Board &b, int character, int set, int row, uint16_t out[]) {
                const uint32_t first = fight::samsho_model::RomWord(b, kSets + 8 * static_cast<uint32_t>(character) + 2 * static_cast<uint32_t>(set));
                return colours::InProgram(b, kPalettes + 32 * (first + static_cast<uint32_t>(row)), out);
            };
            c.loaded = [](const Board &b, int side, int &character, int &set) {
                character = fight::Byte(b, kCharacters + static_cast<uint32_t>(side));
                set = fight::Byte(b, kColour + static_cast<uint32_t>(side));
                return character < static_cast<int>(Model().characters.size()) && set < 4;
            };
            c.firstPalette[0] = 0x80;
            c.firstPalette[1] = 0xA0;
            c.rows = 0xFFFFFFFF;
            c.parts = [](const Board &b, int character) {
                return colours::PartsOf(Model(), Colours().rows, b, character, fight::samsho_model::CountTiles);
            };
            return c;
        }();
        return d;
    }

    fight::Facts Facts() {
        fight::Facts f;
        // (its How to play, then the character select, shown 2436 frames after both players joined, nothing pressed)
        f.selectAfterJoin = SelectAfterJoin(2440);
        f.fighting = Fighting;
        f.selectClock = 0x1003C6;
        f.chosen = [](const Board &b, int p) {
            return fight::Byte(b, kCharacters + static_cast<uint32_t>(p)) != 0xFF;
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
            const uint16_t v = static_cast<uint16_t>(std::clamp(life, 0, 0x7D));
            fight::SetWord(b, info + kLife, v);
            fight::SetWord(b, info + kLifeDisp, v);
            fight::SetWord(b, info + kDamage, 0);
        };
        f.lifeFull = 0x7D;
        f.fillPower = [](Board &b, int p) {
            const uint32_t info = Info(p);
            fight::SetWord(b, info + kRage, 0x4000);
            // (the rage under way kept from running out (043C5A): it would end for a frame and begin again)
            if (Long(b, info + kRageLeft) != 0) {
                const uint32_t entry = kRageTimes + 2u * static_cast<uint32_t>(fight::Word(b, Block(b, p) + kChar) & 0x3F);
                const uint32_t full = static_cast<uint32_t>(RomByte(b, entry) << 8 | RomByte(b, entry + 1)) << 8;
                fight::SetWord(b, info + kRageLeft, static_cast<uint16_t>(full >> 16));
                fight::SetWord(b, info + kRageLeft + 2, static_cast<uint16_t>(full));
            }
            const uint16_t swordMax = static_cast<uint16_t>(fight::Word(b, info + kSwordMax) & 0xFFFF);
            fight::SetWord(b, info + kSword, swordMax ? swordMax : 0x7800);
            fight::SetWord(b, info + kTimeSlow, 0x7D00);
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
                return (st >= 0x0D && st <= 0x12) ? fight::Act::Guard : fight::Act::Hit;
            }
            if (cls == 5) {
                return fight::Act::Hit;
            }
            // (the state's flags, which the game takes from its table as the state begins (0450CE): of the class 0 states,
            // those the fighter may act from have one of the low three bits (standing, walking, running, crouching, the
            // guard held before an attack comes, jumping); the recoil of an attacker whose slash was guarded, 1D to 20,
            // and the win and intro poses have none)
            if (cls == 0 && (fight::Byte(b, Info(p) + kStateFlags) & 7)) {
                return fight::Act::Free;
            }
            return fight::Act::Busy;
        };
        // (a side the computer plays has an object of its own, "ENE COM ", that writes the side's controls; it is ended as
        // the game ends an object, the side marked a person's (0025FA makes the next round's fighter by it, and 00F17E
        // reads the side's own controls), and the fighter and its "COMMAND " object made a person's: the computer's bit
        // of their side word (4 and 8) changed for the person's (1 and 2), and the flag made of it (043BCE) cleared)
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
            z.x = 0.0f;
            z.y = 208.0f;
            return true;
        };
        f.stageColumns = fight::SamshoStage<40, true>;
        f.start = [](Board &) {
            static bool added = false;
            if (!added) {
                added = true;
                AddHook(At(0x04D2C0), "wide left wall", fight::SamshoWall<kZoomX, false>);
                AddHook(At(0x04D2CE), "wide right wall", fight::SamshoWall<kZoomX, true>);
                AddHook(kBoxTestHook, "boxes tested", fight::BoxesTested);
            }
        };
        f.model = &Model();
        f.colours = &Colours();
        static const guest::Stages stages = [] {
            guest::Stages s = fight::SamshoStages<kBlocks, kCameraLeft, kCameraY, kZoomX>();
            s.tunes = {0x2B, 0x2C, 0x2D, 0x2E, 0x2F, 0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39, 0x41, 0x42, 0x43};
            return s;
        }();
        f.stages = &stages;
        return f;
    }
} // namespace

const Game &ThisGame() {
    static const Game game = [] {
        Game g = fight::MakeGame(Facts());
        g.soundtrack = {Soundtrack::Driver::SnkTable, 0x307C, 0x20, 0, 0, 0x20, 0x0A};
        // (the driver takes the byte after each of these as a voice's or a sound's number or a setting, not as music)
        g.soundtrack.paramCmds = 1u << 0x0E | 1u << 0x15 | 1u << 0x16 | 1u << 0x17 | 1u << 0x18 | 1u << 0x19 | 1u << 0x1A | 1u << 0x1B | 1u << 0x1C | 1u << 0x1D | 1u << 0x1E | 1u << 0x1F;
        g.soundtrack.twoParamCmds = 1u << 0x14; // (a bank's command and its voice, both)
        g.songs = GameSongs();
        return g;
    }();
    return game;
}

} // namespace neogecomp
