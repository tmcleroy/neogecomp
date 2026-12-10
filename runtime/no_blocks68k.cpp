// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// A build with no translated 68000 code for the cartridge's program (the game's has not been made yet:
// tools/translate68k.sh): the interpreter runs it.
#include "native68k.h"

namespace neogecomp {
const NativeCode kNativeCode = {nullptr, 0, nullptr, 0, nullptr, 0, 0, 0, 0};
} // namespace neogecomp
