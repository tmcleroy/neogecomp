// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// Windjammers (1994, Data East): facts for the arcade sports toolkit (runtime/sports.h).
//
// Work RAM notes (found from RAM diffs and the game's 68000 code):
//   0x10006A / 0x10006B (u8) : P1 / P2 points in current set
//   0x10006E / 0x10006F (u8) : P1 / P2 sets won (0..2)
//   0x100089 (u8)            : 1P tournament match number (0..5)
//   0x10008D (u8 BCD)        : set timer (0x30 = 30 seconds)
//   0x100322 (u16)           : active court ID (1=Beach, 0=Lawn, 2=Tiled, 5=Concrete, 4=Clay, 3=Stadium)
//   0x100324 (u8)            : court select cursor (0=Beach, 1=Lawn, 2=Tiled, 3=Concrete, 4=Clay, 5=Stadium)
//   0x10007E / 0x100080 (s16): camera scroll/shake Y / X (added to sprite coords at 0x012E20)
//   0x100800 / 0x100880      : P1 / P2 player structs (+0x00 u8 flags [bit7 active, bit4 flipX], +0x04 u16 frame ID,
//                              +0x06 s16 world X, +0x0A s16 world Y, +0x18 u8 collidable [bit7])
//   0x100A00                 : Disc struct (same base layout; +0x21 bit7 = lobbed/airborne, +0x44 s16 altitude,
//                              +0x48 s16 vertical vel, +0x52/+0x54 s16 landing target X/Y)
//   ROM 0x078000 / 0x078004  : hitbox table (used at 0x01A844 & 0x01A92A; indexed by +0x04 frame ID)
//   0x10FDB6 / 0x10FDB7      : MVS BIOS P1 / P2 active flags
#include "../../../runtime/sports.h"

namespace neogecomp {

namespace {
    using sports::Byte;
    using sports::SetByte;
    using sports::SWord;
    using sports::Word;

    constexpr uint32_t kP1Points = 0x10006A, kP2Points = 0x10006B;
    constexpr uint32_t kP1Sets = 0x10006E, kP2Sets = 0x10006F;
    constexpr uint32_t kScrollY = 0x10007E, kScrollX = 0x100080;
    constexpr uint32_t kTourMatch = 0x100089;
    constexpr uint32_t kMatchTimer = 0x10008D;
    constexpr uint32_t kCourtMask = 0x10031B;
    constexpr uint32_t kCourtId = 0x100322;
    constexpr uint32_t kCourtCursor = 0x100324;
    constexpr uint32_t kP1Obj = 0x100800, kP2Obj = 0x100880, kDiscObj = 0x100A00;
    constexpr uint32_t kBiosP1Active = 0x10FDB6, kBiosP2Active = 0x10FDB7;

    // Game-private slot in Board::featureWords (sports.cpp uses 0..1)
    constexpr int kAppliedCourtWord = 32;

    bool AnyHuman(const Board &b) {
        return Byte(b, kBiosP1Active) != 0 || Byte(b, kBiosP2Active) != 0;
    }

    bool InMatch(const Board &b) {
        if (b.frame < 800 || !AnyHuman(b)) {
            return false;
        }
        return (Word(b, kP1Obj) & 0x8000u) != 0 && (Word(b, kP2Obj) & 0x8000u) != 0 &&
               (Word(b, kDiscObj) & 0x8000u) != 0;
    }

    void ApplyCourtChoice(Board &b, int want) {
        if (want < 0 || want >= 6 || !AnyHuman(b) || InMatch(b)) {
            return;
        }
        // 0x00F8A4 tests bit d0 of 0x10031B to decide which court the 1P roulette stops on (bit 6 = roulette active).
        const uint8_t mask = Byte(b, kCourtMask);
        if (mask & 0x40u) {
            SetByte(b, kCourtMask, static_cast<uint8_t>((mask & 0xC0u) | (1u << want)));
        }
        // 2P / manual select reads 0x100324 directly when confirmed; once roulette stops (bit 6 clear), keep cursor on want.
        if ((mask & 0x40u) == 0 && Byte(b, kCourtCursor) != static_cast<uint8_t>(want)) {
            SetByte(b, kCourtCursor, static_cast<uint8_t>(want));
        }
    }

