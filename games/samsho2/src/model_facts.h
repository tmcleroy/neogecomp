// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
#pragma once

#include "../../../runtime/colours.h"
#include "../../../runtime/model.h"

namespace neogecomp::samsho2 {

// Samurai Shodown II for the model viewer (runtime/model.h)
const model::Description &Model();
// Its characters' colours (runtime/colours.h)
const colours::Description &Colours();
// A fighter's routine while the viewer has it: neither the game's own nor none (game.cpp's Fighting)
bool ViewerRoutine(uint32_t routine);

} // namespace neogecomp::samsho2
