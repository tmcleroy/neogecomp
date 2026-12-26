// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// Samurai Shodown II: its facts for the model viewer (runtime/model.h). Read from the game's own program: the routine
// that steps every object's action and has it drawn (03462, with its place on the screen worked out first: 0345E), and the
// one that begins an action (0369E).
//
// An object's block has its character at 64 and its action at 66 (as they were begun at 68 and 6A: another there begins
// it), the action's record shown at 6C and the one after it at 70, how many records it is in at 7C and how many frames
// this one has been shown for at 7D. The table at 220280 has a long for each character: its actions, a long each, where
// each one's records are. A record: a byte (its low 6 bits: how many words of commands; its top 2: one less than the
// sprites it has), the time (one less than the frames of the game), a word of flags (74: the flips and the shadow's size),
// the commands, and a word for each sprite's picture. A command's first byte, by 4s (the table at 034FC): 0 the action is
// over and stays here, 1 it goes round to its first record, 2 to 4 a sound, 8 the picture moved, 9 the boxes.
#include "model_facts.h"

#include "../../../runtime/colour_parts.h"
#include "../../../runtime/fight.h"

#include <algorithm>
#include <cstring>

namespace neogecomp::samsho2 {

namespace {
    using fight::Byte;
    using fight::SetByte;
    using fight::SetWord;
    using fight::Word;

    constexpr uint32_t kBlocks = 0x100A46, kAnimal = 0x100A4E, kClock = 0x100AC6, kStage = 0x100AD9, kCameraX = 0x106906, kCameraY = 0x106908;
    // (each side's choice: its character, and 1 once it has chosen)
    constexpr uint32_t kCharacterChosen[2] = {0x100D0B, 0x100D1B}, kChosen[2] = {0x100D0E, 0x100D1E};
    // (the fighter's own routine, the one that only steps the action and draws, and an `rts`)
    constexpr uint32_t kFighter = 0x025314, kStep = 0x00345E, kNothing = 0x003050, kShadow = 0x044790;
    // (the objects' list: its head, each one's name at +4 and the next one's low word at +E)
    constexpr uint32_t kObjects = 0x102000;
    constexpr uint32_t kActions = 0x220280, kBank = 0x100000;
    constexpr int kGround = 0xE0, kFirstLine = 16, kMiddle = 320, kMostRecords = 0x100;

    // (each character's number in the game, and its stage's: 0A is nobody's)
    constexpr uint8_t kNumbers[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F, 0x10, 0x11};

    uint8_t RomByte(const Board &b, uint32_t at) {
        const size_t place = at < 0x200000 ? at : kBank + (at & 0xFFFFF);
        return place < b.program.size() ? b.program[place] : 0;
    }
    uint32_t RomWord(const Board &b, uint32_t at) {
        return static_cast<uint32_t>(RomByte(b, at)) << 8 | RomByte(b, at + 1);
    }
    uint32_t RomLong(const Board &b, uint32_t at) {
        return RomWord(b, at) << 16 | RomWord(b, at + 2);
    }
    uint32_t Long(const Board &b, uint32_t at) {
        return static_cast<uint32_t>(Word(b, at) & 0xFFFF) << 16 | static_cast<uint32_t>(Word(b, at + 2) & 0xFFFF);
    }
    void SetLong(Board &b, uint32_t at, uint32_t value) {
        SetWord(b, at, static_cast<uint16_t>(value >> 16));
        SetWord(b, at + 2, static_cast<uint16_t>(value));
    }
    bool InBank(uint32_t at) {
        return at >= 0x200000 && at < 0x300000 && !(at & 1);
    }
    uint32_t Block(const Board &b, int player) {
        return Long(b, kBlocks + 4 * static_cast<uint32_t>(player));
    }

