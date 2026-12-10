// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// What the fighting games share (runtime/fight.cpp): free play and the training mode, made from each game's facts
// (Facts below: where it keeps what the tools read and change). A game gives what it knows; a tool whose facts are
// missing is left out of its menu.
//
// The training mode (the in-game menu's Training mode page, laid out as cps2recomp's):
//   - A training session (Start training, and Start in: Training; kept in the board's featureWords, a Reset ends it):
//     player 2 is the dummy. At the select screens player 1's controls choose for player 1 and then for player 2; in a
//     round the clock stops (Clock runs: it runs), life refills after each combo, power stays full, and Start over
//     (Backspace, a gamepad's left shoulder) goes back to the round's beginning. These aids work only in a session (and,
//     those that only show things, while a match replay is watched)
//   - the Dummy page, as cps2recomp's: stands, crouches, jumps, records (player 1's controls work it), replays a
//     recording (one of three, or one at random); guards always, after a hit, at random, the first hit only, standing or
//     crouching only; answers with its recording after guarding or being hit (now and then); Coin records it (tapped
//     twice) and replays it (tapped once)
//   - Combo readout, Input history, Frame data (startup, active, recovery, and who acts first after a hit or a guarded
//     one), Frame meter (stands still once both fighters are free), and the Hit boxes page, each kind of box in a colour
//     of its own
#pragma once

#include "game.h"

#include <cstdint>
#include <vector>

