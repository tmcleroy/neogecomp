// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// Rage of the Dragons: its facts for the model viewer (runtime/noise_model.h). Read from the game's own program.
#include "model_facts.h"

#include "colour_parts.h"

#include "../../../runtime/noise_model.h"

namespace neogecomp::rotd {

namespace {
    using namespace noise;

    // The characters' long table, by number (029DDE): each one's place, whose first long is its table of animations
    constexpr uint32_t kCharacters = 0x100000;
    // Each side's two choices: FF once it is made and the character (the second 4 on); the stage, drawn once both sides have
    // theirs (01C764)
    constexpr uint32_t kPick1 = 0x106BE2, kPick2 = 0x106BF0, kPartner = 4, kStage = 0x106B96;
    // The fight's state for each side (106B22): 2 while nobody may move, 4 and 8 once it is decided
    constexpr uint32_t kState = 0x106B22;

    uint32_t Table(const Board &b, int character) {
        return engine::RomPlace(b, engine::RomPlace(b, kCharacters + 4 * static_cast<uint32_t>(character)));
    }
    // (not drawn, 018804; not pushing, 06A484, and not hit, 069A46)
    void Hide(Board &b, uint32_t at) {
        SetByte(b, at + 0x87, Byte(b, at + 0x87) | 0x08);
        SetByte(b, at + 0x7F, Byte(b, at + 0x7F) | 0x10);
        SetByte(b, at + 0x80, Byte(b, at + 0x80) & ~0x01);
    }
} // namespace

const model::Description &Model() {
    static const model::Description d = [] {
        Places p;
        p.player1 = 0x1023D2;
        p.player2 = 0x10225A;
        p.x = 0x16;
        p.height = 0x1A;
        p.facing = 0x55;
        p.picture = 0x44;
        p.time = 0x52;
        p.left = 0x106BA4;
        p.top = 0x106BA8;
        p.stageWidth = 0x106B98;
        p.stageHeight = 0x106B9A;
        // (their routines at 018EDC)
        p.lengths = {4, 4, 2, 2, 2, 2, 24, 4, 6, 6, 6, 14, 6, 6, 6, 14, 10, 10, 2, 2, 2, 4,
                     2, 2, 2, 6, 18, 4, 20, 2, 4, 2, 4, 4, 2, 4, 2, 2, 2, 4, 4, 4, 4};
        p.withOther = 25;
        p.table = Table;
        p.speed = 0x22;
        p.hide = Hide;
        model::Description m = Describe(p);
        m.characters = {"Billy", "Lynn", "Radel", "Annie", "Cassandra", "Oni", "Pepe", "Pupa",
                        "Alice", "Elias", "Jones", "Kang", "Sonia", "Jimmy", "Abubo", "Johann"};
        m.stages = {"Car park at night", "Schoolyard", "Factory", "Temple court", "Ruined hall",
                    "Night club", "Back street", "Wrestling ring", "Hall of the fire"};
        m.choose = [](Board &b, int character, int stage) {
            for (uint32_t pick : {kPick1, kPick2}) {
                if (Byte(b, pick) != 0xFF || Byte(b, pick + kPartner) != 0xFF) {
                    return;
                }
            }
            // (both of player 1's: a change of fighter is to the same one)
            SetByte(b, kPick1 + 1, static_cast<uint8_t>(character));
            SetByte(b, kPick1 + kPartner + 1, static_cast<uint8_t>(character));
            SetWord(b, kStage, static_cast<uint16_t>(stage));
        };
        m.ready = [](const Board &b) { return !(Byte(b, kState) & 0x0E) && !(Byte(b, kState + 1) & 0x0E); };
        // (30 to 4F are player 1's pair, 50 to 6F player 2's; from the twelfth of each sixteen on, the faces beside the bars)
        m.kind = [](uint8_t palette) {
            return palette < 0x30 || palette >= 0x70 ? NeoVideo::Parts::Stage
                   : palette < 0x50 && (palette & 0x0F) < 0x0C ? NeoVideo::Parts::Model : NeoVideo::Parts::Neither;
        };
        return m;
    }();
    return d;
}

// The characters' colours: a list each (its number at 6ABEC, the lists' longs from 80048 on), as Matrimelee's
// (noise_model.h). A side's two fighters are both loaded, 30 and 40 on for player 1's and 50 and 60 on for player 2's.
const colours::Description &Colours() {
    static const colours::Description d = [] {
        constexpr uint32_t kLists = 0x06ABEC, kTables = 0x080048, kWords = 0x07683A;
        colours::Description c;
        c.sets = {"A", "B", "C", "D"};
        c.palette = [](const Board &b, int character, int set, int row, uint16_t out[]) {
            const uint32_t number = engine::RomWord(b, kLists + 2 * static_cast<uint32_t>(character));
            return engine::ListedPalette(b, engine::RomPlace(b, kTables + 4 * number), kWords, static_cast<uint32_t>(16 * set + row), out);
        };
        c.places = 2;
        c.placeSize = 0x10;
        c.firstPalette[0] = 0x30;
        c.firstPalette[1] = 0x50;
        c.rows = 0x0FFF; // (from the twelfth on, the faces beside the bars)
        c.parts = [](const Board &b, int character) { return colours::PartsOf(kColourParts, Colours().rows, b, character); };
        return c;
    }();
    return d;
}

} // namespace neogecomp::rotd
