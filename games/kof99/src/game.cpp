// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// The King of Fighters '99: its facts for the training mode (runtime/fight.h).
//
// KOF '99 is built on KOF '98's engine (games/kof98/src): the fighters' blocks (108100 and 108300) and what is in them, the box
// slots and the box ids, life (+139), the side byte (+170) and the routine that tests the boxes (KOF '98's 003A1A, here
// 0023FC), each checked in KOF '99's own code and memory as it runs here. What is its own: teams of four, the order screen
// that makes the last of them the striker, the gauge (a word at +E8, three stocks to 9000, and Counter and Armor modes), the
// strike bombs (+1E3), and the clock (10A7E6), phase (10B048), screen edge (10B080) and select screens' blocks (10A7F6),
// each 0E to 14 bytes before KOF 2001's.
#include <algorithm>

#include "../../../runtime/fight.h"
#include "../../../runtime/native68k.h"
#include "ngcd.h"
#include "songs.h"
#include "../../../runtime/kof_wide.h"
#include "../../../runtime/kof_model.h"

namespace neogecomp {

namespace {
    constexpr uint32_t kPlayer1 = 0x108100, kSpace = 0x200;
    uint32_t Block(int player) {
        return kPlayer1 + static_cast<uint32_t>(player) * kSpace;
    }
    // (the round's clock: seconds in BCD, then the frames of the second)
    constexpr uint32_t kTeam = 0x10A7F6, kTeamSpace = 0x15;
    uint32_t Team(int player) {
        return kTeam + static_cast<uint32_t>(player) * kTeamSpace;
    }
    constexpr uint32_t kClock = 0x10A7E6, kPhase = 0x10B048, kScreenLeft = 0x10B080;

    fight::KofBoxes Boxes() {
        fight::KofBoxes k;
        k.screenLeft = kScreenLeft;
        using K = HitBox::Kind;
        const K v = HitBox::Hurt, g = HitBox::Guard, a = HitBox::Attack, p = HitBox::ShotHurt;
        // (each box id's kind, from 1: KOF '98's (Dammit's table for KOF '97): 1-8 hurt boxes, 10-11 and 56-57 guards, 12 on
        // attacks, 58 a projectile's own)
        k.kinds = {v, v, v, v, v, v, v, v, v, g, g, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a,
                   a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, g, g, p, p, p, p, p, p};
        // (the list of the objects that attack this frame, 10BED4 (read at 002414), from its third word)
        k.projectiles = 0x10BED8;
        return k;
    }
    const fight::KofBoxes &TheBoxes() {
        static const fight::KofBoxes k = Boxes();
        return k;
    }

    // The model viewer (runtime/kof_model.h). The match's stage is at 10A7AE
    const model::Description &Model() {
        static const model::Description d = [] {
            fight::KofModel k;
            k.lists = 0x0C1BCC; // (4680)
            k.records = 0x200002;
            k.pictures = {0x200002, 0, 0xE810}; // (4526)
            k.pieces = {0x240000, 0, 0x629A}; // (469C)
            k.smaBank = 0x0AD2;
            k.stand = 0x00E210;
            k.step = 0x0326FC;
            k.nothing = 0x004472;
            k.shadows = {0x0327BC, 0x03285C}; // (and the reflection in the water of one stage)
            k.screenLeft = kScreenLeft;
            k.teams[0] = Team(0) + 4;
            k.teams[1] = Team(1) + 4;
            k.team = 4;
            k.stage = 0x10A7AE;
            k.neither = {0x1E, 0x3E, 0x30, 0x31, 0x32, 0x33}; // (the faces by the life bars, and the second player's)
            k.phase = kPhase;
            k.colourNumbers = 0x0033FA;
            k.palettes = 0x3D77F0;
            k.colourNames = {"A", "D"};
            k.count = 34;
            model::Description m = fight::KofDescription(k);
            m.characters = {"K'", "Maxima", "Benimaru Nikaido", "Shingo Yabuki", "Terry Bogard", "Andy Bogard", "Joe Higashi",
                            "Mai Shiranui", "Ryo Sakazaki", "Robert Garcia", "Yuri Sakazaki", "Takuma Sakazaki", "Leona",
                            "Ralf", "Clark", "Whip", "Athena Asamiya", "Sie Kensou", "Chin Gentsai", "Bao", "King",
                            "Blue Mary", "Kasumi Todoh", "Li Xiangfei", "Kim Kaphwan", "Chang Koehan", "Choi Bounge",
                            "Jhun Hoon", "Kyo Kusanagi", "Kyo-1", "Iori Yagami", "Krizalid", "Krizalid (second form)", "Kyo-2"};
            m.stages = {"Park", "Chinatown", "Airport", "Museum", "Waterway", "Elevator", "Hidden laboratory"};
            return m;
        }();
        return d;
    }

