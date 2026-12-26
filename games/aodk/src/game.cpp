// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// Aggressors of Dark Kombat: its facts for the training mode (runtime/fight.h).
//
// Each address was found in the game's own 68000 code by the routine that uses it, and checked in its RAM as it plays.
//
// Work RAM base (a6) is 108000. The ring is deep: places are three words, across, up and into the picture, in 1/64 pixel
// (a depth of two shows as one line). The two fighters are the objects at 100000 and 100100, what they throw (and the ring's
// weapons in the air) the eight from 100600, 100 bytes each:
//   +28              nonzero while the object is there
//   +50              its attack's number (the table at 048EFA, 10 bytes each: its first word is its box in the one at 04EEFA)
//   +56              nonzero while its attack is out; +5D while nothing can hit it
//   +5C              nonzero while it can act
//   +66              its life, a word (0BFF full)
//   +72              its Crazy gauge, a word: past FFFF it is full, and +70's bit 0 is set (03A338)
//   +80              what it is doing, a word: 0008 to 000E guarding, 02xx attacking or jumping, 03xx hit, down or held
//   +A6              1 facing left
//   +AA              whose it is (1, 2)
//   +B4, +B6, +B8    its place: across, up, into the picture
//   +D0              its boxes that can be hit (the table at 0552FA, 40 bytes each: three boxes of 10; 039884)
//   +D6              its box that pushes (the table at 06E0FA, 10 bytes each; 0366AC)
// A box is six words from the object's place: ahead of it and how wide, up and how high, into the picture and how deep.
//   10B004           1 while a round is fought
//   10B080, 10B0C0   a block a side: +00 1 a person's; +0A 1 once its fighter is chosen
//   10B649           the round's clock (120 to 0)
//   10C043           the rounds before this one
//   10CE02, 10CE04, 10CE06   the camera's place, in pixels: across, up, into the picture
#include "colour_parts.h"
#include "../../../runtime/fight.h"
#include "../../../runtime/adk_wide.h"
#include "../../../runtime/guest.h"
#include "../../../runtime/native68k.h"
#include "../../../runtime/script_model.h"
#include "songs.h"

#include <algorithm>
#include <map>
#include <vector>

namespace neogecomp {

namespace {
    constexpr uint32_t kFighters = 0x100000, kProjectiles = 0x100600, kSpace = 0x100, kProjectileCount = 8;
    constexpr uint32_t kInRound = 0x10B004, kSides = 0x10B080, kSideSpace = 0x40, kSideChosen = 0x0A;
    constexpr uint32_t kClock = 0x10B649, kRoundsBefore = 0x10C043, kCamera = 0x10CE02;
    constexpr uint32_t kUserMode = 0x10FDAF;
    // In an object
    constexpr uint32_t kThere = 0x28, kAttack = 0x50, kAttacking = 0x56, kCanAct = 0x5C, kSafe = 0x5D, kLife = 0x66, kGaugeFull = 0x70, kGauge = 0x72, kDoing = 0x80,
                       kFacing = 0xA6, kSide = 0xAA, kX = 0xB4, kY = 0xB6, kZ = 0xB8, kHurt = 0xD0, kPush = 0xD6;
    // The program's tables
    constexpr uint32_t kAttacks = 0x048EFA, kAttackBoxes = 0x04EEFA, kHurtBoxes = 0x0552FA, kPushBoxes = 0x06E0FA;
    constexpr int kLifeFull = 0x0BFF, kClockHeld = 119;
    // (the picture's middle, and the line the ring's nearest place is on)
    constexpr float kMiddle = 160, kFloor = 200;

    uint32_t At(int player) {
        return kFighters + kSpace * static_cast<uint32_t>(player);
    }
    int RomWord(const Board &b, uint32_t address) {
        return address + 1 < b.program.size() ? static_cast<int16_t>(b.program[address] << 8 | b.program[address + 1]) : 0;
    }
    uint32_t Number(const Board &b, uint32_t address) {
        return static_cast<uint32_t>(fight::Word(b, address) & 0xFFFF);
    }

    float ScreenX(const Board &b, uint32_t at) {
        return static_cast<float>(fight::Word(b, at + kX)) / 64.0f - static_cast<float>(fight::Word(b, kCamera)) + kMiddle;
    }
    float ScreenY(const Board &b, uint32_t at) {
        return kFloor + static_cast<float>(fight::Word(b, kCamera + 2) + fight::Word(b, kCamera + 4)) -
               static_cast<float>(fight::Word(b, at + kY)) / 64.0f - static_cast<float>(fight::Word(b, at + kZ)) / 128.0f;
    }