    // --- The actions ---
    // Where a character's action is: its table ends where the first of its records begins (0: past it, or no record)
    uint32_t Action(const Board &b, int character, int action) {
        const uint32_t table = RomLong(b, kActions + 4u * kNumbers[character]);
        uint32_t end = 0x300000;
        for (int n = 0; n <= action; n++) {
            const uint32_t at = table + 4 * static_cast<uint32_t>(n);
            if (at >= end) {
                return 0;
            }
            const uint32_t records = RomLong(b, at);
            if (!InBank(records)) {
                return 0;
            }
            if (records > table) {
                end = std::min(end, records);
            }
        }
        return RomLong(b, table + 4 * static_cast<uint32_t>(action));
    }
    // (player 1's sprites are in palettes 10 to 17, player 2's 8 on (25D3E: with the rage's one or two more), what a
    // fighter throws or makes from 20 on and the animals from 90 and from B0 on; 22 is the shadows' and the
    // dust's, 9E the referee's, A0 to AF and from C0 on the stages')
    NeoVideo::Parts::Kind Kind(uint8_t palette) {
        const bool stage = palette < 0x10 || palette == 0x22 || palette == 0x9E || (palette & 0xF0) == 0xA0 || palette >= 0xC0;
        return stage ? NeoVideo::Parts::Stage : (palette & 0xF8) == 0x18 ? NeoVideo::Parts::Neither : NeoVideo::Parts::Model;
    }
    // A picture's palette (its first tile's) and how many tiles it is
    struct Shape {
        uint8_t palette = 0;
        int tiles = 0;
        bool nothing = false;
    };
    // Whether a sprite's picture is in the fighter's palettes or in those of what it throws, not nothing (one empty tile),
    // dust or the stage's: by its first tile (04120). Its long is in the table at 72000: its shape in the top four bits, its
    // size in the next ones and its data's place in words from 82004 on. The data: the tile's number and its attributes,
    // whose high byte is the palette, for shape 0; a word first for 9 (045E8); the attributes first for the others
    Shape ShapeOf(const Board &b, uint32_t picture) {
        const uint32_t about = RomLong(b, 0x72000 + 4 * (picture & 0x7FFF)), shape = about >> 28;
        const uint32_t data = 0x82004 + 2 * (about & 0x7FFFF);
        Shape s;
        s.nothing = shape == 0 && (about >> 19 & 0x1FF) == 0 && RomWord(b, data) == 0;
        s.palette = RomByte(b, data + (shape == 0 ? 2 : shape == 9 ? 4 : 0));
        s.tiles = static_cast<int>(((about >> 19 & 31) + 1) * ((about >> 24 & 15) + 1));
        return s;
    }
    bool Seen(const Board &b, uint32_t picture) {
        const Shape s = ShapeOf(b, picture);
        return !s.nothing && Kind(s.palette) == NeoVideo::Parts::Model;
    }

    struct Record {
        uint32_t next = 0;  // where the one after it is
        int time = 1;       // the frames it is shown for
        bool over = false, round = false, drawn = false;
        uint32_t pictures[4] = {}, count = 0;
    };
    Record Read(const Board &b, uint32_t at) {
        Record r;
        const uint8_t head = RomByte(b, at);
        r.time = RomByte(b, at + 1) + 1;
        int words = head & 0x3F;
        const uint32_t sprites = (head >> 6) + 1u;
        at += 4;
        while (words > 0) {
            const uint8_t command = RomByte(b, at) >> 2;
            int took = 1;
            if (command == 0) {
                r.over = true;
            } else if (command == 1) {
                r.round = true;
            } else if (command == 8) {
                took = 2;
            } else if (command == 9) {
                took = 1 + 3 * (RomByte(b, at + 1) + 1);
            } else if (command > 4) {
                return r; // (none of the game's: not a record)
            }
            words -= took;
            at += 2 * static_cast<uint32_t>(took);
        }
        for (uint32_t n = 0; n < sprites; n++) {
            r.pictures[r.count++] = RomWord(b, at + 2 * n);
            r.drawn |= Seen(b, r.pictures[n]);
        }
        r.next = words == 0 ? at + 2 * sprites : 0;
        return r;
    }

    uint32_t AnimationAt(const Board &b, int character, int list, int index) {
        const int action = list * 256 + index;
        const uint32_t first = Action(b, character, action);
        // (several actions are the same records: shown once)
        for (int n = action - 1; first && n >= 0; n--) {
            if (Action(b, character, n) == first) {
                return 0;
            }
        }
        // (one with nothing of the fighter's to draw, or that never ends, is not one)
        bool drawn = false;
        uint32_t at = first;
        for (int n = 0; n < kMostRecords && InBank(at); n++) {
            const Record r = Read(b, at);
            drawn |= r.drawn;
            if (r.over || r.round) {
                return drawn && r.next ? first : 0;
            }
            at = r.next;
        }
        return 0;
    }
    int FrameTime(const Board &b, int, uint32_t frame) {
        return Read(b, frame).time;
    }
    // (the end, or round to the first record: the viewer goes back to the first after either)
    uint32_t NextFrame(const Board &b, int, uint32_t frame) {
        const Record r = Read(b, frame);
        return r.over || r.round ? 0 : r.next;
    }

