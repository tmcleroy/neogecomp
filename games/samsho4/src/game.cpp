// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// Samurai Shodown IV: Amakusa's Revenge: its facts for the training mode (runtime/fight.h).
//
// Samurai Shodown V and V Special (games/samsho5, games/samsh5sp) grew out of this game: its objects have the same
// fields, its work RAM the same order with other places. Each address here was found in this game's own 68000 code by the
// routine that uses it, and checked in its RAM as it plays.
//
// Work RAM base (a5) is 108000:
//   108317           FF while a round is fought: set as the round's task begins (02DC16, its intro included), cleared as
//                    the round is decided (02DF04)
//   108330, 108334   each fighter's object block (a long each; 0xFFFFFFFF outside a round, +0x10 = "FIGHTER ")
//   108368           round clock word (high byte BCD seconds 60..00, low byte sub-second ticks)
//   10836B           the rounds of the match decided so far (0 in the first; counted on at 00D0B0)
//   108412, 108612   each player's info block (stride 0x200): +06/+07 its controls, +0B bit 4 played by the computer
//                    (0425DA), +30 life (0xFC full), +42 pending damage, +59 its state's flags (043994),
//                    +3A rage gauge word (0x4000 full), +0C the rage's time left (a long, from the table at 05AB34 by
//                    character as the rage begins: 042660)
//   108320, 108321   each side a person's (FF), else the computer's or nobody's
//   108322, 108323   each side's character: FF at the select screen until the side has chosen (016E84, 016F52)
//   1080D0           the choices made at the select screens, a bit each (character 1 and 2, technique 4 and 8, level 10
//                    and 20)
//   108B2E, 108B32   camera left X and camera Y offset
//   108B3A, 108B3C   zoom bytes (0xFF unzoomed; scale = (byte + 1) / 256 about x = 0, y = 208: 003456, 003508)
//   109198, 10919A   active collidable objects list (count word, then 16-bit offsets into 100000: 02F21C)
#include "../../../runtime/fight.h"
#include "../../../runtime/native68k.h"
#include "../../../runtime/samsho_guest.h"
#include "../../../runtime/samsho_model.h"
#include "../../../runtime/samsho_wide.h"
#include "songs.h"

#include <algorithm>

namespace neogecomp {

namespace {
    constexpr uint32_t kRoundOn = 0x108317, kPeople = 0x108320;
    // (the objects: 128 blocks of 100 from 100000; the routine that ends one, its first long)
    constexpr uint32_t kObjectSpace = 0x100, kEndObject = 0x00E672;
    constexpr uint32_t kBlocks = 0x108330;
    constexpr uint32_t kClock = 0x108368, kRoundsDecided = 0x10836B;
    constexpr uint32_t kInfo1 = 0x108412, kInfoStride = 0x200;
    constexpr uint32_t kCharacters = 0x108322, kChoices = 0x1080D0;
    constexpr uint32_t kCameraLeft = 0x108B2E, kCameraY = 0x108B32;
    constexpr uint32_t kZoomX = 0x108B3A, kZoomY = 0x108B3C;
    constexpr uint32_t kBoxObjCount = 0x109198, kBoxObjList = 0x10919A;
    constexpr uint32_t kUserMode = 0x10FDAF;
    constexpr uint32_t kBoxTestHook = 0x02F21C;
    // In a fighter / projectile object block
    constexpr uint32_t kFlagsF = 0x0F, kTag = 0x10, kSide = 0x1C, kChar = 0x1E, kState = 0x20;
    constexpr uint32_t kX = 0x2E, kHeight = 0x32, kDepth = 0x36, kScaleX = 0x3A, kScaleY = 0x3C;
    constexpr uint32_t kBank = 0x4E, kBoxCount = 0x7C, kBoxPtr = 0x7E, kOwnerInfo = 0xBE;
    constexpr uint32_t kNoAttacks = 0x0C, kNoHits = 0x0E, kLanded = 0x8E;
    // In a player info block (108412 / 108612)
    constexpr uint32_t kCtrlFlags = 0x0B;
    constexpr uint32_t kLifeDisp = 0x148, kLife = 0x30, kRageLeft = 0x0C, kRage = 0x3A, kStateFlags = 0x59, kDamage = 0x42;
    // Box type tables in fixed ROM: each type as the one testing (02F424) and as the one tested against (02F462), and
    // each character's own for types E0 on (02F446)
    constexpr uint32_t kTypeTable = 0x094130, kTargetTable = 0x094530, kCharTypeTable = 0x094930;
    // Each character's rage time (042660: a word each, times 256)
    constexpr uint32_t kRageTimes = 0x05AB34;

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

