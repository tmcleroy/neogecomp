// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// The King of Fighters '96: its facts for the training mode (runtime/fight.h).
//
// Where KOF '96 keeps its fighters, their life, power and boxes: found in the game's own code and memory as it runs here.
// Its fighters' blocks are laid out as KOF '97's (games/kof97/src); what each box id is comes from the box test's own
// tables.
#include "../../../runtime/fight.h"
#include "../../../runtime/native68k.h"
#include "../../../runtime/kof_wide.h"
#include "../../../runtime/kof_model.h"
#include "ps2.h"

namespace neogecomp {

namespace {
    constexpr uint32_t kPlayer1 = 0x108100, kSpace = 0x200;
    uint32_t Block(int player) {
        return kPlayer1 + static_cast<uint32_t>(player) * kSpace;
    }
    // (the round's clock: seconds in BCD, then the frames of the second)
    constexpr uint32_t kClock = 0x10A836, kPhase = 0x10B08E;

    fight::KofBoxes Boxes() {
        fight::KofBoxes k;
        k.screenLeft = 0x10B0C6;
        using K = HitBox::Kind;
        const K v = HitBox::Hurt, g = HitBox::Guard, a = HitBox::Attack, p = HitBox::ShotHurt;
        // (each box id's kind, from 1, by the box test's tables)
        k.kinds = {v, v, v, v, v, v, v, v, v, g, g, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a,
                   a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, a, g, g, p, p, p, p, p, p};
        k.projectiles = kPhase + 0xE90;
        return k;
    }
    const fight::KofBoxes &TheBoxes() {
        static const fight::KofBoxes k = Boxes();
        return k;
    }

    // The model viewer (runtime/kof_model.h). The teams are at 10A846 and 10A857, three characters each (FF: none yet), the
    // match's stage at 10A7E8
    const model::Description &Model() {
        static const model::Description d = [] {
            fight::KofModel k;
            k.numbers = 0x005C2C; // (4F20, the routine that finds an action's list: its three tables)
            k.lists = 0x078624;
            k.records = 0x080000;
            k.pictures = {0x23C008, 0x100000}; // (4E14)
            k.pieces = {0x26C000, 0x100000}; // (4F4E)
            k.listsFrom = 0x080000;
            k.bank = 0x100000;
            k.stand = 0x00EBC6;
            k.step = 0x023686;
            k.nothing = 0x004D4E;
            k.shadows = {0x02471A};
            k.others = {0x02413A, 0x023BD4}; // (the team beside the fight; the faces by the life bars)
            k.screenLeft = 0x10B0C6;
            k.teams[0] = 0x10A846;
            k.teams[1] = 0x10A857;
            k.stage = 0x10A7E8;
            k.own = {{0x10, 0x1F}, {0x60, 0x6F}};
            k.neither = {0x1F, 0x20, 0x2F}; // (the faces by the life bars)
            k.phase = kPhase;
            k.colourNumbers = 0x0041C4;
            k.palettes = 0x200002;
            k.colourNames = {"A", "D"};
            k.secondColours = 0x20;
            k.count = 29;
            model::Description m = fight::KofDescription(k);
            m.characters = {"Kyo Kusanagi", "Benimaru Nikaido", "Goro Daimon", "Terry Bogard", "Andy Bogard", "Joe Higashi",
                            "Ryo Sakazaki", "Robert Garcia", "Yuri Sakazaki", "Leona", "Ralf", "Clark", "Athena Asamiya",
                            "Sie Kensou", "Chin Gentsai", "Kasumi Todoh", "Mai Shiranui", "King", "Kim Kaphwan",
                            "Chang Koehan", "Choi Bounge", "Iori Yagami", "Mature", "Vice", "Geese Howard",
                            "Wolfgang Krauser", "Mr. Big", "Chizuru Kagura", "Goenitz"};
            m.stages = {"Osaka footbridge", "Railroad crossing", "Railroad crossing, dusk", "Under the bridge",
                            "Osaka footbridge, Athena's fans", "Ballroom", "Korean palace", "Harbour, night",
                            "Theatre on the water", "Stadium", "Stadium in ruins"};
            return m;
        }();
        return d;
    }

