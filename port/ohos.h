// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
//
// HarmonyOS: what a program started by SDL's OpenHarmony backend gets from ArkTS instead of a command line: the
// player's folder for the game (SDL_GetPrefPath), its ROM sets unpacked there from the app's rawfile, and its output
// to the system's log (hilog), as port/android.cpp does on Android.
#pragma once

namespace port {

// Call before anything else in main() (port/main.cpp): makes the game's folder the current one, so its own defaults
// (`rom`, `saves`, `logs`) are the player's; and sends the output to hilog.
void StartOnHarmonyOS();

} // namespace port
