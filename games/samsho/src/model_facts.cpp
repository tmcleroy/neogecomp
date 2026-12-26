// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// Samurai Shodown: its facts for the model viewer (runtime/model.h). Read from the game's own program: the routine that
// steps every object's action, works out its place on the screen and has it drawn (001FC0).
//
// An object's block has its character at 30 and its action at 32 (as they were begun at 34 and 36: another there begins
// it), the frame it is in at 38, how many frames of the game this one has been shown for at 39, and the time it has at 4B.
// The table at 00225C has 20 bytes for each character: 0 the actions (two words each: the strips drawn one over the other,
// each strip's number in the low 12 bits, bit 15 another follows), 8 each action's times (a word each, from the table
// itself, to a byte for each frame: one less than the frames of the game), C where each strip's records begin (a word each),
// 10 the records, four bytes a frame. A record's first byte: bit 7 turned about, 6 the last one, round again, 4 the last
// one, and it stays; the low three and the next byte the picture.
#include "model_facts.h"

#include "colour_parts.h"

#include "../../../runtime/fight.h"

#include <algorithm>

namespace neogecomp::samsho {

namespace {
    using fight::Byte;
    using fight::SetByte;
    using fight::SetWord;
    using fight::Word;

    constexpr uint32_t kBlocks = 0x100A0A, kClock = 0x100A08, kStage = 0x100A8A, kShake = 0x100A36, kCameraX = 0x106146;
    // (each side's choice: its character, and 1 once it has chosen)
    constexpr uint32_t kCharacterChosen[2] = {0x10100B, 0x10102B}, kChosen[2] = {0x10100D, 0x10102D};
    // (the fighter's own routine, the one that only steps the action and draws, an `rts` for what is away, another for the
    // first one's shadow meanwhile, and a shadow's)
    constexpr uint32_t kFighter = 0x00505A, kStep = 0x001FC0, kNothing = 0x001424, kNoShadow = 0x00188E, kShadow = 0x006E02;
    // (the objects' list: its head, and the next one's low word at +6; the dropped swords' routine)
    constexpr uint32_t kObjects = 0x102142, kDropped = 0x017DBC;
    constexpr uint32_t kTable = 0x00225C;
    constexpr int kGround = 0xE0, kFirstLine = 16, kMiddle = 320, kMostFrames = 0x80;
    // (the characters whose pictures the first one's animals have: Galford's dog, and Nakoruru's hawk with the referee)
    constexpr int kDog = 13, kHawk = 14;

