// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp; from cps2recomp: https://github.com/tmcleroy/cps2recomp
//
// What the Z80's translated code is written in terms of (tools/z80/recompz80.py writes the code), and the tables that
// say where it is. The scheme is cps2recomp's: routines over the Z80's state, entered at the block the PC names, left
// when control leaves them or time is up; the instructions are calls of what the interpreter is made of
// (machine/z80.h), so the two cannot differ in what an instruction does.
//
// The code comes in pieces, each made from the bytes the Z80 saw at some addresses (a sound ROM's fixed part, a bank of
// it, code a driver put in RAM), and each kept with those bytes: a piece runs only while the Z80 sees exactly them
// there. The board says when what the Z80 sees may have changed (Z80CodeMapped: another ROM or bank switched in, a
// state put back; Z80CodeWritten: RAM written), and nothing else here knows about the board: which ROM is where, how
// the banks go, is the board's own business. A piece that does not match (another version of the game, a bank not
// the one it was made from) is simply not used: the interpreter runs what is there.
#pragma once

#include "../machine/z80.h"

#include <cstddef>
#include <cstdint>

namespace neogecomp {

struct Z80Entry {
    uint16_t address;
    Z80Fn fn;
};
struct Z80Range {
    uint16_t start, end; // (end 0: to the end of the 64 KB)
};
// One piece of translated code
struct Z80Code {
    const char *name;
    const Z80Entry *entries;
    size_t entryCount;
    const Z80Range *ranges;
    size_t rangeCount;
    const uint8_t *bytes; // (each range's bytes in turn, as the Z80 saw them when the code was made)
};
// All of the game's pieces (generated, work/<game>/gen/z80_table.cpp; none: runtime/no_z80_blocks.cpp)
extern const Z80Code *const kZ80Pieces[];
extern const size_t kZ80PieceCount;
bool HasZ80Code();
// What the Z80 sees may have changed (at reset, a ROM or bank switched in, a state put back): every piece (or only those
// with code between `from` and `to`, `to` 0x10000 at most) checked against what the bus shows (Z80Bus::Peek), and those
// that match used from now on
void Z80CodeMapped(Z80 &z80);
void Z80CodeMapped(Z80 &z80, uint32_t from, uint32_t to);
// A byte of RAM written (`was` before): a piece made from it is dropped at once when it no longer holds what the piece
// was made from (translated code running leaves after this instruction), and taken up again when it does
void Z80CodeWritten(Z80 &z80, uint16_t address, uint8_t was, uint8_t value);
// The pieces in use now (a bit each), for the tools
uint32_t Z80PiecesInUse(const Z80 &z80);

namespace z80native {
    constexpr unsigned kMaxDepth = 32;
    [[noreturn]] void NotHere(Z80 &c, uint16_t routine);
} // namespace z80native

} // namespace neogecomp

#define ZBLOCK(label, address)                                                                                         \
    label:                                                                                                             \
    if (c.cycles >= c.budget) {                                                                                        \
        c.pc = address;                                                                                                \
        return;                                                                                                        \
    }
#define ZLEAVE(address)                                                                                                \
    do {                                                                                                               \
        c.pc = address;                                                                                                \
        return;                                                                                                        \
    } while (0)
// (after an instruction that runs on: the time looked at, as the interpreter looks after each instruction)
#define ZNEXT(address)                                                                                                 \
    if (c.cycles >= c.budget) {                                                                                        \
        c.pc = address;                                                                                                \
        return;                                                                                                        \
    }
#define ZGOTO(label, address) goto label
#define ZFALL(address)
#define ZCALL(fn, address, label, back)                                                                                \
    do {                                                                                                               \
        c.pc = address;                                                                                                \
        if (c.depth >= neogecomp::z80native::kMaxDepth) {                                                                \
            return;                                                                                                    \
        }                                                                                                              \
        c.depth++;                                                                                                     \
        fn(c);                                                                                                         \
        c.depth--;                                                                                                     \
        if (c.pc != back) {                                                                                            \
            return;                                                                                                    \
        }                                                                                                              \
        goto label;                                                                                                    \
    } while (0)
