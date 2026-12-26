// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// The King of Fighters '95: its facts for the training mode (runtime/fight.h).
//
// Where KOF '95 keeps its fighters, their life, power and boxes: found in the game's own code and memory as it runs here.
// It works as KOF '94 does (games/kof94), with its own places for most of it.
#include "../../../runtime/fight.h"
#include "../../../runtime/native68k.h"
#include "ps2.h"
#include "songs.h"
#include "../../../runtime/kof_wide.h"
#include "../../../runtime/kof_model.h"
#include "ngcd.h"

namespace neogecomp {

namespace {
    constexpr uint32_t kPlayer1 = 0x108100, kSpace = 0x200;
    uint32_t Block(int player) {
        return kPlayer1 + static_cast<uint32_t>(player) * kSpace;
    }
    uint32_t Long(const Board &b, uint32_t address) {
        return static_cast<uint32_t>(fight::Word(b, address) & 0xFFFF) << 16 | static_cast<uint32_t>(fight::Word(b, address + 2) & 0xFFFF);
    }
    // (the round's clock: seconds in BCD, then the frames of the second)
    constexpr uint32_t kClock = 0x10A836, kScreenLeft = 0x10B078;
    // The game's state: the routine it runs each frame, kept as its address. TEAM EDIT? is 03E3F6-03E7B7, the team select
    // 03E7B8-03F551, the order select to 03F75F; a match's (a round at 039C04, its KO at 039EF6, a round's entrance from 03AE4E,
    // the next fighter's coming in from 03AFA0) 039C04-03B08F
    constexpr uint32_t kState = 0x108500;
    // (bits 0 and 1: player 1 and 2 have answered TEAM EDIT?)
    constexpr uint32_t kAnswered = 0x10A78F;
    // (how many fighters each side has picked so far, 0x10 apart; it begins again for their order)
    constexpr uint32_t kPicked = 0x10A842;

    fight::KofBoxes Boxes() {
        fight::KofBoxes k;
        k.screenLeft = kScreenLeft;
        k.status = 0x7C;
        k.side = 0x130; // (1 for player 1, 2 for player 2, and bit 7 for a person)
        k.sideBit = 2;
        // (each box id's kind, from 1, by the box test's two tables at 00239C and 0023D4: 1 and 5 attack, 2 to 4 can be hit, 2
        // worn in a guard. The test goes through all four slots of both fighters)
        k.kinds = {HitBox::Attack, HitBox::Guard, HitBox::Hurt, HitBox::Hurt, HitBox::Attack};
        k.secondAttacks = true;
        // (no throw boxes: a throw goes by how far apart the fighters are)
        k.throwableBox = k.throwBox = k.throwBoxId = 0;
        k.projectiles = 0x10BF14; // (the box test's own list of what may attack)
        return k;
    }
    const fight::KofBoxes &TheBoxes() {
        static const fight::KofBoxes k = Boxes();
        return k;
    }

    // How many fighters a side picks: three, or one in a home console's Single play and Single VS (bit 0 of the byte at
    // 10A83F, set for a team: the team select's own test of it is at 03E972)
    int Picks(const Board &b) {
        return fight::Byte(b, 0x10A83F) & 1 ? 3 : 1;
    }

    uint32_t MapPointer(const Board &b, uint32_t address) {
        const uint32_t p = ((fight::Word(b, address) & 255) << 16) | (fight::Word(b, address + 2) & 0xffff);
        return p >= 0x200000 && p < 0x300000 ? p - 0x100000 : p;
    }

    // A plane's columns up to the last with anything in it, of the rows on the screen: its map is in whole pages of
    // sixteen, the last of them often part empty
    int PlaneWidth(const Board &b, uint32_t plane) {
        const auto &rom = b.program;
        const int nx = fight::Word(b, plane + 0x62), ny = fight::Word(b, plane + 0x64);
        const uint32_t map = MapPointer(b, plane + 0x68), pages = MapPointer(b, plane + 0x96);
        if (nx < 1 || nx > 16 || ny < 1 || !map || !pages || map + nx * ny > rom.size()) {
            return 0;
        }
        const int top = (fight::Word(b, plane + 4) - fight::Word(b, plane + 8)) / 16;
        for (int x = nx * 16 - 1; x >= 0; --x) {
            for (int j = 0; j < 16; ++j) {
                const int y = (top + j) & 4095;
                const uint32_t at = pages + rom[map + (y / 16 % ny) * nx + x / 16] * 1024 + (x & 15) * 64 + (y & 15) * 4;
                const int tile = at + 2 <= rom.size() ? rom[at] << 8 | rom[at + 1] : 0;
                if (tile != 0 && tile != 0x20 && tile != 0xFF) {
                    return x + 1;
                }
            }
        }
        return 0;
    }

