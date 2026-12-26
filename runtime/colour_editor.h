// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
//
// The colour editor (Alternative modes, Colour editor): the model viewer (model.h) with a panel of its own, in the same look
// and worked with the same controls, to change a character's colours while it is watched. Its panel has three pages, which D
// goes through: the character and how it is shown (the viewer's own rows), its colours, and what is done to a whole set.
//
// A colour is found by pointing at it on the character (A), and changed with its shades, so that a jacket goes from red to
// blue with its folds as they were; the character's other palettes that have the same colours go with it. The changes are
// colours.h's, seen at once and kept in the player's files.
//
// The viewer (model.cpp) has the controls and the picture; this has the colours and what the panel says of them.
#pragma once

#include "colours.h"
#include "model_panel.h"

namespace neogecomp::colour_editor {

constexpr const char *kPage = "Colour editor";
enum Page { kFighter, kColours, kSet, kHidden, kPages };
// The first page's rows: the viewer's own, but for the button
enum FighterRow { kCharacter, kButton, kBackground, kSize, kAnimation, kFrame, kSpeed, kFighterRows };

// Begun, or gone on with (another character): and over, with what was changed kept
void Begin(const Board &b, int character);
void End(const Board &b);
bool On();

// ---- What the player does ----
Page ShownPage();
void NextPage();
int Row();
void Down(int by);
// Left or right on the Colours page or the Set page (`again`: the direction is still held)
void Across(const Board &b, int by, bool again);
// Button A on them: false, the row has nothing for it to do (the viewer then begins to pick a colour from the character)
bool Act(const Board &b);
void StepButton(const Board &b, int by);
void Undo(const Board &b);
void Compare(bool on); // (held: the game's own colours shown)
// An entry of the character's palettes (its row * 16 and colour) chosen, as pointed at; false: it is not one to be changed
bool Point(const Board &b, int entry);
// What is chosen now, to put back
int Chosen();
void Choose(const Board &b, int entry);

// The animation that shows the part chosen, once each time one is chosen (as Description::Part's); -3: none asked for
int WantedAnimation();
// What there is to say, once ("": nothing)
std::string Said();
// Whether "Save picture" was chosen, once
bool WantsPicture();

// Each frame: what is shown, and the file written a moment after a change
void Frame(const Board &b);
// The panel's rows for its page (`viewer`: the first page's, the viewer's; the button's is filled in here)
void Fill(const Board &b, model::Panel &p, std::vector<model::Panel::Row> viewer);

} // namespace neogecomp::colour_editor
