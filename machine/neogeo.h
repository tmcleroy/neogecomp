// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// The Neo Geo MVS: a 68000 at 12 MHz with 64 KB of work RAM, the video of machine/neogeo_video.h, the sound side of
// machine/neogeo_sound.h, the MVS BIOS (run as it is: the player's own, from MAME's neogeo set), 64 KB of battery RAM
// that the BIOS keeps its settings, the credits and the games' high scores in, and the uPD4990A clock.
//
//   000000  the cartridge's program (the first MB; the BIOS's vectors at 0-7F until the system swaps them out)
//   100000  work RAM (64 KB, mirrored to 1FFFFF)     200000  the program's other banks (a write at 2FFFF0 picks one)
//   300000  player 1 (high byte), the board's DIP switches (low)        300001 written: the watchdog
//   300080  the test switch                         320000  the sound driver's answer (high), the coins, the clock (low)
//   340000  player 2                                380000  the starts and selects, the system's kind
//   380001+ the outputs (the clock's lines at 380051, coin counters)  3A0000  the system latches
//   3C0000  the video's registers                   400000  the palette
//   C00000  the BIOS (128 KB)                       D00000  battery RAM (64 KB)
//
// The map, the latches, the interrupts and the watchdog are as MAME's src/mame/snk/neogeo.cpp describes them
// (BSD-3-Clause); the frame's timing and the raster timer as vornoff's Neo Geo Launcher measured them (MIT). See
// THIRD_PARTY_NOTICES.md.
#pragma once

#include "inputs.h"
#include "m68k.h"
#include "neogeo_sound.h"
#include "soundtrack.h"
#include "neogeo_video.h"
#include "upd4990a.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace neogecomp {

class Archive;

class NeoGeo : public M68KBus {
public:
    NeoGeo();

    M68K cpu;
    NeoVideo video;
    NeoSound sound;
    Upd4990a rtc;

    // The set's (loaded by runtime/romset.cpp; big-endian as the 68000 sees it)
    std::vector<uint8_t> program; // all of the cartridge's P ROMs, the first MB at 000000
    std::vector<uint8_t> bios;    // the active BIOS (128 KB: MVS or AES)
    std::vector<uint8_t> mvsBios; // the MVS BIOS (128 KB, sp-s2.sp1)
    std::vector<uint8_t> aesBios; // optional AES home console BIOS (128 KB: neo-epo.bin, neo-po.bin or aes.rom)
    std::vector<uint8_t> sprites, fix, boardFix, m1, boardM1, adpcmA, adpcmB;
    std::string setName;
    // System mode: false = MVS (arcade, default), true = AES (home console, requires an AES BIOS in neogeo.zip)
    bool aes = false;
    bool HasAesBios() const {
        return !aesBios.empty();
    }
    void SelectBios();

    std::vector<uint8_t> ram;     // 64 KB
    std::vector<uint8_t> backup;  // 64 KB of battery RAM (kept in the saves folder)
    bool backupChanged = false;

    // A cartridge's protection or banking that is not the plain one (machine/neogeo_cart.cpp; none: plain)
    enum class Cart : uint8_t { Plain, Sma, Kof98 };
    Cart cart = Cart::Plain;
    // (KOF '98's: the program's words at 000100 and 000102 as its ROM has them, which its overlay covers; neogeo_cart.cpp)
    uint16_t overlaidRom[2] = {};
    bool overlayOff = false; // (as the MiSTer core, which has no overlay: neogecomp-headless --no-overlay)
    // The cartridge's PWAIT: the clock cycles NEO-C1 holds the 68000 for each word read or written in 200000-2FFFFF
    // (game.cfg's `port_wait`, as the MiSTer core's romsets.xml has it: KOF '97 1, most 0)
    uint8_t portWait = 0;
    static uint32_t PortWait(const void *board, uint32_t address, uint64_t, bool) {
        return (address >> 20) == 0x2 ? static_cast<const NeoGeo *>(board)->portWait : 0u;
    }

