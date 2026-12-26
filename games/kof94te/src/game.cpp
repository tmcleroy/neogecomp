// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// The King of Fighters '94: its facts for the training mode (runtime/fight.h).
//
// Where KOF '94 keeps its fighters, their life, power and boxes: found in the game's own code and memory as it runs here.
// Its fighters' blocks are where the later KOFs have theirs, but most of what is in them is elsewhere or means something
// else.
#include "../../../runtime/fight.h"
#include "../../../runtime/kof94_wide.h"
#include "../../../runtime/kof_model.h"
#include "../../../runtime/native68k.h"
#include "songs.h"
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
    constexpr uint32_t kClock = 0x10882E, kScreenLeft = 0x10904C;
    // The game's state: the routine it runs each frame, kept as its address. The team select's and the order select's are
    // 036E66-037FBF; a match's (a round's entrance, the round at 033FEC, its KO, the next fighter's coming in) 033FEC-03537D
    constexpr uint32_t kState = 0x108584;
    // (the team select is Team Edit's own, in the hack's part of the program)
    constexpr uint32_t kTeamSelect = 0x2BCA74;
    // (a bit for each side, set while it has its team, and then its order, still to choose)
    constexpr uint32_t kChoosing = 0x1087E6;

    fight::KofBoxes Boxes() {
        fight::KofBoxes k;
        k.screenLeft = kScreenLeft;
        k.status = 0x7A;
        k.side = 0x130; // (1 for player 1, 2 for player 2, and bit 7 for a person)
        k.sideBit = 2;
        // (each box id's kind, from 1, by the box test's two tables at 002B12 and 002B2A: 1 and 5 attack, 2 to 4 can be hit, 2
        // worn in a guard. The test goes through all four slots of both fighters)
        k.kinds = {HitBox::Attack, HitBox::Guard, HitBox::Hurt, HitBox::Hurt, HitBox::Attack};
        k.secondAttacks = true;
        // (no throw boxes: a throw goes by how far apart the fighters are)
        k.throwableBox = k.throwBox = k.throwBoxId = 0;
        k.projectiles = 0x1097A2; // (the box test's own list of what may attack)
        return k;
    }
    const fight::KofBoxes &TheBoxes() {
        static const fight::KofBoxes k = Boxes();
        return k;
    }

    // The model viewer (runtime/kof_model.h): the step routine is 48E6, the first of its engine. A fighter's team is in its
    // own block, three characters from +132; the match's stage is at 1087DE
    const model::Description &Model() {
        static const model::Description d = [] {
            fight::KofModel k;
            k.oldest = true;
            k.lists = 0x07BF48; // (4962)
            k.byteLists = true;
            k.records = 0x080000;
            k.pieces = {0x080080}; // (4030)
            k.listsFrom = 0x080000;
            k.actions = 0x100;
            k.stand = 0x00F24A;
            k.step = 0x036EAC;
            k.nothing = 0x036EA8;
            k.shadows = {0x02FB20};
            k.others = {0x02F1B4, 0x00C562, 0x00C430}; // (the faces by the life bars, the team beside the fight and its faces)
            k.neither.clear();
            k.own = {{0x10, 0x39}}; // (fourteen palettes to each of player 1's team, then of player 2's)
            for (int n = 0x3A; n < 0x64; n++) {
                k.neither.push_back(static_cast<uint8_t>(n));
            }
            k.screenLeft = kScreenLeft;
            k.teams[0] = Block(0) + 0x132;
            k.teams[1] = Block(1) + 0x132;
            k.stage = 0x1087DE;
            k.palettes = 0x076000;
            k.teamPalettes = 14;
            k.colourNames = {"A", "D"};
            k.colourRows = 0x3FFF;
            k.secondColours = 0x3A;
            k.count = 26;
            model::Description m = fight::KofDescription(k);
            // (the round itself: 33FEC, what its state is from the end of its call to its KO)
            // (and both done with how they come on, bit 7 of 108831, cleared at 922A: each waits there for the other)
            m.ready = [](const Board &b) { return Long(b, kState) == 0x033FEC && !(fight::Byte(b, 0x108831) & 0x80); };
            m.characters = {"Heidern", "Ralf", "Clark", "Athena Asamiya", "Sie Kensou", "Chin Gentsai", "Kyo Kusanagi",
                            "Benimaru Nikaido", "Goro Daimon", "Heavy D!", "Lucky Glauber", "Brian Battler", "Kim Kaphwan",
                            "Chang Koehan", "Choi Bounge", "Terry Bogard", "Andy Bogard", "Joe Higashi", "Ryo Sakazaki",
                            "Robert Garcia", "Takuma Sakazaki", "Yuri Sakazaki", "Mai Shiranui", "King", "Rugal Bernstein",
                            "Rugal (second form)"};
            m.stages = {"Brazil", "China", "Japan", "USA", "Korea", "Italy", "Mexico", "England", "Rugal's"};
            return m;
        }();
        return d;
    }

    fight::Facts Facts() {
        fight::Facts f;
        // (Start training: its How to play, then the team select, frames after both players joined, nothing pressed)
        f.selectAfterJoin = 1090;
        f.selecting = [](const Board &b) {
            const uint32_t state = Long(b, kState);
            return state == kTeamSelect || (state >= 0x036E66 && state < 0x037FC0);
        };
        // (in Team Edit's team select each side picks its three fighters one at a time, and the hack counts
        // them, 10E80C for player 1 and 10E8AC for player 2, a side being done at 3. The bits of kChoosing stay set
        // through it. After it, the original's: a bit for each side, set while it has its team, and then its order, still to
        // choose. The select begins, at 036E66, with nothing chosen)
        f.chosen = [](const Board &b, int p) {
            const uint32_t state = Long(b, kState);
            if (state == 0x036E66) {
                return false;
            }
            if (state == kTeamSelect) {
                return fight::Byte(b, p ? 0x10E8AC : 0x10E80C) >= 3;
            }
            return (fight::Byte(b, kChoosing) >> p & 1) == 0;
        };
        // (bit 7 of the side's byte is set as a person joins and clear while the computer plays it: the later KOFs have it the
        // other way round. Joining, at 00278C and 0027BC, also points the side at its stick's controls, 10B9CA or 10B9E0, not
        // the computer's made-up ones, 10BA08 or 10BA1E)
        f.givenToPerson = [](Board &b, int p) {
            fight::SetByte(b, Block(p) + 0x130, fight::Byte(b, Block(p) + 0x130) | 0x80);
            const uint32_t at = p ? 0x1087EE : 0x1087EA;
            fight::SetWord(b, at, 0x0010);
            fight::SetWord(b, at + 2, p ? 0xB9E0 : 0xB9CA);
        };
        f.fighting = [](const Board &b) {
            const uint32_t state = Long(b, kState);
            return fight::GameRunning(b, kPlayer1) && state >= 0x033FEC && state < 0x035380;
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
        // What a fighter is doing is the routine it runs each frame, kept as its address at the start of its block: 009236 is
        // standing, walking and crouching, 0099BC and 0099F2 a jump with nothing done in it yet, and an attack comes out the
        // frame after it is back there (as pressing a button frame by frame shows). On the frame of a hit 007AD4 stands in
        // for it, the routine itself at +AE. Bit 5 of +E3 is set while the fighter reels, is thrown, down or held in its guard,
        // and bit 2 of +E1 with it for the guard
        f.act = [](const Board &b, int p) {
            const uint32_t at = Block(p);
            uint32_t routine = Long(b, at);
            if (routine == 0x007AD4) {
                routine = Long(b, at + 0xAE);
            }
            if (routine == 0x009236 || routine == 0x0099BC || routine == 0x0099F2) {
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
        f.stageColumns = fight::Kof94Stage;
        f.start = [](Board &) {
            static bool added = false;
            if (!added) {
                added = true;
                AddHook(0x0028D0, "wide walking range", fight::Kof94Range);
                AddHook(0x0028E0, "wide walking limit", fight::Kof94Limit);
                AddHook(0x00292E, "wide push range", fight::Kof94Range);
                AddHook(0x002940, "wide push limit", fight::Kof94Limit);
                AddHook(0x0029D6, "boxes tested", fight::BoxesTested);
                AddHook(0x036EAC, "the model viewer's frame", fight::KofModelStep);
            }
        };
        f.model = &Model();
        static const colours::Description colours = fight::KofColours<Model>();
        f.colours = &colours;
        static const guest::Stages stages = fight::KofStages({0xB0, 0xEF, {{0x21, 0x29}, {0x2B, 0x2B}}, 0x0C, 528, 256, 720, fight::KofScenery::kTwoRings});
        f.stages = &stages;
        return f;
    }
} // namespace

const Game &ThisGame() {
    static const Game game = [] {
        Game g = fight::MakeGame(Facts());
        g.soundtrack = {Soundtrack::Driver::SnkTable, 0x6907, 0x00, 0, 0, 0x20, 0x0A};
        g.cd = GameCdSoundtrack(); // (a custom soundtrack from the Neo Geo CD version's disc)
        // (the driver takes the byte after each of these as a voice's or a sound's number or a setting, not as music)
        g.soundtrack.paramCmds = 1u << 0x0E | 1u << 0x14 | 1u << 0x15 | 1u << 0x18 | 1u << 0x19 | 1u << 0x1A | 1u << 0x1C;
        g.songs = GameSongs();
        return g;
    }();
    return game;
}

} // namespace neogecomp
