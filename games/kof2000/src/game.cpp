// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// The King of Fighters 2000: its facts for the training mode (runtime/fight.h).
//
// KOF 2000 is built on KOF '99's engine (games/kof99/src), itself KOF '98's: the fighters' blocks (108100 and 108300) and
// what is in them, the box slots and ids, life (+139, full at 66 here), the side byte (+170), the gauge (a word at +E8) and
// the clock (10A7E6), phase (10B048), screen edge (10B080) and select screens' blocks (10A7F6), each checked in KOF 2000's
// own code and memory as it runs here. What is its own: the routine that tests the boxes (0025C8), the strikers' stocks
// (+1E3, up to five, taken from the gauge), and the select screen, its picks counted at +3 of a side's block.
#include <algorithm>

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
    constexpr uint32_t kTeam = 0x10A7F6, kTeamSpace = 0x15;
    uint32_t Team(int player) {
        return kTeam + static_cast<uint32_t>(player) * kTeamSpace;
    }
    // (4 while the select screen takes picks)
    constexpr uint32_t kSelecting = 0x10A784;
    // (the round's clock: seconds in BCD, then the frames of the second)
    constexpr uint32_t kClock = 0x10A7E6, kPhase = 0x10B048, kScreenLeft = 0x10B080;

    fight::KofBoxes Boxes() {
        fight::KofBoxes k;
        k.screenLeft = kScreenLeft;
        using K = HitBox::Kind;
        const K v = HitBox::Hurt, g = HitBox::Guard, a = HitBox::Attack, p = HitBox::ShotHurt;
        // (each box id's kind, from 1: KOF '98's and '99's (Dammit's table for KOF '97): 1-8 hurt boxes, 10-11 and 56-57 guards, 12 on
        // attacks, 58 a projectile's own)
        k.kinds = {v, v, v, v, v, v, v, v, v, g, g, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a,
                   a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, g, g, p, p, p, p, p, p};
        // (the list of the objects that attack this frame, 10BED4 (read at 0025DC), from its third word)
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
            k.lists = 0x0D735C; // (55E6)
            k.records = 0x200002;
            k.pictures = {0x200002, 0, 0xE141}; // (54D0)
            k.pieces = {0x238000, 0, 0xF147}; // (55FE)
            k.offsets = true;
            k.smaBank = 0x4154;
            k.stand = 0x01455A;
            k.step = 0x0372C2;
            k.nothing = 0x005420;
            k.shadows = {0x037366, 0x037462, 0x0374D4}; // (and on the wet floor of one stage, the reflections)
            k.screenLeft = kScreenLeft;
            k.teams[0] = Team(0) + 4;
            k.teams[1] = Team(1) + 4;
            k.team = 4;
            k.stage = 0x10A7AE;
            k.neither = {0x1F, 0x3F, 0x30, 0x31, 0x32, 0x33}; // (the faces by the life bars, and the second player's)
            k.phase = kPhase;
            k.colourNumbers = 0x003AFA;
            k.palettes = 0x1C77F0;
            k.colourNames = {"A", "D"};
            k.count = 36;
            model::Description m = fight::KofDescription(k);
            m.characters = {"K'", "Maxima", "Benimaru Nikaido", "Shingo Yabuki", "Terry Bogard", "Andy Bogard", "Joe Higashi",
                            "Mai Shiranui", "Ryo Sakazaki", "Robert Garcia", "Yuri Sakazaki", "Takuma Sakazaki", "Leona",
                            "Ralf", "Clark", "Whip", "Athena Asamiya", "Sie Kensou", "Chin Gentsai", "Bao", "King",
                            "Blue Mary", "Kasumi Todoh", "Hinako Shijou", "Kim Kaphwan", "Chang Koehan", "Choi Bounge",
                            "Jhun Hoon", "Kyo Kusanagi", "Ramon", "Iori Yagami", "Vanessa", "Lin", "Seth", "Kula Diamond",
                            "Zero"};
            m.stages = {"Factory", "Shipyard", "Ruins", "Desert", "Korea", "Aquarium", "Castle hall", "Factory (snow)", "Shipyard (snow)"};
            return m;
        }();
        return d;
    }

    fight::Facts Facts() {
        fight::Facts f;
        // (Start training: its How to play, then the select screen, frames after both players joined, nothing pressed: the
        // select screen is up (10A784 is 4) 2793 after, its picks taken a little later)
        f.selectAfterJoin = SelectAfterJoin(2874);
        // (a side's choice is done once it has picked its four, at the select screen: each side's block, 15 bytes apart,
        // counts its picks at +3 and has them at +4 to +7)
        f.selectClock = 0x1085D3;
        f.chosen = [](const Board &b, int p) { return fight::Byte(b, Team(p) + 3) >= 4; };
        // (then the order the four fight in, the last of them the striker, at the order screen, both sides at once: it begins
        // as the select screen's flag, 10A784, leaves 4, and +0C to +0F are FF from then until placed)
        f.laterBegun = [](const Board &b) { return fight::Byte(b, kSelecting) != 4; };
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
        f.lifeFull = 0x66;
        f.fillPower = [](Board &b, int p) {
            // (the gauge, a word: three stocks of 3000, full at 9000 (the game's own test of a full gauge at 015E02), where
            // A+B+C starts Counter or Armor mode. While a mode runs (bit 4 of +E0, set as it starts at 015E18) the gauge is
            // left to drain, so the mode ends)
            if (!(fight::Byte(b, Block(p) + 0xE0) & 0x10) && (fight::Word(b, Block(p) + 0xE8) & 0xFFFF) < 0x9000) {
                fight::SetWord(b, Block(p) + 0xE8, 0x9000);
            }
            // (the strikers' stocks, +1E3: three as a fight starts, one used by each call; more can be had from the gauge, up
            // to five (015384), which are left)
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
            // Two columns per portrait in 2000. Their slots follow the actors.
            const auto &v = b.video.s.vram;
            for (int n = 1; n + 3 < 381; ++n) {
                if (v[0x8400 + n] >> 7 == 280 && v[0x8402 + n] >> 7 == 8 &&
                    v[0x8200 + n] == ((512 - 13) << 7 | 3) && v[0x8202 + n] == v[0x8200 + n]) {
                    b.video.sceneOffset[n] = b.video.sceneOffset[n + 2] = b.video.viewLeft + NeoVideo::kMargin;
                    break;
                }
            }
        };
        f.secretHooks = !kAlwaysSecret; // (a hack that has them at its own select screen: no switch, no hooks' work)
        f.start = [](Board &) {
            static bool added = false;
            if (!added) {
                added = true;
                // Secret characters: Kula's place in the select screen's grid is open while bit 4 of 10EB9D is set. The select
                // screen's start sets it only where the BIOS says it is a home console (10FD82), and an arcade's waits for a
                // code (0290E0). Set here as on the home console, her picture put up with the others' (27A44's test of it)
                AddHook(0x02778A, "Kula in the grid", [](M68K &c) {
                    if (!fight::SecretOn()) {
                        return false;
                    }
                    c.bus.Write8(0x10EB9D, c.bus.Read8(0x10EB9D) | 0x10);
                    c.pc = 0x02779E;
                    return true;
                });
                AddHook(0x027A38, "Kula's picture", [](M68K &c) {
                    if (!fight::SecretOn() || c.bus.Read8(0x10A7F5) == 6) {
                        return false;
                    }
                    c.bus.Write8(c.a[4] + 0x174, 0);
                    c.pc = 0x027A4C;
                    return true;
                });
                AddHook(0x08A664, "wide walls", fight::KofWalls);
                AddHook(0x08A838, "wide camera", fight::KofCamera);
                AddHook(0x0025C8, "boxes tested", fight::BoxesTested);
                AddHook(0x0372C2, "the model viewer's frame", fight::KofModelStep);
            }
        };
        f.model = &Model();
        static const colours::Description colours = fight::KofColours<Model>();
        f.colours = &colours;
        static const guest::Stages stages = fight::KofStages({0x90, 0xEF, {{0x22, 0x2E}}});
        f.stages = &stages;
        return f;
    }
} // namespace

const Game &ThisGame() {
    static const Game game = [] {
        Game g = fight::MakeGame(Facts());
        // (its table of commands is at 307C, as in KOF 2001 and 2003: KOF '99's 3038 holds other things here)
        g.soundtrack = {Soundtrack::Driver::SnkTable, 0x307C, 0x20, 0, 0, 0x20, 0x0A};
        // (the driver takes the byte after each of these as a voice's or a sound's number or a setting, not as music)
        g.soundtrack.paramCmds = 1u << 0x0E | 1u << 0x15 | 1u << 0x16 | 1u << 0x17 | 1u << 0x18 | 1u << 0x19 | 1u << 0x1A | 1u << 0x1B | 1u << 0x1C | 1u << 0x1D | 1u << 0x1E | 1u << 0x1F;
        g.soundtrack.twoParamCmds = 1u << 0x14; // (a bank's command and its voice, both)
        g.songs = GameSongs();
        g.ps2 = GamePs2Soundtrack(); // (a custom soundtrack from the PlayStation 2 version's disc)
        return g;
    }();
    return game;
}

} // namespace neogecomp