    bool Playing(Board &b) {
        if (b.frame < 800) {
            return false;
        }
        const int want = sports::TargetStage(b);
        if (want >= 0 && want < 6 && !b.featureWords[kAppliedCourtWord] && AnyHuman(b)) {
            if (!InMatch(b)) {
                ApplyCourtChoice(b, want);
            } else {
                b.featureWords[kAppliedCourtWord] = 1;
            }
        }
        return InMatch(b);
    }

    int CurrentCourt(const Board &b) {
        if (!InMatch(b)) {
            return -1;
        }
        // Table at 0x00FAE6 maps court cursor 0..5 -> 0x100322 = {1, 0, 2, 5, 4, 3}
        static constexpr int kIdToStage[6] = {1, 0, 2, 5, 4, 3};
        const uint16_t id = Word(b, kCourtId);
        return id < 6 ? kIdToStage[id] : -1;
    }

    void Lives(const Board &b, int out[2]) {
        const int p1 = static_cast<int>(Byte(b, kP1Sets)) * 100 + static_cast<int>(Byte(b, kP1Points));
        const int p2 = static_cast<int>(Byte(b, kP2Sets)) * 100 + static_cast<int>(Byte(b, kP2Points));
        out[0] = p1;
        out[1] = p2;
    }

    int Round(const Board &b) {
        if (!InMatch(b)) {
            return 0;
        }
        return 1 + static_cast<int>(Byte(b, kP1Sets)) + static_cast<int>(Byte(b, kP2Sets));
    }

    int Match(const Board &b) {
        return InMatch(b) ? static_cast<int>(Byte(b, kTourMatch)) + 1 : 0;
    }

    void GivenToPerson(Board &b, int side) {
        if (side == 0 || side == 1) {
            SetByte(b, side == 0 ? kBiosP1Active : kBiosP2Active, 1);
        }
    }

    void InfiniteTime(Board &b) {
        if (InMatch(b) && Byte(b, kMatchTimer) < 0x30) {
            SetByte(b, kMatchTimer, 0x30);
        }
    }

    void EndlessSet(Board &b) {
        if (!InMatch(b)) {
            return;
        }
        if (Byte(b, kP1Points) >= 9 || Byte(b, kP2Points) >= 9) {
            SetByte(b, kP1Points, 0);
            SetByte(b, kP2Points, 0);
        }
        if (Byte(b, kP1Sets) != 0) {
            SetByte(b, kP1Sets, 0);
        }
        if (Byte(b, kP2Sets) != 0) {
            SetByte(b, kP2Sets, 0);
        }
    }

    uint16_t RomWord(const Board &b, uint32_t addr) {
        if (addr + 2 > b.program.size()) {
            return 0;
        }
        return static_cast<uint16_t>(static_cast<uint16_t>(b.program[addr]) << 8 | b.program[addr + 1]);
    }

    int16_t RomSWord(const Board &b, uint32_t addr) {
        return static_cast<int16_t>(RomWord(b, addr));
    }

    uint32_t RomLong(const Board &b, uint32_t addr) {
        if (addr + 4 > b.program.size()) {
            return 0;
        }
        return static_cast<uint32_t>(b.program[addr]) << 24 | static_cast<uint32_t>(b.program[addr + 1]) << 16 |
               static_cast<uint32_t>(b.program[addr + 2]) << 8 | b.program[addr + 3];
    }

    void PushCentered(float cx, float cy, float hw, float hh, HitBox::Kind kind, std::vector<HitBox> &out) {
        const float x0 = cx - hw, y0 = cy - hh, x1 = cx + hw, y1 = cy + hh;
        if (x1 < 0 || x0 >= 320 || y1 < 0 || y0 >= 224) {
            return;
        }
        out.push_back({x0, y0, x1, y1, kind, 2});
    }