    M68K::Mode mode = M68K::Mode::Interpreter;

    // After the set is loaded: power on
    void Reset();

    // What is held, active high. Each player: bit 0 up, 1 down, 2 left, 3 right, 4 A, 5 B, 6 C, 7 D (as REG_P1CNT
    // has them, inverted). `system`: machine/inputs.h's kSys bits (and the two Select buttons below)
    uint32_t inputs[2] = {0, 0};
    enum : uint32_t {
        kStart1 = kSysStart1, kStart2 = kSysStart2, kCoin1 = kSysCoin1, kCoin2 = kSysCoin2, kService = kSysService, kTest = kSysTest,
        kSelect1 = 1u << 9, kSelect2 = 1u << 10,
    };
    uint32_t system = 0;
    // Switches a game's feature holds for the player (free play's Start), read with `system`; and words a game's
    // features keep with the board's state (kept and put back with it, as run-ahead and rewind need)
    uint32_t systemHeld = 0;
    uint32_t featureWords[64] = {};
    // The board's DIP switches, as the switch bank reads (active low: 0xFF all off). Bit 6 low: free play
    uint8_t dips = 0xFF;
    // Called when the game (or the BIOS) reads the players' ports (the frontend polls the host's devices then)
    void (*onInputRead)(void *context) = nullptr;
    // After the controls are read (by onInputRead, or as they are): a game's tools change what the game sees (the
    // training dummy's controls), runtime/fight.cpp
    void (*afterInputRead)(NeoGeo &board) = nullptr;
    void *onInputReadContext = nullptr;

    // One frame of the board's time: 264 lines of 768 68000 cycles at 12 MHz (59.1856 Hz, the MVS's 24 MHz crystal),
    // from the start of the top border; the vertical blank's interrupt at line 240
    void RunFrame();
    static constexpr uint64_t kCpuHz = 12000000;
    static constexpr uint64_t kLineCycles = 768;
    static constexpr uint64_t kFrameCycles = kLineCycles * NeoVideo::kLines;
    static constexpr double kFramesPerSecond = static_cast<double>(kCpuHz) / static_cast<double>(kFrameCycles);
    static constexpr uint64_t kFrameNanoseconds = 16896000; // (202,752 cycles at 12 MHz)
    // The 68000's speed relative to the board's 12 MHz (1: arcade perfect; kOverclock: the Slowdown feature's "None
    // (overclocked)", eliminating slowdown while video, sound, raster timer and clock stay at the board's 12 MHz rate)
    static constexpr int kOverclock = 4;
    int cpuSpeed = 1;
    void SetCpuSpeed(int speed) {
        cpuSpeed = speed > 1 ? speed : 1;
        cpu.accessWait = (cpuSpeed == 1 && portWait) ? &NeoGeo::PortWait : nullptr;
    }
    // The watchdog (NEO-B1, as the MiSTer core has it): it counts BNKB's rises, at line 16, unless written; 8 unfed rises
    // hold the 68000 in reset, 8 more let it go (the board sim's KOF '97 first boot: the port 8 frames behind it, the
    // power-on reset's, before and after)
    static constexpr int kWatchdogLine = 16;
    // The 68000 and the interrupt lines, as on the MiSTer core (fx68k; measured with its whole-board simulation
    // in Verilator, the port's bus cycles against the board's, each starting a quarter cycle before the board's
    // address strobe): a level is taken after the first instruction whose last prefetch begins kIrqDelay cycles after
    // the lines go up, or later (the level sampled twice on the CPU's clock, then looked at as the next instruction's
    // first word goes into IR); and the acknowledge ends at once (the board's DTACK, not VPA's E clock wait),
    // kInterruptTime cycles from the instruction's end to the handler's first. The 68000 reads its vectors and starts
    // kResetCycles after the reset is let go
    static constexpr unsigned kIrqDelay = 4; // (as fx68k has it: M68K::irqSync)
    static constexpr uint32_t kInterruptTime = 44;
    static constexpr uint64_t kResetCycles = 41;
    static constexpr int kPowerOnLines = 255;
    static constexpr uint64_t kPowerOnCycles = 16;
    // (where the power-on reset is let go, in the port's time: line kWatchdogLine of the stretched frame before the
    // port's first)
    static constexpr uint64_t kPowerOnRelease = static_cast<uint64_t>(kWatchdogLine) * 768 -
                                                (static_cast<uint64_t>(kWatchdogLine + kPowerOnLines - 264) * 768 + kPowerOnCycles);
    // The calendar chip counts the 68000's clock from the power-on reset's release (the board sim's uPD4990)
    static uint64_t RtcTime(uint64_t t) {
        return t - kPowerOnRelease;
    }
    // A read takes its data this many cycles after its bus cycle begins (fx68k: the data latched at S6)
    static constexpr uint64_t kReadSample = 3;
    uint64_t frame = 0;
    // The picture on show: 320 x 224, 32 bits a pixel, red in the low byte
    void Picture(uint32_t *out) const {
        std::memcpy(out, m_picture.data(), m_picture.size() * 4);
    }
    const std::vector<uint32_t> &PictureData() const {
        return m_picture;
    }
    bool noPicture = false;
    // Frames the game gave the video something new in (always: the Neo Geo's picture is made every frame)
    uint32_t pictures = 0;
    // True on a frame where the 68000 was still busy (not waiting for vertical blank) when vertical blank arrived:
    // the game slowed down on this frame (used by Speed readout and Speed graph to show 0-100% game speed)
    bool frameLate = false;

