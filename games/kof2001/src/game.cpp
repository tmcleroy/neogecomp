// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// The King of Fighters 2001: its facts for the training mode (runtime/fight.h).
//
// KOF 2001 is built on the engine KOF 2002 (games/kof2002/src) has after it: the fighters' blocks (108100 and 108300),
// the box slots and what each box id is, the side byte (+171), life (+138, full at 66), the stocks (+1E3), the clock
// (10A7D2), the screen's left edge (10B08E) and the select screens' blocks (10A7E2, 26 apart) are at the same places, each
// checked in KOF 2001's own code and memory as it runs here. What is its own: teams of four, of whom up to three are
// strikers, the order screen that says which, the stocks a side may hold (one, and one more for each striker) and the
// routine that tests the boxes (0024E6).
#include "../../../runtime/fight.h"
#include "../../../runtime/native68k.h"
#include "../../../runtime/places.h"
#include "ps2.h"
#include "songs.h"
#include "../../../runtime/kof_wide.h"
#include "../../../runtime/kof_model.h"

namespace neogecomp {

namespace {
    constexpr uint32_t kPlayer1 = 0x108100, kSpace = 0x200;
    uint32_t Block(int player) {
        return kPlayer1 + static_cast<uint32_t>(player) * kSpace;
    }
    // (the round's clock: seconds in BCD, then the frames of the second; the screen's left edge, as the sprites are
    // drawn; and a word that is nought outside a fight)
    constexpr uint32_t kClock = 0x10A7D2, kScreenLeft = 0x10B08E, kPhase = 0x10B056;
    // (each side's block at the select screens, 26 bytes apart: the team's four picks at +4 to +7, FF until made; then,
    // from the order screen, the fighters in their order at +0C to +0F and the strikers at +16 to +18, FF until placed)
    constexpr uint32_t kTeam = 0x10A7E2, kTeamSpace = 0x26;
    constexpr uint32_t kSelecting = 0x10A784;
    uint32_t Team(int player) {
        return kTeam + static_cast<uint32_t>(player) * kTeamSpace;
    }

    fight::KofBoxes Boxes() {
        fight::KofBoxes k;
        k.side = 0x171;
        k.screenLeft = kScreenLeft;
        using K = HitBox::Kind;
        const K v = HitBox::Hurt, g = HitBox::Guard, a = HitBox::Attack, p = HitBox::ShotHurt;
        // (each box id's kind, from 1: KOF 2002's. The box test's table (0027D4, one entry an id) sends each id where KOF
        // 2002's does: 17 (23) is a hurt box)
        k.kinds = {v, v, v, v, v, v, v, v, v, g, g, a, a, a, a, a, a, a, a, a, a, a, v, a, a, a, a, a, a, a, a, a,
                   a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, g, g, p, p, p, p, p, p};
        // (the list of the objects that attack this frame (10BEE2, read at 0024FA), from its third word)
        k.projectiles = 0x10BEE6;
        return k;
    }
    const fight::KofBoxes &TheBoxes() {
        static const fight::KofBoxes k = Boxes();
        return k;
    }

    // The model viewer (runtime/kof_model.h). The match's stage is at 10A79A
    const model::Description &Model() {
        static const model::Description d = [] {
            fight::KofModel k;
            k.lists = At(0x0C4356); // (68E8)
            k.records = 0x200002;
            k.pictures = {0x200002, 0x400000}; // (67B2)
            k.pieces = {0x007624, 0x200000}; // (6908)
            k.piecesTables = true;
            k.bank = 0x300000;
            k.twoSets = 39; // (May Lee)
            k.stand = At(0x03293E);
            k.step = At(0x01D926);
            k.nothing = 0x0066F8;
            k.shadows = {At(0x01D95C)};
            k.screenLeft = kScreenLeft;
            k.teams[0] = Team(0) + 4;
            k.teams[1] = Team(1) + 4;
            k.team = 4;
            k.stage = 0x10A79A;
            // (the second player's; the clock, all of D0 to DF; and the faces by the life bars)
            k.own = {{0x10, 0x2F}, {0xE0, 0xEF}};
            k.neither = {0x20, 0xF4, 0xF5};
            for (int n = 0xD0; n < 0xE0; n++) {
                k.neither.push_back(static_cast<uint8_t>(n));
            }
            k.phase = kPhase;
            k.colourNumbers = 0x003584;
            k.palettes = 0x485122;
            k.colourNames = {"A", "D"};
            k.colourRows = 0x00FF;
            k.secondColours = 0x20;
            k.count = 42;
            model::Description m = fight::KofDescription(k);
            m.characters = {"K'", "Maxima", "Whip", "Lin", "Kyo Kusanagi", "Benimaru Nikaido", "Goro Daimon", "Shingo Yabuki",
                            "Iori Yagami", "Vanessa", "Seth", "Ramon", "Leona", "Ralf", "Clark", "Heidern", "Terry Bogard",
                            "Andy Bogard", "Joe Higashi", "Blue Mary", "Ryo Sakazaki", "Robert Garcia", "Yuri Sakazaki",
                            "Takuma Sakazaki", "King", "Mai Shiranui", "Hinako Shijou", "Li Xiangfei", "Kula Diamond", "Foxy",
                            "K9999", "Angel", "Athena Asamiya", "Sie Kensou", "Chin Gentsai", "Bao", "Kim Kaphwan",
                            "Chang Koehan", "Choi Bounge", "May Lee", "Zero", "Igniz"};
            m.stages = {"Japan", "Italy", "Mexico", "USA", "China", "Korea", "Circuit", "Zero's", "Igniz's"};
            return m;
        }();
        return d;
    }