    bool Fighting(const Board &b) {
        return fight::Byte(b, kUserMode) == 2 && fight::Byte(b, kInRound) == 1 && fight::Byte(b, At(0) + kThere) &&
               fight::Byte(b, At(1) + kThere) && fight::GameRunning(b, At(0));
    }

    // (a box with no height is none: 039A88)
    void Add(std::vector<HitBox> &out, const Board &b, uint32_t at, HitBox::Kind kind, int owner, uint32_t box) {
        const float width = static_cast<float>(RomWord(b, box + 2)) / 64.0f, height = static_cast<float>(RomWord(b, box + 6)) / 64.0f;
        if (width == 0 || height == 0) {
            return;
        }
        const float ahead = static_cast<float>(RomWord(b, box)) / 64.0f, up = static_cast<float>(RomWord(b, box + 4)) / 64.0f;
        const float x = ScreenX(b, at), y = ScreenY(b, at);
        const float left = fight::Byte(b, at + kFacing) ? x - ahead - width : x + ahead;
        HitBox found{left, y - up - height, left + width, y - up, kind};
        found.owner = static_cast<uint8_t>(owner);
        out.push_back(found);
    }
    void AddAttack(std::vector<HitBox> &out, const Board &b, uint32_t at, HitBox::Kind kind, int owner) {
        if (fight::Byte(b, at + kAttacking)) {
            Add(out, b, at, kind, owner, kAttackBoxes + 16 * static_cast<uint32_t>(RomWord(b, kAttacks + 16 * Number(b, at + kAttack)) & 0xFFFF));
        }
    }

    void Boxes(const Board &b, std::vector<HitBox> &out) {
        for (int p = 0; p < 2; p++) {
            const uint32_t at = At(p);
            if (!fight::Byte(b, at + kThere)) {
                continue;
            }
            if (!fight::Byte(b, at + kSafe) && Number(b, at + kHurt)) {
                for (uint32_t n = 0; n < 3; n++) {
                    Add(out, b, at, HitBox::Hurt, p, kHurtBoxes + 64 * Number(b, at + kHurt) + 16 * n);
                }
            }
            if (Number(b, at + kPush)) {
                Add(out, b, at, HitBox::Push, p, kPushBoxes + 16 * Number(b, at + kPush));
            }
            AddAttack(out, b, at, HitBox::Attack, p);
        }
        for (uint32_t n = 0; n < kProjectileCount; n++) {
            const uint32_t at = kProjectiles + kSpace * n;
            if (fight::Byte(b, at + kThere)) {
                AddAttack(out, b, at, HitBox::ShotAttack, fight::Byte(b, at + kSide) == 2 ? 1 : 0);
            }
        }
    }

    // The model viewer (runtime/model.h). What a fighter does is a script (the table at 03551A, 20 bytes a character: by the
    // high byte of +80 a list, by the low byte the script; 03616A begins one, 03E342 goes through it): words, each a command's
    // number (the routines at 03E39C) with its own bytes after it, to a 0, where the fighter waits as long as the script said
    constexpr uint32_t kActions = 0x03551A, kSidePick = 0x09, kScene = 0x10B008;
    constexpr uint32_t kFreeze = 0xCD, kPicture = 0x94, kPictureNow = 0xA0, kHeld = 0x5600, kShadow = 0x4800, kShadowPicture = 0xA2C0, kDoingNow = 0x82;
    constexpr int kLists = 8, kPerList = 256, kStand = 0x02;
    constexpr size_t kMostSteps = 0x100;
    // How many bytes follow each command (W: a word a character; sixteen commands a row)
    constexpr const char *kFollow =
        "0200000000020000"
        "6666666666000000"
        "0666666660060000"
        "0662222000200000"
        "2220222022202220"
        "2222002222220022"
        "2222000000022222"
        "0000040000002222"
        "2020220000000000"
        "2020220200000000"
        "W0W0WW0W00000000"
        "W0W0WW0W00W0WW00"
        "WWWW00WW00000000"
        "0022220200002200"
        "00000000000022WW"
        "0000000000000000";
    // (the character of each place at the select screen, 021EDC: 0 and 9 are nobody's. And the stages with a picture, 01358E)
    constexpr uint8_t kPicks[] = {7, 2, 1, 9, 8, 3, 5, 4};
    constexpr uint8_t kStages[] = {0x0B, 0x0C, 0x0D, 0x0E, 0x10, 0x12, 0x13, 0x14};