namespace neogecomp::fight {

// What a fighter is doing this frame, as the game has it
enum class Act : uint8_t {
    Free,  // can act: standing, walking, crouching, jumping freely
    Busy,  // in a move of its own (an attack, a special, a throw): not free until it ends
    Hit,   // reeling from a hit, thrown or knocked down
    Guard, // held in its guard by an attack
};

struct Facts {
    // Whether a round is being fought (its intro and KO too; not the select screens or the BIOS's). The other facts
    // are read only then
    bool (*fighting)(const Board &b) = nullptr;
    // Each fighter's place on the screen (the board's 320 x 224 pixels), whether it is off the ground, which way it faces
    int (*screenX)(const Board &b, int player) = nullptr;
    bool (*airborne)(const Board &b, int player) = nullptr;
    bool (*facingRight)(const Board &b, int player) = nullptr;
    // Life: now, set; and full
    int (*life)(const Board &b, int player) = nullptr;
    void (*setLife)(Board &b, int player, int life) = nullptr;
    int lifeFull = 0;
    // The power gauge (and stocks) kept full
    void (*fillPower)(Board &b, int player) = nullptr;
    // The round's clock: its value now (it changes from frame to frame once the round is under way), and held full
    // The round being fought (1 the first of a match; Game::round): where a kept match ends. roundIsMatch: `fighting` is
    // a whole match (KOF's team battles)
    int (*round)(const Board &b) = nullptr;
    bool roundIsMatch = false;
    // (Game::match: the stage of a one-player game, where its round numbers do not part its matches)
    int (*match)(const Board &b) = nullptr;
    int (*clockValue)(const Board &b) = nullptr;
    void (*holdClock)(Board &b) = nullptr;
    // What the fighter is doing; none: frame data, the frame meter and the dummy's answers are left out
    Act (*act)(const Board &b, int player) = nullptr;
    // Every box the game tests now, each with its owner (HitBox::owner)
    void (*boxes)(const Board &b, std::vector<HitBox> &out) = nullptr;
    // The picture's zoom, for the games that zoom out when the fighters part (the boxes are read as for the unzoomed
    // picture, and drawn as the game shows them): the scale (1: none) about a point of the board's 320 x 224 pixels that
    // stays where it is, and the scale down if the game's differs from across (0: the same). Read as the game is after
    // the frame whose boxes they are (that frame's picture is the one they are drawn on: Hw::kPictureLag). None: the
    // game does not zoom. tools/check_zoom_boxes.py measures the boxes against the fighters' own pixels at each zoom
    struct Zoom {
        float scale = 1, x = 0, y = 0, scaleY = 0;
    };
    bool (*zoom)(const Board &b, Zoom &out) = nullptr;
    unsigned boxKinds = 0; // (1 << HitBox::Kind of each kind the game has: the Hit boxes page's rows)
    // Where the game tests its boxes (a routine's first instruction): the boxes are read there, as the game tests them.
    // Read only after the frame, an attack that hits on its first frame is never seen: the game takes it in as it lands.
    // The game's start hook (games/<id>/src) puts fight::BoxesTested there with AddHook (so the translator sees it)
    void (*start)(Board &b) = nullptr;
    // The select screens (as cps2recomp's session does): whether the game is at one, and whether each side has made its whole
    // choice (KOF '97's mode and team of three with its order; the others' fighter). Until player 1 has chosen, player 1's
    // controls work player 1 alone; once it has and player 2 has not, they work player 2. None: player 2's own controls
    bool (*selecting)(const Board &b) = nullptr;
    bool (*chosen)(const Board &b, int player) = nullptr;
    // What the game asks of each side once both have chosen (KOF 2002's team order, The Last Blade 2's Power or Speed,
    // Garou's T.O.P.), both sides choosing at once: whether that is under way, and whether a side has made its choice there.
    // While it is, these stand for `chosen`: player 1's controls work player 1 until it has chosen, then player 2 until it
    // has. None: the game asks nothing more of a side after its character (or does it one side at a time, as `chosen` says)
    bool (*laterBegun)(const Board &b) = nullptr;
    bool (*laterChosen)(const Board &b, int player) = nullptr;
    // Start training: how many frames after both players have joined the first choice of a two-player match is shown
    // (the MVS How to play run through), nothing pressed
    int selectAfterJoin = 3000;
    // A side the game's computer plays made a person's (Game::givenToPerson): the game's own flag of who plays the side
    void (*givenToPerson)(Board &b, int side) = nullptr;
};

Game MakeGame(const Facts &facts);
// (the hook at the game's box test: Facts::start's)
bool BoxesTested(M68K &c);

// Boxes as the KOF engine keeps them (5 bytes: id, x and y from the fighter's place, half width and half height, x as for
// a fighter facing left), for the games built on it (games/kof97/src). After Dammit's KOF hit box viewer for MAME-rr
// (a description of where they are; no code taken)
struct KofBoxes {
    uint32_t player1 = 0x108100, playerSpace = 0x200;
    uint32_t x = 0x18, y = 0x26, facing = 0x31, status = 0x7C, side = 0x170;
    uint32_t screenLeft = 0;
    int groundLevel = 16;
    uint32_t slots[4] = {0x90, 0x95, 0x9A, 0x9F}; // (each out while its bit of the status byte is set)
    uint32_t pushBox = 0xA4, throwableBox = 0x18D, throwBox = 0x188, throwBoxId = 0x192;
    std::vector<HitBox::Kind> kinds; // (each id's kind, from 1)
    uint32_t projectiles = 0;        // (a list of words: each the low half of an object's place, 0 at its end)
    int projectileCount = 16;
};
void ReadKofBoxes(const KofBoxes &k, const Board &b, std::vector<HitBox> &out);
unsigned KofBoxKinds(const KofBoxes &k);

// Work RAM, read and written as the games keep it (big-endian)
inline uint8_t Byte(const Board &b, uint32_t address) {
    return b.ram[address & 0xFFFF];
}
inline int Word(const Board &b, uint32_t address) {
    const uint8_t *p = &b.ram[address & 0xFFFE];
    return static_cast<int16_t>(p[0] << 8 | p[1]);
}
inline void SetByte(Board &b, uint32_t address, uint8_t value) {
    b.ram[address & 0xFFFF] = value;
}
inline void SetWord(Board &b, uint32_t address, uint16_t value) {
    b.ram[address & 0xFFFE] = static_cast<uint8_t>(value >> 8);
    b.ram[(address & 0xFFFE) + 1] = static_cast<uint8_t>(value);
}
// Whether the game's own code runs, not the BIOS's (its memory test fills work RAM with patterns, and a write of the
// tools' then is an error it reports), judged by a fighter's block at `block`
bool GameRunning(const Board &b, uint32_t block);

} // namespace neogecomp::fight
