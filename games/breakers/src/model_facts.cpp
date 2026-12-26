// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// Breakers: its facts for the model viewer (runtime/breakers_model.h). Read from the game's own program: the
// characters' set-ups (0215DC, begun at 01CEC0), the round loop (its fight at 01F9CC).
#include "model_facts.h"

#include "../../../runtime/breakers_model.h"

namespace neogecomp::breakers {

const model::Description &Model() {
    static const model::Description d = [] {
        breakers::Places p;
        p.player1 = 0x107140;
        p.chosen = 0x107062;
        p.phase = 0x107C18;
        p.fight = 0x01F9CC;
        p.objects = 0x107C98;
        p.stages = 0x1070E2;
        p.setUps = 0x0215DC;
        // (a table for the game's own display of a picture's number has all but the last: 01E6D4)
        p.firsts = {0x001, 0x1D1, 0x366, 0x4CC, 0x6D7, 0x8C0, 0xA79, 0xC5A, 0xE0E, 0xFB3};
        p.end = 0x08851A;
        model::Description m = breakers::Describe(p);
        m.characters = {"Sho", "Dao-Long", "Condor", "Tia", "Rila", "Alsion III", "Pielle", "Maherl", "Bai-Hu"};
        m.stages = {"Kabuki theatre", "Room of folding screens", "Railway station", "Temple in the marsh", "Great tree in the jungle",
                    "Pharaoh's tomb", "Restaurant", "Palace in the desert", "Hall at night"};
        return m;
    }();
    return d;
}

// The characters' colours: a table a colour (their longs at 02149C, 40 on from each other), a long a character to its list
// of palettes, a long each, 0 the end. The loader (as Breakers Revenge does) puts them in 80 on for player 1 and A0 on for player 2; which
// character and which colour a side has are the two words at 14 in its block.
const colours::Description &Colours() {
    static const colours::Description d = [] {
        constexpr uint32_t kLists = 0x02149C, kBlock = 0x107140, kBlockSpace = 0x560;
        constexpr int kSets = 5;
        colours::Description c;
        c.sets = {"A", "B", "C", "D", "Other"};
        c.palette = [](const Board &b, int character, int set, int row, uint16_t out[]) {
            const auto longAt = [&](uint32_t at) { return breakers::engine::RomWord(b, at) << 16 | breakers::engine::RomWord(b, at + 2); };
            const uint32_t list = longAt(kLists + 0x40 * static_cast<uint32_t>(set) + 4 * static_cast<uint32_t>(character));
            for (uint32_t n = 0; n <= static_cast<uint32_t>(row); n++) {
                if (!longAt(list + 4 * n)) {
                    return false;
                }
            }
            return colours::InProgram(b, longAt(list + 4 * static_cast<uint32_t>(row)), out);
        };
        c.loaded = [](const Board &b, int side, int &character, int &set) {
            const uint32_t at = kBlock + kBlockSpace * static_cast<uint32_t>(side);
            character = fight::Word(b, at + 0x14);
            set = std::min(fight::Word(b, at + 0x16), kSets - 1);
            return character >= 0 && character < static_cast<int>(Model().characters.size()) && set >= 0;
        };
        c.firstPalette[0] = 0x80;
        c.firstPalette[1] = 0xA0;
        c.rows = 0xFFFFFFFF & ~(1u << 5); // (the sixth the game goes on changing)
        c.parts = [](const Board &b, int character) {
            return colours::PartsOf(Model(), Colours().rows, b, character, breakers::engine::CountTiles);
        };
        return c;
    }();
    return d;
}

} // namespace neogecomp::breakers
