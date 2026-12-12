// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// The Neo Geo's sound side: a Z80 at 4 MHz (the 68000's clock / 3) running the game's sound driver from the M1 ROM (the
// board's SM1 while the system has it: REG_BRDFIX), banked in four windows by its port reads, 2 KB of RAM, and a
// YM2610 at 8 MHz (FM, SSG, ADPCM-A and -B from the V ROMs; ymfm, BSD-3-Clause, Aaron Giles). The 68000 writes a
// command (an NMI, while the driver has it enabled) and reads the driver's answer.
//
// The map and the ports are MAME's (src/mame/snk/neogeo.cpp, BSD-3-Clause) and vornoff's Neo Geo Launcher's (MIT):
//   0000-7FFF  M1, fixed      8000-BFFF, C000-DFFF, E000-EFFF, F000-F7FF  banks of 16, 8, 4 and 2 KB
//   F800-FFFF  RAM
//   in 00: the command (the NMI taken); in/out 04-07: the YM2610; in 08-0B: a bank chosen by the address's high byte;
//   out 08: the NMI enabled, out 18: disabled; out 0C: the answer
#pragma once

#include "z80.h"

#include <cstdint>
#include <memory>
#include <vector>

namespace neogecomp {

class Archive;

class NeoSound : public Z80Bus {
public:
    NeoSound();
    ~NeoSound() override;

    Z80 z80;
    Z80::Mode z80Mode = Z80::Mode::Interpreter;
    const uint8_t *m1 = nullptr;       // the cartridge's sound driver
    uint32_t m1Size = 0;
    const uint8_t *boardM1 = nullptr;  // the board's (SM1, 128 KB)
    uint32_t boardM1Size = 0;
    const uint8_t *adpcmA = nullptr;   // the V ROMs
    uint32_t adpcmASize = 0;
    const uint8_t *adpcmB = nullptr;
    uint32_t adpcmBSize = 0;

    // The sound made: one channel (the two mixed), 16 bits, at the YM2610's own rate
    std::vector<int16_t> out;          // (stereo: left, right, left, ...)
    static constexpr int kChannels = 2;
    static constexpr uint32_t kSampleRate = 8000000 / 144; // (55,555 a second)
    // While set the chip's samples are not made (run-ahead's frames)
    bool held = false;

    // The 68000's clock cycles in one of the Z80's
    static constexpr unsigned kCpuCyclesPerCycle = 3;
    void Reset(uint64_t cpuCycles, bool powerOn = false);
    // Up to this 68000 time
    void RunTo(uint64_t cpuCycles);
    // The 68000's command (the Z80 brought up to the 68000's time first: the board does that).
    // When a custom soundtrack replaces `origValue` with `value`, Out(0x0C) translates the Z80's reply back so the
    // 68000 sees the exact handshake it expected.
    void Command(uint8_t value, int origValue = -1);
    // The answer as a 68000 read at `cpuCycles` sees it: the Z80's write lands as its I/O cycle ends
    uint8_t Answer(uint64_t cpuCycles) const {
        return cpuCycles >= m_answerAt ? m_l.answer : m_l.oldAnswer;
    }
    // Which ROM the Z80 has at 0000-F7FF: the board's (REG_BRDFIX) or the cartridge's (REG_CRTFIX)
    void UseBoardRom(bool board);
    bool BoardRom() const {
        return m_l.board != 0;
    }
    // The translated code that matches what the Z80 sees now taken up (runtime/native_z80.h: after the ROMs are given,
    // which Reset does)
    void CodeMapped();

    void Serialize(Archive &ar);
    template <typename Mix>
    void Hash(Mix &&mix) const {
        mix(m_ram, sizeof m_ram);
        mix(&z80.pc, sizeof z80.pc);
        mix(z80.r, sizeof z80.r);
        mix(&z80.cycles, sizeof z80.cycles);
        mix(&m_l, sizeof m_l);
    }
    // The Z80's view of memory now (the translator's image)
    void Image(std::vector<uint8_t> &image);

    uint64_t commands = 0, ymWrites = 0;

    // Z80Bus
    uint8_t Read(uint16_t address) override;
    uint8_t Peek(uint16_t address) override {
        return Read(address);
    }
    void Write(uint16_t address, uint8_t value) override;
    uint8_t In(uint16_t port) override;
    void Out(uint16_t port, uint8_t value) override;

private:
    struct Chip;
    std::unique_ptr<Chip> m;
    uint8_t m_ram[0x800] = {};
    struct Latches {
        uint8_t command = 0, answer = 0;
        uint8_t pending = 0;    // a command not yet read (the NMI line up while enabled)
        uint8_t nmiEnabled = 0;
        uint8_t board = 1;      // the board's SM1 in place of M1
        uint8_t bank[4] = {0x1E, 0x0E, 0x06, 0x02}; // (F000, E000, C000, 8000: linear at reset)
        uint8_t oldAnswer = 0;  // (until m_answerAt)
        uint8_t nmiUp = 0;
        uint8_t sentCommand = 0;
        uint8_t origCommand = 0;
        uint8_t pad[3] = {};
    } m_l;
    uint64_t m_answerAt = 0;
    void UpdateNmi();
};

} // namespace neogecomp