    // The record put in the block as the one shown and the one after it, so that the step routine stays on it; its time
    // past the first frame, when a record's sounds are made
    void ShowFrame(Board &b, int, uint32_t frame) {
        const uint32_t at = Block(b, 0);
        SetWord(b, at + 0x50, kGround);
        for (uint32_t moving : {0x52u, 0x56u, 0xD0u}) { // (its speeds: 25C0E, 2F92)
            SetLong(b, at + moving, 0);
        }
        SetWord(b, at + 0xB4, 0);
        SetLong(b, at + 0x68, 0xFFFFFFFF); // (whatever comes next begins)
        if (!frame) {
            SetLong(b, at, kFighter);
            SetWord(b, at + 0xE6, 0);
            SetWord(b, at + 0xC4, 0xFFFF);
            return;
        }
        SetLong(b, at, kStep);
        SetLong(b, at + 0x68, Long(b, at + 0x64));
        SetLong(b, at + 0x6C, frame);
        SetLong(b, at + 0x70, frame);
        SetWord(b, at + 0x7C, 2);
        SetByte(b, at + 0x88, Byte(b, at + 0x88) & 0x3F);
    }

    // The first one's animal (its object: 25E86) beside it as it stands or is played, not in an animation shown by itself:
    // its routine and how it is drawn (+20: 015A8) kept here meanwhile
    void KeepAnimal(Board &b, bool away) {
        static uint32_t routine = 0;
        static uint8_t drawn = 0;
        const uint32_t animal = Long(b, kAnimal);
        if (animal < 0x100000 || animal >= 0x10F000) {
            return;
        }
        const uint32_t now = Long(b, animal);
        if (away && now != kNothing) {
            routine = now;
            drawn = Byte(b, animal + 0x20);
            SetLong(b, animal, kNothing);
            SetByte(b, animal + 0x20, 0);
        } else if (!away && now == kNothing && routine) {
            SetLong(b, animal, routine);
            SetByte(b, animal + 0x20, drawn);
        }
    }

