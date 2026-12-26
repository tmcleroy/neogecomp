// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// Garou: Mark of the Wolves: its facts for the model viewer (runtime/model.h). Read from the game's own program: the
// routines that begin an action (11BC4), step through it (11C9E), and read its times (11D44) and its frames (11EA0).
//
// An action is a number up to 2FF. A character's table (its address at 11DA8) gives the action's row of frames, 32 to a
// row; the row table (at 11804, in the bank at 11A44) gives each frame's record: the picture's number, how far it moves
// the character, and two bytes of flags, the first saying whether the action ends with it (10) or goes round (20). How
// long each is shown is a list apart (at 11AC4, in the bank at 11E5C), one less than the frames of the game.
#include "model_facts.h"

#include "../../../runtime/colour_parts.h"
#include "../../../runtime/fight.h"
#include "program.h"

#include <algorithm>

namespace neogecomp::garou {

namespace {
    using fight::Byte;
    using fight::SetByte;
    using fight::SetWord;
    using fight::Word;
    constexpr uint32_t kOne = 0x100400, kTwo = 0x100500, kStage = 0x100E00;
    constexpr int kActions = 0x300, kFrames = 0x80;
    // (the routines a fighter's block begins with the address of: the one that begins standing, and the one that
    // steps the action on and has the fighter drawn, nothing else)
    constexpr uint32_t kStand = 0x21F92, kStep = 0x20614;
    constexpr uint8_t kEnds = 0x10, kGoesRound = 0x20;

    // The program, as the board has it with the bank chosen
    struct Program {
        const Board &b;
        uint32_t bank = 0;
        uint8_t Byte(uint32_t at) const { return ProgramByte(b, at, bank); }
        uint16_t Word(uint32_t at) const { return static_cast<uint16_t>(Byte(at) << 8 | Byte(at + 1)); }
        int Signed(uint32_t at) const { return static_cast<int16_t>(Word(at)); }
        uint32_t Long(uint32_t at) const { return static_cast<uint32_t>(Word(at)) << 16 | Word(at + 2); }
    };
    Program Fixed(const Board &b) {
        return {b, 0};
    }
    Program Banked(const Board &b, uint16_t select) {
        return {b, BankBase(select)};
    }
    void SetLong(Board &b, uint32_t at, uint32_t value) {
        SetWord(b, at, static_cast<uint16_t>(value >> 16));
        SetWord(b, at + 2, static_cast<uint16_t>(value));
    }

    // (a frame of an action, as the viewer has it: never 0, a later one of the same action larger)
    uint32_t FrameOf(int action, int frame) {
        return 0x1000000u | static_cast<uint32_t>(action) << 8 | static_cast<uint32_t>(frame);
    }
    int ActionOf(uint32_t frame) {
        return static_cast<int>(frame >> 8 & 0xFFFF);
    }
    uint16_t Row(const Board &b, int character, int action) {
        const Program p = Fixed(b);
        return p.Word(p.Long(0x11DA8 + 4 * static_cast<uint32_t>(character)) + 2 * static_cast<uint32_t>(action));
    }
    uint32_t Times(const Board &b, int character, int action) {
        const uint32_t at = 0x11AC4 + 8 * static_cast<uint32_t>(character);
        const Program p = Banked(b, Fixed(b).Word(0x11E5C + 2 * static_cast<uint32_t>(character)));
        const uint32_t base = p.Long(at + 4);
        return base + p.Long(at) + 2 * p.Word(base + 2 * static_cast<uint32_t>(action));
    }
    uint16_t TimeWord(const Board &b, int character, uint32_t frame) {
        const Program p = Banked(b, Fixed(b).Word(0x11E5C + 2 * static_cast<uint32_t>(character)));
        return p.Word(Times(b, character, ActionOf(frame)) + 2 * (frame & 0xFF));
    }
    Program RecordBank(const Board &b, int character) {
        return Banked(b, Fixed(b).Word(0x11A44 + 4 * static_cast<uint32_t>(character)));
    }
    uint32_t Record(const Board &b, int character, uint32_t frame) {
        const Program p = RecordBank(b, character);
        const uint32_t at = 0x11804 + 16 * static_cast<uint32_t>(character), number = frame & 0xFF;
        const uint32_t base = p.Long(at + 4);
        const uint32_t row = base + 0x22 * (Row(b, character, ActionOf(frame)) + (number >> 5));
        return base + p.Long(at) + static_cast<uint32_t>(4 * p.Signed(row) + 4 * p.Byte(row + 2 + (number & 31)));
    }

