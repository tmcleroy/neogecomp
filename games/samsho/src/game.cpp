// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// Samurai Shodown: its facts for the training mode (runtime/fight.h).
//
// Samurai Shodown II (games/samsho2) grew out of this game: the box format, the states' classes and the zoom are alike,
// the places others. Each address here was found in this game's own 68000 code by the routine that uses it, and checked in
// its RAM as it plays.
//
// Work RAM base (a5) is 108000. Every object is a block of 100 whose first long is its routine; a list by priority links
// them (the head at 102142, each one's next the word at +06).
//   100A08           the round's clock (a word: the seconds in BCD, then the ticks), 9910 as a round is made (002C26)
//   100A0A, 100A0E   each fighter's block (a long each; made anew every round, its routine 00505A while it lives). In a
//                    block (and a projectile's): 14 x and 16 y (the stage's; the ground is E0), 30 the character, 4E facing
//                    left, 80 its boxes (four at most), A4 life (80 full), A6 life still to be taken (it drains a point a
//                    frame: 0052E2), AC POW still to be given, AE the rage left (frames), BC what it is doing (a word: its
//                    class, then the state), BF unarmed, C0 its side, C3 crouching, CD the POW gauge (20 full: 0037F8),
//                    CF the state's flags
//   100A36           the picture's shake (added to every y: 002092)
//   100A3A..100A59   the projectiles: four longs for player 1's, four for player 2's (0 none: 0079F6, 007A70)
//   100AA7           the round decided (0 while it is fought: 002D3A)
//   100A8E           the rounds of the match decided so far (002E4A)
//   100AAA           who plays each side: bit 0 player 1, bit 1 player 2 (else the computer)
//   10100D, 10102D   each side's character chosen at the select screen (1)
//   106146, 10615A   the camera: the screen's left edge in the stage, and the middle the zoom is about
//   106158           the zoom out (the word over 16: 0 full size: 0020A2)
#include "../../../runtime/fight.h"
#include "../../../runtime/guest.h"
#include "../../../runtime/native68k.h"
#include "../../../runtime/samsho_wide.h"
#include "model_facts.h"
#include "songs.h"

#include <algorithm>
#include <cmath>

namespace neogecomp {

namespace {
    constexpr uint32_t kClock = 0x100A08, kBlocks = 0x100A0A, kShake = 0x100A36, kProjectiles = 0x100A3A;
    constexpr uint32_t kDecided = 0x100AA7, kRoundsDecided = 0x100A8E, kPeople = 0x100AAA;
    constexpr uint32_t kChosen = 0x10100D, kChosenSpace = 0x20;
    constexpr uint32_t kCameraX = 0x106146, kZoomX = 0x10615A, kZoom = 0x106158;
    constexpr uint32_t kUserMode = 0x10FDAF;
    // (the list of objects' head; a fighter's routine while it lives; the computer's player's; and the routine that ends
    // the object that runs it)
    constexpr uint32_t kObjects = 0x102142, kFighterRoutine = 0x00505A, kComputerMade = 0x035F38, kComputer = 0x035F9C, kEndObject = 0x002B12;
    // In a block
    constexpr uint32_t kNext = 0x06, kX = 0x14, kY = 0x16, kCharacter = 0x30, kFacingLeft = 0x4E, kBoxes = 0x80;
    constexpr uint32_t kScreenX = 0x18, kPictureX = 0x1C; // (its place on the screen, zoomed; and its picture's from its place)
    constexpr uint32_t kLife = 0xA4, kLifeToTake = 0xA6, kPowToGive = 0xAC, kRageLeft = 0xAE, kState = 0xBC, kUnarmed = 0xBF, kSide = 0xC0,
                       kCrouching = 0xC3, kPow = 0xCD, kStateFlags = 0xCF;
    // The bodies that push (32 bytes a character: 0064E8), and the rage's frames (a word a character: 00382C)
    constexpr uint32_t kPushTable = 0x006532, kRageTimes = 0x04D0AC;
    // (the ground's y in the stage, the line the zoom is about; and the screen's first line in the game's own units: the
    // board shows lines 16 to 239 of them)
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
    int RomWord(const Board &b, uint32_t address) {
        return address + 1 < b.program.size() ? static_cast<int16_t>(b.program[address] << 8 | b.program[address + 1]) : 0;
    }

    bool Fighting(const Board &b) {
        if (fight::Byte(b, kUserMode) != 2 || fight::Byte(b, kDecided)) {
            return false;
        }
        for (int p = 0; p < 2; p++) {
            const uint32_t at = Block(b, p);
            if (!InRam(at) || !fight::GameRunning(b, at) || (Long(b, at) != kFighterRoutine && !samsho::ViewerRoutine(Long(b, at)))) {
                return false;
            }
        }
        return true;
    }

