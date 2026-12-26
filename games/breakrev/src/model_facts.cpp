// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// Breakers Revenge: its facts for the model viewer (runtime/breakers_model.h). Read from the game's own program: the
// characters' set-ups (023AFA, begun at 01F014), the round loop (its fight at 021E40).
#include "model_facts.h"

#include "../../../runtime/breakers_model.h"

namespace neogecomp::breakrev {

const model::Description &Model() {
    static const model::Description d = [] {
        breakers::Places p;
        p.player1 = 0x10715C;
        p.chosen = 0x107066;
        p.phase = 0x107C34;
        p.fight = 0x021E40;
        p.objects = 0x107CD6;
        p.stages = 0x1070F0;
        p.setUps = 0x023AFA;
        // (a table for the game's own display of a picture's number has all but the last two: 020B48)
        p.firsts = {0x001, 0x1D1, 0x366, 0x4CC, 0x6D7, 0x8C0, 0xA79, 0xC5A, 0xE0E, 0xFB3, 0x1185};
        p.end = 0x0904EE;
        model::Description m = breakers::Describe(p);
        m.characters = {"Sho", "Dao-Long", "Condor", "Tia", "Rila", "Alsion III", "Pielle", "Maherl", "Bai-Hu", "Saizo"};
        m.stages = {"Kabuki theatre", "Room of folding screens", "Railway station", "Temple in the marsh", "Jungle at night", "Pharaoh's tomb",
                    "Restaurant", "Palace in the desert", "Hall at night", "Castle roof by moonlight"};
        return m;
    }();
    return d;
}

// The characters' colours: a table a colour (their longs at 0239BA, 40 on from each other), a long a character to its list
// of palettes, a long each, 0 the end. The loader (01EFDC) puts them in 80 on for player 1 and A0 on for player 2; which
// character and which colour a side has are the two words at 14 in its block.
const colours::Description &Colours() {
    static const colours::Description d = [] {
        constexpr uint32_t kLists = 0x0239BA, kBlock = 0x10715C, kBlockSpace = 0x560;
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

} // namespace neogecomp::breakrev
