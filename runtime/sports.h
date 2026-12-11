// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// What the arcade sports / 1v1 versus games share (runtime/sports.cpp): free play, Court / Stage select (Start at
// court + Begin at the stage), Match replays + online first-to sets (playing, lives, round, match, givenToPerson),
// Practice aids (Infinite time, Endless set), and Hit boxes with customisable colours (runtime/hit_boxes.h). Made from
// each game's facts (Facts below); no game's addresses live here.
#pragma once

#include "game.h"

#include <cstdint>
#include <string>
#include <vector>

namespace neogecomp::sports {

struct Facts {
    // Court / stage names in order (shown under Start at court after "Off", 0-based)
    std::vector<std::string> stages;
    // Label for the stage selector (default "Start at court")
    const char *stageLabel = "Start at court";
    // Called when the board starts (puts the game's hooks on its 68000, e.g. court selection)
    void (*start)(Board &b) = nullptr;
    // Court / stage currently played (0 = first), or -1 when not in a match
    int (*stage)(const Board &b) = nullptr;
    // True while a match is actively being played (used by Match replays and input lag readout)
    bool (*playing)(Board &b) = nullptr;
    // Controls while running unseen from power-on to `stage` (0-based). Returns -1 once the court/match is reached.
    int (*unseenTo)(Board &b, int stage) = nullptr;
    // Match replay & online first-to sets:
    //   lives(b, out)        : each side's current standing (sets won * 100 + points, so the higher side won the match)
    //   round(b)             : 1-based set/round number within the current match (0 when not in a match)
    //   match(b)             : match/opponent index in 1P mode (parts consecutive 1P matches)
    //   givenToPerson(b, s)  : hands a CPU side over to human controls when taking over a side in a match replay
    void (*lives)(const Board &b, int out[2]) = nullptr;
    int (*round)(const Board &b) = nullptr;
    int (*match)(const Board &b) = nullptr;
    void (*givenToPerson)(Board &b, int side) = nullptr;
    // Practice aids (called before each frame when enabled):
    //   infiniteTime(b) : keeps the match/set clock frozen
    //   endlessSet(b)   : keeps scores/sets from ending the match for endless rally practice
    void (*infiniteTime)(Board &b) = nullptr;
    void (*endlessSet)(Board &b) = nullptr;
    // Hit boxes (all kinds the game reports, with bitmask `boxKinds` of 1u << HitBox::Kind)
    void (*boxes)(const Board &b, std::vector<HitBox> &out) = nullptr;
    unsigned boxKinds = 0;
};

Game MakeGame(const Facts &facts);

// Queryable from a game's CPU hooks (games/<id>/src):
//   TargetStage(b): 0-based court/stage chosen by Start at court (or Begin at the stage), or -1 when Off
int TargetStage(const Board &b);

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

} // namespace neogecomp::sports