    int FrameTime(const Board &b, int character, uint32_t frame) {
        return (TimeWord(b, character, frame) & 0xFF) + 1;
    }
    uint32_t NextFrame(const Board &b, int character, uint32_t frame) {
        const uint8_t flags = RecordBank(b, character).Byte(Record(b, character, frame) + 6);
        if (flags & kGoesRound) {
            return FrameOf(ActionOf(frame), 0);
        }
        return (flags & kEnds) || (frame & 0xFF) + 1 >= kFrames ? 0 : frame + 1;
    }

    // A picture's own data, by its number: its palette, how its tiles are listed (0, 1 or 3: the first one's number at 6),
    // its columns and rows, and its tiles
    constexpr uint32_t kPictures = 0x200100, kPicturesEnd = 0x300000;
    uint32_t PictureAt(const Board &b, int character, uint16_t picture) {
        const Program q = Banked(b, 0x011A);
        const uint32_t list = kPictures + q.Long(kPictures + q.Long(kPictures + 2 + 4 * static_cast<uint32_t>(character)));
        return kPictures + q.Long(list + 4 * static_cast<uint32_t>(picture & 0x7FF));
    }

    // What the viewer has to know of an action, found once
    struct Action {
        bool known = false, shown = false;
        int lift = 0; // how far up it is put
    };
    const Action &Look(const Board &b, int character, int action) {
        static Action all[14][kActions];
        Action &a = all[character][action];
        if (a.known) {
            return a;
        }
        a.known = true;
        // (row 0: what the table has for an action the character has not got)
        if (!Row(b, character, action)) {
            return a;
        }
        const Program p = RecordBank(b, character), q = Banked(b, 0x011A);
        bool under = true;
        int lowest = 0;
        for (uint32_t frame = FrameOf(action, 0); frame;) {
            const uint32_t record = Record(b, character, frame), at = PictureAt(b, character, p.Word(record));
            // (Butt's A181 and Kevin's C89 go on to frames that are none, whose pictures are nowhere: the game never begins
            // them, and stops at them)
            if (at < kPictures || at >= kPicturesEnd) {
                a.shown = false;
                return a;
            }
            // (one of no tiles: Grant's C176)
            const uint8_t listed = q.Byte(at + 1);
            if (q.Long(at + 6) || (listed != 0 && listed != 1 && listed != 3)) {
                const int top = p.Signed(record + 4);
                a.shown = true;
                under = under && top >= 16;
                lowest = std::max(lowest, top + 16 * q.Byte(at + 3));
            }
            const uint32_t next = NextFrame(b, character, frame);
            frame = next > frame ? next : 0;
        }
        // (all of it under the ground, off the screen: Dong Hwan's B3, which the game has with him up in the air)
        a.lift = a.shown && under ? lowest : 0;
        return a;
    }
    uint32_t AnimationAt(const Board &b, int character, int list, int index) {
        const int action = list * 256 + index;
        return action < kActions && Look(b, character, action).shown ? FrameOf(action, 0) : 0;
    }

