// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
//
// The colour editor's parts of a character (colours::Description::parts), from what the model viewer already knows: every
// frame of the character's animations gone through, and how much of each of a set's palettes its picture has, which the
// game's facts read from the picture's own data. The first palette of a set is the body; the others come the most used
// first, each with the animation that has the most of it; then the rest of the set, which only what is thrown or comes of
// a hit can have.
#pragma once

#include "colours.h"
#include "model.h"

#include <algorithm>
#include <vector>

namespace neogecomp::colours {

using Tiles = int[kRows]; // (how many tiles of each palette of a set)

// (what the pictures say; the rest of the set after it)
struct Use {
    int row, tiles = 0, animation = -2, most = 0;
};
inline std::vector<Description::Part> PartsOf(std::vector<Use> uses, uint64_t rows, const Board &b, int character, int body = 0) {
    // (the body's row: the first, in nearly every game)
    std::stable_sort(uses.begin(), uses.end(), [body](const Use &x, const Use &y) {
        return (x.row == body) != (y.row == body) ? x.row == body : x.tiles > y.tiles;
    });
    const Set game = GameSet(b, character, 0);
    std::vector<Description::Part> parts;
    for (const Use &use : uses) {
        const uint16_t *first = &game[static_cast<size_t>(use.row) * kInRow] + 1;
        // (one that no picture has and that is a single colour is an empty place in the set)
        const bool empty = !use.tiles && std::all_of(first, first + kInRow - 1, [&](uint16_t c) { return c == *first; });
        if ((rows >> use.row & 1) && !empty) {
            // (the body, which the character stands in)
            parts.push_back({static_cast<uint8_t>(use.row), static_cast<int16_t>(use.row == body ? -1 : use.animation)});
        }
    }
    return parts;
}
// Of a game whose pictures nothing here reads: `seen`, the palettes each character's animations were seen to have, the most
// first (made by tools/colour_parts.py from a run of the model viewer)
using Seen = std::vector<std::vector<Description::Part>>;
inline std::vector<Description::Part> PartsOf(const Seen &seen, uint64_t rows, const Board &b, int character) {
    std::vector<Use> uses;
    for (int row = 0; row < kRows; row++) {
        uses.push_back({row});
    }
    int body = 0;
    if (character < static_cast<int>(seen.size()) && !seen[static_cast<size_t>(character)].empty()) {
        body = seen[static_cast<size_t>(character)].front().row;
        int tiles = kRows;
        for (const Description::Part &p : seen[static_cast<size_t>(character)]) {
            uses[p.row].tiles = tiles--;
            uses[p.row].animation = p.animation;
        }
    }
    return PartsOf(std::move(uses), rows, b, character, body);
}

// A game that has every character's palettes on the board all the time: `Table`, which are each character's in its first set;
// InSet, which one is in a palette's place in another set; At, where a palette of the board is in the program; Kept, the bits
// of a colour the game puts on the board (one of them leaves out the finest)
template <const Seen &Table, uint8_t (*InSet)(uint8_t palette, int set), uint32_t (*At)(uint8_t palette), uint16_t Kept = 0xFFFF>
Description Standing(std::vector<const char *> sets) {
    Description c;
    c.sets = std::move(sets);
    c.boardPalette = [](int character, int set, int row) {
        const auto &of = Table[static_cast<size_t>(character)];
        return row < static_cast<int>(of.size()) ? InSet(of[static_cast<size_t>(row)].row, set) : uint8_t{0};
    };
    c.palette = [](const Board &b, int character, int set, int row, uint16_t out[]) {
        const auto &of = Table[static_cast<size_t>(character)];
        if (row >= static_cast<int>(of.size()) || !InProgram(b, At(InSet(of[static_cast<size_t>(row)].row, set)), out)) {
            return false;
        }
        std::for_each_n(out, kInRow, [](uint16_t &colour) { colour &= Kept; });
        return true;
    };
    size_t most = 0;
    for (const auto &of : Table) {
        most = std::max(most, of.size());
    }
    c.rows = (uint64_t{1} << most) - 1;
    c.parts = [](const Board &, int character) {
        std::vector<Description::Part> parts;
        for (const Description::Part &p : Table[static_cast<size_t>(character)]) {
            parts.push_back({static_cast<uint8_t>(parts.size()), static_cast<int16_t>(parts.empty() ? -1 : p.animation)});
        }
        return parts;
    };
    return c;
}

// `count` adds a frame's tiles; `description`: of the model viewer, of the game's; `rows`: Description::rows
template <class Count>
std::vector<Description::Part> PartsOf(const model::Description &description, uint64_t rows, const Board &b, int character, const Count &count) {
    std::vector<Use> uses;
    for (int row = 0; row < kRows; row++) {
        uses.push_back({row});
    }
    for (int list = 0; list < description.lists; list++) {
        for (int index = 0; index < description.perList; index++) {
            Tiles here = {};
            int frames = 0;
            for (uint32_t frame = description.animationAt(b, character, list, index); frame && frames++ < 0x100;) {
                count(b, character, frame, here);
                const uint32_t next = description.nextFrame(b, character, frame);
                frame = next > frame ? next : 0;
            }
            for (Use &use : uses) {
                use.tiles += here[use.row];
                if (here[use.row] > use.most) {
                    use.most = here[use.row];
                    use.animation = list * description.perList + index;
                }
            }
        }
    }
    return PartsOf(std::move(uses), rows, b, character);
}

} // namespace neogecomp::colours
