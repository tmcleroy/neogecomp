// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// Art of Fighting 3: its facts for the training mode (runtime/fight.h).
//
// Where Art of Fighting 3 keeps its fighters, their life, spirit, state and boxes: found in the game's own memory and
// code as it runs here. peon2's fbneo-training-mode (games/aof3, and Xenn's aof3-hitboxes) gave the starting points, a
// description of where the fighters' life, spirit, facing and boxes, and the clock, are (no code taken); the box test
// and what each box's id can do, the camera and zoom, the fighters' states, the select screen and the rest were found in
// the game's code.
//
// The game's work RAM base (its a5) is 108000. Its objects are 64 blocks of 100 bytes from 100000: a block's first long
// is its routine (its first byte FF: the block is free) and the 8 bytes at +18 its name ("MAN- P1 ", "P SELECT"). What
// it keeps:
//   104E28, 104E2C   each fighter's block (a long each). In a fighter's block (and in a projectile's): 0A bit 0 set
//                    as a box of it is hit or its guard is (cleared every frame), 16 its maker's block (the address's low word), 2F set while it takes commands, 30 the list of what those may
//                    start (a row of the table at 77000), 68 life (1000 full), 6A spirit (1000 full), 70 its side, 80 x
//                    (the stage's), 84 the line it stands on and 88 its height over that, 8C facing right, BE the
//                    character (0A: a projectile), CA what it is doing, D0 eight boxes of 4 bytes, F0 their ids (FF:
//                    none), F8 the push box
//   104A4E, 104A52   the camera: x and how far it has risen; 104A60, 104A5A the zoom's middle (below); 104A62 the
//                    height the zoom leaves where it is; 104A64 and 104A65 the zoom across and down (FF full size)
//   104AAC, 104AAE   the attack boxes to be tested this frame: the list's length in bytes, and 8 bytes a box (its
//                    object's low word, the slot, the id, the box); 104B32, 104B34 the same for the boxes to be hit
//   104BD6, 104BD7   who plays each side (1 a person, else the computer)
//   104BEA           the stage of a one-player game; 104BEC the rounds of the match decided so far
//   104E31           the round decided (bit 0 player 1 lost, bit 1 player 2)
//   10DF0E, 10DF0F   the clock: its flags (bit 0 shown, bit 1 counting) and its seconds; 10DF11 the frames left of
//                    the second
#include <algorithm>

#include "colour_parts.h"
#include "../../../runtime/fight.h"
#include "../../../runtime/guest.h"
#include "../../../runtime/model.h"
#include "../../../runtime/native68k.h"
#include "songs.h"
#include "ngcd.h"

#include <cstring>

namespace neogecomp {

namespace {
    constexpr uint32_t kBlocks = 0x104E28, kUserMode = 0x10FDAF;
    constexpr uint32_t kCameraX = 0x104A4E, kCameraY = 0x104A52, kLift = 0x104A5C;
    constexpr uint32_t kZoomMiddle = 0x104A60, kZoomEdge = 0x104A5A, kZoomHeight = 0x104A62, kZoom = 0x104A64, kStageEnd = 0x104A88;
    constexpr uint32_t kAttacks = 0x104AAE, kHurts = 0x104B34;
    constexpr uint32_t kPeople = 0x104BD6, kStageNext = 0x104BE8, kStage = 0x104BEA, kRoundsDecided = 0x104BEC;
    constexpr uint32_t kChosen = 0x104C0C, kClockFlags = 0x10DF0E, kClock = 0x10DF0F, kClockFrames = 0x10DF11;
    // In a block
    constexpr uint32_t kMet = 0x0A, kName = 0x18, kTakesCommands = 0x2F, kCommands = 0x30, kLife = 0x68, kSpirit = 0x6A, kSide = 0x70;
    constexpr uint32_t kX = 0x80, kLine = 0x84, kHeight = 0x88, kRight = 0x8C, kCharacter = 0xBE, kDoing = 0xCA;
    constexpr uint32_t kBoxIds = 0xF0, kPushBox = 0xF8;
    constexpr int kProjectile = 0x0A;
    // (the commands' table: 80 bytes a list, a word a command; FFFF: it starts nothing)
    constexpr uint32_t kCommandLists = 0x077000;
    // (what meets what (0EC42): a word for each attack id, 100 bytes for each id to be hit; its first byte 0: nothing)
    constexpr uint32_t kMeetings = 0x0F0000;
    // (the screen's left edge from the camera's x, and the line of the picture the stage's height 0 is on)
    constexpr int kScreenLeft = 80, kBottom = 240;

