// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// Karnov's Revenge: its facts for the training mode (runtime/fight.h).
//
// Each address here was found in this game's own 68000 code by the routine that uses it, and checked in its RAM as it
// plays. The game is Data East's own, unlike any other here: its fighters' boxes come from the table of their animation
// frames (one table for all of them), and it has no power gauge.
#include "../../../runtime/fight.h"
#include "../../../runtime/native68k.h"
#include "colour_parts.h"
#include "model_facts.h"
#include "songs.h"

#include <algorithm>

namespace neogecomp {

namespace {
    // The two fighters' blocks (0038F2: 103670 and 103870)
    constexpr uint32_t kPlayer1 = 0x103670, kSpace = 0x200;
    uint32_t Block(int player) {
        return kPlayer1 + static_cast<uint32_t>(player) * kSpace;
    }
    // In a fighter's block: which way it faces (bit 0 of +21: left), its animation frame, how it is held (+30: its
    // controls, 0C left or right), who plays it and whether it has chosen (+B8: 80 the computer, 02 chosen), its marks
    // (+BF: 20 its attack has landed, 04 it cannot be hit), its place (x, and its height above the floor), its state,
    // its attack's strength (+140, 0 none), its life (+147, FF full: 003F7E) and the life its bar shows (+148: 00482A), a
    // throw's hold (+14F: how much further its box reaches)
    constexpr uint32_t kFlip = 0x21, kFrame = 0x22, kControls = 0x30, kWho = 0xB8, kMarks = 0xBF, kX = 0xC0, kHeight = 0xC4,
                       kState = 0xD0, kStrength = 0x140, kLife = 0x147, kLifeShown = 0x148, kReach = 0x14F;
    // The camera (103424 across, 103428 down) and the stage's shake (106928), as the fighters are drawn: 009DAA
    constexpr uint32_t kCameraX = 0x103424, kCameraY = 0x103428, kShake = 0x106928;
    // The round's clock: seconds (99 at the start), then ticks of the second counted down (00456E)
    constexpr uint32_t kClock = 0x103A70;
    // What the game is at (1 the select screen, 2 a fight), its step there (0 as the fight is set up), the rounds of the
    // match fought so far, and the BIOS's mode (BIOS_USER_MODE: 2 a game, 1 its title and demo)
    constexpr uint32_t kPhase = 0x106908, kStep = 0x10690A, kRoundsFought = 0x10100C, kUserMode = 0x10FDAF;
    // The animation frames, 30 bytes each, by the frame's number; in one, four bytes a box: the body that pushes (+04),
    // where it may be hit (+08 to +20, seven), its attack (+24) and its throw (+28): the box tests 015C20 and 016924
    constexpr uint32_t kFrames = 0x37010, kFrameSize = 0x30;
    // Projectiles: four, 40 bytes each (015D62): its kind, its marks (+01: 01 there, 04 player 2's, 10 spent), whether it
    // hits (+0B: 04; 08 its second box), which way it faces, its place; its box by its kind, two each
    constexpr uint32_t kShots = 0x1064F0, kShotSize = 0x40, kShotBoxes = 0x15CF2;

    uint8_t Data(const Board &b, uint32_t at) {
        return at < b.program.size() ? b.program[at] : 0;
    }
    bool Fighting(const Board &b) {
        return fight::GameRunning(b, kPlayer1) && fight::Byte(b, kUserMode) == 2 && fight::Word(b, kPhase) == 2 &&
               fight::Byte(b, kStep) != 0;
    }

    int DataWord(const Board &b, uint32_t at) {
        return static_cast<int16_t>(Data(b, at) << 8 | Data(b, at + 1));
    }