    // The column streamer at 19D8 only keeps one spare column on either
    // side. Read the other columns from the same 16x16-tile pages as 1C22.
    void FillMargins(Board &b) {
        const auto &rom = b.program;
        for (uint32_t plane = 0x10B0C0; plane < 0x10C0C0; plane += 256) {
            const int first = (fight::Word(b, plane + 0x5A) & 0xffff) - 0x8400;
            const int nx = fight::Word(b, plane + 0x62), ny = fight::Word(b, plane + 0x64);
            if (first < 1 || fight::Word(b, plane + 0x60) != 32 || nx < 1 || ny < 1) {
                continue;
            }
            const uint32_t map = MapPointer(b, plane + 0x68), pages = MapPointer(b, plane + 0x96);
            if (!map || !pages || map + nx * ny > rom.size()) {
                continue;
            }
            const int top = (fight::Word(b, plane + 4) - fight::Word(b, plane + 8)) / 16, width = PlaneWidth(b, plane);
            for (auto &c : b.video.extra) {
                if (c.anchor < first || c.anchor >= first + 32) {
                    continue;
                }
                const int scroll = fight::Word(b, plane);
                const int x = (scroll + c.x - b.video.sceneOffset[c.anchor] + 8) / 16;
                if (x < 0 || x >= width) {
                    continue;
                }
                for (int j = 0; j < 16; ++j) {
                    const int y = (top + j) & 4095;
                    const int page = rom[map + (y / 16 % ny) * nx + x / 16];
                    const uint32_t at = pages + page * 1024 + (x & 15) * 64 + (y & 15) * 4;
                    if (at + 4 <= rom.size()) {
                        c.words[(y & 15) * 2] = (rom[at] << 8) | rom[at + 1];
                        c.words[(y & 15) * 2 + 1] = ((rom[at + 2] << 8) | rom[at + 3]) + (fight::Word(b, plane + 0x18) & 0xff00);
                    }
                }
            }
        }
    }

    // The model viewer (runtime/kof_model.h): the step routine is 3C78, as KOF '97's but for where the lists are, which is
    // in the program, by a table of bytes for each character (3E6A). The teams are at 10A843 and 10A853, the match's
    // stage at 10A7E8
    const model::Description &Model() {
        static const model::Description d = [] {
            fight::KofModel k;
            k.lists = 0x07C948;
            k.byteLists = true;
            k.numbers = 0x057D0A;
            k.records = 0x080000;
            k.pieces = {0x080080}; // (3EAC)
            k.listsFrom = 0x080000;
            k.actions = 0x200;
            k.stand = 0x00FE0E;
            k.step = 0x04E250;
            k.nothing = 0x04E24E;
            k.shadows = {0x036E2A, 0x036ECC, 0x037012}; // (set up at 36DD2: the stage says which)
            k.others = {0x036862, 0x00CF58, 0x00CE08}; // (the faces by the life bars, the team beside the fight)
            k.screenLeft = kScreenLeft;
            // (sixteen palettes to each of player 1's team, then of player 2's; a face's is the last but one)
            k.own = {{0x10, 0x3F}, {0x80, 0x9F}}; // (its team's, and the effects')
            k.neither = {0x1E, 0x2E, 0x3E};
            for (int n = 0x40; n < 0x70; n++) {
                k.neither.push_back(static_cast<uint8_t>(n));
            }
            k.teams[0] = 0x10A843;
            k.teams[1] = 0x10A853;
            k.stage = 0x10A7E8;
            k.colourNumbers = 0x002BB2;
            k.palettes = 0x1D7000;
            k.teamPalettes = 16;
            k.colourNames = {"A", "D"};
            k.secondColours = 0x40;
            k.count = 26;
            model::Description m = fight::KofDescription(k);
            // (the round itself: 39C04, what its state is from the end of its call to its KO)
            m.ready = [](const Board &b) { return Long(b, kState) == 0x039C04; };
            m.characters = {"Heidern", "Ralf", "Clark", "Athena Asamiya", "Sie Kensou", "Chin Gentsai", "Kyo Kusanagi",
                            "Benimaru Nikaido", "Goro Daimon", "Iori Yagami", "Eiji Kisaragi", "Billy Kane", "Kim Kaphwan",
                            "Chang Koehan", "Choi Bounge", "Terry Bogard", "Andy Bogard", "Joe Higashi", "Ryo Sakazaki",
                            "Robert Garcia", "Takuma Sakazaki", "Yuri Sakazaki", "Mai Shiranui", "King", "Saisyu Kusanagi",
                            "Omega Rugal"};
            m.stages = {"Plane wreck", "Waterfall", "Neo-Geo Land", "Factory", "Garden in the rain", "Pier", "Dojo", "Pub",
                            "Rugal's"};
            return m;
        }();
        return d;
    }

