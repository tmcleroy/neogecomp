// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// Strikers 1945 Plus (1999, Psikyo): facts for the shoot-'em-up toolkit (runtime/shmup.h).
//
// Work RAM notes (found from RAM diffs and the game's 68000 code):
//   0x1000B2 / 0x10010E : P1 / P2 player structs (stride 0x5C):
//       +0x00 (u16) : state (5 = active in play, 3/4 = dying/respawning, 6 = continue / game over)
//       +0x12 (u32) : pointer to ship object in pool (0 when dead/inactive)
//       +0x36 (u16) : reserve ships (0x1000E8 / 0x100144)
//       +0x38 (u16) : bombs (0x1000EA / 0x100146)
//       +0x3A (u16) : shot power level 0..4 (0x1000EC / 0x100148)
//   0x1002FA            : 16-word stage-order table (stages 1-1..1-8, 2-1..2-8)
//   0x10031A (u16)      : current stage ID (0..7, loaded from 0x1002FA[Round] at 0x006BF4)
//   0x10031E (u16)      : current round index (0..7 = Loop 1, 8..15 = Loop 2)
//   0x100325 (u8)       : stage-clear flag (0 during stage)
//   0x100330 (u8)       : PlayerUndead (the game's own invincibility flag, checked at 0x011C5E)
//   0x1003CA            : colliman's 8 collision buckets (16 bytes each: u32 base, u16 cap, u32 cur, u16 count, u32):
//       each entry is 12 bytes: u32 obj, s16 y0, s16 x0, s16 y1, s16 x1 (in 1/64 screen pixels)
//       bucket 1 = player ships (Ship), bucket 2 & 3 = player shots / bombs (Shot),
//       bucket 5 = ground enemies (Ground), bucket 6 = air enemies & bosses (Body), bucket 7 = enemy bullets (Bullet)
//   0x10FDB6 / 0x10FDB7 : MVS BIOS P1 / P2 active flags
#include "../../../runtime/native68k.h"
#include "../../../runtime/shmup.h"

namespace neogecomp {

namespace {
    using shmup::Byte;
    using shmup::Long;
    using shmup::SetByte;
    using shmup::SetWord;
    using shmup::SWord;
    using shmup::Word;

    constexpr uint32_t kP1State = 0x1000B2;
    constexpr uint32_t kP1Ships = 0x1000E8, kP1Bombs = 0x1000EA, kP1Power = 0x1000EC;
    constexpr uint32_t kP2State = 0x10010E;
    constexpr uint32_t kP2Ships = 0x100144, kP2Bombs = 0x100146, kP2Power = 0x100148;
    constexpr uint32_t kStageIdWord = 0x10031A;
    constexpr uint32_t kRoundWord = 0x10031E;
    constexpr uint32_t kStageTimerLong = 0x100320;
    constexpr uint32_t kStageClear = 0x100325;
    constexpr uint32_t kPlayerUndead = 0x100330;
    constexpr uint32_t kCollimanBase = 0x1003CA;
    constexpr uint32_t kBiosP1Active = 0x10FDB6, kBiosP2Active = 0x10FDB7;

    // 0x006BF4: movea.w $0010031E, a0 — loads Round index to look up Stage in 0x1002FA[]
    constexpr uint32_t kBeginStagePc = 0x006BF4;

    // Stage frame counter (0x100320) at which each stage's boss enters the screen (indexed by StageID 0..7 at 0x10031A):
    //   0: Cloud (Giant Bomber), 1: Sea (Battleship), 2: Railroad (Armored Train), 3: City (Airship),
    //   4: Desert (Mobile Fortress), 5: Base (Cruiser), 6: Factory (Mecha), 7: Final Boss
    constexpr uint32_t kBossTimer[8] = {5100, 4150, 3400, 4250, 4800, 5100, 3200, 3350};

    bool PlayerActive(const Board &b, uint32_t biosAddr, uint32_t stateAddr) {
        if (Byte(b, biosAddr) == 0) {
            return false;
        }
        const uint16_t s = Word(b, stateAddr);
        return s >= 3 && s <= 5;
    }

    bool InStage(const Board &b) {
        if (b.frame < 350) {
            return false;
        }
        return (PlayerActive(b, kBiosP1Active, kP1State) || PlayerActive(b, kBiosP2Active, kP2State)) &&
               Byte(b, kStageClear) == 0;
    }

    int CurrentStage(const Board &b) {
        if (!InStage(b)) {
            return -1;
        }
        const uint16_t r = Word(b, kRoundWord);
        return r < 16 ? static_cast<int>(r) : -1;
    }

    bool BeginStageHook(M68K &c) {
        Board &b = static_cast<Board &>(c.bus);
        const int want = shmup::TargetStage(b);
        if (want >= 0 && want < 16 && Word(b, kRoundWord) == 0) {
            SetWord(b, kRoundWord, static_cast<uint16_t>(want));
        }
        return false;
    }

    bool BossOn(const Board &b) {
        if (!InStage(b)) {
            return false;
        }
        const uint16_t sid = Word(b, kStageIdWord);
        return sid < 8 && Long(b, kStageTimerLong) >= kBossTimer[sid];
    }

    void Invincible(Board &b, bool on) {
        if (b.frame >= 350) {
            SetByte(b, kPlayerUndead, on ? 1 : 0);
        }
    }