    uint32_t Long(const Board &b, uint32_t address) {
        return static_cast<uint32_t>(fight::Word(b, address) & 0xFFFF) << 16 | static_cast<uint32_t>(fight::Word(b, address + 2) & 0xFFFF);
    }
    bool IsObject(uint32_t address) {
        return address >= 0x100000 && address < 0x104000 && (address & 0xFF) == 0;
    }
    bool Named(const Board &b, uint32_t at, const char *name) {
        return fight::Byte(b, at) != 0xFF && std::memcmp(&b.ram[(at + kName) & 0xFFFF], name, 8) == 0;
    }
    uint32_t Block(const Board &b, int player) {
        return Long(b, kBlocks + 4 * static_cast<uint32_t>(player));
    }
    // The program's own tables (its first megabyte)
    uint8_t RomByte(const Board &b, uint32_t address) {
        return address < b.program.size() ? b.program[address] : 0;
    }
    int RomWord(const Board &b, uint32_t address) {
        return RomByte(b, address) << 8 | RomByte(b, address + 1);
    }

    bool Fighting(const Board &b) {
        if (fight::Byte(b, kUserMode) != 2) {
            return false;
        }
        const uint32_t one = Block(b, 0), two = Block(b, 1);
        return IsObject(one) && IsObject(two) && fight::GameRunning(b, one) && Named(b, one, "MAN- P1 ") && Named(b, two, "MAN- P2 ");
    }

    // The select screen's object, whose words at +62 and +64 are where each side is in choosing: 1 choosing, 2 and more
    // once it has chosen, 0 a side not asked (039918). 0: not at the select screen
    uint32_t Select(const Board &b) {
        if (fight::Byte(b, kUserMode) != 2) {
            return 0;
        }
        for (uint32_t at = 0x100200; at < 0x104000; at += 0x100) {
            if (Named(b, at, "P SELECT")) {
                return at;
            }
        }
        return 0;
    }

    // What a fighter's list of commands lets it start: whether a command (its number in 0131AC's tables) starts a move
    bool Starts(const Board &b, int list, int command) {
        return list >= 0 && list < 0x80 &&
               RomWord(b, kCommandLists + static_cast<uint32_t>(list) * 0x80 + 2 * static_cast<uint32_t>(command)) != 0xFFFF;
    }

    fight::Act ActOf(const Board &b, int p) {
        const uint32_t at = Block(b, p);
        const int list = fight::Word(b, at + kCommands), doing = fight::Word(b, at + kDoing);
        const bool commands = fight::Byte(b, at + kTakesCommands) != 0;
        // (free: it takes commands, and its list has both A's attack (0B) and C's (0D), as standing, walking, crouching,
        // jumping and holding a guard have. An attack that takes commands as it ends has only its own next ones)
        if (commands && Starts(b, list, 0x0B) && Starts(b, list, 0x0D)) {
            return fight::Act::Free;
        }
        // (a guarded attack's recoil, standing and crouching: their lists (2B, 2D, 31) are theirs alone)
        if (list == 0x2B || list == 0x2D || list == 0x31) {
            return fight::Act::Guard;
        }
        // (60..86 and 8F..97 the reactions to a hit (0F4BA and on give them), falling and lying down, 23 the getting up)
        if ((doing >= 0x60 && doing <= 0x84) || doing == 0x86 || doing == 0x8F || (doing >= 0x92 && doing <= 0x97) || doing == 0x23) {
            return fight::Act::Hit;
        }
        return fight::Act::Busy;
    }