    // As 11D44 and 11EA0 put a frame in the block; its time held high, so that the game's own stepper never gets to the
    // next one, and the action never over
    void ShowFrame(Board &b, int character, uint32_t frame) {
        if (!frame) {
            // (standing begun as the game does it, and its action as 11BC4 begins one, which the stepper then loads)
            SetLong(b, kOne, kStand);
            SetWord(b, kOne + 0x60, 0);
            SetWord(b, kOne + 0x64, 0xFFFF);
            SetByte(b, kOne + 0x66, 0);
            SetByte(b, kOne + 0x6A, 0);
            SetByte(b, kOne + 0x7E, 0);
            SetWord(b, kOne + 0x6E, 0);
            return;
        }
        // (what runs the fighter each frame: its action, not what it does by the controls; and the fighter on the ground, in no jump)
        SetLong(b, kOne, kStep);
        SetLong(b, kOne + 0x28, 0);
        SetLong(b, kOne + 0xC6, 0);
        SetLong(b, kOne + 0xCA, 0);
        const int action = ActionOf(frame);
        const uint16_t row = Row(b, character, action);
        SetWord(b, kOne + 0x60, static_cast<uint16_t>(action));
        SetWord(b, kOne + 0x62, row);
        SetWord(b, kOne + 0x64, row);
        SetByte(b, kOne + 0x66, static_cast<uint8_t>(frame));
        const Program p = RecordBank(b, character);
        const uint32_t record = Record(b, character, frame);
        const uint16_t picture = p.Word(record);
        const uint8_t flags = p.Byte(record + 6), kind = p.Byte(record + 7);
        SetLong(b, kOne + 0x6A, (Times(b, character, action) & 0xFFFFFF) | static_cast<uint32_t>(flags) << 24);
        SetWord(b, kOne + 0x6E, static_cast<uint16_t>((TimeWord(b, character, frame) & 0xFF00) | 0x40));
        SetByte(b, kOne + 0x7E, 0);
        SetWord(b, kOne + 0x5E, picture);
        SetLong(b, kOne + 0x54, p.Long(record + 2));
        SetWord(b, kOne + 0x56, static_cast<uint16_t>(p.Signed(record + 4) - Look(b, character, action).lift));
        const uint32_t boxes = kind & 0x18 ? static_cast<uint32_t>(kind & 7) : 0;
        SetLong(b, kOne + 0x7A, boxes ? ((record + 8 + ((flags & 3) ? 1 : 0)) & 0xFFFFFF) | boxes << 24 : 0);
        // The picture's own data: its size, and where its tiles are
        const Program q = Banked(b, 0x011A);
        const uint32_t at = PictureAt(b, character, picture);
        SetByte(b, kOne + 0x81, q.Byte(at));
        SetByte(b, kOne + 0x67, static_cast<uint8_t>((p.Byte(0x11A46 + 4 * static_cast<uint32_t>(character)) & 0xC0) | q.Byte(at + 1) << 2));
        SetByte(b, kOne + 0x5C, (q.Byte(at + 2) - 1) & 0x1F);
        SetByte(b, kOne + 0x5D, (q.Byte(at + 3) - 1) & 0x0F);
        SetWord(b, kOne + 0x82, q.Word(at + 4));
        SetLong(b, kOne + 0x76, ((at + 6) & 0xFFFFFF) | static_cast<uint32_t>(kind) << 24);
    }

