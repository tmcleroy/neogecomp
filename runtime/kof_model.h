// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
//
// The model viewer (runtime/model.h) of the games on KOF '97's engine: how that engine keeps an animation, read from the
// games' own programs (KOF '98's step routine, 5BA6). A game gives a KofModel, its own addresses.
//
// A fighter's block (a4) has its character at +70, the action it is in at +72, and what the step routine keeps: the
// character and action as they were begun (+76, +78: another there begins it again), how far into the action's records it
// is (+74, bytes), the frames left of the one shown (+7A), and bit 7 of +7C once the action is over. An action is a number;
// the character's table of words (in the program) gives its list's number, and the character's table of lists (a long
// each, in a bank) where it is. A list's records are 6 bytes: the time (one less than the frames of the game), a byte, the
// picture's number, two bytes of flags; or, the first byte negative, something to do: FF goes round, FE ends, the others
// (a box, a sound, a move, an object) are gone past.
#pragma once

#include "one_game.h"
#include "colour_parts.h"
#include "fight.h"
#include "model.h"

#include <array>

#include <algorithm>
#include <vector>

namespace neogecomp::fight {
inline namespace NEOGECOMP_ONE_GAME {

struct KofModel {
    uint32_t lists = 0;      // the characters' tables of words, a long each, in the program
    uint32_t records = 0;    // the characters' tables of lists, a long each, in the bank
    uint32_t numbers = 0;    // (KOF '96: a table of words, the tables' number of each character; 0: the character's own)
    bool byteLists = false;  // (KOF '94 and '95: the characters' tables are of bytes, two for each action and the second the one meant)
    bool offsets = false;    // (KOF 2000: the words are the lists' places in the table of lists, in bytes, not their numbers)
    // (KOF '94's step routine, 48E6, which keeps some of it elsewhere: the frames left at +76, bit 7 of +7A once the action
    // is over, the character and action begun in the bytes +78 and +79)
    bool oldest = false;
    uint32_t bank = 0;       // where that bank is in the program ROMs (what is seen at 200000)
    uint16_t smaBank = 0;    // (a cartridge with an SMA chip: what the step routine writes to the chip for that bank, instead)
    // (KOF 2001 and 2002: the one character with as many actions again, May Lee once she has changed; the game has +82 of
    // her block, 400 then, added to the place in the table of words)
    int twoSets = -1;
    uint32_t listsFrom = 0x200000; // (the lists are from here on, in the bank or, KOF '96, the program)
    int actions = 0x200;     // how many actions a character has
    // The pictures' data, to tell an action that draws nothing: each character's table of pictures (the record's number is
    // into it, 6 bytes each; 0: the record has the picture's address itself, KOF '94 and '95) and its table of pieces (a
    // long each), and the banks they are read in (as `bank` and `smaBank`). 0 for `pieces`: not looked at
    struct Place {
        uint32_t at = 0, bank = 0;
        uint16_t smaBank = 0;
    };
    Place pictures, pieces;
    bool piecesTables = false; // (KOF 2001 and 2002: `pieces` is, for each character, the place of such a table)
    // The routines a fighter's block begins with the address of: the one that begins standing, and the one that steps the
    // action and has the fighter drawn, nothing else
    // (and an `rts`: a fighter that does nothing and is not drawn)
    uint32_t stand = 0, step = 0, nothing = 0;
    uint32_t player1 = 0x108100, playerSpace = 0x200;
    // The objects of the round that are not wanted, by their routines: the shadows' (the fighter each is of at +84), and
    // the team waiting beside the fight
    std::vector<uint32_t> shadows, others;
    uint32_t objects = 0x100100; // (the objects' blocks, up to the fighters')
    uint32_t screenLeft = 0; // the camera, across (Facts' own)
    // The palettes of player 1's sprites (its own, then its flames', shots' and the like), and those of what is drawn
    // neither as the character nor as the stage: the second player's and the faces beside the life bars (one of either
    // may be among the first)
    struct Own {
        uint8_t from, to;
        int character = -1; // (this one's alone, by the game's number)
    };
    std::vector<Own> own = {{0x10, 0x2F}};
    std::vector<uint8_t> neither = {0x17, 0x30, 0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37};
    int groundLevel = 16;    // the picture's row 0 in the fighters' height (+26)
    // The match: each side's team, so many characters (FF: none yet), and the stage
    uint32_t teams[2] = {0, 0}, stage = 0, team = 3;
    uint32_t order = 0;      // (SVC: the same again, so many bytes on, in the order they fight: what the fight goes by)
    // The characters in the viewer's order: the game's number of each, with kOther for its other version (Start held at the
    // select screen: a bit for each of the team, in the byte `otherBits` on from it, which sets +1D6 of its block); empty:
    // the game's own order
    static constexpr int kOther = 0x100;
    uint32_t otherBits = 0x0C;
    std::vector<int> characters;
    // The characters' colours: the table (in the program) of the number of each one's first palette in each of its colours
    // (`colourNames`), a word each (none: they are one after another, `teamPalettes` each); how many characters further on the other version's are (0: by the number as it is); and where
    // the palettes are in the program ROMs, 32 bytes each from number 0 on
    uint32_t colourNumbers = 0, palettes = 0;
    int otherColours = 0;
    uint8_t teamPalettes = 0; // (KOF '94 and '95 have the whole team's loaded, so many palettes each, and don't keep the colour at +DA)
    std::vector<const char *> colourNames = {"A", "B", "C", "D"};
    uint64_t notSecondRows = 0;
    uint64_t colourRows = 0xFFFF;  // (which of the sixteen are the fighter's: KOF 2002 has everyone's effects in the last eight)
    uint8_t secondColours = 0x30;  // (player 2's first palette)
    int count = 0;           // (how many characters: with `characters` empty)
    // (a fighter in the colours of a version the viewer has not got, by its block: left the game's)
    bool (*otherVersion)(const Board &b, uint32_t block) = nullptr;
    // The round under way: its phase, not 0 (with player 1 free to act: bit 0 of +F4)
    uint32_t phase = 0;
};

// (the game's: one a program)
inline KofModel &TheKofModel() {
    static KofModel k;
    return k;
}

namespace kof_model {
    inline uint8_t ByteIn(const Board &b, uint32_t bank, uint16_t smaBank, uint32_t at) {
        at &= 0xFFFFFF;
        const size_t place = at < 0x200000 ? at : (smaBank ? b.SmaBank(smaBank) : bank) + (at & 0xFFFFF);
        return place < b.program.size() ? b.program[place] : 0xFF;
    }
    inline uint8_t ByteAt(const Board &b, uint32_t at) {
        return ByteIn(b, TheKofModel().bank, TheKofModel().smaBank, at);
    }
    inline uint32_t WordAt(const Board &b, uint32_t at) {
        return static_cast<uint32_t>(ByteAt(b, at)) << 8 | ByteAt(b, at + 1);
    }
    inline uint32_t LongAt(const Board &b, uint32_t at) {
        return WordAt(b, at) << 16 | WordAt(b, at + 2);
    }
    inline void SetLong(Board &b, uint32_t at, uint32_t value) {
        SetWord(b, at, static_cast<uint16_t>(value >> 16));
        SetWord(b, at + 2, static_cast<uint16_t>(value));
    }
    // (a character of the viewer's list, as the game numbers it)
    inline int Which(int character) {
        const std::vector<int> &list = TheKofModel().characters;
        return static_cast<size_t>(character) < list.size() ? list[static_cast<size_t>(character)] : character;
    }
    // (the one in the fight now)
    inline int &Shown() {
        static int shown = 0;
        return shown;
    }
    constexpr int kMost = 0x100; // (records of an action looked at)

    // (a frame of an action, as the viewer has it: never 0, a later one of the same action larger)
    inline uint32_t FrameOf(int action, int record) {
        return 0x1000000u | static_cast<uint32_t>(action) << 12 | static_cast<uint32_t>(record);
    }
    inline int ActionOf(uint32_t frame) {
        return static_cast<int>(frame >> 12 & 0xFFF);
    }
    inline uint32_t Number(const Board &b, int character) {
        const KofModel &k = TheKofModel();
        const uint32_t number = static_cast<uint32_t>(Which(character)) & 0xFF;
        return k.numbers ? WordAt(b, k.numbers + 2 * number) : number;
    }
    // (0: it has no such action. The games' tables of lists are full, 200 of them, and what a character has not got is a
    // list at the end of its own, where, in most of these games, its table of lists itself begins: KOF 2002's Benimaru
    // from 1F8 on. Its addresses gone through as records take the game down)
    inline uint32_t List(const Board &b, int character, int action) {
        const KofModel &k = TheKofModel();
        const uint32_t of = 4 * Number(b, character);
        uint32_t list = WordAt(b, LongAt(b, k.lists + of) + 2 * static_cast<uint32_t>(action));
        if (k.byteLists) {
            list &= 0xFF;
        }
        const uint32_t table = LongAt(b, k.records + of), at = LongAt(b, table + (k.offsets ? 1 : 4) * list);
        const uint32_t size = 4u * static_cast<uint32_t>(k.actions) * (Which(character) == k.twoSets ? 2 : 1);
        return at - table < size ? 0 : at;
    }
    // The first of the list's frames from `record` on (0: it ends first; `round`: it goes round, to its beginning)
    inline uint32_t FrameFrom(const Board &b, int character, int action, int record, bool round) {
        const KofModel &k = TheKofModel();
        const uint32_t list = List(b, character, action);
        if (list < k.listsFrom || list >= 0x300000 || (list & 1)) {
            return 0;
        }
        for (; record < kMost; record++) {
            const uint8_t first = ByteAt(b, list + 6 * static_cast<uint32_t>(record));
            if (first < 0x80) {
                return FrameOf(action, record);
            }
            if (first == 0xFF && round) {
                return FrameFrom(b, character, action, 0, false);
            }
            if (first >= 0xFE) {
                return 0;
            }
        }
        return 0;
    }

    // Whether a palette is the character's (the game's number)
    inline bool OwnPalette(int character, uint8_t palette) {
        const KofModel &k = TheKofModel();
        return std::find(k.neither.begin(), k.neither.end(), palette) == k.neither.end() &&
               std::any_of(k.own.begin(), k.own.end(), [&](const KofModel::Own &r) {
                   return palette >= r.from && palette <= r.to && (r.character < 0 || r.character == character);
               });
    }
    // Whether a piece of a picture has no tile with a pixel in it. Its data (KOF 2002's drawing, 6944, and the eleven ways
    // to write a piece it goes on to, 6BE4; the same in the others from '96, and in KOF 2003): the palette, the way, the
    // columns, the rows (either 0: none), and from the fifth byte on
    //   0, 1, 4: the first tile's number (a long), the masks; the others' numbers follow on
    //   2, 5, 6: (5 and 6: the masks,) three bytes a tile, its number's word and a byte with bits 16 to 19 at its top, in
    //            turns the word first and the byte first
    //   3, 7, 8: a word with bits 16 to 19 of all of them, (7 and 8: the masks,) a word a tile
    //   9, 10:   that word with bits 8 to 15 as well, the masks, a byte a tile
    // A mask is the tiles a column has, from the top: a word, or for the ways 1, 6, 8 and 10 a byte. '94 and '95: the
    // columns, the rows, the palette, a byte with bits 16 to 19, the first tile's word, the masks, in '95 bytes for eight
    // rows or fewer
    // (`byte`: the piece's bytes, by their place in it; `old`: '94's and '95's, `wordsOnly` '94's)
    template <class Bytes> bool NoTiles(const Board &b, const Bytes &byte, bool old = false, bool wordsOnly = false) {
        const auto word = [&](uint32_t at) { return static_cast<uint32_t>(byte(at)) << 8 | byte(at + 1); };
        const uint32_t way = old ? 0 : byte(1), columns = byte(old ? 0 : 2), rows = byte(old ? 1 : 3);
        if (!columns || !rows) {
            return true;
        }
        if (way > 10) {
            return false;
        }
        const bool run = way == 0 || way == 1 || way == 4, threes = way == 2 || way == 5 || way == 6;
        const bool masked = way != 2 && way != 3;
        const bool words = old ? wordsOnly || rows > 8 : way == 0 || way == 4 || way == 5 || way == 7 || way == 9;
        const uint32_t masks = old ? 6 : run ? 8 : threes ? 4 : 6;
        uint32_t tiles = masks + (masked ? (words ? 2 : 1) * columns : 0);
        if (way < 9) {
            tiles = (tiles + 1) & ~1u; // (words are at even places)
        }
        const uint32_t shared = old ? static_cast<uint32_t>(byte(3) & 0x0F) << 16 | word(4)
                                : run ? (word(4) & 0x0F) << 16 | word(6)
                                      : (word(4) & 0xF0) << 12 | (word(4) & 0xFF00); // (the ways 9 and 10's)
        uint32_t n = 0; // (the tiles gone past)
        for (uint32_t column = 0; column < columns; column++) {
            const uint32_t mask = !masked ? 0 : words ? word(masks + 2 * column) : static_cast<uint32_t>(byte(masks + column)) << 8;
            for (uint32_t row = 0; row < rows; row++) {
                if (masked && (row > 15 || !(mask << row & 0x8000))) {
                    continue;
                }
                uint32_t number = shared + n;
                if (threes) {
                    const uint32_t at = tiles + 3 * n;
                    number = static_cast<uint32_t>(byte(n & 1 ? at : at + 2) & 0xF0) << 12 | word(at + (n & 1));
                } else if (way == 3 || way == 7 || way == 8) {
                    number = (shared & 0xF0000) | word(tiles + 2 * n);
                } else if (way >= 9) {
                    number = shared | byte(tiles + n);
                }
                n++;
                const size_t from = number * size_t{128};
                if (from + 128 > b.sprites.size() || std::any_of(b.sprites.begin() + static_cast<ptrdiff_t>(from), b.sprites.begin() + static_cast<ptrdiff_t>(from + 128),
                                                                 [](uint8_t pixels) { return pixels != 0; })) {
                    return false;
                }
            }
        }
        return true;
    }
    // Each piece of a frame's picture (6 bytes each: across, up, and a word with the piece's number, bit 13 another after
    // it), given as its bytes by their place in it, until `each` has had enough (false)
    template <class Each> void Pieces(const Board &b, int character, uint32_t frame, const Each &each) {
        const KofModel &k = TheKofModel();
        const auto longIn = [&](const KofModel::Place &p, uint32_t at) {
            uint32_t value = 0;
            for (uint32_t n = 0; n < 4; n++) {
                value = value << 8 | ByteIn(b, p.bank, p.smaBank, at + n);
            }
            return value;
        };
        const uint32_t of = 4 * Number(b, character), record = List(b, character, ActionOf(frame)) + 6 * (frame & 0xFFF);
        uint32_t picture = k.pictures.at ? longIn(k.pictures, k.pictures.at + of) + 6 * WordAt(b, record + 2) : LongAt(b, record);
        const uint32_t pieces = longIn(k.pieces, k.piecesTables ? longIn(k.pieces, k.pieces.at + of) + of : k.pieces.at + of);
        for (int n = 0; n < 32; n++, picture += 6) {
            const uint32_t piece = longIn(k.pictures, picture + 2) & 0xFFFF;
            const uint32_t at = longIn(k.pieces, pieces + 4 * (piece & (k.pictures.at ? 0x3FF : 0x1FF)));
            if (!each([&](uint32_t m) { return ByteIn(b, k.pieces.bank, k.pieces.smaBank, at + m); }) || !(piece & 0x2000)) {
                return;
            }
        }
    }
    // Whether a frame draws nothing: its picture's pieces have nothing in them, or are in the stage's palettes: an effect
    // that only the game's own object for it gives its colours
    inline bool Blank(const Board &b, int character, uint32_t frame) {
        const KofModel &k = TheKofModel();
        bool blank = k.pieces.at != 0;
        if (blank) {
            Pieces(b, character, frame, [&](const auto &byte) {
                blank = NoTiles(b, byte, !k.pictures.at, k.oldest) || !OwnPalette(Which(character) & 0xFF, byte(k.pictures.at ? 0 : 2));
                return blank;
            });
        }
        return blank;
    }

    inline uint32_t AnimationAt(const Board &b, int character, int list, int index) {
        const int action = list * 256 + index;
        const KofModel &k = TheKofModel();
        if (action >= (Which(character) == k.twoSets ? 2 : 1) * k.actions) {
            return 0;
        }
        // (several actions are the same list: shown once)
        const uint32_t at = List(b, character, action);
        for (int before = action - 1; before >= 0; before--) {
            if (List(b, character, before) == at) {
                return 0;
            }
        }
        // (nor one with nothing drawn from its beginning to its end: what a character has not got may be a list of the
        // blank picture)
        const uint32_t first = FrameFrom(b, character, action, 0, false);
        for (uint32_t frame = first; frame; frame = FrameFrom(b, character, action, static_cast<int>(frame & 0xFFF) + 1, false)) {
            if (!Blank(b, character, frame)) {
                return first;
            }
        }
        return 0;
    }
    inline int FrameTime(const Board &b, int character, uint32_t frame) {
        const int time = ByteAt(b, List(b, character, ActionOf(frame)) + 6 * (frame & 0xFFF));
        return TheKofModel().oldest ? std::max(time, 1) : time + 1; // (KOF '94 counts the frame it is begun on)
    }
    inline uint32_t NextFrame(const Board &b, int character, uint32_t frame) {
        return FrameFrom(b, character, ActionOf(frame), static_cast<int>(frame & 0xFFF) + 1, true);
    }

    // The frame wanted (the viewer's), and the board's frame it was asked for in
    struct Wanted {
        uint32_t frame = 0;
        uint64_t at = 0;
    };
    inline Wanted &TheWanted() {
        static Wanted w;
        return w;
    }
    // Only the routine is changed here, as the board's frame begins: the game is in the middle of its own then, and may be
    // reading the rest of the block (KOF '94 goes from the place in the list to the picture's data as it draws, and a place
    // changed under it hangs it). The rest is done at the step routine itself (KofModelStep)
    inline void ShowFrame(Board &b, int, uint32_t frame) {
        const KofModel &k = TheKofModel();
        TheWanted() = {frame, b.frame};
        SetLong(b, k.player1, frame ? k.step : k.stand);
    }
    // The frame given to the step routine as the action's next one, which it then takes in itself; once it has, its time
    // held, so that it never gets to the one after
    inline void Give(Board &b, uint32_t frame) {
        const KofModel &k = TheKofModel();
        const uint32_t at = k.player1;
        SetLong(b, at + 0x20, 0); // (on the ground, and moving nowhere)
        SetLong(b, at + 0x50, 0);
        SetLong(b, at + 0x54, 0);
        const uint16_t action = static_cast<uint16_t>(ActionOf(frame)), place = static_cast<uint16_t>(6 * (frame & 0xFFF));
        if (k.oldest) {
            const bool there = Word(b, at + 0x72) == static_cast<int16_t>(action) && Byte(b, at + 0x79) == (action & 0xFF) &&
                               Word(b, at + 0x74) == static_cast<int16_t>(place);
            SetByte(b, at + 0x7A, Byte(b, at + 0x7A) & 0x7F);
            SetWord(b, at + 0x76, there ? 0x4000 : 0x0100);
            if (!there) {
                SetWord(b, at + 0x72, action);
                SetByte(b, at + 0x78, Byte(b, at + 0x71));
                SetByte(b, at + 0x79, static_cast<uint8_t>(action));
                SetWord(b, at + 0x74, static_cast<uint16_t>(place - 6));
            }
            return;
        }
        if (k.twoSets >= 0) {
            SetWord(b, at + 0x82, 0);
        }
        const bool there = Word(b, at + 0x72) == static_cast<int16_t>(action) && Word(b, at + 0x78) == static_cast<int16_t>(action) &&
                           Word(b, at + 0x74) == static_cast<int16_t>(place);
        SetByte(b, at + 0x7C, Byte(b, at + 0x7C) & 0x7F);
        if (there) {
            SetByte(b, at + 0x7A, 0x40);
            return;
        }
        SetWord(b, at + 0x72, action);
        SetWord(b, at + 0x76, static_cast<uint16_t>(Word(b, at + 0x70)));
        SetWord(b, at + 0x78, action);
        SetWord(b, at + 0x74, static_cast<uint16_t>(place - 6));
        SetWord(b, at + 0x7A, 0);
    }

    // The second fighter beside the first (the camera goes by the two of them), neither drawn, stepped nor hitting
    // anything; and what else the round has around them put away
    inline void Keep(Board &b, bool shadow) {
        const KofModel &k = TheKofModel();
        Shown() = Word(b, k.player1 + 0x70);
        const uint32_t one = k.player1, two = one + k.playerSpace;
        SetLong(b, two, k.nothing);
        SetWord(b, two + 0x18, static_cast<uint16_t>(Word(b, one + 0x18) + 0x20));
        SetWord(b, two + 0x44, 0);
        for (uint32_t n = 0; n < 5; n++) {
            SetByte(b, two + 0xA4 + n, 0); // (its box that pushes the other away)
        }
        SetLong(b, two + 0x20, 0);
        for (uint32_t at = k.objects; at < one; at += k.playerSpace) {
            const uint32_t routine = static_cast<uint32_t>(Word(b, at) & 0xFFFF) << 16 | static_cast<uint32_t>(Word(b, at + 2) & 0xFFFF);
            const uint32_t of = static_cast<uint32_t>(Word(b, at + 0x86) & 0xFFFF);
            const auto is = [&](uint32_t which) { return std::find(k.shadows.begin(), k.shadows.end(), which) != k.shadows.end(); };
            // (a shadow put away keeps its routine at the end of its block, which nothing else uses, to have it back)
            const uint32_t kept = static_cast<uint32_t>(Word(b, at + 0x1FC) & 0xFFFF) << 16 | static_cast<uint32_t>(Word(b, at + 0x1FE) & 0xFFFF);
            if (is(routine) && (of != (one & 0xFFFF) || !shadow)) {
                SetLong(b, at + 0x1FC, routine);
                SetLong(b, at, k.nothing);
            } else if (routine == k.nothing && shadow && of == (one & 0xFFFF) && is(kept)) {
                SetLong(b, at, kept);
            } else if (std::find(k.others.begin(), k.others.end(), routine) != k.others.end()) {
                SetLong(b, at, k.nothing);
            }
        }
    }
    inline void Begin(Board &b) {
        // (in the middle of what the camera has: it is the stage's own object's, and moves only as the fighters do)
        const KofModel &k = TheKofModel();
        SetWord(b, k.player1 + 0x18, static_cast<uint16_t>(Word(b, k.screenLeft) + NeoVideo::kWidth / 2));
        SetByte(b, k.player1 + 0x31, Byte(b, k.player1 + 0x31) | 1); // (facing right)
    }
    // (a team written once the player has chosen all of it: the same character each time, the other side another)
    inline void Choose(Board &b, int of, int stage) {
        const KofModel &k = TheKofModel();
        const int which = Which(of), character = which & 0xFF;
        for (int side = 0; side < 2; side++) {
            if (Byte(b, k.teams[side] + k.team - 1) == 0xFF) {
                continue;
            }
            for (uint32_t n = 0; n < k.team; n++) {
                const uint8_t whose = static_cast<uint8_t>(side == 0 ? character : character ? 0 : 1);
                SetByte(b, k.teams[side] + n, whose);
                SetByte(b, k.teams[side] + k.order + n, whose);
            }
        }
        if (!k.characters.empty() && Byte(b, k.teams[0] + k.team - 1) != 0xFF) {
            SetByte(b, k.teams[0] + k.otherBits, which & KofModel::kOther ? 0xFF : 0);
        }
        SetByte(b, k.stage, static_cast<uint8_t>(stage));
    }
    inline bool Ready(const Board &b) {
        const KofModel &k = TheKofModel();
        return Byte(b, k.phase) != 0 && (Byte(b, k.player1 + 0xF4) & 1) != 0;
    }
    inline void Anchor(const Board &b, int &x, int &y) {
        const KofModel &k = TheKofModel();
        x = Word(b, k.player1 + 0x18) - Word(b, k.screenLeft);
        y = Word(b, k.player1 + 0x26) - k.groundLevel;
    }
} // namespace kof_model

// The characters' colours (runtime/colours.h). A fighter's block has the one it is in at +DA, and its other version
// at +1D6; the loader (KOF '98's: 0492C) takes the number of its first palette from the table, puts sixteen in 10 on (player
// 2: 30 on), and takes off each channel what the stage is tinted by
inline colours::Description KofColourSets() {
    colours::Description c;
    c.sets = TheKofModel().colourNames;
    c.palette = [](const Board &b, int character, int set, int row, uint16_t out[]) {
        const KofModel &k = TheKofModel();
        const int which = kof_model::Which(character);
        const int at = (which & 0xFF) + (which & KofModel::kOther ? k.otherColours : 0);
        const uint32_t place = static_cast<uint32_t>(at) * static_cast<uint32_t>(k.colourNames.size()) + static_cast<uint32_t>(set);
        const uint32_t first = k.colourNumbers ? kof_model::WordAt(b, k.colourNumbers + 2 * place) : k.teamPalettes * place;
        return colours::InProgram(b, k.palettes + 32 * (first + static_cast<uint32_t>(row)), out);
    };
    c.loaded = [](const Board &b, int side, int &character, int &set) {
        const KofModel &k = TheKofModel();
        const uint32_t at = k.player1 + static_cast<uint32_t>(side) * k.playerSpace;
        const int number = Word(b, at + 0x70);
        set = Byte(b, at + 0xDA);
        if (set >= static_cast<int>(k.colourNames.size()) || (k.otherVersion && k.otherVersion(b, at))) {
            return false;
        }
        const std::vector<int> &list = k.characters;
        if (list.empty()) {
            character = number;
            return number >= 0 && number < k.count;
        }
        const auto find = [&](int which) { return std::find(list.begin(), list.end(), which); };
        auto found = Byte(b, at + 0x1D6) ? find(number | KofModel::kOther) : list.end();
        if (found == list.end()) {
            found = find(number);
        }
        character = static_cast<int>(found - list.begin());
        return found != list.end();
    };
    if (TheKofModel().teamPalettes) {
        c.loaded = nullptr;
        c.places = static_cast<int>(TheKofModel().team);
        c.placeSize = TheKofModel().teamPalettes;
        if (TheKofModel().oldest) {
            // (KOF '94's team, in the order it fights in)
            c.who = [](const Board &b, int side, int place, int &character) {
                character = Byte(b, TheKofModel().teams[side] + static_cast<uint32_t>(place));
                return character < TheKofModel().count;
            };
        }
    }
    c.firstPalette[0] = 0x10;
    c.firstPalette[1] = TheKofModel().secondColours;
    c.rows = TheKofModel().colourRows;
    c.notSecond = TheKofModel().notSecondRows; // (of the sixteen, what the game puts something else over for player 2)
    return c;
}

// What is the same in all of them; the parts are the game's (Parts, with its own descriptions)
template <const model::Description &(*Model)()> colours::Description KofColours() {
    Model(); // (its places)
    colours::Description c = KofColourSets();
    c.parts = [](const Board &b, int character) {
        return colours::PartsOf(Model(), TheKofModel().colourRows, b, character, [](const Board &board, int who, uint32_t frame, colours::Tiles &tiles) {
            kof_model::Pieces(board, who, frame, [&](const auto &byte) {
                const uint8_t palette = byte(TheKofModel().pictures.at ? 0 : 2);
                if (palette >= 0x10 && palette < 0x20) {
                    tiles[palette - 0x10] += byte(2) * byte(3);
                }
                return true;
            });
        });
    };
    return c;
}

// The hook at the step routine (KofModel::step; the game's start has it, so that the translator sees it)
inline bool KofModelStep(M68K &c) {
    Board &b = static_cast<Board &>(c.bus);
    const kof_model::Wanted &w = kof_model::TheWanted();
    if (w.frame && b.frame - w.at <= 1 && (c.a[4] & 0xFFFFFF) == TheKofModel().player1) {
        kof_model::Give(b, w.frame);
    }
    return false;
}

// The stages in other games, and theirs in it (runtime/guest.h)
struct KofScenery {
    uint8_t from = 0x90, to = 0xEF; // the stages' palettes
    std::vector<std::pair<uint8_t, uint8_t>> tunes; // the fights' music, from and to
    // The camera's height: its word, from the camera across on, and what it is with the camera at its lowest (KOF '94: less
    // as it goes up; the others': 0, and more)
    uint32_t height = 8;
    int lowest = 0;
    // How far the camera goes across (none: as the game says, at +8C and +90)
    int left = 0, right = 0;
    // The first games' planes have tiles in other palettes too, the fighters' among them: their scenery is told by the
    // planes' own sprites as well, each frame. KOF '94's are its two planes with a map, 32 columns
    // each from the one at +9A of their records; KOF '95's are as theirs say (the first at +5A, how many at +60)
    enum Planes { kByPalette, kTwoRings, kRecords } planes = kByPalette;
    std::array<bool, 381> ofPlane{};
    int firstPlane = 0; // the first sprite of any plane: a shadow before it is of something far off (KOF '99's airport)
    uint32_t camera = 0; // the camera's own place, where the model viewer's is a plane's
};
inline KofScenery &TheKofScenery() {
    static KofScenery scenery;
    return scenery;
}
inline guest::Stages KofStages(const KofScenery &scenery) {
    TheKofScenery() = scenery;
    guest::Stages s;
    s.scenery = [](int sprite, uint8_t palette) {
        const KofScenery &k = TheKofScenery();
        return (palette == 0xFE && sprite < k.firstPlane) || (sprite < 381 && k.ofPlane[static_cast<size_t>(sprite)]) || (palette >= k.from && palette <= k.to);
    };
    // (the two who fight; the rest of a team, who have others, may wait behind things of the stage)
    s.fighter = [](int, uint8_t palette) { return palette >= 0x10 && palette < 0x30; };
    s.camera = [](const Board &b, guest::Camera &c) {
        KofScenery &k = TheKofScenery();
        const uint32_t at = k.camera ? k.camera : TheKofModel().screenLeft;
        const int height = Word(b, at + k.height);
        c = {Word(b, at), k.right ? k.left : Word(b, at + 0x8C), k.right ? k.right : Word(b, at + 0x90), k.lowest ? k.lowest - height : height};
        k.ofPlane.fill(false);
        k.firstPlane = 0;
        if (k.planes == KofScenery::kTwoRings) {
            for (const uint32_t plane : {at, at + 0x100}) {
                const int first = Word(b, plane + 0x9A);
                for (int n = first; first > 0 && n < std::min(first + 32, 381); n++) {
                    k.ofPlane[static_cast<size_t>(n)] = true;
                }
            }
            return;
        }
        for (uint32_t plane = at; plane < at + 0x800; plane += 0x100) {
            const int first = (Word(b, plane + 0x5A) & 0xFFFF) - 0x8400, count = Word(b, plane + 0x60);
            if (first > 0 && first < 381 && count > 0 && count <= 32) {
                k.firstPlane = k.firstPlane ? std::min(k.firstPlane, first) : first;
            }
            for (int n = first; k.planes == KofScenery::kRecords && first > 0 && count <= 32 && n < first + count && n < 381; n++) {
                k.ofPlane[static_cast<size_t>(n)] = true;
            }
        }
    };
    s.aim = [](Board &b, int x, int up) {
        const KofModel &k = TheKofModel();
        const KofScenery &scene = TheKofScenery();
        const uint32_t at = scene.camera ? scene.camera : k.screenLeft;
        SetWord(b, at, static_cast<uint16_t>(x));
        SetWord(b, at + scene.height, static_cast<uint16_t>(scene.lowest ? scene.lowest - up : up));
        SetWord(b, k.player1 + 0x18, static_cast<uint16_t>(x + 130));
        SetWord(b, k.player1 + k.playerSpace + 0x18, static_cast<uint16_t>(x + 190));
    };
    s.floor = 200;
    for (const auto &[from, to] : scenery.tunes) {
        for (int song = from; song <= to; song++) {
            s.tunes.push_back(static_cast<uint16_t>(song));
        }
    }
    return s;
}

// What is the same in all of them; the names are the game's
inline model::Description KofDescription(const KofModel &k) {
    TheKofModel() = k;
    model::Description m;
    m.lists = ((k.twoSets >= 0 ? 2 : 1) * k.actions + 255) / 256;
    m.choose = kof_model::Choose;
    m.ready = kof_model::Ready;
    m.begin = kof_model::Begin;
    m.keep = kof_model::Keep;
    m.animationAt = kof_model::AnimationAt;
    m.frameTime = kof_model::FrameTime;
    m.nextFrame = kof_model::NextFrame;
    m.showFrame = kof_model::ShowFrame;
    m.kind = [](uint8_t palette) {
        const std::vector<uint8_t> &neither = TheKofModel().neither;
        if (std::find(neither.begin(), neither.end(), palette) != neither.end()) {
            return NeoVideo::Parts::Neither;
        }
        return kof_model::OwnPalette(kof_model::Shown(), palette) ? NeoVideo::Parts::Model : NeoVideo::Parts::Stage;
    };
    m.anchor = kof_model::Anchor;
    return m;
}

} // namespace NEOGECOMP_ONE_GAME
} // namespace neogecomp::fight
