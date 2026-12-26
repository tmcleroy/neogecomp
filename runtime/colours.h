// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
//
// The player's own colours for a fighting game's characters (the Display page's Custom colours), made in the colour editor
// (colour_editor.h) or by hand in text files. As cps2recomp's, but for one thing: they are put in as the picture is drawn
// (NeoVideo::Recolour) and nothing of the board's is changed, so online matches, match replays and save states are the
// same with them and without, and online each player sees their own.
//
// A game says in a Description (fight::Facts::colours) where its program has each character's sets of colours and which
// one each side has loaded. A set is what one button chooses: up to 64 palettes of 16 colours, each a colour word of the
// board's.
//
// The files, beside the game's saves: palettes/<Character>.txt, with a [name] line a set and under it a line a palette, of 16 colours: #RRGGBB, #RGB, or - for the game's own (a line of one - is all the game's; what follows a # that is
// no colour is a remark). palettes/presets/<Character>/<name>.txt is one set by itself, for any of the character's buttons.
#pragma once

#include "game.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace neogecomp::colours {

constexpr int kRows = 64, kInRow = 16, kEntries = kRows * kInRow;
constexpr const char *kFeature = "custom_colours";
using Set = std::array<uint16_t, kEntries>;

struct Description {
    // The sets by name ("A": the button that chooses it), and how many of them a character has (none: all)
    std::vector<const char *> sets;
    int (*setsOf)(int character) = nullptr;
    // One palette of a set, from the cartridge's program (InProgram, for one that is there as it is): false, it has none there
    bool (*palette)(const Board &b, int character, int set, int row, uint16_t out[kInRow]) = nullptr;
    // Which character's set a side's palettes are loaded with now: false, none known
    bool (*loaded)(const Board &b, int side, int &character, int &set) = nullptr;
    // Or, with no `loaded`, the board's palettes themselves say: the set that is there colour for colour. `who` is which
    // character it should be (false: not known now), for what they alone can't tell: a set two characters have alike, and
    // one that is only seen faded so far
    bool (*who)(const Board &b, int side, int place, int &character) = nullptr;
    // Each side's first palette on the board; and a team whose fighters are all loaded at once (no `loaded`): how many
    // there are, and how many palettes on from one the next is
    uint8_t firstPalette[2] = {};
    int places = 1;
    uint8_t placeSize = 0;
    // Or, for a game that has every character's palettes loaded all the time, where on the board each is (0: the set has no
    // such palette). None of the above then: which are drawn says who is there, and in which set. The first is the body's,
    // no other set's.
    uint8_t (*boardPalette)(int character, int set, int row) = nullptr;
    // Where such a game has a second one of a palette, darker, for some of its stages (0: it has none): the player's colours are
    // made as much darker there as the game's own are. `palette` of it is in `out`
    uint8_t (*darkPalette)(const Board &b, int character, int set, int row, uint16_t out[]) = nullptr;
    // The palettes of a set that are the character's (a bit each): the rest the game puts something else in
    uint64_t rows = 0xFFFF;
    uint64_t notSecond = 0; // (those of them that are something else for player 2)
    // A character's parts, in the editor's order: a palette, and an animation (model::Description's: list * perList + index)
    // that shows it best. -1: standing shows it; -2: no animation does (what is thrown, say: only play shows it)
    struct Part {
        uint8_t row;
        int16_t animation;
    };
    std::vector<Part> (*parts)(const Board &b, int character) = nullptr;
};

// The Custom colours feature put in the game's list (`names`: the characters', which their files go by)
void Register(const Description &description, const std::vector<const char *> &names, Game &game);
// A board's picture drawn with the player's colours from now on
void Attach(Board &b);
// Each frame, with the feature's value taken
void BeforeFrame(const std::vector<int> &values);

const Description &TheDescription();
// Sixteen colour words at a place in the program
bool InProgram(const Board &b, uint32_t at, uint16_t out[kInRow]);
int Sets(int character);
// A set as the game has it, and as the player does
Set GameSet(const Board &b, int character, int set);
const Set &OwnSet(const Board &b, int character, int set);
void Change(const Board &b, int character, int set, const Set &colours);
// The character's file written (or taken away, with every set the game's own)
bool Save(const Board &b, int character);
// Every file read again
void Reload();
std::string Folder();

// What the first side's palettes are, of its set: a place in the board's (palette * 16 + colour) as one in the set, -1: in none
int EntryOf(int entry, const Board *b = nullptr);
// The editor's: what side 1, this character, is shown in, in place of its set (nullptr: its own as in play)
void Preview(const Set *colours, int character = -1);

// The saved sets
std::vector<std::string> Presets(int character);
bool SavePreset(const Board &b, int character, int set, std::string &name);
bool ReadPreset(int character, const std::string &name, Set &colours); // (over what `colours` has: - keeps it)
bool RemovePreset(int character, const std::string &name);

// A colour's red, green and blue (0 to 31), and back
inline int Level(uint16_t c, int part) {
    return ((c >> (8 - 4 * part)) & 15) << 1 | ((c >> (14 - part)) & 1);
}
inline uint16_t Word(int red, int green, int blue) {
    const int v[3] = {red, green, blue};
    int c = 0;
    for (int part = 0; part < 3; part++) {
        c |= (v[part] >> 1) << (8 - 4 * part) | (v[part] & 1) << (14 - part);
    }
    return static_cast<uint16_t>(c);
}
std::string Text(uint16_t colour); // "#RRGGBB"

} // namespace neogecomp::colours
