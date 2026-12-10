// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp; from cps2recomp: https://github.com/tmcleroy/cps2recomp
//
// A Zilog Z80: on the Neo Geo the sound CPU, running the cartridge's sound driver (its M1 ROM, banked by the board)
// or the board's own (SM1), with the YM2610 and the 68000's latches on its I/O ports (machine/neogeo_sound.h). The
// core knows nothing of the board: memory and ports are the Z80Bus's.
//
// An interpreter: Step runs one instruction (or takes the interrupt) and says how many clock cycles it took.
// The undocumented halves of IX and IY and the undocumented flag bits are there; the undocumented block
// I/O flags are not.
#pragma once

#include <cstdint>
#include <vector>

namespace neogecomp {

class Archive;

struct Z80Bus {
    virtual ~Z80Bus() = default;
    virtual uint8_t Read(uint16_t address) = 0;
    // An opcode's read (the M1 cycle: an instruction's first byte, and the one after a prefix): the same as any
    // other read but on a board whose Z80 deciphers its opcodes another way (Kabuki)
    virtual uint8_t ReadOpcode(uint16_t address) {
        return Read(address);
    }
    virtual void Write(uint16_t address, uint8_t value) = 0;
    // What a read would give, with no side effects (for checking translated code against what is mapped)
    virtual uint8_t Peek(uint16_t address) {
        return Read(address);
    }
    virtual uint8_t In(uint16_t port) {
        return 0xFF;
    }
    virtual void Out(uint16_t port, uint8_t value) {}
    // For the check of translated code, which runs a block twice: a write that changes what reads give
    // afterwards (a ROM bank register) has to take effect in the trial run too, and be put back after it
    virtual bool ChangesMapping(uint16_t address) {
        return false;
    }
    virtual uint32_t Mapping() {
        return 0;
    }
    virtual void SetMapping(uint32_t mapping) {}
};

class Z80;
// A translated routine of the sound driver (runtime/native_z80.h)
using Z80Fn = void (*)(Z80 &);

class Z80 {
public:
    explicit Z80(Z80Bus &bus)
        : bus(bus) {}

    void Reset();
    // The interrupt line; held until the CPU takes the interrupt
    // In mode 2 the vector is the low byte of the table address the device puts on the bus
    void RaiseInterrupt(uint8_t vector = 0xFF) {
        m_interrupt = true;
        m_vector = vector;
    }
    void ClearInterrupt() {
        m_interrupt = false;
    }
    // ... or a level one: taken whenever it is up and interrupts are on, until the device drops it
    void SetInterruptLine(bool up) {
        m_interrupt = up;
        m_level = true;
    }
    // The non-maskable interrupt (an edge): taken before the next instruction, to 0066h
    void Nmi() {
        m_nmi = true;
    }
    // One instruction or interrupt; the clock cycles it took (not added to `cycles`)
    unsigned Step();
    // Runs until `cycles` reaches `until` (a little past it: to the end of the instruction)
    void Run(uint64_t until);
    // How Run goes about it: the interpreter, or the driver's translated code where the Z80 sees the bytes it was made
    // from (runtime/recomp_z80.cpp: `codeAt`) and the interpreter for the rest. Both do the same thing
    // cycle for cycle: translated code looks at the time after each instruction, and leaves for the run loop
    // (which takes interrupts) after each instruction that can change whether one is taken (EI, the returns, IN
    // and OUT, HALT)
    enum class Mode { Interpreter, Native };
    void Run(uint64_t until, Mode mode);
    // For translated code: the instruction at `address` done by the interpreter (the rare ones)
    void Interpret(uint16_t address);
    // Called when the CPU takes the interrupt (mode 2): the vector, and the device can drop its line
    uint8_t (*acknowledge)(void *) = nullptr;
    void *acknowledgeContext = nullptr;
    void Serialize(Archive &ar);

    // Registers: b c d e h l (unused) a, in the order of the instruction encoding
    uint8_t r[8] = {};
    uint8_t f = 0;
    uint8_t r2[8] = {}; // the alternate set
    uint8_t f2 = 0;
    uint16_t ix = 0, iy = 0, sp = 0, pc = 0;
    uint8_t i = 0, refresh = 0;
    bool iff1 = false, iff2 = false, halted = false;
    uint8_t mode = 0;

    uint64_t cycles = 0; // clock cycles since reset
    // Where in the instruction running its I/O cycle begins, in cycles from its start (OUT (n),A: 7: the board
    // takes the write some way into that cycle: NeoSound::Out)
    unsigned ioAt = 0;
    Z80Bus &bus;
    uint64_t budget = 0; // translated code leaves after the first instruction that takes `cycles` to this
    unsigned depth = 0;  // of translated routines calling one another on the host's stack
    // Translated code in use (runtime/recomp_z80.cpp): by address, the routine a block starting there is in, of the
    // pieces whose bytes the Z80 sees now (empty: no translated code); and how many of each piece's bytes differ
    std::vector<Z80Fn> codeAt;
    std::vector<uint32_t> pieceDiffers;
    // Addresses reached in ways the translator cannot follow, kept when recording is on: each with the board's
    // `mapTag` (which program it had mapped then) in the bits above the address
    bool recording = false;
    uint16_t mapTag = 0;
    std::vector<uint32_t> newEntries;
    uint64_t interpretedCycles = 0, nativeCycles = 0, haltedCycles = 0; // (for the tools)

