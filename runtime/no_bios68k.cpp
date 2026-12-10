// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// A build with no translated code for the BIOS (tools/translate68k.sh makes it, from the player's own BIOS: gen's
// bios_*.cpp): the interpreter runs it.
#include "native68k.h"

namespace neogecomp {
const NativeCode kNativeCode_bios = {nullptr, 0, nullptr, 0, nullptr, 0, 0xC00000, 0, 0};
} // namespace neogecomp