    // The game's music from the player's files (machine/soundtrack.h): sees the game's sound commands
    Soundtrack soundtrack;
    // Online play leaves the sound side out of StateHash() so each player's custom soundtrack never desyncs
    bool hashSound = true;

    uint64_t StateHash() const;
    uint64_t StateHashPart(uint32_t part, uint32_t parts) const;
    void Serialize(Archive &ar);
    void Redraw();
    // Run-ahead and online play's rollback: the board kept and put back (`which`: one of two moments kept at once)
    void KeepNow(bool exact = false, int which = 0);
    void PutBack(int which = 0);
    struct Aside {
        std::vector<uint8_t> state;
        std::vector<uint32_t> picture;
    };
    void SetAside(Aside &to);
    void Trade(Aside &with, bool hold);
    std::vector<int16_t> &SoundOut() {
        return sound.out;
    }

    // M68KBus
    uint8_t Read8(uint32_t address) override;
    uint16_t Read16(uint32_t address) override;
    void Write8(uint32_t address, uint8_t value) override;
    void Write16(uint32_t address, uint16_t value) override;
    uint16_t Fetch16(uint32_t address) override;
    bool IsMemory(uint32_t address) const override {
        const uint32_t a = address & 0xFFFFFF;
        return a < 0x300000 || (a >= 0x400000 && a < 0x800000) || a >= 0xC00000;
    }

