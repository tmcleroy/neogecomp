// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp; from cps2recomp: https://github.com/tmcleroy/cps2recomp
//
// Running the Z80: the loop around the sound driver's translated code and the interpreter (Z80::Run with a mode). It
// does what Z80::Step does, in the same order, so a run on translated code and one on the interpreter go the same way
// cycle for cycle (tools/checkz80.sh): interrupts are looked at where the interpreter looks, which in translated code
// can only matter after an instruction that leaves it (native_z80.h). Which pieces of translated code may run is kept
// here from what the board says it has mapped (Z80CodeMapped, Z80CodeWritten): nothing here knows the board.
#include "native_z80.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace neogecomp {

namespace {
    struct Piece {
        std::vector<uint8_t> covered, expected; // (64 KB each: whether the piece was made from the byte there, and what it was)
        uint32_t low = 0x10000, high = 0;       // (the addresses its bytes are at: from, to)
    };
    struct Tables {
        std::vector<Piece> pieces;
        std::vector<uint8_t> coveredAny = std::vector<uint8_t>(0x10000, 0);
        Tables() {
            pieces.resize(kZ80PieceCount);
            for (size_t p = 0; p < kZ80PieceCount; p++) {
                const Z80Code &code = *kZ80Pieces[p];
                Piece &piece = pieces[p];
                piece.covered.assign(0x10000, 0);
                piece.expected.assign(0x10000, 0);
                size_t at = 0;
                for (size_t n = 0; n < code.rangeCount; n++) {
                    const uint32_t end = code.ranges[n].end ? code.ranges[n].end : 0x10000;
                    for (uint32_t a = code.ranges[n].start; a < end; a++) {
                        piece.covered[a] = 1;
                        piece.expected[a] = code.bytes[at++];
                        coveredAny[a] = 1;
                    }
                    piece.low = std::min<uint32_t>(piece.low, code.ranges[n].start);
                    piece.high = std::max<uint32_t>(piece.high, end);
                }
            }
        }
    };
    const Tables &GetTables() {
        static const Tables *tables = new Tables;
        return *tables;
    }

    // The table of routines by address made again from the pieces that match now (only when one comes or goes: rare)
    void Rebuild(Z80 &z80) {
        std::fill(z80.codeAt.begin(), z80.codeAt.end(), nullptr);
        for (size_t p = 0; p < kZ80PieceCount; p++) {
            if (z80.pieceDiffers[p] == 0) {
                const Z80Code &code = *kZ80Pieces[p];
                for (size_t n = 0; n < code.entryCount; n++) {
                    z80.codeAt[code.entries[n].address] = code.entries[n].fn;
                }
            }
        }
    }
} // namespace

bool HasZ80Code() {
    return kZ80PieceCount != 0;
}

void Z80CodeMapped(Z80 &z80) {
    Z80CodeMapped(z80, 0, 0x10000);
}

void Z80CodeMapped(Z80 &z80, uint32_t from, uint32_t to) {
    if (!HasZ80Code()) {
        return;
    }
    const Tables &t = GetTables();
    if (z80.codeAt.empty()) {
        z80.codeAt.assign(0x10000, nullptr);
        z80.pieceDiffers.assign(kZ80PieceCount, 1);
        from = 0;
        to = 0x10000;
    }
    bool changed = false;
    for (size_t p = 0; p < kZ80PieceCount; p++) {
        const Piece &piece = t.pieces[p];
        if (piece.high <= from || piece.low >= to) {
            continue;
        }
        uint32_t differ = 0;
        for (uint32_t a = piece.low; a < piece.high; a++) {
            differ += piece.covered[a] && z80.bus.Peek(static_cast<uint16_t>(a)) != piece.expected[a];
        }
        changed = changed || (differ == 0) != (z80.pieceDiffers[p] == 0);
        z80.pieceDiffers[p] = differ;
    }
    if (changed) {
        Rebuild(z80);
        z80.budget = 0; // (translated code running leaves after this instruction)
    }
}

void Z80CodeWritten(Z80 &z80, uint16_t address, uint8_t was, uint8_t value) {
    if (was == value || z80.codeAt.empty()) [[likely]] {
        return;
    }
    const Tables &t = GetTables();
    if (!t.coveredAny[address]) [[likely]] {
        return;
    }
    bool changed = false;
    for (size_t p = 0; p < kZ80PieceCount; p++) {
        const Piece &piece = t.pieces[p];
        if (!piece.covered[address]) {
            continue;
        }
        const bool before = z80.pieceDiffers[p] == 0;
        z80.pieceDiffers[p] += (value != piece.expected[address]);
        z80.pieceDiffers[p] -= (was != piece.expected[address]);
        changed = changed || before != (z80.pieceDiffers[p] == 0);
    }
    if (changed) {
        Rebuild(z80);
        z80.budget = 0;
    }
}

uint32_t Z80PiecesInUse(const Z80 &z80) {
    uint32_t bits = 0;
    for (size_t p = 0; p < z80.pieceDiffers.size() && p < 32; p++) {
        bits |= (z80.pieceDiffers[p] == 0 ? 1u : 0u) << p;
    }
    return bits;
}

namespace z80native {
    void NotHere(Z80 &c, uint16_t routine) {
        fprintf(stderr, "translated sound routine %04X entered at %04X, where it has no block\n", routine, c.pc);
        abort();
    }
} // namespace z80native

void Z80::Record(uint16_t address) {
    if (recording && (codeAt.empty() || !codeAt[address])) {
        newEntries.push_back(static_cast<uint32_t>(mapTag) << 16 | address);
        if (newEntries.size() > 100000) {
            std::sort(newEntries.begin(), newEntries.end());
            newEntries.erase(std::unique(newEntries.begin(), newEntries.end()), newEntries.end());
        }
    }
}

void Z80::Run(uint64_t until, Mode runMode) {
    if (runMode == Mode::Interpreter && !recording) {
        Run(until);
        return;
    }
    const bool native = runMode == Mode::Native && !codeAt.empty();
    while (cycles < until) {
        // (Step's order: the interrupt, the instruction after EI, a halt, then the instruction)
        m_cycles = 0;
        if (const unsigned taken = TakeInterrupt()) {
            cycles += taken;
            interpretedCycles += taken;
            Record(pc);
            continue;
        }
        const bool afterEI = m_afterEI;
        m_afterEI = false;
        if (halted) {
            if (HaltEnds()) {
                cycles += 4;
                haltedCycles += 4;
            } else {
                SkipHalt(until);
            }
            continue;
        }
        if (native) {
            if (const Z80Fn fn = codeAt[pc]) {
                const uint64_t from = cycles;
                // (just after EI one instruction, then the loop again for the interrupt it lets in: translated code
                // looks at the time after each instruction, so a budget a cycle on stops it after the first)
                budget = afterEI ? std::min(until, cycles + 1) : until;
                depth = 0;
                fn(*this);
                nativeCycles += cycles - from;
                Record(pc); // (where it left to, if no translated code starts there: every instruction of it can be entered)
                continue;
            }
        }
        const uint64_t from = cycles;
        m_jumped = false;
        refresh++;
        Execute(FetchOpcode(), 0);
        cycles += m_cycles;
        interpretedCycles += cycles - from;
        if (m_jumped) {
            Record(pc);
        }
    }
}

} // namespace neogecomp