    // Boxes as the game tests them at 02F21C: iterates all active objects in 10919A (fighters and projectiles), reads
    // each object's 6-byte box list from banked ROM (02F2C6..02F3FC), classifies by 094130/094930, and projects with
    // the unzoomed camera formula of 003448/0034F4 (zoom is applied by Facts::zoom).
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
                // (either of two banks: 02F2C6 to 02F314)
                const uint32_t bankNum = fight::Byte(b, at + kBank) ? 2u : 1u;
                romAt = (bankNum + 1u) * 0x100000u + (ptr & 0xFFFFFu);
            }
            if (romAt + static_cast<uint32_t>(nBoxes) * 6u > b.program.size()) {
                continue;
            }
            const bool isFighter = (at == p1 || at == p2);
            // (the attack test's own conditions, 02F4B8 to 02F4DC: an object's attacks are out until one lands (+8E bit 0,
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
                    // (what may hit it is in the other table, the box as the one tested against (02F462): types 04 to 06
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
    // (01AA0 finds an animation by 1C14 and 1CC4, 0297E goes past a frame's movement by 29E0; the fighter's routine as it
    // stands is the first of its states', 05E83C)
    const model::Description &Model() {
        static const model::Description d = [] {
            fight::SamshoModel k;
            k.words = 0x001C14;
            k.places = 0x001CC4;
            k.movements = 0x0029E0;
            k.numbers = 0x730;
            k.blank = 0x7800;
            k.stand = 0x049E86;
            k.shadow = 0x02C808;
            k.step = 0x01AC06;
            k.nothing = 0x00E6D6;
            k.blocks = kBlocks;
            k.characters = kCharacters;
            k.stage = 0x108B2A;
            k.cameraLeft = kCameraLeft;
            k.cameraY = kCameraY;
            k.cameraMiddle = 0x1097B8;
            k.clock = kClock;
            return fight::SamshoDescription(k, {"Haohmaru", "Nakoruru", "Rimururu", "Hanzo Hattori", "Galford", "Kyoshiro Senryo", "Ukyo Tachibana",
                                                "Genjuro Kibagami", "Basara", "Shizumaru Hisame", "Gaira Kafuin", "Shiro Tokisada Amakusa", "Jubei Yagyu",
                                                "Zankuro Minazuki", "Charlotte", "Tam Tam", "Kazuki Kazama", "Sogetsu Kazama"},
                                            {"Cherry trees at night", "Rocks below the castle", "Village at night", "Old temple", "Bamboo wood", "Hall of statues",
                                                "Seashore", "Burning village", "Castle ruins", "Amakusa's castle, the spirit", "Amakusa's castle"});
        }();
        return d;
    }