    // An attack box's kind by its id, as the table of meetings has them: 41..4A, 51, 60, 67 and 68 take hold (thrower and
    // thrown then go through a throw of the same number), 5A..5D hit nothing (a fighter holding back puts them out to
    // feel for the attacks' 9A..9D)
    bool Feels(uint8_t id) {
        return id >= 0x5A && id <= 0x5D;
    }
    bool Throws(uint8_t id) {
        return (id >= 0x41 && id <= 0x4A) || id == 0x51 || id == 0x60 || id == 0x67 || id == 0x68;
    }
    // ... and a box to be hit's. False: nothing meets it
    bool HurtKind(const Board &b, uint8_t id, bool fighter, HitBox::Kind &kind) {
        // (9A..9D go with an attack: what makes the other fighter guard. 8D, 9E, A1 and A2 catch an attack or turn it away)
        if ((id >= 0x9A && id <= 0x9D) || id == 0x8D || id == 0x9E || id == 0xA1 || id == 0xA2) {
            kind = HitBox::Guard;
            return true;
        }
        bool hit = false, thrown = false;
        for (uint32_t attack = 0; attack < 0x80; attack++) {
            if (RomByte(b, kMeetings + (static_cast<uint32_t>(id & 0x7F) << 8) + 2 * attack)) {
                (Throws(static_cast<uint8_t>(attack)) ? thrown : hit) = true;
            }
        }
        kind = !fighter ? HitBox::ShotHurt : hit ? HitBox::Hurt : HitBox::Throwable;
        return hit || thrown;
    }

    // The boxes the game tests this frame, from its own two lists (made by each object's 0EAC2, tested by 0EBD8), each
    // still out: one that has hit is taken from its object (0ECDE, 0ED46). A box is two corners from its object's place,
    // signed bytes of 2 pixels, across as for a fighter facing left, and up (0FEA2)
    void Boxes(const Board &b, std::vector<HitBox> &out) {
        const int cameraX = fight::Word(b, kCameraX) + kScreenLeft;
        const int bottom = kBottom + fight::Word(b, kCameraY) - fight::Word(b, kLift);
        auto add = [&](uint32_t at, uint32_t corners, HitBox::Kind kind) {
            auto part = [&](uint32_t n) { return 2 * static_cast<int8_t>(fight::Byte(b, corners + n)); };
            int x0 = part(0), x1 = part(2);
            if (fight::Byte(b, at + kRight) & 1) {
                const int t = x0;
                x0 = -x1;
                x1 = -t;
            }
            const int x = fight::Word(b, at + kX) - cameraX, y = bottom - fight::Word(b, at + kLine) - fight::Word(b, at + kHeight);
            HitBox box{static_cast<float>(x + x0), static_cast<float>(y - part(3)), static_cast<float>(x + x1 + 1),
                       static_cast<float>(y - part(1) + 1), kind};
            box.owner = static_cast<uint8_t>(fight::Byte(b, at + kSide) & 1);
            out.push_back(box);
        };
        auto list = [&](uint32_t from, bool attacks) {
            for (uint32_t n = 0, one = from; n < 16 && fight::Word(b, one) >= 0; n++, one += 8) {
                const uint32_t at = 0x100000u + static_cast<uint32_t>(fight::Word(b, one));
                const uint32_t slot = fight::Byte(b, one + 2);
                if (!IsObject(at) || slot > 7 || fight::Byte(b, at) == 0xFF) {
                    continue;
                }
                const uint8_t id = fight::Byte(b, at + kBoxIds + slot);
                const bool fighter = fight::Word(b, at + kCharacter) < kProjectile;
                if (id == 0xFF || (id & 0x80) == (attacks ? 0x80 : 0)) {
                    continue;
                }
                // (landed this frame: the game tests no more of a side's attacks on one just met (0EC16), though a
                // second box of the same attack stays)
                if (attacks && (fight::Byte(b, Block(b, 1 - (fight::Byte(b, at + kSide) & 1)) + kMet) & 1)) {
                    continue;
                }
                HitBox::Kind kind = HitBox::Attack;
                if (!attacks) {
                    if (!HurtKind(b, id, fighter, kind)) {
                        continue;
                    }
                } else if (Feels(id)) {
                    continue;
                } else if (Throws(id)) {
                    kind = HitBox::Throw;
                } else if (!fighter) {
                    kind = HitBox::ShotAttack;
                }
                add(at, one + 4, kind);
            }
        };
        list(kHurts, false);
        list(kAttacks, true);
        // (the fighters' push boxes: all 0, it pushes nothing (013F98))
        for (int p = 0; p < 2; p++) {
            const uint32_t at = Block(b, p);
            if (Long(b, at + kPushBox)) {
                add(at, at + kPushBox, HitBox::Push);
            }
        }
    }