    // An object's place across the screen at full size. As the picture zooms it is the game's own (+18: 0020BA), taken back
    // through the zoom: the camera moves after the objects are placed, so the camera now is not the one they are drawn by.
    int PlaceAcross(const Board &b, uint32_t at) {
        const int out = (fight::Word(b, kZoom) & 0xFFFF) >> 4 & 0xFF;
        if (!out) {
            return fight::Word(b, at + kX) - fight::Word(b, kCameraX);
        }
        const float middle = static_cast<float>(fight::Word(b, kZoomX)), drawn = static_cast<float>(fight::Word(b, at + kScreenX));
        return static_cast<int>(std::lround((drawn - middle) * 256.0f / static_cast<float>(256 - out) + middle)) - fight::Word(b, at + kPictureX);
    }

    void Add(std::vector<HitBox> &out, const Board &b, uint32_t at, HitBox::Kind kind, int owner, int left, int width, int top, int height) {
        // (facing left, a box is turned about the object's place: 007068)
        const int x = PlaceAcross(b, at), y = fight::Word(b, at + kY) + fight::Word(b, kShake) - kFirstLine;
        const int x0 = x + (fight::Byte(b, at + kFacingLeft) ? -(left + width) : left);
        HitBox box{static_cast<float>(x0), static_cast<float>(y + top), static_cast<float>(x0 + width), static_cast<float>(y + top + height), kind};
        box.owner = static_cast<uint8_t>(owner);
        out.push_back(box);
    }
    // An object's boxes (0072F6 and 007320 read them so): six bytes each, the last with bit 7 of its first: an id, its
    // bits, then the top, the height, the left edge and the width, each a signed byte of 4 pixels. Its bits: 7 an attack
    // (007208), else 5 and 6 the sword's (it only meets the other's: a clash, 00722A), else any a body's (00721A)
    void ObjectBoxes(const Board &b, uint32_t at, int owner, bool projectile, std::vector<HitBox> &out) {
        for (uint32_t n = 0; n < 4; n++) {
            const uint32_t box = at + kBoxes + 6 * n;
            const uint8_t bits = fight::Byte(b, box + 1);
            auto edge = [&](uint32_t k) { return 4 * static_cast<int8_t>(fight::Byte(b, box + k)); };
            if (bits & 0x80) {
                Add(out, b, at, projectile ? HitBox::ShotAttack : HitBox::Attack, owner, edge(4), edge(5), edge(2), edge(3));
            } else if (bits && !(bits & 0x60) && !projectile) {
                Add(out, b, at, HitBox::Hurt, owner, edge(4), edge(5), edge(2), edge(3));
            }
            if (fight::Byte(b, box) & 0x80) {
                break;
            }
        }
    }
    void Boxes(const Board &b, std::vector<HitBox> &out) {
        // (the bodies push only while neither fighter's state has bit 7 of its flags: 00646C)
        const bool pushing = !((fight::Byte(b, Block(b, 0) + kStateFlags) | fight::Byte(b, Block(b, 1) + kStateFlags)) & 0x80);
        for (int p = 0; p < 2; p++) {
            const uint32_t at = Block(b, p);
            ObjectBoxes(b, at, p, false, out);
            if (pushing) {
                uint32_t entry = kPushTable + 32u * static_cast<uint32_t>(fight::Word(b, at + kCharacter) & 0x0F);
                if (fight::Byte(b, at + kUnarmed)) {
                    entry += 16;
                } else if (fight::Byte(b, at + kCrouching)) {
                    entry += 8;
                }
                Add(out, b, at, HitBox::Push, p, RomWord(b, entry + 2), RomWord(b, entry), RomWord(b, entry + 6), RomWord(b, entry + 4));
            }
        }
        for (uint32_t n = 0; n < 8; n++) {
            const uint32_t at = Long(b, kProjectiles + 4 * n);
            if (InRam(at)) {
                ObjectBoxes(b, at, n < 4 ? 0 : 1, true, out);
            }
        }
    }

