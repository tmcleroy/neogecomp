// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
//
// A custom soundtrack (port/soundtrack.h) made from the player's own disc of the game's PlayStation 2 version (SNK's
// NeoGeo Online Collection), whose arranged music is ADX files (port/adx.h), each named for the music command it is
// played for, in an archive on the disc (runtime/game.h, Ps2Soundtrack: games/<id>/src/ps2.h). Each is written to the
// folder as an Ogg Vorbis file ("PS2 30.ogg") with the loop the disc's file gives, in its LOOPSTART and LOOPLENGTH
// tags, and soundtrack.ini says which command plays which. A song that is the same file in the disc's archive of the
// original music is left out: it is a recording of the board, which plays it itself. The disc is only read.
#pragma once

#include "../runtime/game.h"

#include <functional>
#include <string>

namespace port {

// Whether the image at `disc` is one with the archive of `ps2` on it
bool IsPs2Disc(const neogecomp::Ps2Soundtrack &ps2, const std::string &disc);
// Makes the folder (made if need be; its files of an earlier one written over) from the disc image at `disc`: the
// songs of `songs` the disc has. `say`: a line for each step done. False, with `error` saying why, if it could not.
bool MakePs2Soundtrack(const neogecomp::Ps2Soundtrack &ps2, const std::vector<neogecomp::Song> &songs, const std::string &disc,
                       const std::string &folder, const std::function<void(const std::string &)> &say, std::string &error);

} // namespace port