    // The second fighter beside the first (the camera is between the two), neither drawn, stepped nor touched; the referee
    // and who throws things to the fighters away; the shadows: the first one's, or none
    void Keep(Board &b, bool shadow) {
        const uint32_t one = Block(b, 0), two = Block(b, 1);
        SetLong(b, two, kNothing);
        SetWord(b, two + 0x4E, static_cast<uint16_t>(Word(b, one + 0x4E) + 2));
        SetWord(b, two + 0x50, kGround);
        SetWord(b, two + 0x26, 0xFFFF); // (its boxes: none)
        SetWord(b, two + 0x3A, 0xFFFF);
        SetByte(b, two + 0xFF, Byte(b, two + 0xFF) | 0x80); // (it does not push: 0CC14)
        KeepAnimal(b, Long(b, one) == kStep);
        uint32_t at = kObjects;
        for (int n = 0; n < 128; n++) {
            at = 0x100000u | static_cast<uint32_t>(Word(b, at + 0x0E) & 0xFFFF);
            if (at == kObjects || at == 0x100000) {
                break;
            }
            const char *name = reinterpret_cast<const char *>(&b.ram[(at + 4) & 0xFFFF]);
            const auto named = [&](const char *is) { return !memcmp(name, is, strlen(is)); };
            if (named("KAGE  P1")) {
                SetLong(b, at, shadow ? kShadow : kNothing);
            } else if (named("KAGE  P2") || named("KURO-SYS") || named("ITEM-SYS")) {
                SetLong(b, at, kNothing);
                SetByte(b, at + 0x20, 0); // (not drawn after its routine either: 015A8)
            }
        }
    }
} // namespace

bool ViewerRoutine(uint32_t routine) {
    return routine == kStep || routine == kNothing;
}

const model::Description &Model() {
    static const model::Description d = [] {
        model::Description m;
        m.characters = {"Haohmaru", "Nakoruru", "Hanzo Hattori", "Galford", "Wan-Fu", "Ukyo Tachibana", "Kyoshiro Senryo", "Genan Shiranui",
                        "Earthquake", "Jubei Yagyu", "Charlotte", "Genjuro Kibagami", "Cham Cham", "Neinhalt Sieger", "Nicotine Caffeine",
                        "Mizuki Rashojin", "Kuroko"};
        // (each the stage of the character of the same number: a match's is its loser's or its challenger's, 13F0C)
        m.stages = {"Haohmaru's", "Nakoruru's", "Hanzo's", "Galford's", "Wan-Fu's", "Ukyo's", "Kyoshiro's", "Genan's",
                    "Earthquake's", "Jubei's", "Charlotte's", "Genjuro's", "Cham Cham's", "Sieger's", "Nicotine's",
                    "Mizuki's", "Kuroko's"};
        m.choose = [](Board &b, int character, int stage) {
            // (once both have chosen: the select screen's own pictures follow the cursors until then)
            if (Byte(b, kChosen[0]) && Byte(b, kChosen[1])) {
                SetByte(b, kCharacterChosen[0], kNumbers[character]);
                SetByte(b, kCharacterChosen[1], character ? 0 : 2);
                SetByte(b, kStage, kNumbers[stage]);
            }
        };
        // (the round begun: until then the clock is above 99 seconds and the fighters' controls are held, 07180)
        m.ready = [](const Board &b) {
            for (int p = 0; p < 2; p++) {
                const uint32_t at = Block(b, p);
                if (at < 0x100000 || at >= 0x10F000 || Long(b, at) != kFighter) {
                    return false;
                }
            }
            return Byte(b, 0x10FDAF) == 2 && (Word(b, kClock) & 0xFFFF) <= 0x9900;
        };
        m.begin = [](Board &b) {
            SetWord(b, Block(b, 0) + 0x4E, kMiddle);
            SetByte(b, Block(b, 0) + 0x7F, 0);
            SetByte(b, Block(b, 0) + 0xE8, 0); // (not at an edge of the picture, where it would hold the camera: 07F0C)
            SetWord(b, kCameraX, kMiddle - NeoVideo::kWidth / 2);
        };
        m.keep = Keep;
        m.animationAt = AnimationAt;
        m.frameTime = FrameTime;
        m.nextFrame = NextFrame;
        m.showFrame = ShowFrame;
        m.kind = Kind;
        // (0385C: the camera's word is half the way across)
        m.anchor = [](const Board &b, int &x, int &y) {
            const uint32_t at = Block(b, 0);
            x = Word(b, at + 0x4E) - Word(b, kCameraX);
            y = Word(b, at + 0x50) + 0x120 - Word(b, kCameraY) - kFirstLine;
        };
        return m;
    }();
    return d;
}

// The characters' colours: a fighter's eight palettes are at a long of the table at FD10, whose first for each character is
// at FCA4 (0FDA0 loads them, 10 on for player 1 and 18 on for player 2). Each side has a byte for each character, 0 or 12:
// how much further on its second colours are.
const colours::Description &Colours() {
    static const colours::Description d = [] {
        constexpr uint32_t kFirst = 0x00FCA4, kSets = 0x00FD10, kSecond = 0x12;
        static constexpr uint32_t kColour[2] = {0x1009FA, 0x100A0C};
        colours::Description c;
        c.sets = {"A", "D"};
        c.palette = [](const Board &b, int character, int set, int row, uint16_t out[]) {
            const uint32_t which = RomByte(b, kFirst + kNumbers[character]) + (set ? kSecond : 0);
            return colours::InProgram(b, kBank + (RomLong(b, kSets + 4 * which) & 0xFFFFF) + 32 * static_cast<uint32_t>(row), out);
        };
        c.loaded = [](const Board &b, int side, int &character, int &set) {
            const uint8_t number = Byte(b, kCharacterChosen[side]);
            const auto *at = std::find(std::begin(kNumbers), std::end(kNumbers), number);
            character = static_cast<int>(at - std::begin(kNumbers));
            set = Byte(b, kColour[side] + number) ? 1 : 0;
            return at != std::end(kNumbers);
        };
        c.firstPalette[0] = 0x10;
        c.firstPalette[1] = 0x18;
        c.rows = 0xFF;
        c.parts = [](const Board &b, int character) {
            return colours::PartsOf(Model(), Colours().rows, b, character, [](const Board &board, int, uint32_t frame, colours::Tiles &tiles) {
                const Record r = Read(board, frame);
                for (uint32_t n = 0; n < r.count; n++) {
                    const Shape s = ShapeOf(board, r.pictures[n]);
                    if (!s.nothing && (s.palette & 0xF8) == 0x10) {
                        tiles[s.palette & 7] += s.tiles;
                    }
                }
            });
        };
        return c;
    }();
    return d;
}

} // namespace neogecomp::samsho2
