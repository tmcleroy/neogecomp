// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// What the shoot-'em-ups share (runtime/shmup.cpp): free play, Hit boxes with customizable colours (runtime/hit_boxes.h),
// Start at stage + Straight to the boss (and Begin at the stage), and the Cheats page (invincibility, infinite ships,
// infinite bombs, max power). Made from each game's facts (Facts below); no game's addresses live here.
#pragma once

#include "game.h"

#include <cstdint>
#include <string>
#include <vector>

namespace neogecomp::shmup {

struct Facts {
    // Stage names in order (shown under Start at stage after "Off", 0-based)
    std::vector<std::string> stages;
    // Called when the board starts (puts the game's hooks on its 68000, e.g. stage selection)
    void (*start)(Board &b) = nullptr;
    // Stage currently played (0 = first), or -1 when not in a stage
    int (*stage)(const Board &b) = nullptr;
    // True while actively playing a stage (not title, select, or game over)
    bool (*inStage)(const Board &b) = nullptr;
    // True once a stage's boss encounter has begun (for Straight to the boss)
    bool (*bossOn)(const Board &b) = nullptr;
    // Controls while running unseen from power-on to `stage` (0-based), and if `toBoss` is true, continuing through
    // the stage (protected/invincible) until `bossOn(b)` is true. Returns -1 once the target is reached.
    int (*unseenTo)(Board &b, int stage, bool toBoss) = nullptr;
    // Cheats / training aids (called before each frame; invincible receives on/off so native undead flags clear when turned off)
    void (*invincible)(Board &b, bool on) = nullptr;
    void (*infiniteShips)(Board &b) = nullptr;
    void (*infiniteBombs)(Board &b) = nullptr;
    void (*maxPower)(Board &b) = nullptr;
    // Hit boxes (all kinds the game reports, with bitmask `boxKinds` of 1u << HitBox::Kind)
    void (*boxes)(const Board &b, std::vector<HitBox> &out) = nullptr;
    unsigned boxKinds = 0;
};

Game MakeGame(const Facts &facts);

// Queryable from a game's CPU hooks (games/<id>/src):
//   TargetStage(b): 0-based stage chosen by Start at stage (or Begin at the stage), or -1 when Off
//   Protected(b)  : true while the ship should be kept out of harm (Invincibility on, or running unseen to boss)
int TargetStage(const Board &b);
bool Protected(const Board &b);

// Work RAM helpers (big-endian, as the 68000 keeps it)
inline uint8_t Byte(const Board &b, uint32_t address) {
    return b.ram[address & 0xFFFF];
}
inline void SetByte(Board &b, uint32_t address, uint8_t value) {
    b.ram[address & 0xFFFF] = value;
}
inline uint16_t Word(const Board &b, uint32_t address) {
    const uint32_t a = address & 0xFFFE;
    return static_cast<uint16_t>(b.ram[a] << 8 | b.ram[a + 1]);
}
inline void SetWord(Board &b, uint32_t address, uint16_t value) {
    const uint32_t a = address & 0xFFFE;
    b.ram[a] = static_cast<uint8_t>(value >> 8);
    b.ram[a + 1] = static_cast<uint8_t>(value);
}
inline int16_t SWord(const Board &b, uint32_t address) {
    return static_cast<int16_t>(Word(b, address));
}
inline uint32_t Long(const Board &b, uint32_t address) {
    const uint32_t a = address & 0xFFFE;
    return static_cast<uint32_t>(b.ram[a]) << 24 | static_cast<uint32_t>(b.ram[a + 1]) << 16 |
           static_cast<uint32_t>(b.ram[a + 2]) << 8 | b.ram[a + 3];
}

} // namespace neogecomp::shmup