    // --- the model viewer (runtime/model.h) ---
    // An animation is a list of words (00A43C): a picture's number, or with the top bit set a command (its number in the low
    // 7 bits of its first byte, 00A474 their routines, each taking the bytes it reads from after it), FFFF its end. A
    // picture is shown with the commands before it done. 81 gives how fast the time runs (+98, added to +99 each frame:
    // the next picture as it carries), 87 what comes after the picture that follows (00A256): 1 it stays, 2 from the start
    // again, 3 from the mark that command 88 set, that many times (0: for good), and others that wait for something. A
    // character's animations are longs from its own table (at 10C0, by +BE), by +CA
    constexpr uint32_t kActions = 0x0010C0;
    constexpr int kActionCount = 0x200, kModelFrames = 0x100;
    constexpr uint32_t kDraw = 0x0C, kNext = 0x28, kWait = 0x60, kPicture = 0x9A, kLayerMore = 0x9E, kOrderMore = 0x9F;
    constexpr uint32_t kOffsetX = 0xC4, kOffsetY = 0xC6;
    // (routines: what a fighter does is begun by its number at +28; its place told to the camera, no more;
    // a shadow drawn; an `rts`)
    constexpr uint32_t kStand = 0x013958, kStill = 0x0138C4, kDrawShadow = 0x03FEE8, kNothing = 0x013A6E;