    // --- what instructions are made of, shared by the interpreter and translated code ---

    uint8_t Rd(uint16_t address);
    void Wr(uint16_t address, uint8_t value);
    uint16_t Read16(uint16_t address);
    void Write16(uint16_t address, uint16_t value);
    void Push(uint16_t value);
    uint16_t Pop();
    uint16_t BC() const {
        return static_cast<uint16_t>((r[0] << 8) | r[1]);
    }
    uint16_t DE() const {
        return static_cast<uint16_t>((r[2] << 8) | r[3]);
    }
    uint16_t HL() const {
        return static_cast<uint16_t>((r[4] << 8) | r[5]);
    }
    uint16_t AF() const {
        return static_cast<uint16_t>((r[7] << 8) | f);
    }
    void SetBC(uint16_t v) {
        r[0] = v >> 8;
        r[1] = static_cast<uint8_t>(v);
    }
    void SetDE(uint16_t v) {
        r[2] = v >> 8;
        r[3] = static_cast<uint8_t>(v);
    }
    void SetHL(uint16_t v) {
        r[4] = v >> 8;
        r[5] = static_cast<uint8_t>(v);
    }
    void SetAF(uint16_t v) {
        r[7] = v >> 8;
        f = static_cast<uint8_t>(v);
    }
    // With an index prefix (1: IX, 2: IY) the HL of an instruction is that register
    uint16_t Index(unsigned prefix) const {
        return prefix == 0 ? HL() : prefix == 1 ? ix : iy;
    }
    void SetIndex(unsigned prefix, uint16_t v) {
        if (prefix == 0) {
            SetHL(v);
        } else if (prefix == 1) {
            ix = v;
        } else {
            iy = v;
        }
    }
    uint8_t Reg(unsigned n, unsigned prefix) const;
    void SetReg(unsigned n, unsigned prefix, uint8_t v);
    uint16_t Pair(unsigned n, unsigned prefix) const; // bc de hl sp
    void SetPair(unsigned n, unsigned prefix, uint16_t v);
    bool Condition(unsigned cc) const;
    void Alu(unsigned op, uint8_t value); // add adc sub sbc and xor or cp, on A
    uint8_t Inc(uint8_t v);
    uint8_t Dec(uint8_t v);
    uint8_t Rotate(unsigned op, uint8_t v); // rlc rrc rl rr sla sra sll srl
    void Add16(unsigned prefix, uint16_t value);
    void AdcHL(uint16_t value);
    void SbcHL(uint16_t value);
    void RotateA(unsigned op); // rlca rrca rla rra
    void Daa();
    void Cpl();
    void Scf();
    void Ccf();
    void Bit(unsigned bit, uint8_t value, uint8_t undocumented);
    void Neg();
    void LoadAFromIR(uint8_t value); // ld a,i / ld a,r
    void Rrd();
    void Rld();
    // One step of ldi/ldd (step 1 / -1), cpi/cpd; true if a repeating one (ldir, cpir...) goes round again
    bool BlockLoad(int step, bool repeat);
    bool BlockCompare(int step, bool repeat);
    void ExchangeAF();
    void Exx();
    void EnableInterrupts() {
        iff1 = iff2 = true;
        m_afterEI = true;
    }

private:
    bool m_interrupt = false, m_level = false, m_nmi = false;
    uint8_t m_vector = 0xFF;
    bool m_afterEI = false; // (interrupts are taken one instruction after EI)
    unsigned m_cycles = 0;
    bool m_jumped = false; // the instruction went somewhere the translator cannot follow
    void Record(uint16_t address);
    // Halted, the Z80 does nothing until an interrupt is taken; and no interrupt can come up while it runs (the board
    // raises them between runs). So a halt with none waiting lasts to the run's end: in steps of 4 cycles, as Step
    // takes it, all at once
    bool HaltEnds() const {
        return m_nmi || (m_interrupt && iff1);
    }
    void SkipHalt(uint64_t until) {
        const uint64_t steps = (until - cycles + 3) / 4;
        cycles += 4 * steps;
        haltedCycles += 4 * steps;
        m_afterEI = false;
    }

    uint8_t Fetch();
    uint8_t FetchOpcode();
    uint16_t Fetch16();
    uint16_t Operand(unsigned prefix); // the address of (HL), or of (IX+d) / (IY+d)
    unsigned TakeInterrupt();
    void Execute(uint8_t op, unsigned prefix);
    void ExecuteCB(unsigned prefix);
    void ExecuteED();
};

} // namespace neogecomp