    struct Step {
        uint16_t body = 0, held = 0; // (the fighter's picture, and one drawn with it)
        bool turned = false;
        int time = 0;
        bool Same(const Step &o) const { return body == o.body && held == o.held; }
    };
    using Shown = model::Shown<Step>;
    uint32_t ScriptOf(const Board &b, int character, int list, int index) {
        return model::ScriptIn(b, model::RomLong(b, kActions + 0x20u * kPicks[character] + 4u * static_cast<uint32_t>(list)), index, kPerList);
    }
    // (some pictures have nothing in them: no size, in the record the table at 250000 names, 00BE24)
    uint16_t Drawn(const Board &b, uint32_t picture) {
        const uint32_t record = model::RomLong(b, 0x150000 + (picture & 0xFFFF));
        return record >= 0x200000 && model::RomWord(b, record - 0x100000) ? static_cast<uint16_t>(picture) : 0;
    }
    Shown Expand(const Board &b, int character, uint32_t at) {
        Shown s;
        Step now;
        std::map<uint32_t, int> been; // (where in the script a step began)
        std::map<uint32_t, int> times;
        uint32_t back = 0, next = 0;
        bool last = false;
        int time = 0;
        for (int n = 0; n < 0x1000 && s.steps.size() < kMostSteps; n++) {
            been.emplace(at, static_cast<int>(s.steps.size()));
            const uint32_t command = model::RomWord(b, at), here = at;
            if (command > 0xFF) {
                return {};
            }
            const uint16_t word = static_cast<uint16_t>(model::RomWord(b, at + 2));
            const uint32_t to = model::RomLong(b, at + 4);
            const auto mine = static_cast<uint16_t>(model::RomWord(b, at + 2 + 2u * kPicks[character]));
            at += 2 + (kFollow[command] == 'W' ? 0x20u : static_cast<uint32_t>(kFollow[command] - '0'));
            if (!command) {
                if (now.body || now.held) {
                    now.time = std::clamp(time ? time : 30, 1, 250);
                    s.steps.push_back(now);
                }
                if (last || !time) {
                    break;
                }
                time = 0;
                if (next) {
                    const auto found = been.find(next);
                    if (found != been.end() && !times.count(next)) {
                        s.round = found->second;
                        break;
                    }
                    if (found != been.end()) {
                        been.erase(found);
                    }
                    at = next;
                    next = 0;
                }
            } else if (command == 0x01 || command == 0x53) {
                time = word;
            } else if (command == 0x74) {
                time = 1; // (as long as the other fighter's)
            } else if (command == 0x02) {
                last = true;
            } else if (command == 0x80 || command == 0x82 || command == 0x84 || command == 0x85) {
                now.body = Drawn(b, word);
            } else if (command == 0x81) {
                now.body = 0;
            } else if (command == 0x90 || command == 0x92 || command == 0x94 || command == 0x95 || command == 0x97) {
                now.held = Drawn(b, word);
            } else if (command == 0x91) {
                now.held = 0;
            } else if (command >= 0xA0 && command <= 0xA7 && kFollow[command] == 'W') {
                now.body = Drawn(b, mine);
            } else if (command >= 0xB0 && command <= 0xBD && kFollow[command] == 'W') {
                now.held = Drawn(b, mine);
            } else if (command == 0x43) {
                now.turned = !now.turned;
            } else if (command == 0x10 || command == 0x18 || command == 0x19 || command == 0x1E || command == 0x1F) {
                // (always, or while neither fighter is down)
                const auto found = been.find(to);
                if (found != been.end()) {
                    s.round = found->second;
                    break;
                }
                at = to;
            } else if (command == 0x12) {
                next = to;
            } else if (command == 0x13) {
                // (back as many times as it says)
                int &left = times.emplace(here, word).first->second;
                if (left > 0) {
                    left--;
                    next = to;
                    times.emplace(to, 0);
                }
            } else if (command == 0x28) {
                back = at;
                at = to;
            } else if (command == 0x29) {
                if (!back) {
                    break;
                }
                at = back;
            }
        }
        model::EndIfHeld(s);
        return s;
    }
    using Actions = model::Scripts<Step, ScriptOf, Expand, kLists, kPerList>;