    // The camera on player 1 alone (its two pointers to who it follows, both player 1's); player 2 a way off to the right,
    // so that player 1 faces right, not pushing (its byte at EE) nor to be hit (B3), and with no shadow (DA's bit 6)
    void Keep(Board &b, bool shadow) {
        SetLong(b, 0x107422, kOne);
        SetLong(b, 0x107426, kOne);
        SetWord(b, kTwo + 0x20, static_cast<uint16_t>(Word(b, kOne + 0x20) + 0x80));
        SetByte(b, kTwo + 0xEE, 1);
        SetByte(b, kTwo + 0xB3, 1);
        SetByte(b, kTwo + 0xDA, Byte(b, kTwo + 0xDA) & ~0x40);
        SetByte(b, kOne + 0xDA, static_cast<uint8_t>(shadow ? Byte(b, kOne + 0xDA) | 0x40 : Byte(b, kOne + 0xDA) & ~0x40));
    }
} // namespace

const model::Description &Model() {
    static const model::Description d = [] {
        model::Description m;
        m.characters = {"Terry Bogard", "Rock Howard", "Kim Dong Hwan", "Kim Jae Hoon", "Hotaru Futaba", "Gato", "B. Jenet",
                        "Khushnood Butt", "Hokutomaru", "Freeman", "Tizoc", "Kevin Rian", "Grant", "Kain R. Heinlein"};
        // (each the stage of the character of the same number: "Background: Terry's")
        m.stages = {"Terry's", "Rock's", "Dong Hwan's", "Jae Hoon's", "Hotaru's", "Gato's",
                    "B. Jenet's", "Butt's", "Hokutomaru's", "Freeman's", "Tizoc's", "Kevin's",
                    "Grant's", "Kain's"};
        m.choose = [](Board &b, int character, int stage) {
            SetWord(b, 0x10742A, static_cast<uint16_t>(character));
            SetWord(b, 0x10742C, static_cast<uint16_t>((character + 1) % 14));
            SetWord(b, 0x107434, static_cast<uint16_t>(stage));
        };
        // (the round's state: 44 while it is fought)
        m.ready = [](const Board &b) { return Byte(b, 0x10748A) == 0x44; };
        // (the camera too: it follows only what nears its edges)
        m.begin = [](Board &b) {
            SetWord(b, kOne + 0x20, 0x140);
            SetWord(b, kStage + 0x20, 0x140 - NeoVideo::kWidth / 2);
        };
        m.keep = Keep;
        m.animationAt = AnimationAt;
        m.frameTime = FrameTime;
        m.nextFrame = NextFrame;
        m.showFrame = ShowFrame;
        // (player 1's sprites are in palettes 60 to 6F, player 2's in 70 to 7F; shadows are in the stage's own)
        m.kind = [](uint8_t palette) {
            return (palette & 0xF0) == 0x60 ? NeoVideo::Parts::Model : (palette & 0xF0) == 0x70 ? NeoVideo::Parts::Neither : NeoVideo::Parts::Stage;
        };
        m.anchor = [](const Board &b, int &x, int &y) {
            x = Word(b, kOne + 0x20) - Word(b, kStage + 0x20);
            y = 224 - Word(b, kOne + 0x24) + Word(b, kStage + 0x28) - 4;
        };
        return m;
    }();
    return d;
}

// The characters' colours: 32 bytes a palette from CE000 on, told by number. The loader (20174) takes a side's set from
// the tables at 2023C (24 characters to a button, words: the set's first palette), puts its 16 palettes in 60 on (player
// 2: 70), and notes at 10A4BA, a long word a side, where it put them and the number it took. Each character has a set for
// each button and a fifth, which only Grant and Kain are given (as the last opponents). The fourth and fifth palettes of a
// set are written over at once with the power gauge's glow, the same for every character: left the game's.
const colours::Description &Colours() {
    static const colours::Description d = [] {
        constexpr uint32_t kPalettes = 0xCE000, kSets = 0x2023C, kLoaded = 0x10A4BC;
        constexpr int kCharacters = 14;
        colours::Description c;
        c.sets = {"A", "B", "C", "D", "Boss"};
        c.setsOf = [](int character) { return character >= 12 ? 5 : 4; };
        c.palette = [](const Board &b, int character, int set, int row, uint16_t out[]) {
            // (as the table at kSets has them)
            static constexpr uint16_t kFirst[kCharacters] = {0x0A8, 0x0F8, 0x148, 0x198, 0x1E8, 0x238, 0x328, 0x058, 0x378, 0x3C8, 0x418, 0x288, 0x2D8, 0x468};
            return colours::InProgram(b, kPalettes + 32u * (kFirst[character] + static_cast<uint32_t>(16 * set + row)), out);
        };
        c.loaded = [](const Board &b, int side, int &character, int &set) {
            const int number = static_cast<uint16_t>(Word(b, kLoaded + 4 * static_cast<uint32_t>(side)));
            if (Word(b, kLoaded - 2 + 4 * static_cast<uint32_t>(side)) != 0x60 + 0x10 * side) {
                return false; // (nothing noted yet)
            }
            const Program p = Fixed(b);
            for (character = 0; character < kCharacters; character++) {
                const int first = p.Word(kSets + 2 * static_cast<uint32_t>(character)), sets = character >= 12 ? 5 : 4;
                if (number >= first && number < first + 16 * sets && (number - first) % 16 == 0) {
                    set = (number - first) / 16;
                    return true;
                }
            }
            return false;
        };
        c.firstPalette[0] = 0x60;
        c.firstPalette[1] = 0x70;
        c.rows = 0xFFFF & ~(1u << 3 | 1u << 4);
        // (each picture's data begins with its palette)
        c.parts = [](const Board &b, int character) {
            const Program p = RecordBank(b, character), q = Banked(b, 0x011A);
            return colours::PartsOf(Model(), Colours().rows, b, character, [&](const Board &, int, uint32_t frame, colours::Tiles &tiles) {
                const uint32_t at = PictureAt(b, character, p.Word(Record(b, character, frame)));
                if ((q.Byte(at) & 0xF0) == 0x60) {
                    tiles[q.Byte(at) & 15] += q.Byte(at + 2) * q.Byte(at + 3);
                }
            });
        };
        return c;
    }();
    return d;
}

} // namespace neogecomp::garou