    // The machine's own state (what a save state keeps beside the chips and the memories)
    struct Latches {
        uint32_t bankBase = 0x100000; // the program's offset seen at 200000
        uint8_t cartVectors = 0;      // REG_SWPROM: the cartridge's vectors at 0 (else the BIOS's)
        uint8_t backupUnlocked = 0;   // REG_SRAMUNLOCK
        uint8_t irq3 = 1;             // the power-on interrupt (level 3), until acknowledged
        uint8_t vblankIrq = 0, timerIrq = 0;
        uint8_t cardBank = 0, outputs = 0, pad = 0;
        uint64_t watchdogFed = 0;     // the 68000's time when the watchdog was last written
        uint64_t lineStart = 0;       // the 68000's time this line began
        uint64_t frameStart = 0;
        uint32_t resets = 0;          // (the watchdog's)
        uint32_t smaRandom = 0x2345;  // (SMA cartridges: their random number generator, neogeo_cart.cpp)
        uint8_t watchdogEdges = 0;    // NEO-B1's watchdog: BNKB rises (line 16) since it was last written
        uint8_t resetHeld = 0;        // its reset held: the 68000 stopped until the 16th rise
        uint8_t overlay = 0;          // (KOF '98's cartridge: what 000100-000103 read, neogeo_cart.cpp: 0 the ROM's)
        // This frame's vertical blank (its interrupt's lines, from the frame's start) and length: other than usual in a
        // frame the reset is let go in, where the LSPC2 starts its line count again (Reset, SoftReset)
        uint8_t blankPending = 1;
        uint32_t blankAt = static_cast<uint32_t>(NeoVideo::kBlankLine) * 768;
        uint32_t frameLength = 768 * NeoVideo::kLines;
    } l;

private:
    std::vector<uint32_t> m_picture;
    std::vector<uint8_t> m_kept[2], m_traded;
    // The 68000's own cycle origin for the current frame and line (equals l.frameStart / l.lineStart at cpuSpeed == 1;
    // advances by cpuSpeed * board cycles when overclocked so sound, video, raster timer and RTC stay at 12 MHz)
    uint64_t m_cpuFrameStart = 0, m_cpuLineStart = 0;
    int m_activeCpuSpeed = 1;
    // CPU state sampled at the end of line 238, compared at the end of line 239 (just before VBlank) to detect whether
    // the 68000 is idling in a VBlank wait loop or still busy (slowdown)
    uint32_t m_preBlankPc = 0;
    uint32_t m_preBlankD[8] = {}, m_preBlankA[8] = {};
    void UpdateIrq();
    void UpdateIrq(uint64_t at);
    uint64_t BoardTime(uint64_t cpuAt) const {
        if (m_activeCpuSpeed <= 1 && m_cpuLineStart == l.lineStart) {
            return cpuAt;
        }
        const int64_t diff = static_cast<int64_t>(cpuAt) - static_cast<int64_t>(m_cpuLineStart);
        return static_cast<uint64_t>(static_cast<int64_t>(l.lineStart) + diff / m_activeCpuSpeed);
    }
    int Pixel(uint64_t at) const {
        if (m_activeCpuSpeed <= 1 && m_cpuLineStart == l.lineStart) {
            return static_cast<int>((at - l.lineStart) / 2);
        }
        const int64_t diff = static_cast<int64_t>(at) - static_cast<int64_t>(m_cpuLineStart);
        return static_cast<int>((diff / m_activeCpuSpeed) / 2);
    }
    void RunLine(int line);
    void SoftReset();
    void LspcRestart(uint64_t release);
    void SystemLatch(uint32_t address);
    void IoControl(uint32_t address, uint8_t value);
    uint8_t ReadByte(uint32_t address);
    void InputsRead() {
        if (onInputRead) {
            onInputRead(onInputReadContext);
        }
        if (afterInputRead) {
            afterInputRead(*this);
        }
    }
    uint16_t ReadWord(uint32_t address);
    // (machine/neogeo_cart.cpp: SMA cartridges' reads and writes at 2xxxxx, KOF '98's writes; false: not theirs)
    bool CartRead(uint32_t address, uint16_t &value);
    bool CartWrite(uint32_t address, uint16_t value);
    // (KOF '98's overlay put into the program's words at 000100, which translated code reads directly)
    void CartOverlay();

public:
    // (machine/neogeo_cart.cpp: decrypts a cartridge's ROMs at load: "" plain, "cmc42", "garou", "kof98", "matrim", "kof2002";
    // spriteCheck: game.cfg's sprite_check, the CRC-32 of a slice of the decrypted sprites by which the sprite key is
    // found. False: not known, or no key found)
    bool Protect(const std::string &kind, const std::string &spriteCheck = "");
};

} // namespace neogecomp