    // How much more of the stage, the camera at 320 to 640 in it, the wider picture shows on a side
    int Room(const Board &b, bool right) {
        const int camera = fight::Word(b, kCameraX);
        return std::clamp(right ? 640 - camera : camera - 320, 0, NeoVideo::kMargin);
    }
    // A fighter's side is stopped 16 pixels from the picture's. Its place on the screen, 65536 to a pixel, or the place it is
    // put at, is in Register as it is about to be used: moved by as many times the room on the left and on the right
    template<int Register, int Left, int Right> bool WideWall(M68K &c) {
        const auto &b = static_cast<Board &>(c.bus);
        if (fight::WideArena(b)) {
            c.d[Register] += static_cast<uint32_t>((Left * Room(b, false) + Right * Room(b, true)) * 0x10000);
        }
        return false;
    }

    // The same for the right wall's test at 00CB1C, unsigned: a place that comes out left of 0 is not beyond it (Register is
    // not used after)
    template<int Register> bool WideRightTest(M68K &c) {
        WideWall<Register, -1, -1>(c);
        if (static_cast<int32_t>(c.d[Register]) < 0 && fight::WideArena(static_cast<Board &>(c.bus))) {
            c.d[Register] = 0;
        }
        return false;
    }

    // A thing's columns off the screen are not made sprites (D2 where one is, across): those on the wider picture are
    bool WideColumns(M68K &c) {
        const auto &b = static_cast<Board &>(c.bus);
        const int x = static_cast<int16_t>(c.d[2]), left = b.video.viewLeft;
        if (fight::WideShown(b) && x > left - 16 && x < left + NeoVideo::kWideWidth) {
            c.pc = 0x00F004;
            return true;
        }
        return false;
    }

    // The stage (00AB58): three lists by its number, of columns each a sprite by itself from 33 on: how many rows, their
    // tiles, and its place in its layer, y then x. All their tiles are in VRAM; those off the screen have no height. The
    // floor before them, 512 pixels, goes round.
    void StageColumns(Board &b) {
        auto &video = b.video;
        const auto &v = video.s.vram;
        video.viewLeft = Room(b, true) - Room(b, false) - NeoVideo::kMargin;
        video.ringFirst = 1;
        video.ringCount = 32;
        const uint32_t lists = (fight::Word(b, kRoundsFought) ? 0x7592u : 0x7544u) + 6u * static_cast<uint32_t>(fight::Word(b, 0x103464) & 15);
        int first = 33;
        for (uint32_t layer = 0; layer < 3; ++layer) {
            const uint32_t entry = static_cast<uint32_t>(DataWord(b, lists + layer * 2) & 0xFFFF);
            if (!entry) {
                continue;
            }
            uint32_t at = static_cast<uint32_t>(DataWord(b, 0x90020 + entry) & 0xFFFF) << 16 | static_cast<uint32_t>(DataWord(b, 0x90022 + entry) & 0xFFFF);
            const int count = Data(b, at + 1);
            const int across = 0x280 - fight::Word(b, 0x103434 + layer * 16);
            const int down = fight::Word(b, 0x103438 + layer * 16) + fight::Word(b, kShake);
            // (the sprites are a frame behind the camera: by how much, as one that is shown has it)
            int late = 0;
            bool known = false;
            // (the first layer begins with the backdrop, one tall column beside the other)
            int backdrop = 0, backdropX = 0, backdropY = 0, backdropRows = 0;
            const size_t from = video.layers.size();
            at += 2;
            for (int n = first; n < first + count && n < 381; ++n) {
                const int rows = DataWord(b, at) & 63;
                at += 2 + 4 * static_cast<uint32_t>(rows);
                const int x = DataWord(b, at + 2) + across;
                const int y = (DataWord(b, at) + 1 + down + 0x100) & 511;
                at += 4;
                if (layer == 0 && (n == first || (n == first + backdrop && x == backdropX + backdrop * 16 && y == backdropY && rows == backdropRows))) {
                    if (n == first) {
                        backdropX = x;
                        backdropY = y;
                        backdropRows = rows;
                    }
                    ++backdrop;
                }
                if (!(v[0x8200 + n] & 63)) {
                    if (rows) {
                        video.layers.push_back({n, 1, x, y, rows, 256, 255});
                    }
                } else if (!known) {
                    late = (((v[0x8400 + n] >> 7) - x + 256) & 511) - 256;
                    known = true;
                }
            }
            // The backdrop is no wider than the board ever shows of it: it goes on from its other end
            if (backdrop >= 16) {
                for (int i = 0; i < backdrop; ++i) {
                    for (int x : {backdropX + (i - backdrop) * 16, backdropX + (i + backdrop) * 16}) {
                        if (x > video.viewLeft - 32 && x < video.viewLeft + NeoVideo::kWideWidth + 16) {
                            video.layers.push_back({first + i, 1, x, backdropY, backdropRows, 256, 255, true});
                        }
                    }
                }
            }
            for (size_t i = from; i < video.layers.size(); ++i) {
                video.layers[i].x += late;
            }
            std::stable_sort(video.layers.begin() + static_cast<std::ptrdiff_t>(from), video.layers.end(),
                             [](const auto &p, const auto &q) { return p.first < q.first; });
            first += count;
        }
    }