    fight::Facts Facts() {
        fight::Facts f;
        // Secret characters: Saisyu Kusanagi and Omega Rugal (its code at the select screen sets bit 0)
        f.secretAt = 0x10E79A;
        f.secretBits = 0x01;
        // (Start training: its How to play, then the team select, frames after both players joined, nothing pressed)
        f.selectAfterJoin = 1360;
        f.selecting = [](const Board &b) {
            const uint32_t state = Long(b, kState);
            return state >= 0x03E3F6 && state < 0x03F760;
        };
        // (both sides choose at once, three times: whether to edit the team, the team, whole or fighter by fighter, then its order)
        f.selectClock = 0x1085D1;
        f.chosen = [](const Board &b, int p) {
            if (Long(b, kState) < 0x03E7B8) {
                return (fight::Byte(b, kAnswered) >> p & 1) != 0;
            }
            return fight::Byte(b, kPicked + 0x10 * static_cast<uint32_t>(p)) >= Picks(b);
        };
        // (bit 7 of the side's byte is set as a person joins and clear while the computer plays it, as in KOF '94. Joining, at
        // 0020EA and 00211E, also points the side at its stick's controls, 10D7BC or 10D7D2, not the computer's made-up ones)
        f.givenToPerson = [](Board &b, int p) {
            fight::SetByte(b, Block(p) + 0x130, fight::Byte(b, Block(p) + 0x130) | 0x80);
            const uint32_t at = p ? 0x10A7F6 : 0x10A7F2;
            fight::SetWord(b, at, 0x0010);
            fight::SetWord(b, at + 2, p ? 0xD7D2 : 0xD7BC);
        };
        f.fighting = [](const Board &b) {
            const uint32_t state = Long(b, kState);
            return fight::GameRunning(b, kPlayer1) && state >= 0x039C04 && state < 0x03B090;
        };
        // (the state is a match's for the whole of a team battle, its fighters' rounds one after the other)
        f.round = [](const Board &) { return 1; };
        f.roundIsMatch = true;
        f.screenX = [](const Board &b, int p) { return fight::Word(b, Block(p) + 0x18) - fight::Word(b, kScreenLeft); };
        f.airborne = [](const Board &b, int p) { return fight::Word(b, Block(p) + 0x26) < 214; };
        f.facingRight = [](const Board &b, int p) { return (fight::Byte(b, Block(p) + 0x31) & 1) != 0; };
        f.life = [](const Board &b, int p) { return fight::Word(b, Block(p) + 0x120); };
        // (and the life its bar still shows, which runs down after it)
        f.setLife = [](Board &b, int p, int life) {
            fight::SetWord(b, Block(p) + 0x120, static_cast<uint16_t>(life));
            fight::SetWord(b, Block(p) + 0x122, static_cast<uint16_t>(life));
        };
        f.lifeFull = 0xCF;
        // (just short of full: 7F is MAXIMUM, which the game begins itself, with the time it lasts)
        f.fillPower = [](Board &b, int p) {
            if (fight::Word(b, Block(p) + 0x118) < 0x7E) {
                fight::SetWord(b, Block(p) + 0x118, 0x7E);
            }
        };
        f.clockValue = [](const Board &b) { return fight::Word(b, kClock) & 0xFFFF; };
        // (only the seconds, once they have begun to count down)
        f.holdClock = [](Board &b) {
            if (fight::Byte(b, kClock) < 0x60) {
                fight::SetByte(b, kClock, 0x60);
            }
        };
        // What a fighter is doing is the routine it runs each frame, kept as its address at the start of its block: 009428 is
        // standing, walking and crouching, 009BFE and 009C34 a jump with nothing done in it yet, and an attack comes out the
        // frame after it is back there (as pressing a button frame by frame shows). On the frame of a hit 007A9A stands in
        // for it, the routine itself at +AE. Bit 5 of +E3 is set while the fighter reels, is thrown, down or held in its guard,
        // and bit 2 of +E1 with it for the guard
        f.act = [](const Board &b, int p) {
            const uint32_t at = Block(p);
            uint32_t routine = Long(b, at);
            if (routine == 0x007A9A) {
                routine = Long(b, at + 0xAE);
            }
            if (routine == 0x009428 || routine == 0x009BFE || routine == 0x009C34) {
                return fight::Act::Free;
            }
            if (fight::Byte(b, at + 0xE3) & 0x20) {
                return fight::Byte(b, at + 0xE1) & 4 ? fight::Act::Guard : fight::Act::Hit;
            }
            return fight::Act::Busy;
        };
        // (+AA is set to the attack box's id on the frame it lands, and for no other: the attack itself stays out that frame,
        // where the later KOFs clear it)
        f.landed = [](const Board &b, int p) {
            const uint8_t id = fight::Byte(b, Block(p) + 0xAA);
            return id == 1 || id == 5;
        };
        f.boxes = [](const Board &b, std::vector<HitBox> &out) { fight::ReadKofBoxes(TheBoxes(), b, out); };
        f.boxKinds = fight::KofBoxKinds(TheBoxes());
        // (the routine that tests every attack against every fighter)
        f.stageColumns = [](Board &b) {
            // The stage object holds the camera copied to 10B078, followed
            // by the other planes. Portrait pairs here use two strips each.
            fight::KofStage<0x10B0C0, PlaneWidth>(b);
            FillMargins(b);
            const auto &v = b.video.s.vram;
            for (int n = 1; n < 381; ++n) {
                const int x = v[0x8400 + n] >> 7;
                const int y = (512 - (v[0x8200 + n] >> 7)) & 511;
                if ((y == 24 && (x == 8 || x == 280)) ||
                    (y == 56 && (x == 16 || x == 32 || x == 272 || x == 288))) {
                    b.video.sceneOffset[n] = b.video.viewLeft + NeoVideo::kMargin;
                }
            }
        };
        f.start = [](Board &) {
            static bool added = false;
            if (!added) {
                added = true;
                AddHook(0x03B512, "wide walls", fight::KofWalls);
                AddHook(0x03B704, "wide camera", fight::KofCamera);
                AddHook(0x0022CE, "boxes tested", fight::BoxesTested);
                AddHook(0x04E250, "the model viewer's frame", fight::KofModelStep);
            }
        };
        f.model = &Model();
        static const colours::Description colours = fight::KofColours<Model>();
        f.colours = &colours;
        static const guest::Stages stages = fight::KofStages({0xB0, 0xEF, {{0x22, 0x2A}, {0x37, 0x37}, {0x50, 0x50}}, 8, 0, 0, 0, fight::KofScenery::kRecords, {}, 0, 0x10B0C0});
        f.stages = &stages;
        return f;
    }
} // namespace

const Game &ThisGame() {
    static const Game game = [] {
        Game g = fight::MakeGame(Facts());
        g.soundtrack = {Soundtrack::Driver::SnkTable, 0x72B4, 0x00, 0, 0, 0x20, 0x0A};
        g.cd = GameCdSoundtrack(); // (a custom soundtrack from the Neo Geo CD version's disc)
        // (the driver takes the byte after each of these as a voice's or a sound's number or a setting, not as music)
        g.soundtrack.paramCmds = 1u << 0x0E | 1u << 0x14 | 1u << 0x15 | 1u << 0x18 | 1u << 0x19 | 1u << 0x1A | 1u << 0x1B | 1u << 0x1C | 1u << 0x1E;
        g.ps2 = GamePs2Soundtrack(); // (a custom soundtrack from the PlayStation 2 version's disc)
        g.songs = GameSongs();
        return g;
    }();
    return game;
}

} // namespace neogecomp
