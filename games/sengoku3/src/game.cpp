// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// Sengoku 3 (2001, Noise Factory / SNK): facts for the beat-'em-up toolkit (runtime/beat.h).
//
// Work RAM notes (68000 A5 = 0x108000; found from RAM diffs and the game's 68000 code):
//   0x10010E + i * 0x32 : active task table (word +0x00 = type):
//       0x0600 (P1), 0x0601 (P2): word +0x12 = health (max 0x60), word +0x16 = lives
//       0x0500 (stage timer)    : word +0x16 = seconds left (starts at 0x3C = 60)
//   0x108384..0x108386  : stages 0..2 (China, Italy, Japan) chosen/cleared flags
//   0x10838C            : 0xFF while a stage is under way, 0x00 at title / select screens
//   0x1083E0 / 0x1083FE : P1 / P2 lives (words)
//   0x1083E6 / 0x108404 : P1 / P2 score (32-bit BCD)
//   0x108411..0x108413  : stages 0..2 mirror flags
//   0x108414            : current area ID (written at 0x00B0BA from the 6-byte stage table at 0x00B0C0:
//                         China 0x00, Italy 0x04, Japan 0x08, Brazil 0x0D, USA 0x13, Kyoto 0x17)
//   0x108456            : stage timer copy (word, low byte = seconds)
//   0x10FDB6 / 0x10FDB7 : MVS BIOS player 1 / player 2 active flags (1 in game, 0 at title / game over)
#include "../../../runtime/beat.h"
#include "../../../runtime/native68k.h"

namespace neogecomp {

namespace {
    using beat::Byte;
    using beat::FromBcd;
    using beat::Long;
    using beat::SetByte;
    using beat::SetWord;
    using beat::Word;

    constexpr uint32_t kTaskBase = 0x10010E;
    constexpr uint32_t kTaskStride = 0x32;
    constexpr int kTaskSlots = 24;
    constexpr uint16_t kTaskP1 = 0x0600, kTaskP2 = 0x0601, kTaskTimer = 0x0500;
    constexpr uint16_t kHealthFull = 0x60;
    constexpr uint16_t kTimeFull = 0x3C;

    constexpr uint32_t kStageFlags = 0x108384; // 3 bytes: China, Italy, Japan
    constexpr uint32_t kInStage = 0x10838C;    // 0xFF during stage play
    constexpr uint32_t kP1Lives = 0x1083E0;
    constexpr uint32_t kP1Score = 0x1083E6;
    constexpr uint32_t kP2Lives = 0x1083FE;
    constexpr uint32_t kStageMirror = 0x108411; // 3 bytes
    constexpr uint32_t kAreaId = 0x108414;
    constexpr uint32_t kTimerGlobal = 0x108456;
    constexpr uint32_t kBiosP1Active = 0x10FDB6;
    constexpr uint32_t kBiosP2Active = 0x10FDB7;

    // 0x00B0B2: maps stage index d0 (0..5) through the table at 0x00B0C0 into 0x108414 (kAreaId)
    constexpr uint32_t kStageLookupPc = 0x00B0B2;

    bool InGame(const Board &b) {
        return b.frame >= 300 && (Byte(b, kBiosP1Active) != 0 || Byte(b, kBiosP2Active) != 0);
    }

    bool InStage(const Board &b) {
        return InGame(b) && Byte(b, kInStage) == 0xFF;
    }

    int CurrentStage(const Board &b) {
        if (!InStage(b)) {
            return -1;
        }
        const uint8_t area = Byte(b, kAreaId);
        if (area < 0x04) {
            return 0;
        }
        if (area < 0x08) {
            return 1;
        }
        if (area < 0x0D) {
            return 2;
        }
        if (area < 0x13) {
            return 3;
        }
        if (area < 0x17) {
            return 4;
        }
        return 5;
    }

    bool StageSelectHook(M68K &c) {
        Board &b = static_cast<Board &>(c.bus);
        const int want = beat::TargetStage(b);
        if (want < 0 || want >= 6) {
            return false;
        }
        // Only override the first stage of a new game (before any stage has started)
        if (Byte(b, kInStage) == 0xFF) {
            return false;
        }
        const int cleared = (Byte(b, kStageFlags) ? 1 : 0) + (Byte(b, kStageFlags + 1) ? 1 : 0) + (Byte(b, kStageFlags + 2) ? 1 : 0);
        if (cleared > 1) {
            return false;
        }
        c.d[0] = (c.d[0] & ~0xFFu) | static_cast<uint32_t>(want);
        if (want >= 3) {
            // Mark the three opening stages cleared so Brazil -> USA -> Kyoto progresses linearly
            for (uint32_t i = 0; i < 3; i++) {
                SetByte(b, kStageFlags + i, 1);
                SetByte(b, kStageMirror + i, 1);
            }
        } else {
            for (uint32_t i = 0; i < 3; i++) {
                const uint8_t v = (static_cast<int>(i) == want) ? 1 : 0;
                SetByte(b, kStageFlags + i, v);
                SetByte(b, kStageMirror + i, v);
            }
        }
        return false;
    }