    void ShowFrame(Board &b, int character, uint32_t frame) {
        const uint32_t at = At(0);
        fight::SetWord(b, at + kY, 0);
        if (!frame) {
            // (standing, begun as the game begins what a fighter does)
            fight::SetByte(b, at + kFreeze, 0);
            fight::SetByte(b, at + kFacing, 0);
            fight::SetWord(b, at + kDoing, kStand);
            fight::SetWord(b, at + kDoingNow, 0);
            fight::SetWord(b, At(0) + kHeld + kPictureNow, 0);
            return;
        }
        // (held as by a hit: 035B80)
        const Step step = Actions::StepOf(b, character, frame);
        fight::SetByte(b, at + kFreeze, 0x7F);
        fight::SetByte(b, at + kFacing, step.turned);
        fight::SetWord(b, at + kPicture, step.body);
        fight::SetWord(b, at + kPictureNow, step.body);
        fight::SetWord(b, at + kHeld + kPictureNow, step.held);
    }
    // The second fighter with no picture, no boxes and nothing to do, where the first is
    void Keep(Board &b, bool shadow) {
        const uint32_t two = At(1);
        fight::SetByte(b, two + kFreeze, 0x7F);
        fight::SetWord(b, two + kPicture, 0);
        fight::SetWord(b, two + kPictureNow, 0);
        fight::SetWord(b, two + kHeld + kPictureNow, 0);
        for (uint32_t n = 0; n < 4; n++) {
            fight::SetWord(b, two + kHurt + 2 * n, 0); // (its boxes: the one that pushes is the last)
        }
        fight::SetWord(b, two + kX, static_cast<uint16_t>(fight::Word(b, At(0) + kX)));
        fight::SetWord(b, two + kY, 0);
        for (int p = 0; p < 2; p++) {
            fight::SetWord(b, At(p) + kShadow + kPicture, shadow && !p ? kShadowPicture : 0);
            fight::SetWord(b, At(p) + kShadow + kPictureNow, shadow && !p ? kShadowPicture : 0);
        }
        // (the two who walk by and throw weapons in: the time to their next, 0A15D0)
        for (uint32_t at : {kFighters + 0x400, kFighters + 0x500}) {
            if (fight::Word(b, at + kDoing) == 1 && fight::Word(b, at + 0x40)) {
                fight::SetWord(b, at + 0x40, 0x100);
            }
        }
        auto &v = b.video.s.vram;
        for (int n = 350; n < 381; ++n) {
            v[0x8200 + n] &= ~0x3F; // (the life bars: no lines high)
        }
    }
    const model::Description &Model() {
        static const model::Description d = [] {
            model::Description m;
            m.characters = {"Kisarah", "Fuuma", "Goh", "Leonhalt", "Sheen", "Joe", "Lee", "Bobby"};
            m.stages = {"Forest", "London street", "Basketball court", "Desert ruins", "Waterfall hall", "Car park at night", "Wrestling ring", "Train yard"};
            m.choose = [](Board &b, int character, int stage) {
                if (fight::Byte(b, kSides + kSideChosen) && fight::Byte(b, kSides + kSideSpace + kSideChosen)) {
                    fight::SetByte(b, kSides + kSidePick, static_cast<uint8_t>(character + 1));
                    const int scene = fight::Byte(b, kScene);
                    if (scene >= 0x0B && scene <= 0x14) {
                        fight::SetByte(b, kScene, kStages[stage]);
                    }
                }
            };
            m.ready = Fighting;
            m.begin = [](Board &b) {
                fight::SetWord(b, At(0) + kX, 0);
                fight::SetByte(b, At(0) + kFacing, 0);
            };
            m.keep = Keep;
            Actions::Fill(m);
            m.showFrame = ShowFrame;
            m.kind = [](uint8_t palette) { return palette >= 0x10 && palette < 0x20 ? NeoVideo::Parts::Model : NeoVideo::Parts::Stage; };
            m.anchor = [](const Board &b, int &x, int &y) {
                x = static_cast<int>(ScreenX(b, At(0)));
                y = static_cast<int>(ScreenY(b, At(0)));
            };
            return m;
        }();
        return d;
    }