    // Where a thing is on the screen: across, and its floor
    int ScreenX(const Board &b, uint32_t at) {
        return fight::Word(b, at) - fight::Word(b, kCameraX);
    }
    int ScreenY(const Board &b, uint32_t at) {
        return 208 - fight::Word(b, at) + fight::Word(b, kCameraY) + fight::Word(b, kShake);
    }
    // A box: its middle from the owner's place (across as for a fighter facing right, and down; signed), half its width
    // and half its height (01612A). All four 0: none
    void Add(const Board &b, std::vector<HitBox> &out, HitBox::Kind kind, int owner, uint32_t box, int x, int y, bool left, int reach = 0) {
        const int across = static_cast<int8_t>(Data(b, box)), down = static_cast<int8_t>(Data(b, box + 1));
        const int wide = Data(b, box + 2) + reach, high = Data(b, box + 3);
        if (!across && !down && !Data(b, box + 2) && !high) {
            return;
        }
        const int mx = left ? x - across : x + across, my = y + down;
        HitBox h{static_cast<float>(mx - wide), static_cast<float>(my - high), static_cast<float>(mx + wide), static_cast<float>(my + high), kind};
        h.owner = static_cast<uint8_t>(owner);
        out.push_back(h);
    }

    void Boxes(const Board &b, std::vector<HitBox> &out) {
        for (int p = 0; p < 2; p++) {
            const uint32_t at = Block(p);
            const uint32_t frame = kFrames + static_cast<uint32_t>(fight::Word(b, at + kFrame) & 0xFFFF) * kFrameSize;
            const int x = ScreenX(b, at + kX), y = ScreenY(b, at + kHeight);
            const bool left = (fight::Byte(b, at + kFlip) & 1) != 0;
            const uint8_t marks = fight::Byte(b, at + kMarks), reach = fight::Byte(b, at + kReach);
            Add(b, out, HitBox::Push, p, frame + 0x04, x, y, left);
            if (!(marks & 0x04)) {
                for (uint32_t box = 0x08; box <= 0x20; box += 4) {
                    Add(b, out, HitBox::Hurt, p, frame + box, x, y, left);
                }
            }
            // (an attack that has landed is tested no more)
            if (!(marks & 0x20)) {
                Add(b, out, HitBox::Attack, p, frame + 0x24, x, y, left, reach);
            }
            // (a throw: left or right held as the attack comes, or a throwing move's own)
            if (reach || ((fight::Byte(b, at + kControls) & 0x0C) && fight::Byte(b, at + kStrength))) {
                Add(b, out, HitBox::Throw, p, frame + 0x28, x, y, left, reach);
            }
        }
        for (uint32_t n = 0; n < 4; n++) {
            const uint32_t at = kShots + n * kShotSize;
            const uint8_t marks = fight::Byte(b, at + 1), hits = fight::Byte(b, at + 0x0B);
            if (!(marks & 0x01) || (marks & 0x10) || !(hits & 0x04)) {
                continue;
            }
            const uint32_t box = kShotBoxes + static_cast<uint32_t>(fight::Byte(b, at)) * 8 + ((hits & 0x08) ? 4 : 0);
            Add(b, out, HitBox::ShotAttack, (marks & 0x04) ? 1 : 0, box, ScreenX(b, at + 0x10), ScreenY(b, at + 0x14),
                (fight::Byte(b, at + 0x0D) & 1) != 0);
        }
    }