    fight::Facts Facts() {
        fight::Facts f;
        f.fighting = Fighting;
        // (its How to play, then the character select, shown 2181 frames after both players joined, nothing pressed)
        f.selectAfterJoin = 2200;
        f.selectClock = 0x100C35;
        f.selectClockFirst = 1;
        f.chosen = [](const Board &b, int p) { return fight::Byte(b, kChosen + kChosenSpace * static_cast<uint32_t>(p)) != 0; };
        f.round = [](const Board &b) { return static_cast<int>(fight::Byte(b, kRoundsDecided)) + 1; };
        f.screenX = [](const Board &b, int p) { return fight::Word(b, Block(b, p) + kX) - fight::Word(b, kCameraX); };
        f.airborne = [](const Board &b, int p) { return fight::Word(b, Block(b, p) + kY) < kGround; };
        f.facingRight = [](const Board &b, int p) { return fight::Byte(b, Block(b, p) + kFacingLeft) == 0; };
        // (life less what is still to drain: the game's own count as a round ends (002D52) adds them, damage below 0)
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
        // (the POW gauge full is the game's rage: filled by the game's own way (POW to give), it starts its rage there, and
        // the rage is kept from running out)
        f.fillPower = [](Board &b, int p) {
            const uint32_t at = Block(b, p);
            if (fight::Word(b, at + kRageLeft) > 0) {
                fight::SetWord(b, at + kRageLeft, static_cast<uint16_t>(RomWord(b, kRageTimes + 2u * (fight::Word(b, at + kCharacter) & 0x0F))));
            } else if (fight::Byte(b, at + kPow) < 0x20 && fight::Byte(b, at + kPowToGive) == 0) {
                fight::SetByte(b, at + kPowToGive, 0x20);
            }
        };
        f.clockValue = [](const Board &b) { return fight::Word(b, kClock) & 0xFFFF; };
        f.holdClock = [](Board &b) {
            if (!fight::Byte(b, kDecided)) {
                fight::SetWord(b, kClock, 0x9910);
            }
        };
        f.act = [](const Board &b, int p) {
            const uint32_t at = Block(b, p);
            const int stateClass = fight::Byte(b, at + kState), state = fight::Byte(b, at + kState + 1);
            // (class 3, a hit's effects: 12 and 13 guarding, standing and crouching; class 0: 0E..11 the guard as an attack
            // comes near and its end; up to 0B standing, walking, crouching, jumping)
            if (stateClass == 3) {
                return state == 0x12 || state == 0x13 ? fight::Act::Guard : fight::Act::Hit;
            }
            if (stateClass == 5) {
                return fight::Act::Hit;
            }
            if (stateClass == 0) {
                return state <= 0x0B ? fight::Act::Free : state >= 0x0E && state <= 0x11 ? fight::Act::Guard : fight::Act::Busy;
            }
            return fight::Act::Busy;
        };
        // (the computer's player of the side, an object of its own, ended as the game ends one, the side marked a person's)
        f.givenToPerson = [](Board &b, int p) {
            uint32_t at = kObjects;
            for (int n = 0; n < 64; n++) {
                const uint32_t next = static_cast<uint32_t>(fight::Word(b, at + kNext)) & 0xFFFF;
                if (!next) {
                    break;
                }
                at = 0x100000 | next;
                const uint32_t routine = Long(b, at);
                if ((routine == kComputer || routine == kComputerMade) && fight::Byte(b, at + kSide) == p) {
                    SetLong(b, at, kEndObject);
                    break;
                }
            }
            fight::SetByte(b, kPeople, static_cast<uint8_t>(fight::Byte(b, kPeople) | (1u << p)));
        };
        f.boxes = Boxes;
        f.boxKinds = 1u << HitBox::Hurt | 1u << HitBox::Attack | 1u << HitBox::Push | 1u << HitBox::ShotAttack;
        // (the game's own place on the screen, 002092: the scale 1 less the zoom out over 256, about the word at 10615A
        // across and the ground's line down)
        f.zoom = [](const Board &b, fight::Facts::Zoom &z) {
            const int out = (fight::Word(b, kZoom) & 0xFFFF) >> 4 & 0xFF;
            if (!out) {
                return false;
            }
            z.scale = static_cast<float>(256 - out) / 256.0f;
            z.x = static_cast<float>(fight::Word(b, kZoomX));
            z.y = static_cast<float>(kGround - kFirstLine);
            return true;
        };
        // (where the game tests every box: a task of its own, run after the fighters')
        f.stageColumns = fight::SamshoStage<0>;
        f.start = [](Board &) {
            static bool added = false;
            if (!added) {
                added = true;
                AddHook(0x00547E, "wide walls", fight::SamshoPivotWall<kCameraX, kZoom>);
                AddHook(0x0066DA, "boxes tested", fight::BoxesTested);
            }
        };
        f.model = &samsho::Model();
        f.colours = &samsho::Colours();
        static const guest::Stages stages = [] {
            guest::Stages t;
            // (the stage's palettes are from 60 on; the fighters', what is theirs and the referee's from 10, their shadows 20)
            t.scenery = [](int, uint8_t palette) { return palette >= 0x60; };
            t.fighter = [](int, uint8_t palette) { return palette >= 0x10 && palette < 0x60 && palette != 0x20; };
            // (the camera's place as the picture's middle has it: it moves out around a place of its own)
            t.camera = [](const Board &b, guest::Camera &c) {
                const int left = fight::Word(b, kCameraX), around = fight::Word(b, kZoomX), scale = 256 - (fight::Word(b, kZoom) >> 4 & 255);
                c = {std::clamp(left + around + (160 - around) * 256 / scale - 160, 0, 320), 0, 320, 0};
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
            t.tunes = {0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x28, 0x2A, 0x40, 0x41, 0x42, 0x43, 0x44, 0x45};
            return t;
        }();
        f.stages = &stages;
        return f;
    }
} // namespace

const Game &ThisGame() {
    static const Game game = [] {
        Game g = fight::MakeGame(Facts());
        g.soundtrack = {Soundtrack::Driver::SnkTable, 0x59C2, 0x00, 0, 0, 0x20, 0x0A};
        // (the driver takes the byte after each of these as a voice's or a sound's number or a setting, not as music)
        g.soundtrack.paramCmds = 1u << 0x0E | 1u << 0x14 | 1u << 0x15 | 1u << 0x18 | 1u << 0x19 | 1u << 0x1A | 1u << 0x1B | 1u << 0x1C | 1u << 0x1D | 1u << 0x1E;
        g.songs = GameSongs();
        return g;
    }();
    return game;
}

} // namespace neogecomp