    void SetLong(Board &b, uint32_t address, uint32_t value) {
        fight::SetWord(b, address, static_cast<uint16_t>(value >> 16));
        fight::SetWord(b, address + 2, static_cast<uint16_t>(value));
    }
    // (the program as the 68000 sees it: its first MB at 000000, its second at 200000)
    uint32_t ProgramWord(const Board &b, uint32_t at) {
        return static_cast<uint32_t>(RomWord(b, at >= 0x200000 ? at - 0x100000 : at));
    }
    uint32_t ProgramLong(const Board &b, uint32_t at) {
        return ProgramWord(b, at) << 16 | ProgramWord(b, at + 2);
    }
    // An animation gone through as the game would, a picture at a time
    struct Script {
        uint32_t at = 0, mark = 0; // (0: there is none)
        int picture = -1, speed = 0xFF, after = 0, times = 0xFF;
        int layer = 0, order = 0, x = 0, y = 0;
        bool turned = false;
        // The picture that begins at `at`; false: there is none
        bool Take(const Board &b) {
            // (bytes of each command)
            static constexpr uint8_t kLengths[] = {2, 2, 2, 6, 6, 6, 6, 2, 2, 4, 4, 4, 2, 2, 6, 4, 6, 6, 2, 2, 2, 2, 6,
                                                   2, 2, 2, 2, 2, 2, 4, 2, 2, 2, 2, 2, 4, 4, 4, 4, 6, 2, 4, 2, 2, 4};
            x = y = after = 0;
            for (int n = 0; n < 0x80; n++) {
                const uint32_t word = ProgramWord(b, at), command = word >> 8 & 0x7F, value = word & 0xFF;
                if (!(word & 0x8000)) {
                    picture = static_cast<int>(word);
                    at += 2;
                    return true;
                }
                if (command >= sizeof kLengths) {
                    return false;
                }
                switch (command) {
                    case 0x01: speed = static_cast<int>(value); break;
                    case 0x02: turned = value == 2 ? turned : turned != ((value & 1) != 0); break;
                    case 0x03:
                        x = static_cast<int16_t>(ProgramWord(b, at + 2));
                        y = static_cast<int16_t>(ProgramWord(b, at + 4));
                        break;
                    case 0x07: after = static_cast<int>(value); break;
                    case 0x08: mark = at + 2, times = value ? static_cast<int>(value) : 0xFF; break;
                    case 0x0C: layer = static_cast<int>(value); break;
                    case 0x0D: order = static_cast<int>(value); break;
                }
                at += kLengths[command];
            }
            return false;
        }
    };
    // (a frame: the animation's number, and where its picture's words begin in the character's table: never 0, a later one of
    // the same animation larger)
    uint32_t TableOf(const Board &b, int character) {
        return ProgramLong(b, kActions + 4u * static_cast<uint32_t>(character));
    }
    uint32_t BeginningOf(const Board &b, int character, uint32_t action) {
        return ProgramLong(b, TableOf(b, character) + 4 * action);
    }
    // The animation at a frame; false: it has none there
    bool ScriptAt(const Board &b, int character, uint32_t frame, Script &script) {
        const uint32_t table = TableOf(b, character), from = BeginningOf(b, character, frame >> 20);
        script = Script{};
        script.at = table + from;
        for (int n = 0; from < 0x15000 && n < kModelFrames; n++) {
            const uint32_t begins = script.at;
            if (!script.Take(b)) {
                return false;
            }
            if (begins == table + (frame & 0xFFFFF)) {
                return true;
            }
        }
        return false;
    }
    uint32_t ModelAnimation(const Board &b, int character, int list, int index) {
        const uint32_t action = static_cast<uint32_t>(list * 256 + index);
        if (action >= kActionCount) {
            return 0;
        }
        const uint32_t from = BeginningOf(b, character, action), frame = action << 20 | from;
        for (uint32_t before = 0; before < action; before++) {
            if (BeginningOf(b, character, before) == from) {
                return 0;
            }
        }
        Script script;
        return ScriptAt(b, character, frame, script) ? frame : 0;
    }
    int ModelTime(const Board &b, int character, uint32_t frame) {
        Script script;
        return ScriptAt(b, character, frame, script) && script.speed ? std::max(1, (0x100 + script.speed / 2) / script.speed) : 8;
    }
    uint32_t ModelNext(const Board &b, int character, uint32_t frame) {
        Script script;
        if (!ScriptAt(b, character, frame, script) || !script.speed || script.after == 1 || script.after == 0x0A) {
            return 0;
        }
        uint32_t next = script.at;
        if (script.after == 2) {
            next = TableOf(b, character) + BeginningOf(b, character, frame >> 20);
        } else if (script.after == 3 && script.mark && script.times == 0xFF) {
            next = script.mark;
        }
        next = (frame & ~0xFFFFFu) | (next - TableOf(b, character));
        return ScriptAt(b, character, next, script) ? next : 0;
    }
    // A frame's picture given to the block with what the commands before it leave there, the fighter doing nothing but be
    // drawn: its commands would also make sounds, sparks and shots
    void ModelShow(Board &b, int character, uint32_t frame) {
        const uint32_t at = Block(b, 0);
        fight::SetWord(b, at + kHeight, 0);
        fight::SetWord(b, at + kHeight + 2, 0);
        Script script;
        if (!frame || !ScriptAt(b, character, frame, script)) {
            fight::SetByte(b, at + kRight, 1);
            fight::SetByte(b, at + kWait, 0);
            fight::SetWord(b, at + kNext, 0);
            SetLong(b, at, kStand);
            return;
        }
        SetLong(b, at, kStill);
        SetLong(b, at + kPushBox, 0);
        SetLong(b, at + kBoxIds, 0xFFFFFFFF);
        SetLong(b, at + kBoxIds + 4, 0xFFFFFFFF);
        fight::SetByte(b, at + kRight, script.turned ? 0 : 1);
        fight::SetByte(b, at + kLayerMore, static_cast<uint8_t>(script.layer));
        fight::SetByte(b, at + kOrderMore, static_cast<uint8_t>(script.order));
        fight::SetWord(b, at + kOffsetX, static_cast<uint16_t>(script.turned ? script.x : -script.x));
        fight::SetWord(b, at + kOffsetY, static_cast<uint16_t>(script.y));
        fight::SetWord(b, at + kPicture, static_cast<uint16_t>(script.picture));
    }
    // Player 2 doing nothing, undrawn, near enough for the picture not to be zoomed out
    void ModelKeep(Board &b, bool shadow) {
        const uint32_t one = Block(b, 0), two = Block(b, 1);
        SetLong(b, two, kStill);
        SetLong(b, two + kDraw, kNothing);
        fight::SetWord(b, two + kX, static_cast<uint16_t>(fight::Word(b, one + kX) + 0x10));
        SetLong(b, two + kHeight, 0);
        SetLong(b, two + kPushBox, 0);
        SetLong(b, two + kBoxIds, 0xFFFFFFFF);
        SetLong(b, two + kBoxIds + 4, 0xFFFFFFFF);
        for (uint32_t at = 0x100000; at < 0x104000; at += 0x100) {
            if (Named(b, at, "SHADW 1P")) {
                SetLong(b, at + kDraw, shadow ? kDrawShadow : kNothing);
            } else if (Named(b, at, "SHADW 2P")) {
                SetLong(b, at + kDraw, kNothing);
            }
        }
    }
    constexpr uint8_t kStages[] = {1, 2, 3, 4, 5, 6, 7, 9, 12, 13, 14}; // (by the game's numbers)
    const model::Description &Model() {
        static const model::Description description = [] {
            model::Description m;
            m.characters = {"Robert Garcia", "Ryo Sakazaki", "Karman Cole", "Kasumi Todoh", "Rody Birts", "Lenny Creston", "Wang Koh-San", "Jin Fu-Ha", "Sinclair", "Wyler"};
            // (the ones its lists of a character's fights have, 00BD56; 0, 8, 10 and 11 have no picture, or no whole one)
            m.stages = {"Filling station at sunset", "Filling station at night", "Railway by day", "Railway at night", "Street at night", "Village square",
                        "Gate", "Glasshouse", "Waterfalls by day", "Waterfalls at night", "Graveyard"};
            // (only once the game itself runs: it tests its memory before)
            m.choose = [](Board &b, int character, int stage) {
                if (fight::Byte(b, kUserMode) != 2) {
                    return;
                }
                fight::SetWord(b, kChosen, static_cast<uint16_t>(character));
                fight::SetWord(b, kStageNext, kStages[stage]);
                if (const uint32_t at = Select(b)) {
                    fight::SetByte(b, at + 0x50 + (fight::Word(b, at + 0x66) & 15), static_cast<uint8_t>(character));
                }
            };
            m.ready = [](const Board &b) { return Fighting(b) && (fight::Byte(b, kClockFlags) & 2); };
            m.begin = [](Board &b) {
                const uint32_t at = Block(b, 0);
                fight::SetWord(b, at + kX, static_cast<uint16_t>(fight::Word(b, kCameraX) + kScreenLeft + NeoVideo::kWidth / 2));
                fight::SetByte(b, at + kRight, 1);
            };
            m.keep = ModelKeep;
            m.lists = 2;
            m.animationAt = ModelAnimation;
            m.frameTime = ModelTime;
            m.nextFrame = ModelNext;
            m.showFrame = ModelShow;
            m.largeLift = 64; // (its fighters are taller than most)
            m.kind = [](uint8_t palette) {
                return palette >= 0x10 && palette < 0x20 ? NeoVideo::Parts::Model : NeoVideo::Parts::Stage;
            };
            m.anchor = [](const Board &b, int &x, int &y) {
                const uint32_t at = Block(b, 0);
                x = fight::Word(b, at + kX) - fight::Word(b, kCameraX) - kScreenLeft;
                y = kBottom + fight::Word(b, kCameraY) - fight::Word(b, kLift) - fight::Word(b, at + kLine) - fight::Word(b, at + kHeight);
            };
            return m;
        }();
        return description;
    }