    // How many fighters a side picks: three, or one in a home console's Single play and Single VS (bit 0 of the byte at
    // 10A842, set for a team: the select screen's own test of it is at 01B9CA)
    int Picks(const Board &b) {
        return fight::Byte(b, 0x10A842) & 1 ? 3 : 1;
    }

    fight::Facts Facts() {
        fight::Facts f;
        // Secret characters: Chizuru Kagura and Goenitz (bit 0)
        f.secretAt = 0x10E752;
        f.secretBits = 0x01;
        // (Start training: its How to play, then the team select, frames after both players joined, nothing pressed)
        f.selectAfterJoin = 1845;
        // (a side's choice is done once it has picked its three fighters, at the select screen, and then their order: the
        // count of each side's picks so far, 0x11 apart, which begins again for the order)
        f.selectClock = 0x1085D3;
        f.chosen = [](const Board &b, int p) { return fight::Byte(b, 0x10A845 + 0x11 * static_cast<uint32_t>(p)) >= Picks(b); };
        // (bit 7 of the byte at +170 of a fighter's block is set while the computer plays it; a person has it clear)
        f.givenToPerson = [](Board &b, int p) {
            fight::SetByte(b, Block(p) + 0x170, fight::Byte(b, Block(p) + 0x170) & 0x7F);
        };
        f.fighting = [](const Board &b) { return fight::GameRunning(b, kPlayer1) && fight::Byte(b, kPhase) != 0; };
        // (the phase is set for the whole of a team battle, its fighters' rounds one after the other: each time it is set
        // a match begins, the next opponents' team or a rematch)
        f.round = [](const Board &) { return 1; };
        f.roundIsMatch = true;
        f.screenX = [](const Board &b, int p) { return fight::Word(b, Block(p) + 0x18) - fight::Word(b, 0x10B0C6); };
        f.airborne = [](const Board &b, int p) { return fight::Word(b, Block(p) + 0x26) < 214; };
        f.facingRight = [](const Board &b, int p) { return (fight::Byte(b, Block(p) + 0x31) & 1) != 0; };
        f.life = [](const Board &b, int p) { return static_cast<int>(fight::Byte(b, Block(p) + 0x139)); };
        f.setLife = [](Board &b, int p, int life) { fight::SetByte(b, Block(p) + 0x139, static_cast<uint8_t>(life)); };
        f.lifeFull = 0x67;
        f.fillPower = [](Board &b, int p) {
            // (just short of full: a full gauge would start MAXIMUM by itself)
            if (fight::Byte(b, Block(p) + 0xE8) < 0x7F) {
                fight::SetByte(b, Block(p) + 0xE8, 0x7F);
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
            // (what the fighter may do now: bits for what it may start, 0F anything, 0 nothing; bit 0 a normal attack)
            if (fight::Byte(b, at + 0xF4) & 1) {
                return fight::Act::Free;
            }
            // (bit 5 of +E3: another's attack has it, a guard; with bit 6, a hit or a throw)
            const uint8_t held = fight::Byte(b, at + 0xE3) & 0x60;
            return held == 0x60 ? fight::Act::Hit : held == 0x20 ? fight::Act::Guard : fight::Act::Busy;
        };
        f.boxes = [](const Board &b, std::vector<HitBox> &out) { fight::ReadKofBoxes(TheBoxes(), b, out); };
        f.boxKinds = fight::KofBoxKinds(TheBoxes());
        // (the routine that tests every attack against every fighter: an attack that lands is taken in there, its bit
        // cleared, so after the frame it is gone)
        f.stageColumns = fight::KofStage<0x10B0C6>;
        f.start = [](Board &) {
            static bool added = false;
            if (!added) {
                added = true;
                AddHook(0x04F994, "wide walls", fight::KofWalls);
                AddHook(0x04FB68, "wide camera", fight::KofCamera);
                AddHook(0x003164, "boxes tested", fight::BoxesTested);
                AddHook(0x023686, "the model viewer's frame", fight::KofModelStep);
            }
        };
        f.model = &Model();
        static const colours::Description colours = fight::KofColours<Model>();
        f.colours = &colours;
        static const guest::Stages stages = fight::KofStages({0x90, 0xEF, {{0x21, 0x2D}}});
        f.stages = &stages;
        return f;
    }
} // namespace

const Game &ThisGame() {
    static const Game game = [] {
        Game g = fight::MakeGame(Facts());
        g.soundtrack = {Soundtrack::Driver::SnkTable, 0x2E6C, 0x20, 0, 0, 0x20, 0x0A};
        // (the driver takes the byte after each of these as a voice's or a sound's number or a setting, not as music)
        g.soundtrack.paramCmds = 1u << 0x0E | 1u << 0x18 | 1u << 0x19 | 1u << 0x1A | 1u << 0x1B | 1u << 0x1C | 1u << 0x1D | 1u << 0x1E;
        g.soundtrack.twoParamCmds = 1u << 0x14 | 1u << 0x15; // (a bank's command and its voice, both)
        // Each song's number was matched to its title by its length: the driver run on its own with each number, its intro
        // and loop timed, against the soundtrack's (VGMRips' list of the game's music, after Pony Canyon PCCB-00223)
        g.ps2 = GamePs2Soundtrack(); // (a custom soundtrack from the PlayStation 2 version's disc)
        g.songs = {
            {0x40, "in_1996", "\"In 1996\" (title)", true},
            {0x46, "roulette", "Roulette (player select)"},
            {0x41, "challenger", "Here Comes Challenger (another player joins)"},
            {0x21, "esaka", "Esaka? (Hero Team)"},
            {0x22, "big_shot", "Big Shot! \"Mellow\" (Fatal Fury Team)"},
            {0x23, "long_horned_beetle", "Long-horned Beetle (Art of Fighting Team)"},
            {0x24, "rumbling_on_the_city", "Rumbling on the City (New Ikari Team)"},
            {0x25, "psycho_soldier", "Psycho Soldier Remix '96 (Psycho Soldier Team)"},
            {0x26, "seoul_road", "Seoul Road (Kim Team)"},
            {0x27, "getn_up", "Get'n Up (New Women Fighters Team)"},
            {0x28, "stormy_saxophone_2", "Stormy Saxophone 2 (Yagami Team)"},
            {0x2A, "stiff_shoulders", "Stiff Shoulders for Geese (Geese)"},
            {0x2B, "dust_man", "Dust Man (Mr. Big)"},
            {0x29, "dies_irae", "Requiem in D Minor K.626 Dies Irae (Krauser)"},
            {0x2C, "fairy", "Fairy (Chizuru)"},
            {0x2D, "trash_head", "Trash Head (Goenitz)"},
            {0x42, "oraora", "Oraora (victory)", true},
            {0x43, "protector", "Protector (demo 1)"},
            {0x44, "wind", "Wind (demo 2)"},
            {0x45, "to_the_sky", "To the Sky (demo 3)"},
            {0x47, "den_1", "Den! (ending 1)"},
            {0x48, "den_2", "Den! Den! (ending 2)"},
            {0x49, "den_3", "Den! Den! Den! (ending 3)"},
            {0x4B, "self", "Self (Hero Team ending)"},
            {0x2E, "rising_red", "Rising Red (staff roll)"},
            {0x4A, "sound_loop", "A two-second sound loop (not on the soundtrack album)"},
            {0x4C, "sound_1", "A short sound (not on the soundtrack album)", true},
            {0x4D, "sound_2", "A short sound (not on the soundtrack album)", true},
        };
        return g;
    }();
    return game;
}

} // namespace neogecomp