    fight::Facts Facts() {
        fight::Facts f;
        // Secret characters: Kyo Kusanagi (bit 5) and Iori Yagami (bit 4)
        f.secretAt = 0x10EB49;
        f.secretBits = 0x30;
        // (Start training: its How to play, then the select screen, frames after both players joined, nothing pressed: both
        // sides' picks are cleared, their cursors there, 3295 after)
        f.selectAfterJoin = 3305;
        // (a side's choice is done once it has picked its four, at the select screen: each side's block, 15 bytes apart,
        // has the picks at +4 to +7, FF until made)
        f.selectClock = 0x1085D3;
        f.chosen = [](const Board &b, int p) { return fight::Byte(b, Team(p) + 7) != 0xFF; };
        // (then the order the four fight in, the last of them the striker, at the order screen, both sides at once: +0C to +0F,
        // FF from its start until placed)
        f.laterBegun = [](const Board &b) { return fight::Byte(b, Team(0) + 7) != 0xFF && fight::Byte(b, Team(1) + 7) != 0xFF; };
        f.laterChosen = [](const Board &b, int p) {
            for (uint32_t i = 0xC; i <= 0xF; i++) {
                if (fight::Byte(b, Team(p) + i) == 0xFF) {
                    return false;
                }
            }
            return true;
        };
        // (bit 7 of the byte at +170 of a fighter's block is set while the computer plays it, as in KOF '97: the side's routine
        // calls the computer's input routine while it is set. The block is the one of the fighter now on, so a team's next
        // member is taken the same way)
        f.givenToPerson = [](Board &b, int p) {
            fight::SetByte(b, Block(p) + 0x170, fight::Byte(b, Block(p) + 0x170) & 0x7F);
        };
        f.fighting = [](const Board &b) { return fight::GameRunning(b, kPlayer1) && fight::Byte(b, kPhase) != 0; };
        // (the phase is set for the whole of a team battle, its fighters' rounds one after the other: each time it is set
        // a match begins, the next opponents' team or a rematch)
        f.round = [](const Board &) { return 1; };
        f.roundIsMatch = true;
        f.screenX = [](const Board &b, int p) { return fight::Word(b, Block(p) + 0x18) - fight::Word(b, kScreenLeft); };
        f.airborne = [](const Board &b, int p) { return fight::Word(b, Block(p) + 0x26) < 214; };
        f.facingRight = [](const Board &b, int p) { return (fight::Byte(b, Block(p) + 0x31) & 1) != 0; };
        // (signed: a knock-out takes it below nought, FA to FF, for some frames before the next fighter's comes)
        f.life = [](const Board &b, int p) { return std::max(0, static_cast<int>(static_cast<int8_t>(fight::Byte(b, Block(p) + 0x139)))); };
        f.setLife = [](Board &b, int p, int life) { fight::SetByte(b, Block(p) + 0x139, static_cast<uint8_t>(life)); };
        f.lifeFull = 0x65;
        f.fillPower = [](Board &b, int p) {
            // (the gauge, a word: three stocks of 3000, full at 9000 (the game's own test of a full gauge at 00FF46), where
            // A+B+C starts Counter or Armor mode. While a mode runs (bit 4 of +E0, set as it starts at 00FF3E, tested before
            // a super at 010492) the gauge is left to drain, so the mode ends. And the strike bombs, +1E3: three)
            if (!(fight::Byte(b, Block(p) + 0xE0) & 0x10) && (fight::Word(b, Block(p) + 0xE8) & 0xFFFF) < 0x9000) {
                fight::SetWord(b, Block(p) + 0xE8, 0x9000);
            }
            if (fight::Byte(b, Block(p) + 0x1E3) < 3) {
                fight::SetByte(b, Block(p) + 0x1E3, 3);
            }
        };
        f.clockValue = [](const Board &b) { return fight::Word(b, kClock) & 0xFFFF; };
        // (only the seconds, once they have begun to count down: the round's intro has its own value there, which the game
        // waits on)
        f.holdClock = [](Board &b) {
            if (fight::Byte(b, kClock) < 0x60) {
                fight::SetByte(b, kClock, 0x60);
            }
        };
        f.act = [](const Board &b, int p) {
            const uint32_t at = Block(p);
            if (fight::Byte(b, at + 0x1B0)) {
                return fight::Act::Hit; // (the game's own: reeling, the combo going on)
            }
            // (what the fighter may do now: bits for what it may start, 0F anything, 0 nothing; bit 0 a normal attack: with
            // it the fighter can act, as pressing a button frame by frame shows. A move's last frames have only a
            // special's cancel, a guard's last frames everything but walking) and what it is busy with (4 a guard)
            const bool free = (fight::Byte(b, at + 0xF4) & 1) != 0;
            if (free) {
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
            fight::KofStage<0x10B080>(b);
            // Two columns per portrait in 99. Their slots follow the actors.
            const auto &v = b.video.s.vram;
            for (int n = 1; n + 3 < 381; ++n) {
                if (v[0x8400 + n] >> 7 == 280 && v[0x8402 + n] >> 7 == 8 &&
                    v[0x8200 + n] == ((512 - 26) << 7 | 2) && v[0x8202 + n] == v[0x8200 + n]) {
                    b.video.sceneOffset[n] = b.video.sceneOffset[n + 2] = b.video.viewLeft + NeoVideo::kMargin;
                    break;
                }
            }
        };
        f.start = [](Board &) {
            static bool added = false;
            if (!added) {
                added = true;
                AddHook(0x0A1656, "wide walls", fight::KofWalls);
                AddHook(0x0A1832, "wide camera", fight::KofCamera);
                AddHook(0x0023FC, "boxes tested", fight::BoxesTested);
                AddHook(0x0326FC, "the model viewer's frame", fight::KofModelStep);
            }
        };
        f.model = &Model();
        static const colours::Description colours = fight::KofColours<Model>();
        f.colours = &colours;
        static const guest::Stages stages = fight::KofStages({0x90, 0xEF, {{0x22, 0x2A}, {0x2C, 0x2E}}});
        f.stages = &stages;
        return f;
    }
} // namespace

const Game &ThisGame() {
    static const Game game = [] {
        Game g = fight::MakeGame(Facts());
        g.soundtrack = {Soundtrack::Driver::SnkTable, 0x3038, 0x20, 0, 0, 0x20, 0x0A};
        // (the driver takes the byte after each of these as a voice's or a sound's number or a setting, not as music)
        g.soundtrack.paramCmds = 1u << 0x0E | 1u << 0x15 | 1u << 0x16 | 1u << 0x17 | 1u << 0x18 | 1u << 0x19 | 1u << 0x1A | 1u << 0x1B | 1u << 0x1C | 1u << 0x1D | 1u << 0x1E;
        g.soundtrack.twoParamCmds = 1u << 0x14; // (a bank's command and its voice, both)
        g.songs = GameSongs();
        g.cd = GameCdSoundtrack(); // (a custom soundtrack from the Neo Geo CD version's disc)
        return g;
    }();
    return game;
}

} // namespace neogecomp