    fight::Facts Facts() {
        fight::Facts f;
        f.model = &Model();
        // The characters' colours: all on the board all the time, the same on both sides
        static const colours::Description colours = colours::Standing<aodk::kColourParts,
            [](uint8_t palette, [[maybe_unused]] int set) { return palette; },
            [](uint8_t palette) { return (palette < 0x80 ? 0x001000 : 0x003000) + 32u * palette; }>({"Colours"});
        f.colours = &colours;
        static const guest::Stages stages = [] {
            guest::Stages t;
            // (the stage's palettes are from 80 on; the fighters', what is theirs and their shadows' from 10, the panel's 0A)
            t.scenery = [](int, uint8_t palette) { return palette >= 0x80; };
            t.fighter = [](int, uint8_t palette) { return palette >= 0x10 && palette < 0x80; };
            t.panel = [](int sprite, uint8_t palette) { return sprite >= 350 && palette == 0x0A; };
            t.camera = [](const Board &b, guest::Camera &c) { c = {fight::Word(b, kCamera), -160, 160, std::max(0, fight::Word(b, kCamera + 2))}; };
            // (the camera goes to within 8 pixels of the middle of the two, 4 at most a frame: a guest's, whose program is its
            // own copy, as far as it is asked, the branch at 037B70 always taken)
            t.aim = [](Board &b, int x, int) {
                if (b.program[0x037B70] == 0x63) {
                    b.program[0x037B70] = 0x60;
                }
                const int camera = fight::Word(b, kCamera), middle = x + 8 * ((x > camera) - (x < camera));
                fight::SetWord(b, At(0) + kX, static_cast<uint16_t>((middle - 30) * 64));
                fight::SetWord(b, At(1) + kX, static_cast<uint16_t>((middle + 30) * 64));
            };
            t.allTheWay = true;
            t.floor = static_cast<int>(kFloor);
            t.tunes = {0x04, 0x0A, 0x0B, 0x14, 0x19, 0x2B, 0x3E, 0x43};
            return t;
        }();
        f.stages = &stages;
        f.fighting = Fighting;
        // (player 1's How to play runs first; player 2 is let in at the character select after it)
        f.selectAfterJoin = 60;
        f.selectClock = 0x10B649;
        f.chosen = [](const Board &b, int p) { return fight::Byte(b, kSides + kSideSpace * static_cast<uint32_t>(p) + kSideChosen) != 0; };
        f.round = [](const Board &b) { return fight::Byte(b, kRoundsBefore) + 1; };
        f.screenX = [](const Board &b, int p) { return static_cast<int>(ScreenX(b, At(p))); };
        f.airborne = [](const Board &b, int p) { return fight::Word(b, At(p) + kY) > 0; };
        f.facingRight = [](const Board &b, int p) { return !fight::Byte(b, At(p) + kFacing); };
        f.life = [](const Board &b, int p) {
            const int life = fight::Word(b, At(p) + kLife);
            return life > kLifeFull || life < 0 ? 0 : life;
        };
        f.setLife = [](Board &b, int p, int life) { fight::SetWord(b, At(p) + kLife, static_cast<uint16_t>(life)); };
        f.lifeFull = kLifeFull;
        // (the gauge at its end, as the hit that fills it leaves it)
        f.fillPower = [](Board &b, int p) {
            fight::SetWord(b, At(p) + kGauge, 0xFFFF);
            fight::SetByte(b, At(p) + kGaugeFull, fight::Byte(b, At(p) + kGaugeFull) | 1);
        };
        f.clockValue = [](const Board &b) { return static_cast<int>(fight::Byte(b, kClock)); };
        f.holdClock = [](Board &b) { fight::SetByte(b, kClock, kClockHeld); };
        f.act = [](const Board &b, int p) {
            const int doing = fight::Word(b, At(p) + kDoing) & 0xFFFF;
            if (fight::Byte(b, At(p) + kCanAct)) {
                return fight::Act::Free;
            }
            return doing >= 0x300 ? fight::Act::Hit : doing >= 0x08 && doing <= 0x0E ? fight::Act::Guard : fight::Act::Busy;
        };
        f.givenToPerson = [](Board &b, int p) { fight::SetByte(b, kSides + kSideSpace * static_cast<uint32_t>(p), 1); };
        f.boxes = Boxes;
        f.boxKinds = 1u << HitBox::Hurt | 1u << HitBox::Attack | 1u << HitBox::Push | 1u << HitBox::ShotAttack;
        // (where the game tests its attacks)
        f.strip.fixedFrom = 350; // (the life bars)
        f.stageAtPicture = true;
        f.stageColumns = fight::AdkStage<0x108216, -160, 160>;
        f.start = [](Board &) {
            static bool added = false;
            if (!added) {
                added = true;
                // A fighter's X, 64 to a pixel, stopped D1 from the camera's (in D5)
                AddHook(0x036CDE, "wide walls", [](M68K &c) {
                    const auto &b = static_cast<Board &>(c.bus);
                    if (fight::WideArena(b)) {
                        const bool right = static_cast<int16_t>(c.d[4]) >= static_cast<int16_t>(c.d[5]);
                        c.d[1] += static_cast<uint32_t>(fight::AdkRoom<0x10CE02, -160, 160>(b, right) * 64);
                    }
                    return false;
                });
                AddHook(0x0393E2, "boxes tested", fight::BoxesTested);
            }
        };
        return f;
    }
} // namespace

const Game &ThisGame() {
    static const Game game = [] {
        Game g = fight::MakeGame(Facts());
        g.soundtrack = {Soundtrack::Driver::Adk, 0x6A82, 0, 0, 0, 0xFF, 0};
        g.songs = GameSongs();
        return g;
    }();
    return game;
}

} // namespace neogecomp
