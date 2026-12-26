// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// The King of Fighters '98: its facts for the training mode (runtime/fight.h).
//
// KOF '98 is built on KOF '97's engine: the fighters' blocks (108100 and 108300) and what is in them, the box slots and
// the box ids are KOF '97's (games/kof97/src), each checked in KOF '98's own memory as it runs here. What moved: the
// round's phase (10B094), the screen's left edge (10B0CC), the select screens' counts (10A84D) and the routine that
// tests the boxes (003A1A), each found from KOF '97's.
#include "../../../runtime/fight.h"
#include "../../../runtime/native68k.h"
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
    constexpr uint32_t kClock = 0x10A83A, kPhase = 0x10B094;

    fight::KofBoxes Boxes() {
        fight::KofBoxes k;
        k.screenLeft = 0x10B0CC;
        using K = HitBox::Kind;
        const K v = HitBox::Hurt, g = HitBox::Guard, a = HitBox::Attack, p = HitBox::ShotHurt;
        // (each box id's kind, from 1: Dammit's table for KOF '97, the ids KOF '98 uses the same: 1-8 its hurt boxes,
        // 10-11 and 56-57 guards, 12 on attacks, 58 a projectile's own)
        k.kinds = {v, v, v, v, v, v, v, v, v, g, g, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a,
                   a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, g, g, p, p, p, p, p, p};
        // (the list of the objects that attack this frame, from its third word: KOF '97's 10BF22, two bytes on)
        k.projectiles = 0x10BF24;
        return k;
    }
    const fight::KofBoxes &TheBoxes() {
        static const fight::KofBoxes k = Boxes();
        return k;
    }

    // The model viewer (runtime/kof_model.h). The teams are at 10A84E and 10A85F, three characters each (FF: none yet), the
    // match's stage at 10A7EA
    const model::Description &Model() {
        static const model::Description d = [] {
            fight::KofModel k;
            k.lists = 0x0B9536;
            k.records = 0x200002;
            k.pictures = {0x200002, 0x200000}; // (5C74)
            k.pieces = {0x240000, 0x200000}; // (5DD0)
            k.bank = 0x300000;
            k.stand = 0x013AA2;
            k.step = 0x08D330;
            k.nothing = 0x005BAE;
            k.shadows = {0x0361C2};
            k.others = {0x035B5A, 0x035726}; // (the team beside the fight; the faces by the life bars)
            k.screenLeft = 0x10B0CC;
            k.teams[0] = 0x10A84E;
            k.teams[1] = 0x10A85F;
            k.stage = 0x10A7EA;
            for (int n = 0; n < 38; n++) {
                k.characters.push_back(n);
            }
            for (int n : {21, 22, 23}) {
                k.characters.push_back(n | fight::KofModel::kOther);
            }
            k.notSecondRows = 1u << 7;
            k.colourNumbers = 0x004A1A;
            k.palettes = 0x3D77F0;
            k.otherColours = 0x11;
            // (Rugal's: 00495A)
            k.otherVersion = [](const Board &b, uint32_t at) { return fight::Word(b, at + 0x70) == 0x24 && fight::Byte(b, at + 0x1D6); };
            k.phase = kPhase;
            model::Description m = fight::KofDescription(k);
            m.characters = {"Kyo Kusanagi", "Benimaru Nikaido", "Goro Daimon", "Terry Bogard", "Andy Bogard", "Joe Higashi",
                            "Ryo Sakazaki", "Robert Garcia", "Yuri Sakazaki", "Leona", "Ralf", "Clark", "Athena Asamiya",
                            "Sie Kensou", "Chin Gentsai", "Chizuru Kagura", "Mai Shiranui", "King", "Kim Kaphwan", "Chang Koehan",
                            "Choi Bounge", "Yashiro Nanakase", "Shermie", "Chris", "Ryuji Yamazaki", "Blue Mary", "Billy Kane",
                            "Iori Yagami", "Mature", "Vice", "Heidern", "Takuma Sakazaki", "Saisyu Kusanagi", "Heavy D!",
                            "Lucky Glauber", "Brian Battler", "Rugal Bernstein", "Shingo Yabuki", "Orochi Yashiro",
                            "Orochi Shermie", "Orochi Chris"};
            m.stages = {"City street", "Lakeside", "Harbour", "Bazaar", "Palace", "Rail yard", "Old temple", "Slums", "Rugal's"};
            return m;
        }();
        return d;
    }

    fight::Facts Facts() {
        fight::Facts f;
        // (Start training: its How to play, then the select screen with its mode select, frames after both players joined,
        // nothing pressed)
        f.selectAfterJoin = 2210;
        // (a side's choice is done once it has picked its three fighters, at the select screen: the count of each side's
        // team so far, 0x11 apart; the mode before it is a part of the same choice, player 1 chooses on after it for
        // player 2)
        f.selectClock = 0x1085D3;
        f.chosen = [](const Board &b, int p) { return fight::Byte(b, 0x10A84D + 0x11 * static_cast<uint32_t>(p)) >= 3; };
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
        f.screenX = [](const Board &b, int p) { return fight::Word(b, Block(p) + 0x18) - fight::Word(b, 0x10B0CC); };
        f.airborne = [](const Board &b, int p) { return fight::Word(b, Block(p) + 0x26) < 214; };
        f.facingRight = [](const Board &b, int p) { return (fight::Byte(b, Block(p) + 0x31) & 1) != 0; };
        f.life = [](const Board &b, int p) { return static_cast<int>(fight::Byte(b, Block(p) + 0x139)); };
        f.setLife = [](Board &b, int p, int life) { fight::SetByte(b, Block(p) + 0x139, static_cast<uint8_t>(life)); };
        f.lifeFull = 0x67;
        f.fillPower = [](Board &b, int p) {
            // (just short of full: a full gauge would start Extra mode's MAX by itself), and Advanced mode's three stocks
            if (fight::Byte(b, Block(p) + 0xE8) < 0x7F) {
                fight::SetByte(b, Block(p) + 0xE8, 0x7F);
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
        f.stageColumns = fight::KofStage<0x10B0CC>;
        // Secret characters: a fighter chosen with Start held is its other version, and Rugal's (character 24) is there
        // only where the BIOS says it is a home console (10FD82). The two places that ask it, as on the home console: the
        // choice itself (28758, on to its test of Start) and the picture and name shown while Start is held (28DE4)
        f.secretHooks = true;
        f.start = [](Board &) {
            static bool added = false;
            if (!added) {
                added = true;
                AddHook(0x090E1A, "wide walls", fight::KofWalls);
                AddHook(0x090FF8, "wide camera", fight::KofCamera);
                AddHook(0x028758, "Rugal chosen", [](M68K &c) {
                    if (!fight::SecretOn() || (c.d[1] & 0xFF) != 0x24) {
                        return false;
                    }
                    c.bus.Write8(c.a[0] + 4 + static_cast<uint32_t>(static_cast<int16_t>(c.d[0])), 0x24);
                    c.pc = 0x0287BE;
                    return true;
                });
                AddHook(0x028DE4, "Rugal shown", [](M68K &c) {
                    if (!fight::SecretOn() || (c.d[0] & 0xFF) != 0x24) {
                        return false;
                    }
                    c.d[0] = (c.d[0] & ~0xFFu) | 0x29;
                    c.pc = 0x028DF6;
                    return true;
                });
                AddHook(0x003A1A, "boxes tested", fight::BoxesTested);
                AddHook(0x08D330, "the model viewer's frame", fight::KofModelStep);
            }
        };
        f.model = &Model();
        static const colours::Description colours = fight::KofColours<Model>();
        f.colours = &colours;
        static const guest::Stages stages = fight::KofStages({0x90, 0xEF, {{0x30, 0x48}, {0x51, 0x55}}});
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
        return g;
    }();
    return game;
}

} // namespace neogecomp