    // (the most stocks a side can hold: one, and one more for each of its strikers, whose number its fighter's block has
    // at +1F0; the game's own test at 034AD2)
    int MostStocks(const Board &b, int p) {
        return fight::Byte(b, Block(p) + 0x1F0) + 1;
    }

    fight::Facts Facts() {
        fight::Facts f;
        // (Start training: its How to play, then the select screen, frames after both players joined, nothing pressed: the
        // select screen begins 2041 after, and both sides' picks are cleared, their cursors there, 2151 after)
        f.selectAfterJoin = SelectAfterJoin(2160);
        // (a side's choice is done once it has picked its four fighters, at the select screen, or its one in a home
        // console's Single play and Single VS: bit 0 of the byte at 10A7E1, set for a team, as the game tests it at 00EA70)
        f.selectClock = 0x101D75;
        f.selectClockStep = 6;
        f.chosen = [](const Board &b, int p) {
            return fight::Byte(b, Team(p) + (fight::Byte(b, 0x10A7E1) & 1 ? 7 : 4)) != 0xFF;
        };
        // (then the order they fight in and which of them are strikers, at the order screen, both sides at once. The byte at
        // 10A784 is 4 while the team select runs (the game's start of it, 00F7CC); a side is done once all four are placed)
        f.laterBegun = [](const Board &b) {
            return fight::Byte(b, kSelecting) != 4 && fight::Byte(b, Team(0) + 7) != 0xFF && fight::Byte(b, Team(1) + 7) != 0xFF;
        };
        f.laterChosen = [](const Board &b, int p) {
            int placed = 0;
            for (const uint32_t at : {0x0Cu, 0x0Du, 0x0Eu, 0x0Fu, 0x16u, 0x17u, 0x18u}) {
                placed += fight::Byte(b, Team(p) + at) != 0xFF;
            }
            return placed >= 4;
        };
        // (bit 7 of the byte at +171 of a fighter's block is set while the computer plays it (the game's start of a
        // computer's fighter sets it, 000AA6, 000ADA); a person has it clear. The block is the one of the fighter now on,
        // so a team's next member is taken the same way)
        f.givenToPerson = [](Board &b, int p) {
            fight::SetByte(b, Block(p) + 0x171, fight::Byte(b, Block(p) + 0x171) & 0x7F);
        };
        f.fighting = [](const Board &b) { return fight::GameRunning(b, kPlayer1) && fight::Byte(b, kPhase) != 0; };
        // (the phase is set for the whole of a team battle, its fighters' rounds one after the other: each time it is set
        // a match begins, the next opponents' team or a rematch)
        f.round = [](const Board &) { return 1; };
        f.roundIsMatch = true;
        f.screenX = [](const Board &b, int p) { return fight::Word(b, Block(p) + 0x18) - fight::Word(b, kScreenLeft); };
        // (the height above the ground: +26, KOF '97's test, is the place on the screen, which moves with the camera)
        f.airborne = [](const Board &b, int p) { return fight::Word(b, Block(p) + 0x20) > 0; };
        f.facingRight = [](const Board &b, int p) { return (fight::Byte(b, Block(p) + 0x31) & 1) != 0; };
        f.life = [](const Board &b, int p) { return fight::Word(b, Block(p) + 0x138); };
        f.setLife = [](Board &b, int p, int life) { fight::SetWord(b, Block(p) + 0x138, static_cast<uint16_t>(life)); };
        f.lifeFull = 0x66;
        f.fillPower = [](Board &b, int p) {
            // (every stock the side can hold: with them all the gauge stays where it is, as the game fills it only while a
            // stock is to be had, 034228)
            const int most = MostStocks(b, p);
            if (fight::Byte(b, Block(p) + 0x1E3) < most) {
                fight::SetByte(b, Block(p) + 0x1E3, static_cast<uint8_t>(most));
            }
        };
        f.clockValue = [](const Board &b) { return fight::Word(b, kClock) & 0xFFFF; };
        // (only the seconds, once the round has given them: before, the clock is nought, and the game sets it)
        f.holdClock = [](Board &b) {
            const uint8_t seconds = fight::Byte(b, kClock);
            if (seconds && seconds < 0x60) {
                fight::SetByte(b, kClock, 0x60);
            }
        };
        f.act = [](const Board &b, int p) {
            const uint32_t at = Block(p);
            if (fight::Byte(b, at + 0x1B0)) {
                return fight::Act::Hit; // (the game's own: reeling, the combo going on)
            }
            // (what the fighter may do now: bits for what it may start, 0F anything, 0 nothing; bit 0 a normal attack: with
            // it the fighter can act) and what it is busy with (4 a guard)
            if (fight::Byte(b, at + 0xF4) & 1) {
                return fight::Act::Free;
            }
            if (fight::Byte(b, at + 0xE0) == 4) {
                return fight::Act::Guard;
            }
            return fight::Act::Busy;
        };
        f.boxes = [](const Board &b, std::vector<HitBox> &out) { fight::ReadKofBoxes(TheBoxes(), b, out); };
        f.boxKinds = fight::KofBoxKinds(TheBoxes());
        // (the routine that tests every attack against every fighter: an attack that lands is taken in there, its bit
        // cleared, so after the frame it is gone)
        f.stageColumns = [](Board &b) {
            fight::KofStage<0x10B08E>(b);
            // The clock (three frame columns and two digits) is followed
            // by both portraits. The earlier sprites are actors and effects.
            const auto &v = b.video.s.vram;
            for (int n = 1; n + 10 < 381; ++n) {
                if (v[0x8400 + n] >> 7 == 140 && v[0x8405 + n] == 0 && v[0x8408 + n] >> 7 == 272 &&
                    v[0x8205 + n] == ((512 - 16) << 7 | 3) && v[0x8208 + n] == v[0x8205 + n]) {
                    for (int i = 0; i < 11; ++i) {
                        b.video.sceneOffset[n + i] = b.video.viewLeft + NeoVideo::kMargin;
                    }
                    break;
                }
            }
        };
        f.start = [](Board &) {
            static bool added = false;
            if (!added) {
                added = true;
                AddHook(At(0x09F530), "wide walls", fight::KofWalls);
                AddHook(At(0x09F710), "wide camera", fight::KofCamera);
                AddHook(0x0024E6, "boxes tested", fight::BoxesTested);
                AddHook(At(0x01D926), "the model viewer's frame", fight::KofModelStep);
            }
        };
        f.model = &Model();
        static const colours::Description colours = fight::KofColours<Model>();
        f.colours = &colours;
        static const guest::Stages stages = fight::KofStages({0x70, 0xAF, {{0x23, 0x2E}, {0x30, 0x30}, {0x32, 0x34}}});
        f.stages = &stages;
        return f;
    }
} // namespace

const Game &ThisGame() {
    static const Game game = [] {
        Game g = fight::MakeGame(Facts());
        // (a byte follows each of 15 to 1F: the number of a sound or a voice of that kind; the driver's own table, 0D7B)
        g.soundtrack = {Soundtrack::Driver::SnkTable, 0x307C, 0x20, 0, 0, 0x20, 0x0A, 0xFFE00000u};
        g.soundtrack.paramCmds = 1u << 0x0E | 1u << 0x15 | 1u << 0x16 | 1u << 0x17 | 1u << 0x18 | 1u << 0x19 | 1u << 0x1A | 1u << 0x1B | 1u << 0x1C | 1u << 0x1D | 1u << 0x1E | 1u << 0x1F;
        g.soundtrack.twoParamCmds = 1u << 0x14; // (a bank's command and its voice, both)
        g.songs = GameSongs();
        g.ps2 = GamePs2Soundtrack(); // (a custom soundtrack from the PlayStation 2 version's disc)
        return g;
    }();
    return game;
}

} // namespace neogecomp
