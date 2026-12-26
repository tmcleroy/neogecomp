// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// The King of Fighters 2002: its facts for the training mode (runtime/fight.h).
//
// KOF 2002 is built on the engine of KOF '97 and '98 (games/kof97/src, games/kof98/src): the fighters' blocks (108100
// and 108300), their places, the box slots and what each box id is are theirs, each checked in KOF 2002's own memory as
// it runs here. What moved or changed, found from the game's own code: the side byte (+171: bit 0 the side, bit 7 set
// while the computer plays it), life (a word at +138, full at 66), the power gauge and its stocks (a stock gained each
// time the gauge at +E8 reaches 4200, up to three for a team's first fighter, four for its second and five for its
// third), the round's clock (10A7D2), the screen's left edge (10B08E), the select screens' team bytes (10A7E2, 26
// apart) and the routine that tests the boxes (0024CE).
#include "../../../runtime/fight.h"
#include "../../../runtime/native68k.h"
#include "../../../runtime/places.h"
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
    // drawn: KOF '98's 10B0CC; and the word KOF '98 has at 10B094, nought outside a fight, KOF 2002's at 10B056)
    constexpr uint32_t kClock = 0x10A7D2, kScreenLeft = 0x10B08E, kPhase = 0x10B056;
    // (each side's block at the select screens, 26 bytes apart: the team's three picks at +4, +5 and +6, FF until made,
    // and at +3 which of the team is fighting now (0 the first))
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
        // (each box id's kind, from 1: KOF '98's, but for 17 (23), which the box test's table (0027BC, one entry an id)
        // no longer takes for an attack: it is a hurt box there, one only some attacks reach (002922))
        k.kinds = {v, v, v, v, v, v, v, v, v, g, g, a, a, a, a, a, a, a, a, a, a, a, v, a, a, a, a, a, a, a, a, a,
                   a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, g, g, p, p, p, p, p, p};
        // (the list of the objects that attack this frame (10BEE2, as KOF '98's 10BF20), from its third word)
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
            k.lists = 0x0C4D6C; // (65F4)
            k.records = 0x200002;
            k.pictures = {0x200002, 0x400000}; // (64B6)
            k.pieces = {0x007330, 0x200000}; // (6614)
            k.piecesTables = true;
            k.bank = 0x300000;
            k.twoSets = 20; // (May Lee)
            k.stand = 0x02DE48;
            k.step = 0x014FCE;
            k.nothing = 0x0063FC;
            k.shadows = {0x01501C};
            k.screenLeft = kScreenLeft;
            k.teams[0] = Team(0) + 4;
            k.teams[1] = Team(1) + 4;
            k.stage = 0x10A79A;
            k.own = {{0x10, 0x2F}, {0xE0, 0xEF}}; // (its own, and the effects'; the stages' are from 30 on)
            k.neither = {0x20, 0xF4, 0xF5}; // (the second player's, and the faces by the life bars)
            k.colourNumbers = 0x0B18AA;
            k.palettes = 0x486B62;
            k.count = 41;
            k.colourRows = 0x00FF;
            k.secondColours = 0x20;
            // (the Orochi versions of Yashiro, Shermie and Chris: 02093C)
            k.otherVersion = [](const Board &b, uint32_t at) {
                const int number = fight::Word(b, at + 0x70);
                return number >= 0x1B && number <= 0x1D && (fight::Byte(b, at + 0x11D) & 0x10);
            };
            k.phase = kPhase;
            model::Description m = fight::KofDescription(k);
            m.characters = {"Kyo Kusanagi", "Benimaru Nikaido", "Goro Daimon", "Terry Bogard", "Andy Bogard", "Joe Higashi",
                            "Kim Kaphwan", "Chang Koehan", "Choi Bounge", "Athena Asamiya", "Sie Kensou", "Chin Gentsai",
                            "Leona", "Ralf", "Clark", "Ryo Sakazaki", "Robert Garcia", "Takuma Sakazaki", "Mai Shiranui",
                            "Yuri Sakazaki", "May Lee", "Iori Yagami", "Mature", "Vice", "Ryuji Yamazaki", "Blue Mary",
                            "Billy Kane", "Yashiro Nanakase", "Shermie", "Chris", "K'", "Maxima", "Whip", "Vanessa", "Seth",
                            "Ramon", "Kula Diamond", "K9999", "Angel", "Omega Rugal", "Kusanagi"};
            m.stages = {"Japanese garden", "Korea", "China", "The Netherlands", "Ruined temples", "Mexico", "Italy",
                            "Rugal's", "Italy, dark"};
            return m;
        }();
        return d;
    }

    // (the most stocks a side can hold now: three, and one more for each of its team already beaten, five at most, as
    // the game's own test at 02FEE2)
    int MostStocks(const Board &b, int p) {
        const int most = fight::Byte(b, Team(p) + 3) + 3;
        return most < 5 ? most : 5;
    }

    fight::Facts Facts() {
        fight::Facts f;
        // (Start training: its How to play, then the select screen, frames after both players joined, nothing pressed: the
        // select screen's first frame is 2224 after)
        f.selectAfterJoin = SelectAfterJoin(2230);
        // (a side's choice is done once it has picked its three fighters, at the select screen, or its one in a home
        // console's Single play and Single VS: bit 0 of the byte at 10A7E1, set for a team, as the game tests it at 00CBA4)
        f.selectClock = 0x100FD2;
        f.chosen = [](const Board &b, int p) {
            return fight::Byte(b, Team(p) + (fight::Byte(b, 0x10A7E1) & 1 ? 6 : 4)) != 0xFF;
        };
        // (then the order they fight in, at the order select, both sides at once. The byte at 10A784 is 4 while the team
        // select runs (the game's start of it, 00D5C4; cleared as it ends, 00DBBA); a side's order is at +1A, +1B and +1C
        // of its block, FF until chosen, made FF as the order select begins)
        f.laterBegun = [](const Board &b) {
            return fight::Byte(b, kSelecting) != 4 && fight::Byte(b, Team(0) + 6) != 0xFF && fight::Byte(b, Team(1) + 6) != 0xFF;
        };
        f.laterChosen = [](const Board &b, int p) { return fight::Byte(b, Team(p) + 0x1C) != 0xFF; };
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
            // stock is to be had. MAX mode (+11D bit 5, its time at +EA) is the game's own: begun, it uses a stock, which
            // comes back, and runs out as it does in a match)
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
        f.stageColumns = fight::KofStage<0x10B08E>;
        f.secretHooks = !kAlwaysSecret;
        f.start = [](Board &) {
            static bool added = false;
            if (!added) {
                added = true;
                // Secret characters: the select screen's grid has one more place, Rugal's, in the table it uses where the
                // BIOS says it is a home console (B9030; an arcade's is B8EE8). The two places that choose the table
                static constexpr auto kHomeGrid = [](M68K &c) {
                    if (kAlwaysSecret || fight::SecretOn()) {
                        c.a[0] = At(0x0B9030);
                    }
                    return false;
                };
                AddHook(0x00E2EA, "the select grid", kHomeGrid);
                AddHook(0x00E558, "the select grid again", kHomeGrid);
                AddHook(0x0A9126, "wide walls", fight::KofWalls);
                AddHook(0x0A9306, "wide camera", fight::KofCamera);
                AddHook(0x0024CE, "boxes tested", fight::BoxesTested);
                AddHook(0x014FCE, "the model viewer's frame", fight::KofModelStep);
            }
        };
        f.model = &Model();
        static const colours::Description colours = fight::KofColours<Model>();
        f.colours = &colours;
        static const guest::Stages stages = fight::KofStages({0x30, 0x9F, {{0x23, 0x28}, {0x2A, 0x2B}, {0x2E, 0x2E}, {0x30, 0x30}, {0x33, 0x35}, {0x37, 0x3A}, {0x3C, 0x40}}});
        f.stages = &stages;
        return f;
    }
} // namespace

const Game &ThisGame() {
    static const Game game = [] {
        Game g = fight::MakeGame(Facts());
        g.soundtrack = {Soundtrack::Driver::SnkTable, 0x307C, 0x20, 0, 0, 0x20, 0x0A};
        // (the driver takes the byte after each of these as a voice's or a sound's number or a setting, not as music)
        g.soundtrack.paramCmds = 1u << 0x0E | 1u << 0x15 | 1u << 0x16 | 1u << 0x17 | 1u << 0x18 | 1u << 0x19 | 1u << 0x1A | 1u << 0x1B | 1u << 0x1C | 1u << 0x1D | 1u << 0x1E | 1u << 0x1F;
        g.soundtrack.twoParamCmds = 1u << 0x14; // (a bank's command and its voice, both)
        g.songs = GameSongs();
        return g;
    }();
    return game;
}

} // namespace neogecomp
