// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// What the beat-'em-ups share (runtime/beat.cpp): free play, Start at stage (and Begin at the stage), the Cheats page
// (infinite health, infinite lives, infinite time), and Score attack (one player, one credit, no continues, no cheats,
// best score saved beside settings.ini). Made from each game's facts (Facts below); no game's addresses live here.
#pragma once

#include "game.h"

#include <cstdint>
#include <string>
#include <vector>

namespace neogecomp::beat {

struct Facts {
    // The stages a game can start at (shown under Start at stage after "Off", in order from 0)
    std::vector<std::string> stages;
    // Called when the board starts (puts the game's hooks on its 68000, e.g. stage selection)
    void (*start)(Board &b) = nullptr;
    // The stage played now (0 the first), or -1 when not in a stage (title, select, game over)
    int (*stage)(const Board &b) = nullptr;
    // True once the board's power-on check is over and a coin + Start will begin a game
    bool (*canStart)(const Board &b) = nullptr;
    // True while a player's game is under way (from player/stage select through gameplay, false at title and game over)
    bool (*inGame)(const Board &b) = nullptr;
    // Controls while running unseen from power-on to where a mode begins:
    //   stage >= 0 : Begin at the stage (run to the beginning of that stage, then return -1)
    //   stage == -1: Score attack (insert one credit, press Start, hand control to player 1 at player select, return -1)
    // Returns -1 once the target point is reached, or player 1's inputs | kUnseenCoin | kUnseenStart
    int (*unseenTo)(Board &b, int stage) = nullptr;
    // Cheats: called before each frame while not in Score attack and the corresponding switch is on
    void (*infiniteHealth)(Board &b) = nullptr;
    void (*infiniteLives)(Board &b) = nullptr;
    void (*infiniteTime)(Board &b) = nullptr;
    // Score attack: player 1's score as shown on screen (decimal)
    uint32_t (*score)(const Board &b) = nullptr;
};

Game MakeGame(const Facts &facts);

// For a game's CPU hooks (games/<id>/src):
//   TargetStage(b)  : 0-based stage chosen by Start at stage (or Begin at the stage), or -1 when off or in Score attack
//   InScoreAttack(b): true while a Score attack run is active
int TargetStage(const Board &b);
bool InScoreAttack(const Board &b);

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
inline uint32_t Long(const Board &b, uint32_t address) {
    const uint32_t a = address & 0xFFFE;
    return static_cast<uint32_t>(b.ram[a]) << 24 | static_cast<uint32_t>(b.ram[a + 1]) << 16 |
           static_cast<uint32_t>(b.ram[a + 2]) << 8 | b.ram[a + 3];
}
inline uint32_t FromBcd(uint32_t bcd) {
    uint32_t value = 0;
    for (int shift = 28; shift >= 0; shift -= 4) {
        value = value * 10 + ((bcd >> shift) & 0xF);
    }
    return value;
}

} // namespace neogecomp::beat