    void InfiniteShips(Board &b) {
        if (b.frame < 350) {
            return;
        }
        if (PlayerActive(b, kBiosP1Active, kP1State) && Word(b, kP1Ships) < 2) {
            SetWord(b, kP1Ships, 2);
        }
        if (PlayerActive(b, kBiosP2Active, kP2State) && Word(b, kP2Ships) < 2) {
            SetWord(b, kP2Ships, 2);
        }
    }

    void InfiniteBombs(Board &b) {
        if (b.frame < 350) {
            return;
        }
        if (PlayerActive(b, kBiosP1Active, kP1State) && Word(b, kP1Bombs) < 2) {
            SetWord(b, kP1Bombs, 2);
        }
        if (PlayerActive(b, kBiosP2Active, kP2State) && Word(b, kP2Bombs) < 2) {
            SetWord(b, kP2Bombs, 2);
        }
    }

    void MaxPower(Board &b) {
        if (b.frame < 350) {
            return;
        }
        if (PlayerActive(b, kBiosP1Active, kP1State) && Word(b, kP1Power) < 4) {
            SetWord(b, kP1Power, 4);
        }
        if (PlayerActive(b, kBiosP2Active, kP2State) && Word(b, kP2Power) < 4) {
            SetWord(b, kP2Power, 4);
        }
    }

    void ReadBucket(const Board &b, int bucket, HitBox::Kind kind, std::vector<HitBox> &out) {
        const uint32_t hdr = kCollimanBase + static_cast<uint32_t>(bucket) * 0x10u;
        const uint32_t base = Long(b, hdr);
        const uint16_t cap = Word(b, hdr + 4);
        const uint16_t cnt = Word(b, hdr + 10);
        if (base < 0x100000 || base >= 0x10FF00 || cnt <= 1 || cnt > cap || cap > 128) {
            return;
        }
        const int active = static_cast<int>(cnt) - 1;
        for (int i = 0; i < active; i++) {
            const uint32_t entry = base + static_cast<uint32_t>(i) * 12u;
            if (entry + 12u > 0x110000u) {
                break;
            }
            if (Long(b, entry) == 0) {
                continue;
            }
            const float y0 = static_cast<float>(SWord(b, entry + 4)) / 64.0f - 16.0f;
            const float x0 = static_cast<float>(SWord(b, entry + 6)) / 64.0f;
            const float y1 = static_cast<float>(SWord(b, entry + 8)) / 64.0f - 16.0f;
            const float x1 = static_cast<float>(SWord(b, entry + 10)) / 64.0f;
            if (x1 <= x0 || y1 <= y0 || x1 < 0 || x0 >= 320 || y1 < 0 || y0 >= 224) {
                continue;
            }
            out.push_back({x0, y0, x1, y1, kind, 2});
        }
    }

    void ReadBoxes(const Board &b, std::vector<HitBox> &out) {
        if (b.frame < 350) {
            return;
        }
        // Only draw when colliman's buckets are initialized (during play or attract demo)
        if (Long(b, kCollimanBase) != 0x100452u) {
            return;
        }
        ReadBucket(b, 5, HitBox::Ground, out);
        ReadBucket(b, 6, HitBox::Body, out);
        ReadBucket(b, 2, HitBox::Shot, out);
        ReadBucket(b, 3, HitBox::Shot, out);
        ReadBucket(b, 7, HitBox::Bullet, out);
        ReadBucket(b, 1, HitBox::Ship, out);
    }

    int UnseenTo(Board &b, int /*stage*/, bool toBoss) {
        if (b.frame >= (toBoss ? 12000 : 3000)) {
            return -1;
        }
        if (InStage(b)) {
            if (!toBoss || BossOn(b)) {
                return -1;
            }
            return 0;
        }
        if (b.frame < 360) {
            return 0;
        }
        if (Byte(b, kBiosP1Active) == 0) {
            const uint64_t t = (b.frame - 360) % 40;
            if (t < 4) {
                return kUnseenCoin;
            }
            if (t >= 16 && t < 20) {
                return kUnseenStart;
            }
            return 0;
        }
        if (((b.frame - 360) % 30) < 4) {
            return static_cast<int>(kInButton1);
        }
        return 0;
    }

    shmup::Facts Facts() {
        shmup::Facts f;
        f.stages = {"Stage 1-1", "Stage 1-2", "Stage 1-3", "Stage 1-4", "Stage 1-5", "Stage 1-6", "Stage 1-7", "Stage 1-8",
                    "Stage 2-1", "Stage 2-2", "Stage 2-3", "Stage 2-4", "Stage 2-5", "Stage 2-6", "Stage 2-7", "Stage 2-8"};
        f.start = [](Board &) {
            static bool added = false;
            if (!added) {
                added = true;
                AddHook(kBeginStagePc, "begin stage", BeginStageHook);
            }
        };
        f.stage = CurrentStage;
        f.inStage = InStage;
        f.bossOn = BossOn;
        f.unseenTo = UnseenTo;
        f.invincible = Invincible;
        f.infiniteShips = InfiniteShips;
        f.infiniteBombs = InfiniteBombs;
        f.maxPower = MaxPower;
        f.boxes = ReadBoxes;
        f.boxKinds = (1u << HitBox::Ship) | (1u << HitBox::Bullet) | (1u << HitBox::Body) | (1u << HitBox::Shot) |
                     (1u << HitBox::Ground);
        return f;
    }
} // namespace

const Game &ThisGame() {
    static const Game game = [] {
        Game g = shmup::MakeGame(Facts());
        g.soundtrack = {Soundtrack::Driver::Range, 0, 0, 0x20, 0x40, 0x0C, 0};
        return g;
    }();
    return game;
}

} // namespace neogecomp
