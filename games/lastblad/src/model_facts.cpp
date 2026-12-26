// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// The Last Blade: its facts for the model viewer (runtime/lastblade_model.h). Read from the game's own program: the
// routine that begins an action (033FFC: a block has its action at 94, its list at 9C and how far into it it is at AE),
// the one that steps it (03447A, what a list can do at 03459A), the drawing (033E8A), the two fighters' task (02D548) and
// the game's own pause of it (02CAB0). A stage's own code (010350, 01145C and on) has its number.
#include "model_facts.h"

#include "../../../runtime/lastblade_model.h"

namespace neogecomp::lastblad {

namespace {
    lastblade::Places GamePlaces() {
        lastblade::Places p;
        p.blocks = 0x10AC98;
        p.drawn = 0x10EC26;
        p.pauseBits = 0x10EC01;
        p.paused = 0x10ACB9;
        p.cameraX = 0x10AC20;
        p.cameraY = 0x10AC24;
        p.clockState = 0x10E32E;
        p.boxTest = 0x10E292;
        p.notTesting = 0x049D3C;
        p.objects = 0x100600;
        p.end = 0x00173A;
        p.ended = 0x0015DA;
        p.characters = 0x10ACA4;
        p.actions = 0x03415C;
        p.x = 0x18;
        p.height = 0x20;
        p.character = 0x90;
        p.facingRight = 0xE3;
        p.side = 0xE0;
        p.moved = 0xA0;
        p.turned = 0xDA;
        p.frozen = 0xE2;
        p.push = 0xE4;
        p.picture = 0xC2; // (035002; the bits: 037AA6)
        p.atEnd = 0xA9;
        return p;
    }
} // namespace

const model::Description &Model(bool (*chosen)(const Board &)) {
    static const model::Description d = [chosen] {
        model::Description m = lastblade::Describe(GamePlaces(), chosen);
        // (14 is Kaede once his power has woken)
        m.characters = {"Kaede", "Moriya", "Yuki", "Okina", "Akari", "Juzoh", "Washizuka", "Mukuro", "Amano", "Lee Rekka", "Zantetsu", "Shigen",
                        "Musashi", "Kagami", "Kaede, awakened"};
        // (a stage is a character's own: the opponent's here)
        m.stages = {"Gate in autumn", "Bamboo grove by moonlight", "Garden in the snow", "Great tree in the mist", "Festival at sunset",
                    "Town by day", "Town at night", "Ruins in the rain", "Bridge at night", "Harbour at sunset", "Ship's hold", "Cavern shrine",
                    "Hell's gate", "Hall by candlelight"};
        return m;
    }();
    return d;
}

// The characters' colours: 56 palettes a set, three sets a character, one after another from B0720 on (Mukuro's and the ones
// after further on; the awakened Kaede's are Kaede's). Player 1's go to 60 on and player 2's to 98 on.
const colours::Description &Colours() {
    static const colours::Description d = [] {
        constexpr uint32_t kFirst = 0x0B0720, kFromMukuro = 0x0BC060;
        constexpr int kMukuro = 7, kAwakened = 14;
        colours::Description c;
        c.sets = {"A", "D", "Other"};
        c.palette = [](const Board &b, int character, int set, int row, uint16_t out[]) {
            const int who = character == kAwakened ? 0 : character;
            const uint32_t first = who < kMukuro ? kFirst : kFromMukuro;
            const int sets = 3 * (who < kMukuro ? who : who - kMukuro) + set;
            return colours::InProgram(b, first + 32 * static_cast<uint32_t>(56 * sets + row), out);
        };
        c.who = [](const Board &b, int side, int, int &character) {
            character = fight::Word(b, GamePlaces().characters + 2 * static_cast<uint32_t>(side));
            return character >= 0 && character < kAwakened + 1;
        };
        c.firstPalette[0] = 0x60;
        c.firstPalette[1] = 0x98;
        c.rows = (uint64_t{1} << 56) - 1;
        c.parts = [](const Board &b, int character) {
            return colours::PartsOf(Model(nullptr), Colours().rows, b, character, lastblade::engine::CountTiles);
        };
        return c;
    }();
    return d;
}

} // namespace neogecomp::lastblad