    fight::Facts Facts() {
        fight::Facts f;
        f.model = &Model();
        // The characters' colours: eight palettes a set, two sets a character, then eight for both (their effects'), from 058000
        // on; to 10 on for player 1 and 20 on for player 2
        static const colours::Description colours = [] {
            colours::Description c;
            c.sets = {"A", "D"};
            c.palette = [](const Board &b, int character, int set, int row, uint16_t out[]) {
                const int place = 64 * character + (row < 8 ? 8 * set : 8) + row;
                return colours::InProgram(b, 0x058000 + 32 * static_cast<uint32_t>(place), out);
            };
            c.firstPalette[0] = 0x10;
            c.firstPalette[1] = 0x20;
            c.parts = [](const Board &b, int character) { return colours::PartsOf(aof3::kColourParts, 0xFFFF, b, character); };
            return c;
        }();
        f.colours = &colours;
        static const guest::Stages stages = [] {
            guest::Stages t;
            // (the stage's palettes are from 80 on; below them the fighters', what is theirs and the shadows')
            t.scenery = [](int, uint8_t palette) { return palette >= 0x80; };
            t.fighter = [](int, uint8_t palette) { return palette >= 0x10 && palette < 0x80; };
            // (from the stage's left end, 4096, to the end it has)
            t.camera = [](const Board &b, guest::Camera &c) {
                c = {fight::Word(b, kCameraX) + kScreenLeft, 4096, std::max(4096, fight::Word(b, kStageEnd) - 320), std::max(0, fight::Word(b, kCameraY))};
            };
            // (the camera goes after the middle of the two, a sixth of the way a frame)
            t.aim = [](Board &b, int x, int) {
                const int camera = fight::Word(b, kCameraX) + kScreenLeft, middle = x + 160 + (x - camera) * 5;
                for (int p = 0; p < 2; p++) {
                    if (const uint32_t at = Block(b, p); IsObject(at)) {
                        fight::SetWord(b, at + kX, static_cast<uint16_t>(middle + (p ? 30 : -30)));
                    }
                }
            };
            t.floor = 216;
            t.tunes = {0x23, 0x24, 0x25, 0x26, 0x27, 0x28, 0x2A, 0x2B, 0x2C, 0x2D, 0x2E};
            return t;
        }();
        f.stages = &stages;
        // (Start training: its How to play, then the player select, first shown 1427 frames after both players joined, nothing
        // pressed)
        f.selectAfterJoin = 1440;
        f.selecting = [](const Board &b) { return Select(b) != 0; };
        f.selectClock = 0x10046B;
        f.chosen = [](const Board &b, int p) {
            const uint32_t at = Select(b);
            return !at || fight::Word(b, at + 0x62 + 2 * static_cast<uint32_t>(p)) >= 2;
        };
        f.fighting = Fighting;
        f.round = [](const Board &b) { return fight::Word(b, kRoundsDecided) + 1; };
        f.match = [](const Board &b) { return fight::Word(b, kStage); };
        f.screenX = [](const Board &b, int p) { return fight::Word(b, Block(b, p) + kX) - fight::Word(b, kCameraX) - kScreenLeft; };
        f.airborne = [](const Board &b, int p) { return fight::Word(b, Block(b, p) + kHeight) > 0; };
        f.facingRight = [](const Board &b, int p) { return (fight::Byte(b, Block(b, p) + kRight) & 1) != 0; };
        f.life = [](const Board &b, int p) { return fight::Word(b, Block(b, p) + kLife); };
        f.setLife = [](Board &b, int p, int life) { fight::SetWord(b, Block(b, p) + kLife, static_cast<uint16_t>(life)); };
        f.lifeFull = 0x1000;
        f.fillPower = [](Board &b, int p) { fight::SetWord(b, Block(b, p) + kSpirit, 0x1000); };
        // (its frames too: they count down from the moment the round begins)
        f.clockValue = [](const Board &b) { return fight::Byte(b, kClock) << 8 | fight::Byte(b, kClockFrames); };
        // (the second never runs out (028786): 60 frames, set again before they are gone. FF seconds is a clock the game
        // itself has stopped for good)
        f.holdClock = [](Board &b) {
            if ((fight::Byte(b, kClockFlags) & 2) && fight::Byte(b, kClock) != 0xFF && fight::Byte(b, kClock) > 0) {
                if (fight::Byte(b, kClock) < 60) {
                    fight::SetByte(b, kClock, 60);
                }
                fight::SetByte(b, kClockFrames, 0x3C);
            }
        };
        f.act = ActOf;
        // (013BBC asks every frame who plays the side, until the round is decided)
        f.givenToPerson = [](Board &b, int p) { fight::SetByte(b, kPeople + static_cast<uint32_t>(p), 1); };
        f.boxes = Boxes;
        f.boxKinds = 1u << HitBox::Hurt | 1u << HitBox::Attack | 1u << HitBox::Guard | 1u << HitBox::Push | 1u << HitBox::Throw |
                     1u << HitBox::Throwable | 1u << HitBox::ShotHurt | 1u << HitBox::ShotAttack;
        // (the picture zooms out as the fighters part or one jumps. Where it draws a fighter (0AE28): across, its distance
        // from the zoom's middle (104A60 less 104A5A, which moves with the camera to the stage's edges) shrunk; down, its
        // height over 104A62's shrunk)
        f.zoom = [](const Board &b, fight::Facts::Zoom &z) {
            const int across = fight::Byte(b, kZoom), down = fight::Byte(b, kZoom + 1);
            if (across == 0xFF && down == 0xFF) {
                return false;
            }
            z.scale = static_cast<float>(across + 1) / 256.0f;
            z.scaleY = static_cast<float>(down + 1) / 256.0f;
            z.x = static_cast<float>(fight::Word(b, kZoomMiddle) - fight::Word(b, kZoomEdge) - kScreenLeft);
            z.y = static_cast<float>(kBottom + fight::Word(b, kCameraY) - fight::Word(b, kLift) - fight::Word(b, kZoomHeight));
            return true;
        };
        // (the game's one box test, after every object has run: an attack that lands is taken from its object there)
        f.strip = {49, 112};
        f.start = [](Board &) {
            static bool added = false;
            if (!added) {
                added = true;
                // The game derives both shared limits from the camera in
                // D0. Widen them together so the camera and fighters agree.
                AddHook(0x0066FA, "wide left wall", [](M68K &c) {
                    const auto &b = static_cast<Board &>(c.bus);
                    if (fight::WideArena(b)) {
                        const int margin = NeoVideo::kMargin * 256 / (fight::Byte(b, kZoom) + 1);
                        c.d[0] -= std::clamp(static_cast<int>(c.d[0] & 65535) - 0x1014, 0, margin);
                    }
                    return false;
                });
                AddHook(0x006704, "wide right wall", [](M68K &c) {
                    const auto &b = static_cast<Board &>(c.bus);
                    if (fight::WideArena(b)) {
                        const int margin = NeoVideo::kMargin * 256 / (fight::Byte(b, kZoom) + 1);
                        const int end = fight::Word(b, 0x104A88) - 0x15;
                        if (end < 0x1014 + 415) {
                            return false;
                        }
                        const int left = std::clamp(fight::Word(b, kCameraX) + 0x20, 0x1014, end - 415);
                        c.d[0] += std::min(end, left + 415 + margin) - static_cast<int>(c.d[0] & 65535);
                    }
                    return false;
                });
                AddHook(0x00EBD8, "boxes tested", fight::BoxesTested);
            }
        };
        return f;
    }
} // namespace

const Game &ThisGame() {
    static const Game game = [] {
        Game g = fight::MakeGame(Facts());
        g.soundtrack = {Soundtrack::Driver::SnkTable, 0x5F5E, 0x00, 0, 0, 0x20, 0x0A};
        g.cd = GameCdSoundtrack(); // (a custom soundtrack from the Neo Geo CD version's disc)
        // (the driver takes the byte after each of these as a voice's or a sound's number or a setting, not as music)
        g.soundtrack.paramCmds = 1u << 0x0E | 1u << 0x18 | 1u << 0x19 | 1u << 0x1A | 1u << 0x1B | 1u << 0x1C | 1u << 0x1D | 1u << 0x1E;
        g.soundtrack.twoParamCmds = 1u << 0x14; // (a bank's command and its voice, both)
        g.songs = GameSongs();
        return g;
    }();
    return game;
}

} // namespace neogecomp
