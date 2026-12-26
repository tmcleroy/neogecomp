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
//   800000  the memory card (AES, odd bytes)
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
    // The program's offset an SMA board shows at 200000 once `select` is written to its bank register
    uint32_t SmaBank(uint16_t select) const;
    // Every offset the cartridge's board can show there (found as it is first asked for; no part of the board's state)
    const std::vector<uint32_t> &ProgramBanks() const;
    mutable std::vector<uint32_t> banks;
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
    // The country the BIOS says it is for, which the games take their title, language and rules from (its byte 401, at C00401;
    // the BIOS keeps it at 10FD83): the BIOS's own (sp-s2.sp1's and neo-epo.bin's: Europe), or that byte changed to another's,
    // as the BIOSes made for each country differ there. Part of the board's state; put in at Reset
    enum class Region : uint8_t { Bios, Japan, Usa, Europe };
    Region region = Region::Bios;
    Region BiosRegion() const; // (the MVS BIOS's own country, as its file has it)
    // How many frames later than on the BIOS's own (Europe's) board a game starts: the BIOS shows Japan's and the USA's boards
    // a warning after its own logo, unless the cartridge shows its own (its byte 114)
    uint64_t WarningFrames() const;
    void SelectBios();
    void UseTranslatedCode();

    std::vector<uint8_t> ram;     // 64 KB
    std::vector<uint8_t> backup;  // 64 KB of battery RAM (kept in the saves folder)
    bool backupChanged = false;
    // The home console's memory card (AES only; 2 KB, on the bus's low byte at 800000-BFFFFF, always in its slot and
    // never write-protected): the games' own saves, kept in the saves folder. An MVS here has its slot empty
    static constexpr size_t kCardSize = 0x800;
    std::vector<uint8_t> card;
    bool cardChanged = false;

    // A cartridge's protection or banking that is not the plain one (machine/neogeo_cart.cpp; none: plain)
    enum class Cart : uint8_t { Plain, Sma, Kof98, Pvc, Mslugx, Ct0, Brezza };
    Cart cart = Cart::Plain;
    // (an SMA cartridge's: which game's chip it is, for its registers' places and its bank table, neogeo_cart.cpp)
    enum class Sma : uint8_t { Garou, Kof99, Kof2000, Mslug3 };
    Sma sma = Sma::Garou;
    // (KOF '98's: the program's words at 000100 and 000102 as its ROM has them, which its overlay covers; neogeo_cart.cpp)
    uint16_t overlaidRom[2] = {};
    // (The King of Fighters 2004 Ultra Plus's: its board shows the byte last written to 2FFFF3 in the program at 058197, and
    // the game writes one and reads it there, over and over: it stops itself if the two differ; neogeo_cart.cpp)
    static constexpr uint32_t kPvcByte = 0x058197;
    bool pvcByte = false;
    bool overlayOff = false; // (as the MiSTer core, which has no overlay: neogecomp-headless --no-overlay)
    // The cartridge's PWAIT: the clock cycles NEO-C1 holds the 68000 for each word read or written in 200000-2FFFFF
    // (game.cfg's `port_wait`, as the MiSTer core's romsets.xml has it: KOF '97 1, most 0)
    uint8_t portWait = 0;
    // Its ROMWAIT: the same for each word read in 000000-0FFFFF, instructions and data (`rom_wait`: KOF '94 1, most 0)
    uint8_t romWait = 0;
    static uint32_t CartWait(const void *board, uint32_t address, uint64_t, bool) {
        const NeoGeo &b = *static_cast<const NeoGeo *>(board);
        if ((address >> 20) == 0x2) {
            return b.portWait;
        }
        if (b.aes && (address >> 22) == 0x2) {
            return 1; // (the memory card's: NEO-C1 holds the 68000 for it as for a slow ROM)
        }
        // (the vectors are the BIOS's, which has no wait, until the system swaps the cartridge's in)
        return (address >> 20) == 0 && (address >= 0x80 || b.l.cartVectors) ? b.romWait : 0u;
    }
    // The 68000 told of the cartridge's waits (none when overclocked)
    void SetWaits() {
        const bool waits = cpuSpeed == 1;
        cpu.accessWait = waits && (portWait || romWait || aes) ? &NeoGeo::CartWait : nullptr;
        cpu.accessWaitBoard = this;
        cpu.romWait = waits ? romWait : 0;
        cpu.portFetchWait = waits ? portWait : 0;
        // (translated code reads the program directly from romLow up: with a wait on it, through the board)
        cpu.romLow = cpu.romWait ? cpu.romSize : cpu.romSize > 0x80 ? 0x80 : 0;
    }

    M68K::Mode mode = M68K::Mode::Interpreter;

    // After the set is loaded: power on
    void Reset();

    // What is held, active high. Each player: bit 0 up, 1 down, 2 left, 3 right, 4 A, 5 B, 6 C, 7 D (as REG_P1CNT
    // has them, inverted). `system`: machine/inputs.h's kSys bits (and the two Select buttons below)
    // With a trackball: bits 16-23 and 24-31 of inputs[0] also turn it, so far right and down this frame (signed)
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
    // A trackball in place of the first stick (game.cfg's `trackball`; The Irritating Maze): two 8-bit counters, right and
    // down counting up, read inverted at 300000, the one bit 0 of 380001 selects. Its buttons are on the second port
    bool trackball = false;
    struct Ball {
        uint8_t count[2] = {0, 0}; // across, down
        uint8_t held = 0;          // for how many frames the stick has been held (as far as it matters), when a stick turns it
        uint8_t pad = 0;
        uint32_t turned = 0;       // the frame it last turned in: once a frame, as the controls are read
    } ball;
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
    // The 68000's speed relative to the board's 12 MHz (1: arcade perfect; more, the Slowdown feature's 2, 4 and 8: no
    // slowdown, while video, sound, raster timer and clock stay at the board's 12 MHz rate).
    // A program that has left the watchdog alone since before this frame runs at the board's speed whatever is chosen:
    // ten of the games (KOF '98 among them) look for a copied board at their first power on by counting to 200,000 with
    // the watchdog unfed, some 18 frames on the board, which resets it long before the end. At 4x the count ended first,
    // the game noted a copy in the battery RAM (kCopyNote) and showed its warning at every start from then on. From
    // the board's own state only, so that a state put back or a match online goes the same way
    int cpuSpeed = 1; // (this frame's)
    void SetCpuSpeed(int speed) {
        m_chosenSpeed = speed > 1 ? speed : 1;
        ApplySpeed();
    }
    // A copy noted that way (by a version before this was so) taken out of the battery RAM, where a board that passed
    // has 0. True if there was one
    static constexpr uint32_t kCopyNote = 0x100; // (D00100, the word)
    bool ClearCopyNote();
    // The watchdog (NEO-B1, as the MiSTer core has it): it counts BNKB's rises, at line 16, unless written; 8 unfed rises
    // hold the 68000 in reset, 8 more let it go (the board sim's KOF '97 first boot: the port 8 frames behind it, the
    // power-on reset's, before and after)
    static constexpr int kWatchdogLine = 16;
    static constexpr int kRedrawSlot = 4; // (m_kept: One frame less's look at the next frame, RedrawAhead)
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
    bool guest = false; // (another game's, run beside the program's for its stage: runtime/guest.h)
    // One frame less (Input latency): the next frame's picture shown a frame sooner (RedrawAhead), without changing
    // any board state (CPU, RAM, VRAM, audio).
    bool oneFrameLess = false;
    // ... a frame has run and its picture is still owed: made (RedrawAhead) only for a frame that is shown, not for the
    // frames run unseen, nor run-ahead's frames before the one it shows. Cleared by the next frame or a state put back
    bool aheadPending = false;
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
    void RedrawAhead();
    // Run-ahead and online play's rollback: the board kept and put back (`which`: one of two moments kept at once)
    void KeepNow(bool exact = false, int which = 0);
    void PutBack(int which = 0);
    static constexpr int kViewerSlot = 5; // (the model viewer's: the select screen it chooses a character from)
    bool HasKept(int which) const { return !m_kept[which].empty(); }
    struct Aside {
        std::vector<uint8_t> state;
        std::vector<uint32_t> picture, widePicture;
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
        if (pvcByte && a == kPvcByte) {
            return false; // (the bank register's own byte, seen in the program)
        }
        return a < 0x300000 || (a >= 0x400000 && a < 0x800000) || a >= 0xC00000;
    }

    bool SameChip(uint32_t written, uint32_t read) const override {
        return (pvcByte && (read & 0xFFFFFF) == kPvcByte && (written & 0xFFFFF0) == 0x2FFFF0) || M68KBus::SameChip(written, read);
    }

    // The machine's own state (what a save state keeps beside the chips and the memories)
    struct Latches {
        uint32_t bankBase = 0x100000; // the program's offset seen at 200000
        uint8_t cartVectors = 0;      // REG_SWPROM: the cartridge's vectors at 0 (else the BIOS's)
        uint8_t backupUnlocked = 0;   // REG_SRAMUNLOCK
        uint8_t irq3 = 1;             // the power-on interrupt (level 3), until acknowledged
        uint8_t vblankIrq = 0, timerIrq = 0;
        uint8_t cardBank = 0, outputs = 0;
        uint8_t select = 0; // (380001, the controller select: which of a trackball's counters is read)
        // The memory card's lock (REG_CRDLOCK1, REG_CRDUNLOCK2): written only with 0 and 1 here. (Placed after the ones
        // above, where the structure had two bytes unused: the save states made before them still read)
        uint8_t cardLocked = 0, cardUnlocked = 0;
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

    // A NEO-PVC's own state (neogeo_cart.cpp; kept in a save state only with such a cartridge, so that the other games'
    // states are as they were): its 8 KB of RAM at 2FE000, the colour it last took apart, the one it last put together
    struct Pvc {
        uint8_t ram[0x2000];
        uint16_t greenBlue, shadowRed, packed;
    } pvc{};
    // Metal Slug X's protection chip (its PROGEOP board's PLD at 2FFFE0-2FFFEF, neogeo_cart.cpp; kept in a save state only
    // with that cartridge): the command the game has written, and the chip's own count of the bits it has given
    struct Mslugx {
        uint16_t command, counter;
    } mslugx{};
    // The PRO-CT0 security chip's register (Fatal Fury 2's and Super Sidekicks' cartridge: the sprite shifter ZMC2 reused, written
    // by the 68000 and read back; neogeo_cart.cpp Ct0Write and Ct0Byte; kept in a save state only with that cartridge)
    struct Ct0 {
        uint32_t shift;
    } ct0{};
    // BrezzaSoft's cartridge (V-Liner, Jockey Grand Prix): 8 KB of battery-backed RAM at 200000 (kept after the board's own
    // in `backup`) and two ports for switches of its own, 280000 and 2C0000: what they read, as the game says (null: the
    // second player's controls, and 0)
    static constexpr uint32_t kBrezzaRam = 0x2000;
    uint16_t (*cartPort)(NeoGeo &board, int which) = nullptr;
    // (the coin slots are wired to the cartridge's port, not the board: V-Liner)
    bool cartCoins = false;
    bool ct0InWord = false; // (a word write is being made as its low byte's: the chip has had it already)

private:
    std::vector<uint32_t> m_picture;
    std::vector<uint8_t> m_kept[6], m_traded;
    // The 68000's own cycle origin for the current frame and line (equals l.frameStart / l.lineStart at cpuSpeed == 1;
    // advances by cpuSpeed * board cycles when overclocked so sound, video, raster timer and RTC stay at 12 MHz)
    uint64_t m_cpuFrameStart = 0, m_cpuLineStart = 0;
    int m_activeCpuSpeed = 1;
    int m_chosenSpeed = 1; // (SetCpuSpeed's)
    void ApplySpeed() {
        const int speed = l.watchdogEdges ? 1 : m_chosenSpeed;
        if (speed != cpuSpeed) {
            cpuSpeed = speed;
            SetWaits();
        }
    }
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
    void TurnBall();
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
    void Ct0Write(uint32_t address, uint16_t value);
    uint8_t Ct0Byte(uint32_t address) const;
    bool MslugxRead(uint32_t address, uint16_t &value);
    // (KOF '98's overlay put into the program's words at 000100, which translated code reads directly)
    void CartOverlay();
    // (the NEO-PVC at the reset: its RAM filled, its bank the first)
    void PvcReset();
    void PvcWrite(uint32_t address, uint16_t value, bool high, bool low);

public:
    // (machine/neogeo_cart.cpp: decrypts a cartridge's ROMs at load: "" plain, "cmc42", "cmc50", "garou", "kof99", "kof2000", "kof98", "matrim", "kof2002",
    // "brezza" (RAM and ports of its own), "jockeygp" (brezza with CMC50), "samsh5sp", "samsho5" (as samsh5sp, its program in another order), "kof2003", "svc" (as kof2003), "mslug3", "mslug4" (CMC50 + the NEO-PCM2 of 1999), "rotd" (as mslug4), "mslug5" (NEO-PVC + CMC50 + NEO-PCM2, as kof2003), "mslugx" (no decryption: the protection chip Metal Slug X reads, answered by MslugxRead), "ct0" (no decryption: the PRO-CT0 security chip, answered by Ct0Read),
    // and the bootlegs' "svcplus", "svcsplus", "kog", "kf2k2mp2", "kf2k3upl" (machine/neogeo_bootleg.cpp);
    // spriteCheck: game.cfg's sprite_check, the CRC-32 of a slice of the decrypted sprites by which the sprite key is
    // found (CRC@place: the slice that far from the end, where 64 KB before it is blank); sampleCheck: its sample_check, two CRC-32s of the samples as heard, by which the NEO-PCM2's values are. False: not known, or no key found)
    bool Protect(const std::string &kind, const std::string &spriteCheck = "", const std::string &sampleCheck = "");
};

} // namespace neogecomp