    void InfiniteHealth(Board &b) {
        if (!InStage(b)) {
            return;
        }
        for (int i = 0; i < kTaskSlots; i++) {
            const uint32_t slot = kTaskBase + static_cast<uint32_t>(i) * kTaskStride;
            const uint16_t type = Word(b, slot);
            if (type == kTaskP1 || type == kTaskP2) {
                const uint16_t hp = Word(b, slot + 0x12);
                if (hp > 0 && hp < kHealthFull) {
                    SetWord(b, slot + 0x12, kHealthFull);
                }
            }
        }
    }

    void InfiniteLives(Board &b) {
        if (!InStage(b)) {
            return;
        }
        for (int i = 0; i < kTaskSlots; i++) {
            const uint32_t slot = kTaskBase + static_cast<uint32_t>(i) * kTaskStride;
            const uint16_t type = Word(b, slot);
            if (type == kTaskP1 || type == kTaskP2) {
                if (Word(b, slot + 0x16) < 2) {
                    SetWord(b, slot + 0x16, 2);
                }
            }
        }
        if (Byte(b, kBiosP1Active) && Word(b, kP1Lives) < 2) {
            SetWord(b, kP1Lives, 2);
        }
        if (Byte(b, kBiosP2Active) && Word(b, kP2Lives) < 2) {
            SetWord(b, kP2Lives, 2);
        }
    }

    void InfiniteTime(Board &b) {
        if (!InStage(b)) {
            return;
        }
        for (int i = 0; i < kTaskSlots; i++) {
            const uint32_t slot = kTaskBase + static_cast<uint32_t>(i) * kTaskStride;
            if (Word(b, slot) == kTaskTimer) {
                const uint16_t t = Word(b, slot + 0x16);
                if (t > 0 && t < kTimeFull) {
                    SetWord(b, slot + 0x16, kTimeFull);
                }
            }
        }
        const uint16_t gt = Word(b, kTimerGlobal);
        if (gt > 0 && gt < kTimeFull) {
            SetWord(b, kTimerGlobal, kTimeFull);
        }
    }

    int UnseenTo(Board &b, int stage) {
        if (b.frame >= 3000) {
            return -1;
        }
        if (stage < 0) {
            // Score attack: insert 1 credit, press Start, hand control to player 1 at player select
            if (b.frame >= 420 && Byte(b, kBiosP1Active) != 0) {
                return -1;
            }
            if (b.frame >= 340 && b.frame < 344) {
                return kUnseenCoin;
            }
            if (b.frame >= 370 && b.frame < 374) {
                return kUnseenStart;
            }
            return 0;
        }
        // Begin at the stage: coin + Start, then tap A to pass How to play, Player select and Stage select
        if (InStage(b)) {
            return -1;
        }
        if (b.frame >= 340 && b.frame < 344) {
            return kUnseenCoin;
        }
        if (b.frame >= 370 && b.frame < 374) {
            return kUnseenStart;
        }
        if (b.frame >= 650 && ((b.frame - 650) % 45) < 4) {
            return static_cast<int>(kInButton1);
        }
        return 0;
    }

    beat::Facts Facts() {
        beat::Facts f;
        f.stages = {"China", "Italy", "Japan", "Brazil", "USA", "Kyoto"};
        f.start = [](Board &) {
            static bool added = false;
            if (!added) {
                added = true;
                AddHook(kStageLookupPc, "stage select", StageSelectHook);
            }
        };
        f.stage = CurrentStage;
        f.canStart = [](const Board &b) { return b.frame >= 320; };
        f.inGame = InGame;
        f.unseenTo = UnseenTo;
        f.infiniteHealth = InfiniteHealth;
        f.infiniteLives = InfiniteLives;
        f.infiniteTime = InfiniteTime;
        f.score = [](const Board &b) { return InStage(b) ? FromBcd(Long(b, kP1Score)) : 0u; };
        return f;
    }
} // namespace

const Game &ThisGame() {
    static const Game game = [] {
        Game g = beat::MakeGame(Facts());
        g.soundtrack = {Soundtrack::Driver::SnkTable, 0x3038, 0x20, 0, 0, 0x20, 0x0A};
        return g;
    }();
    return game;
}

} // namespace neogecomp