    fight::Facts Facts() {
        fight::Facts f;
        // (its How to play, then the character select, shown 820 frames after both players joined, nothing pressed)
        f.selectAfterJoin = 830;
        f.fighting = Fighting;
        f.selectClock = 0x1003C6;
        f.chosen = [](const Board &b, int p) {
            return fight::Byte(b, kCharacters + static_cast<uint32_t>(p)) != 0xFF;
        };
        // (then each side's technique, Slash or Bust, and its level, both sides at once: a bit for each side as it has made
        // each choice, the characters in 1 and 2, the techniques in 4 and 8, the levels in 10 and 20)
        f.laterBegun = [](const Board &b) { return (fight::Byte(b, kChoices) & 3) == 3; };
        f.laterChosen = [](const Board &b, int p) {
            const uint8_t made = fight::Byte(b, kChoices);
            return (made & ((made & 0x0C) == 0x0C ? 0x10 : 0x04) << p) != 0;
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
            const uint16_t v = static_cast<uint16_t>(std::clamp(life, 0, 0xFC));
            fight::SetWord(b, info + kLife, v);
            fight::SetWord(b, info + kLifeDisp, v);
            fight::SetWord(b, info + kDamage, 0);
        };
        f.lifeFull = 0xFC;
        f.fillPower = [](Board &b, int p) {
            const uint32_t info = Info(p);
            fight::SetWord(b, info + kRage, 0x4000);
            // (the rage under way kept from running out : it would end for a frame and begin again)
            if (Long(b, info + kRageLeft) != 0) {
                const uint32_t entry = kRageTimes + 2u * static_cast<uint32_t>(fight::Word(b, Block(b, p) + kChar) & 0x3F);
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
                return (st >= 0x0D && st <= 0x12) ? fight::Act::Guard : fight::Act::Hit;
            }
            if (cls == 5) {
                return fight::Act::Hit;
            }
            // (the state's flags, which the game takes from its table as the state begins (043994): of the class 0 states,
            // those the fighter may act from have one of the low three bits (standing, walking, running, crouching, the
            // guard held before an attack comes, jumping); the recoil of an attacker whose slash was guarded, 1D to 20,
            // and the win and intro poses have none)
            if (cls == 0 && (fight::Byte(b, Info(p) + kStateFlags) & 7)) {
                return fight::Act::Free;
            }
            return fight::Act::Busy;
        };
        // (a side the computer plays has an object of its own, "ENE COM ", that writes the side's controls; it is ended as
        // the game ends an object, the side marked a person's (0025FA makes the next round's fighter by it, and 00F260
        // reads the side's own controls), and the fighter and its "COMMAND " object made a person's: the computer's bit
        // of their side word (4 and 8) changed for the person's (1 and 2), and the flag made of it (0425C6) cleared)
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
        f.strip.fixedFrom = 361; // (the life bars)
        f.stageColumns = fight::SamshoStage<30>;
        f.start = [](Board &) {
            static bool added = false;
            if (!added) {
                added = true;
                AddHook(0x04C7E8, "wide left wall", fight::SamshoWall<kZoomX, false>);
                AddHook(0x04C7F6, "wide right wall", fight::SamshoWall<kZoomX, true>);
                AddHook(kBoxTestHook, "boxes tested", fight::BoxesTested);
            }
        };
        f.model = &Model();
        // (the characters' colours: a technique's, then its other ones, which B chooses)
        static const colours::Description colours = fight::SamshoColours<Model>(0x0C1000, {"Slash", "Slash 2", "Bust", "Bust 2"});
        f.colours = &colours;
        static const guest::Stages stages = [] {
            guest::Stages s = fight::SamshoStages<kBlocks, kCameraLeft, kCameraY, kZoomX>();
            s.tunes = {0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x30, 0x31, 0x32, 0x33};
            return s;
        }();
        f.stages = &stages;
        return f;
    }
} // namespace

const Game &ThisGame() {
    static const Game game = [] {
        Game g = fight::MakeGame(Facts());
        g.soundtrack = {Soundtrack::Driver::SnkTable, 0x2FBC, 0x20, 0, 0, 0x20, 0x0A};
        // (the driver takes the byte after each of these as a voice's or a sound's number or a setting, not as music)
        g.soundtrack.paramCmds = 1u << 0x0E | 1u << 0x18 | 1u << 0x19 | 1u << 0x1A | 1u << 0x1B | 1u << 0x1C | 1u << 0x1D | 1u << 0x1E;
        g.soundtrack.noopCmd = 0x40; // (34, the table's first of type 0, leaves the attract mode's own sounds playing on)
        g.soundtrack.twoParamCmds = 1u << 0x14 | 1u << 0x15; // (a bank's command and its voice, both)
        g.songs = GameSongs();
        return g;
    }();
    return game;
}

} // namespace neogecomp