    fight::Facts Facts() {
        fight::Facts f;
        // (Start training: the select screen is shown 1630 frames after both players have joined, nothing pressed: its How
        // to play first)
        f.selectAfterJoin = 1640;
        f.selecting = [](const Board &b) { return fight::Byte(b, kUserMode) == 2 && fight::Word(b, kPhase) == 1; };
        f.selectClock = 0x106732;
        f.selectClockFirst = 1;
        f.chosen = [](const Board &b, int p) { return (fight::Byte(b, Block(p) + kWho) & 0x02) != 0; };
        f.fighting = Fighting;
        f.round = [](const Board &b) { return fight::Word(b, kRoundsFought) + 1; };
        f.screenX = [](const Board &b, int p) { return ScreenX(b, Block(p) + kX); };
        f.airborne = [](const Board &b, int p) { return fight::Word(b, Block(p) + kHeight) > 0; };
        f.facingRight = [](const Board &b, int p) { return !(fight::Byte(b, Block(p) + kFlip) & 1); };
        f.life = [](const Board &b, int p) { return static_cast<int>(fight::Byte(b, Block(p) + kLife)); };
        f.setLife = [](Board &b, int p, int life) {
            fight::SetByte(b, Block(p) + kLife, static_cast<uint8_t>(life));
            // (the bar is drawn only as it goes down: left one step to go, it is drawn once more, at this life)
            fight::SetByte(b, Block(p) + kLifeShown, static_cast<uint8_t>(life + 1));
        };
        f.lifeFull = 0xFF;
        f.clockValue = [](const Board &b) { return fight::Word(b, kClock); };
        f.holdClock = [](Board &b) {
            if (fight::Byte(b, kClock) < 99) {
                fight::SetByte(b, kClock, 99);
            }
        };
        f.act = [](const Board &b, int p) {
            // (its state: 0 to 3 standing, crouching, walking and jumping; 4 and 5 its guard; from 20 its moves; the others
            // hit, thrown, down and getting up, but 7 to 9, its poses)
            const int state = fight::Word(b, Block(p) + kState);
            if (state <= 3) {
                return fight::Act::Free;
            }
            if (state <= 5) {
                return fight::Act::Guard;
            }
            return state >= 0x20 || (state >= 7 && state <= 9) ? fight::Act::Busy : fight::Act::Hit;
        };
        f.givenToPerson = [](Board &b, int p) {
            const uint32_t who = Block(p) + kWho;
            fight::SetByte(b, who, static_cast<uint8_t>(fight::Byte(b, who) & 0x7F));
        };
        f.boxes = Boxes;
        f.boxKinds = 1u << HitBox::Hurt | 1u << HitBox::Attack | 1u << HitBox::Push | 1u << HitBox::Throw | 1u << HitBox::ShotAttack;
        // (where the game tests its boxes, throws first, then the fighters' attacks and the projectiles': an attack that
        // lands is marked there)
        f.strip.fixedFrom = 379; // (the clock)
        f.stageAtPicture = true;
        f.stageColumns = StageColumns;
        f.start = [](Board &) {
            static bool added = false;
            if (!added) {
                added = true;
                // (compared as unsigned, the room on the left added first so none is below 0)
                AddHook(0x00EFF0, "wide columns", WideColumns);
                AddHook(0x00C6C2, "wide walls", WideWall<0, 1, 0>);
                AddHook(0x00C6C6, "wide walls", WideWall<1, 1, 0>);
                AddHook(0x00C6D0, "wide walls", WideWall<0, -1, 0>);
                AddHook(0x00C6DA, "wide walls", WideWall<1, -1, 0>);
                AddHook(0x00C880, "wide walls", WideWall<0, 1, 1>);
                AddHook(0x00C882, "wide walls", WideWall<1, 1, 1>);
                AddHook(0x00C654, "wide walls", WideWall<6, 1, 0>);
                AddHook(0x00C664, "wide walls", WideWall<6, -1, -1>);
                AddHook(0x00C686, "wide walls", WideWall<7, 1, 0>);
                AddHook(0x00C698, "wide walls", WideWall<7, -1, -1>);
                AddHook(0x00C854, "wide walls", WideWall<0, 1, 0>);
                AddHook(0x00C85E, "wide walls", WideWall<0, -1, -1>);
                AddHook(0x00C868, "wide walls", WideWall<1, 1, 0>);
                AddHook(0x00C872, "wide walls", WideWall<1, -1, -1>);
                AddHook(0x00C95E, "wide walls", WideWall<0, 1, 0>);
                AddHook(0x00C96C, "wide walls", WideWall<5, -1, 0>);
                AddHook(0x00C980, "wide walls", WideWall<0, 0, -1>);
                AddHook(0x00C98E, "wide walls", WideWall<5, 0, 1>);
                AddHook(0x00CA0C, "wide walls", WideWall<0, 1, 0>);
                AddHook(0x00CA1A, "wide walls", WideWall<5, -1, 0>);
                AddHook(0x00CA2E, "wide walls", WideWall<0, 0, -1>);
                AddHook(0x00CA3C, "wide walls", WideWall<5, 0, 1>);
                AddHook(0x00CB0C, "wide walls", WideWall<0, 1, 0>);
                AddHook(0x00CB14, "wide walls", WideWall<1, 1, 0>);
                AddHook(0x00CB1C, "wide walls", WideRightTest<0>);
                AddHook(0x00CB24, "wide walls", WideRightTest<1>);
                AddHook(0x00CB56, "wide walls", WideWall<0, 1, 0>);
                AddHook(0x00CB8E, "wide walls", WideWall<0, 0, -1>);
                AddHook(0x015BDC, "boxes tested", fight::BoxesTested);
            }
        };
        f.model = &karnovr::Model();
        // The characters' colours: all on the board all the time, the fighters' from 40 on and, in their second colours, from 50 on
        static const colours::Description colours = [] {
            colours::Description c = colours::Standing<karnovr::kColourParts,
            [](uint8_t palette, [[maybe_unused]] int set) { return static_cast<uint8_t>(palette + (set && palette >= 0x40 ? 0x10 : 0)); },
            [](uint8_t palette) { return 0x065000 + 32u * palette; }>({"A", "D"});
            c.setsOf = [](int character) { return character == 13 ? 1 : 2; }; // (Ox)
            return c;
        }();
        f.colours = &colours;
        // Its stages in the other games' fights, and theirs in its own (runtime/guest.h)
        static const guest::Stages stages = [] {
            guest::Stages t;
            // (from E0 on: 14 of them at a time; the fighters' are 40 to 4F)
            t.scenery = [](int, uint8_t palette) { return palette >= 0xE0; };
            t.fighter = [](int, uint8_t palette) { return palette >= 0x40 && palette < 0x50; };
            t.camera = [](const Board &b, guest::Camera &c) { c = {fight::Word(b, kCameraX), 320, 640, std::max(0, 8 - fight::Word(b, kCameraY))}; };
            // (the camera follows who comes within 102 pixels of the picture's sides)
            t.aim = [](Board &b, int x, int) {
                const guest::Stand at = guest::StandFor(fight::Word(b, kCameraX), x, 102, 218);
                fight::SetWord(b, Block(0) + kX, static_cast<uint16_t>(at.one));
                fight::SetWord(b, Block(1) + kX, static_cast<uint16_t>(at.two));
            };
            t.floor = 214;
            t.tunes = {0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F, 0x10, 0x11, 0x12, 0x13, 0x14};
            return t;
        }();
        f.stages = &stages;
        return f;
    }
} // namespace

const Game &ThisGame() {
    static const Game game = [] {
        Game g = fight::MakeGame(Facts());
        g.soundtrack = {Soundtrack::Driver::DataEast, 0x7100, 0, 0, 0, 0x15, 0};
        g.songs = GameSongs();
        return g;
    }();
    return game;
}

} // namespace neogecomp