    uint8_t RomByte(const Board &b, uint32_t at) {
        return at < 0x100000 ? b.program[at] : 0;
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
    uint32_t Block(const Board &b, int player) {
        return Long(b, kBlocks + 4 * static_cast<uint32_t>(player));
    }

    // --- The actions ---
    // One of the table's addresses for a character
    uint32_t Part(const Board &b, int character, uint32_t which) {
        return RomLong(b, kTable + 32 * static_cast<uint32_t>(character) + which);
    }
    // (the times' table ends where the first of them begins)
    int Actions(const Board &b, int character) {
        return static_cast<int>(RomWord(b, Part(b, character, 8)) / 2);
    }
    // The strips of an action: how many, and each one's number
    int Strips(const Board &b, int character, int action, uint32_t strips[2]) {
        const uint32_t at = Part(b, character, 0) + 4 * static_cast<uint32_t>(action);
        strips[0] = RomWord(b, at) & 0xFFF;
        strips[1] = RomWord(b, at + 2) & 0xFFF;
        return RomWord(b, at) & 0x8000 ? 2 : 1;
    }
    uint32_t Record(const Board &b, int character, uint32_t strip, int frame) {
        return Part(b, character, 0x10) + 4 * (RomWord(b, Part(b, character, 0x0C) + 2 * strip) + static_cast<uint32_t>(frame));
    }

    // (a frame for the viewer: its action and its place there, and a bit so that it is never 0)
    constexpr uint32_t FrameOf(int action, int frame) {
        return 0x80000000u | static_cast<uint32_t>(action) << 8 | static_cast<uint32_t>(frame);
    }
    constexpr int ActionOf(uint32_t frame) {
        return static_cast<int>(frame >> 8 & 0xFFFF);
    }

    bool Last(const Board &b, int character, uint32_t frame) {
        uint32_t strips[2];
        const int count = Strips(b, character, ActionOf(frame), strips);
        return (RomByte(b, Record(b, character, strips[count - 1], static_cast<int>(frame & 0xFF))) & 0x50) != 0;
    }

    uint32_t AnimationAt(const Board &b, int character, int list, int index) {
        const int action = list * 256 + index;
        if (action >= Actions(b, character)) {
            return 0;
        }
        // (several actions are the same strips: shown once)
        uint32_t strips[2], others[2];
        const int count = Strips(b, character, action, strips);
        for (int n = 0; n < action; n++) {
            if (Strips(b, character, n, others) == count && std::equal(strips, strips + count, others)) {
                return 0;
            }
        }
        bool drawn = false;
        for (int n = 0; n < kMostFrames; n++) {
            for (int s = 0; s < count; s++) {
                drawn |= (RomWord(b, Record(b, character, strips[s], n)) & 0x7FF) != 0;
            }
            if (Last(b, character, FrameOf(action, n))) {
                return drawn ? FrameOf(action, 0) : 0;
            }
        }
        return 0;
    }
    int FrameTime(const Board &b, int character, uint32_t frame) {
        const uint32_t times = Part(b, character, 8);
        return RomByte(b, times + RomWord(b, times + 2 * static_cast<uint32_t>(ActionOf(frame))) + (frame & 0xFF)) + 1;
    }
    uint32_t NextFrame(const Board &b, int character, uint32_t frame) {
        return Last(b, character, frame) ? 0 : frame + 1;
    }

    // The frame put in the block as one just begun: Keep holds it there, before the step routine goes on to the next
    void ShowFrame(Board &b, int, uint32_t frame) {
        const uint32_t at = Block(b, 0);
        SetWord(b, at + 0x16, kGround);
        SetLong(b, at + 0x20, 0); // (its speeds: 003D9C, 003DB0)
        SetLong(b, at + 0x24, 0);
        if (!frame) {
            SetLong(b, at, kFighter);
            SetWord(b, at + 0xBC, 0);
            SetWord(b, at + 0xA8, 0xFFFF);
            SetLong(b, at + 0x34, 0xFFFFFFFF); // (whatever comes next begins)
            return;
        }
        SetLong(b, at, kStep);
        SetWord(b, at + 0x32, static_cast<uint16_t>(ActionOf(frame)));
        SetLong(b, at + 0x34, Long(b, at + 0x30));
        SetByte(b, at + 0x38, static_cast<uint8_t>(frame));
        SetByte(b, at + 0x39, 0);
        SetByte(b, at + 0x3E, static_cast<uint8_t>(frame)); // (not the game's: which frame is shown)
    }

    // The first one's animal, and the animal's shadow, beside it as it stands or is played, not in an animation shown by
    // itself: their routines and whether they are drawn after them (+51) kept here meanwhile
    struct Away {
        uint32_t at = 0, routine = 0;
        uint8_t drawn = 0;
    };
    void KeepAnimal(Board &b, uint32_t at, bool away) {
        static Away kept[4];
        const bool gone = Long(b, at) == kNothing;
        for (Away &k : kept) {
            if (away && !gone && (!k.at || k.at == at)) {
                k = {at, Long(b, at), Byte(b, at + 0x51)};
                SetLong(b, at, kNothing);
                SetByte(b, at + 0x51, 0);
                return;
            }
            if (!away && gone && k.at == at) {
                SetLong(b, at, k.routine);
                SetByte(b, at + 0x51, k.drawn);
                k = {};
                return;
            }
        }
    }

    // The second fighter beside the first (the camera is between the two), neither stepped nor drawn; the referee and the
    // dropped swords away; the shadows: the first one's, or none
    void Keep(Board &b, bool shadow) {
        const uint32_t one = Block(b, 0), two = Block(b, 1);
        SetLong(b, two, kNothing);
        SetWord(b, two + 0x14, static_cast<uint16_t>(Word(b, one + 0x14) + 2));
        SetWord(b, two + 0x16, kGround);
        uint32_t at = kObjects, animal = 0;
        for (int n = 0; n < 128; n++) {
            at = 0x100000u | static_cast<uint32_t>(Word(b, at + 6) & 0xFFFF);
            if (at == kObjects || at == 0x100000) {
                break;
            }
            const uint32_t routine = Long(b, at);
            if (routine == kShadow || routine == kNoShadow) {
                SetLong(b, at, shadow && !Byte(b, at + 0xC0) ? kShadow : kNoShadow);
                continue;
            }
            // (whose it is: a fighter's block, or its animal's)
            const uint32_t whose = Long(b, at + 0x10);
            const int character = Word(b, at + 0x30);
            if (at == one || at == two) {
                continue;
            }
            if ((whose == one && (character == kDog || character == kHawk)) || (animal && whose == animal)) {
                animal = whose == one ? at : animal;
                KeepAnimal(b, at, Long(b, one) == kStep);
            } else if (character == kHawk || routine == kDropped) {
                SetLong(b, at, kNothing);
                SetByte(b, at + 0x51, 0); // (nor stepped and drawn after its routine)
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
        m.characters = {"Haohmaru", "Nakoruru", "Hanzo Hattori", "Galford", "Wan-Fu", "Ukyo Tachibana", "Kyoshiro Senryo", "Gen-an Shiranui",
                        "Earthquake", "Jubei Yagyu", "Tam Tam", "Charlotte", "Shiro Tokisada Amakusa"};
        // (each the stage of the character of the same number)
        m.stages = {"Haohmaru's", "Nakoruru's", "Hanzo's", "Galford's", "Wan-Fu's", "Ukyo's", "Kyoshiro's", "Gen-an's", "Earthquake's",
                    "Jubei's", "Tam Tam's", "Charlotte's", "Amakusa's"};
        m.choose = [](Board &b, int character, int stage) {
            // (once both have chosen: the select screen's own pictures follow the cursors until then)
            if (Byte(b, kChosen[0]) && Byte(b, kChosen[1])) {
                SetByte(b, kCharacterChosen[0], static_cast<uint8_t>(character));
                SetByte(b, kCharacterChosen[1], 0);
                SetByte(b, kStage, static_cast<uint8_t>(stage));
            }
        };
        // (the round begun: until then the clock is at 9910)
        m.ready = [](const Board &b) {
            for (int p = 0; p < 2; p++) {
                const uint32_t at = Block(b, p);
                if (at < 0x100000 || at >= 0x10F000 || Long(b, at) != kFighter) {
                    return false;
                }
            }
            return Byte(b, 0x10FDAF) == 2 && (Word(b, kClock) & 0xFFFF) < 0x9910;
        };
        m.begin = [](Board &b) {
            SetWord(b, Block(b, 0) + 0x14, kMiddle);
            SetByte(b, Block(b, 0) + 0x4E, 0);
            SetByte(b, Block(b, 0) + 0xC8, 0); // (its sword in its hands: 017DBC)
            SetWord(b, kCameraX, kMiddle - NeoVideo::kWidth / 2);
        };
        m.keep = Keep;
        m.animationAt = AnimationAt;
        m.frameTime = FrameTime;
        m.nextFrame = NextFrame;
        m.showFrame = ShowFrame;
        // (player 1's sprites are in palettes 10 to 17, player 2's in 18 to 1F; 20 is the shadows', from 60 on the stages')
        m.kind = [](uint8_t palette) {
            const bool stage = palette < 0x10 || palette == 0x20 || palette >= 0x60;
            return stage ? NeoVideo::Parts::Stage : (palette & 0xF8) == 0x18 ? NeoVideo::Parts::Neither : NeoVideo::Parts::Model;
        };
        m.anchor = [](const Board &b, int &x, int &y) {
            const uint32_t at = Block(b, 0);
            x = Word(b, at + 0x14) - Word(b, kCameraX);
            y = Word(b, at + 0x16) + Word(b, kShake) - kFirstLine;
        };
        return m;
    }();
    return d;
}

// The characters' colours: eight palettes a set, the second colours after everyone's first (035E8 loads them: their number is
// in the table at 3598, a byte for each character, and their longs from 362C on), 10 on for player 1 and 18 on for player 2
const colours::Description &Colours() {
    static const colours::Description d = [] {
        constexpr uint32_t kFirst = 0x003598, kSets = 0x00362C, kSecond = 13;
        colours::Description c;
        c.sets = {"A", "D"};
        c.palette = [](const Board &b, int character, int set, int row, uint16_t out[]) {
            const uint32_t which = RomByte(b, kFirst + static_cast<uint32_t>(character)) + (set ? kSecond : 0);
            return colours::InProgram(b, RomLong(b, kSets + 4 * which) + 32 * static_cast<uint32_t>(row), out);
        };
        c.who = [](const Board &b, int side, int, int &character) {
            character = Byte(b, kCharacterChosen[side]);
            return character < static_cast<int>(Model().characters.size());
        };
        c.firstPalette[0] = 0x10;
        c.firstPalette[1] = 0x18;
        c.rows = 0xFF;
        c.parts = [](const Board &b, int character) { return colours::PartsOf(kColourParts, Colours().rows, b, character); };
        return c;
    }();
    return d;
}

} // namespace neogecomp::samsho