    void PushObjBoxes(const Board &b, uint32_t obj, int scrollX, int scrollY, HitBox::Kind kind, bool disc,
                      std::vector<HitBox> &out) {
        const uint8_t flags = Byte(b, obj);
        if ((flags & 0x80u) == 0 || (Byte(b, obj + 0x18) & 0x80u) == 0) {
            return;
        }
        const uint16_t fid = Word(b, obj + 0x04);
        const uint16_t maxFid = RomWord(b, 0x032004u);
        if (fid >= maxFid) {
            return;
        }
        const uint16_t idx = RomWord(b, 0x078004u + static_cast<uint32_t>(fid) * 2u);
        if (idx == 0) {
            return;
        }
        const uint32_t tblBase = RomLong(b, 0x078000u);
        const uint32_t ptr = RomLong(b, tblBase + idx);
        if (ptr == 0 || ptr + 16 > b.program.size()) {
            return;
        }
        // Disc collision (0x01A8BE): while lobbed high (bit 7 of +0x21 and rising or altitude >= 3), the disc
        // cannot be caught in midair; the game instead tests players against the landing point (+0x52, +0x54 + 4).
        const bool airborne =
            disc && (Byte(b, obj + 0x21) & 0x80u) != 0 && (SWord(b, obj + 0x48) >= 0 || SWord(b, obj + 0x44) >= 3);
        const int ox = airborne ? SWord(b, obj + 0x52) : SWord(b, obj + 0x06);
        const int oy = airborne ? SWord(b, obj + 0x54) + 4 : SWord(b, obj + 0x0A);
        for (int n = 0; n < 8; n++) {
            const uint32_t e = ptr + static_cast<uint32_t>(n) * 0xAu;
            if (e + 16 > b.program.size()) {
                break;
            }
            int dx = RomSWord(b, e + 8);
            if (flags & 0x10u) {
                dx = -dx;
            }
            const int dy = RomSWord(b, e + 0xA);
            const float cx = static_cast<float>(ox + dx + scrollX);
            const float cy = static_cast<float>(oy + dy + scrollY - 16);
            if (airborne) {
                PushCentered(cx, cy, 1.5f, 1.5f, kind, out);
                break;
            }
            const float hw = static_cast<float>(RomSWord(b, e + 0xC));
            const float hh = static_cast<float>(RomSWord(b, e + 0xE));
            if (hw > 0 && hh > 0) {
                PushCentered(cx, cy, hw, hh, kind, out);
            }
            if (disc || b.program[e + 6] == 0) {
                break;
            }
        }
    }

    void ReadBoxes(const Board &b, std::vector<HitBox> &out) {
        if (b.frame < 800 || (Word(b, kP1Obj) & 0x8000u) == 0 || (Word(b, kP2Obj) & 0x8000u) == 0) {
            return;
        }
        const int sx = SWord(b, kScrollX);
        const int sy = SWord(b, kScrollY);
        PushObjBoxes(b, kP1Obj, sx, sy, HitBox::Ship, false, out);
        PushObjBoxes(b, kP2Obj, sx, sy, HitBox::Body, false, out);
        PushObjBoxes(b, kDiscObj, sx, sy, HitBox::Bullet, true, out);
    }

    int UnseenTo(Board &b, int stage) {
        if (b.frame >= 3000) {
            return -1;
        }
        if (b.frame < 800) {
            return 0;
        }
        ApplyCourtChoice(b, stage);
        if (InMatch(b)) {
            b.featureWords[kAppliedCourtWord] = 1;
            return -1;
        }
        if (Byte(b, kBiosP1Active) == 0) {
            const uint64_t t = (b.frame - 800) % 40;
            if (t < 4) {
                return kUnseenCoin;
            }
            if (t >= 16 && t < 20) {
                return kUnseenStart;
            }
            return 0;
        }
        if (((b.frame - 800) % 24) < 4) {
            return static_cast<int>(kInButton1);
        }
        return 0;
    }

    sports::Facts Facts() {
        sports::Facts f;
        f.stages = {"Beach", "Lawn", "Tiled", "Concrete", "Clay", "Stadium"};
        f.stageLabel = "Start at court";
        f.start = [](Board &b) { b.featureWords[kAppliedCourtWord] = 0; };
        f.stage = CurrentCourt;
        f.playing = Playing;
        f.unseenTo = UnseenTo;
        f.lives = Lives;
        f.round = Round;
        f.match = Match;
        f.givenToPerson = GivenToPerson;
        f.infiniteTime = InfiniteTime;
        f.endlessSet = EndlessSet;
        f.boxes = ReadBoxes;
        f.boxKinds = (1u << HitBox::Ship) | (1u << HitBox::Body) | (1u << HitBox::Bullet);
        return f;
    }
} // namespace

const Game &ThisGame() {
    static const Game game = [] {
        Game g = sports::MakeGame(Facts());
        g.soundtrack = {Soundtrack::Driver::DataEast, 0x7100, 0, 0, 0, 0x15, 0};
        return g;
    }();
    return game;
}

} // namespace neogecomp
