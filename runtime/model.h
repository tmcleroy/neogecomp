// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
//
// The model viewer (the menu's Alternative modes, Model viewer), as cps2recomp's: one character alone, on one of the
// game's stages or on plain white or black, at a size from a quarter to twenty-five times its own, moved with player 1's
// controls or going through any one of its animations, a frame at a time if wanted; and its picture, or every frame of an animation, saved as files.
//
// Everything is done from a panel on the picture (model_panel.h) with player 1's controls: the stick chooses a row and
// changes it, A pauses (or saves), B held moves the view, C centres it, D puts the panel away (the stick then goes through
// the animations and the sizes), Start hands the controls to the character and takes them back. The menu's page has the
// same choices.
//
// It is a round of a two-player match reached unseen (runtime/fight.cpp runs the board there), with the second player out
// of the way. A game says how in a Description (Facts::model): the match's characters and stage, where each animation's
// frames are, and how one is put in the fighter's block with the game's own stepping kept off. What is the same in every
// game is here: the page and its choices, the animation gone through, and the picture, made from the board's sprites taken
// apart by their palettes as the video draws them (NeoVideo::Parts): the stage's by themselves, and the character's laid
// over them (or over a plain colour) at the size wanted, about the place where it stands.
//
// That the viewer is on is in the board's featureWords (fight.cpp), so a reset, or a state loaded from outside it, ends it.
#pragma once

#include "game.h"

#include <cstdint>
#include <string>
#include <vector>

namespace neogecomp::model {

struct Panel; // (model_panel.h)

constexpr const char *kPage = "Model viewer", *kExportPage = "Export";

struct Description {
    // The characters by name, in the game's own numbers' order, and the stages
    std::vector<const char *> characters, stages;

    // --- the match ---
    // Each frame from the select screen until the round: what the match is to be, written where the game keeps it
    void (*choose)(Board &b, int character, int stage) = nullptr;
    // The round is under way and the fighters may move
    bool (*ready)(const Board &b) = nullptr;
    // How long button A is held for each press on the way from the select screen (a hack whose select screen reads the
    // controls only now and then needs longer)
    int press = 4;
    // Down pressed between them (a hack whose cursor stays on a fighter once picked, and cannot pick it twice)
    bool walk = false;
    // As the round is under way, and at the viewer's Centre: the character and the camera put in the middle of the stage
    void (*begin)(Board &b) = nullptr;
    // Each frame of the viewer, before the game runs it: the second player kept out of the way (the camera on the first
    // alone, nothing of either's hitting the other). `shadow`: the character's own shadow is drawn
    void (*keep)(Board &b, bool shadow) = nullptr;

    // --- the animations ---
    // `lists` lists of up to `perList`, named by a letter and a number (A34)
    int lists = 3, perList = 256;
    // Where animation `index` of list `list` of a character begins (0: it has none of that number); how many frames of the
    // game a frame is shown for; and the frame after it (0: the animation ends there; one not after it: it goes round).
    // What a frame's number means is the game's
    uint32_t (*animationAt)(const Board &b, int character, int list, int index) = nullptr;
    int (*frameTime)(const Board &b, int character, uint32_t frame) = nullptr;
    uint32_t (*nextFrame)(const Board &b, int character, uint32_t frame) = nullptr;
    // A frame put in the fighter's block as the game would, its own stepping kept off (0: back to standing)
    void (*showFrame)(Board &b, int character, uint32_t frame) = nullptr;

    // --- the picture ---
    // What a sprite is, by its palette
    NeoVideo::Parts::Kind (*kind)(uint8_t palette) = nullptr;
    // Where the character stands in the board's 320 x 224 (its feet), as the frame after this one shows it
    void (*anchor)(const Board &b, int &x, int &y) = nullptr;
    // How far up from the feet the larger sizes are centred
    int largeLift = 56;
};

// The page's rows put in the game's list (its commands from `game.commands.size()` on); the values it is given after are
// in the order of `game.features`
// (`editor`: the game has its colours told, runtime/colours.h, and the viewer its colour editor)
void Register(const Description &description, Game &game, bool editor = false);

// The page's commands: which of them `which` is (an index into Game::commands), if any
bool IsStart(int which);
int StartCommand();
// The command that starts it was chosen: the viewer by itself, or its colour editor (colour_editor.h)
void Starting(int which);
bool Command(Board &b, int which); // (one done to the board as it is: Game::commandNow)
std::string CommandFolder(int which);
// (checks: a match of any character on any stage: neogecomp-headless --match) What the match is to be, written each frame
// from the select screen on until the fighters may move, which it says
bool ChooseMatch(Board &b, int character, int stage);
int StageCount();
// What is held on frame `frame` of the way there: A pressed every 40 frames (Description::press, walk)
uint32_t Presses(uint64_t frame);

// What the viewer that is on shows (its character and background), to tell it from one a state was saved in
uint32_t Key();

// The viewer begins, with the choices made now (`again`: it was on, and goes to another character or stage)
void Begin(const std::vector<int> &values, bool again);
// The choices made since need another match than the one it began with, and have been left alone for a moment: it is to
// begin again (asked once a frame)
bool Changed(const std::vector<int> &values);

// On the way to the round, each frame before the game runs it (from the select screen on); and whether it is there
void Choose(Board &b);
bool Arrived(Board &b);

// While viewing: before and after each frame; and nothing of the viewer's left in the video once it is over
void BeforeFrame(Board &b, const std::vector<int> &values);
void AfterFrame(Board &b, const std::vector<int> &values);
// (`going`: only for another character or stage to be fetched: the colour editor goes on there)
void Off(Board &b, bool going = false);
// As the game reads the controls: player 1's taken for the panel, or left to the character being played
void TakeControls(Board &b);
// How many times slower the game is to run (1: at its own speed)
int SlowedBy(const std::vector<int> &values);
// The check's run is over (NEOGECOMP_REPORT_MODEL: every animation gone through and one saved, or the round lost)
bool Reported();
// What is written over the picture now
const Panel &ShownPanel();

} // namespace neogecomp::model
