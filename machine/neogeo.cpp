// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// The map, the latches and the watchdog after MAME's src/mame/snk/neogeo.cpp (BSD-3-Clause); the line loop and the
// raster timer after vornoff's Neo Geo Launcher's src/main.c (MIT). See neogeo.h.
#include "neogeo.h"

#include "../runtime/state.h"

#include <algorithm>
#include <cstdlib>

namespace neogecomp {

NeoGeo::NeoGeo()
    : cpu(*this)
    , ram(0x10000, 0)
    , backup(0x10000, 0)
    , m_picture(static_cast<size_t>(NeoVideo::kWidth) * NeoVideo::kHeight, 0xFF000000u) {}

void NeoGeo::SelectBios() {
    if (aes && !aesBios.empty()) {
        bios = aesBios;
    } else {
        aes = false;
        if (!mvsBios.empty()) {
            bios = mvsBios;
        }
    }
}

void NeoGeo::Reset() {
    SelectBios();
    l = Latches{};
    CartOverlay();
    std::fill(ram.begin(), ram.end(), 0);
    video.sprites = sprites.data();
    video.spriteBytes = static_cast<uint32_t>(sprites.size());
    video.fix = fix.data();
    video.fixBytes = static_cast<uint32_t>(fix.size());
    video.boardFix = boardFix.size() >= 0x20000 ? boardFix.data() : nullptr;
    std::memset(&video.s, 0, sizeof video.s);
    video.s.useBoardFix = aes ? 0 : 1;
    // (the board holds the 68000 in reset for its first 8 frames, its video running: the auto-animation timer 8 on
    // when the game's first frame begins, as the board sim has it)
    video.s.animTimer = 8;
    sound.m1 = m1.data();
    sound.m1Size = static_cast<uint32_t>(m1.size());
    sound.boardM1 = boardM1.data();
    sound.boardM1Size = static_cast<uint32_t>(boardM1.size());
    sound.adpcmA = adpcmA.data();
    sound.adpcmASize = static_cast<uint32_t>(adpcmA.size());
    sound.adpcmB = adpcmB.empty() ? adpcmA.data() : adpcmB.data();
    sound.adpcmBSize = static_cast<uint32_t>(adpcmB.empty() ? adpcmA.size() : adpcmB.size());
    sound.UseBoardRom(!aes);
    rtc = Upd4990a{};
    cpu.ram = ram.data();
    cpu.ramBase = 0x100000;
    cpu.ramSize = 0x10000;
    // (translated code reads the program's first MB directly but for its vectors, 0-7F: the BIOS's are there until the
    // system swaps them out, and the BIOS reads them, as its checksum, through the bus)
    cpu.rom = program.data();
    cpu.romSize = static_cast<uint32_t>(std::min<size_t>(program.size(), 0x100000));
    cpu.romLow = cpu.romSize > 0x80 ? 0x80 : 0;
    // (the translated code of each, if it was made from the program and the BIOS loaded: their CRCs; the interpreter
    // runs any other)
    cpu.UseNativeCode(program.data(), cpu.romSize, bios.data(), bios.size(), 0xC00000);
    // (power-on, as on the MiSTer core: the reset is let go as line kWatchdogLine begins, the 68000 reading its vectors
    // and starting kResetCycles later, as after the watchdog's; and the LSPC2 starts its line count again then, at
    // 0x001, so that the first frame lasts kPowerOnLines lines and kPowerOnCycles cycles more from there. The port's
    // first frame is that frame's last 264 lines: the 68000 starts that much less into it)
    {
        const uint64_t release = kPowerOnRelease;
        const int speed = std::max(cpuSpeed, 1);
        cpu.cycles = (release + kResetCycles) * static_cast<uint64_t>(speed);
        LspcRestart(release);
        sound.Reset(release, true); // (the Z80 starts as the reset is let go)
        m_activeCpuSpeed = speed;
    }
    cpu.Reset(true);
    cpu.irqSync = kIrqDelay;
    cpu.fixedInterruptTime = kInterruptTime;
    cpu.accessWait = (cpuSpeed == 1 && portWait) ? &NeoGeo::PortWait : nullptr;
    cpu.accessWaitBoard = this;
    m_cpuFrameStart = 0;
    m_cpuLineStart = 0;
    frame = 0;
    pictures = 0;
    frameLate = false;
    UpdateIrq();
}

// The watchdog's reset: the CPUs and the latches, not the memories
void NeoGeo::SoftReset() {
    if (getenv("NEOGECOMP_LOG_RESET")) {
        fprintf(stderr, "watchdog reset at frame %llu (pc %06X)\n", static_cast<unsigned long long>(frame), cpu.pc);
    }
    const uint64_t now = BoardTime(cpu.cycles);
    l.cartVectors = 0;
    l.backupUnlocked = 0;
    l.timerIrq = l.vblankIrq = 0;
    l.irq3 = 0;
    l.watchdogFed = now;
    l.watchdogEdges = 0;
    l.resetHeld = 0;
    l.bankBase = 0x100000;
    video.s.shadow = 0;
    video.s.paletteBank = 0;
    video.s.useBoardFix = aes ? 0 : 1;
    sound.UseBoardRom(!aes);
    sound.Reset(now);
    cpu.Reset(false);
    cpu.cycles = std::max(cpu.cycles, m_cpuLineStart + kResetCycles * static_cast<uint64_t>(m_activeCpuSpeed));
    LspcRestart(l.lineStart - l.frameStart);
    l.frameLength = static_cast<uint32_t>(l.lineStart - l.frameStart + kPowerOnCycles + static_cast<uint64_t>(kPowerOnLines) * kLineCycles);
    UpdateIrq();
}

// The LSPC2's line count started again by the reset, let go `release` cycles into the frame: at 0x001 kPowerOnCycles
// later, so that its blank (0x0F0) comes 239 lines on, and the frame's end (0x100) 255
void NeoGeo::LspcRestart(uint64_t release) {
    l.blankAt = static_cast<uint32_t>(release + kPowerOnCycles + 239 * kLineCycles);
}

void NeoGeo::UpdateIrq() {
    UpdateIrq(cpu.cycles);
}

void NeoGeo::UpdateIrq(uint64_t at) {
    const uint8_t level = l.irq3 ? 3 : l.timerIrq ? 2 : l.vblankIrq ? 1 : 0;
    cpu.SetInterruptLevel(level, at);
}

// ---- reads ----

uint8_t NeoGeo::ReadByte(uint32_t a) {
    const uint16_t w = ReadWord(a & ~1u);
    return (a & 1) ? static_cast<uint8_t>(w) : static_cast<uint8_t>(w >> 8);
}

uint16_t NeoGeo::ReadWord(uint32_t a) {
    a &= 0xFFFFFE;
    auto word = [](const std::vector<uint8_t> &v, size_t at) -> uint16_t {
        return at + 1 < v.size() ? static_cast<uint16_t>(v[at] << 8 | v[at + 1]) : 0xFFFF;
    };
    switch (a >> 20) {
    case 0x0:
        if (a < 0x80 && !l.cartVectors) {
            return word(bios, a);
        }
        return program.empty() ? 0xFFFF : word(program, a % std::min<size_t>(program.size(), 0x100000));
    case 0x1:
        return word(ram, a & 0xFFFF);
    case 0x2: {
        uint16_t value;
        if (cart != Cart::Plain && CartRead(a, value)) {
            return value;
        }
        return word(program, l.bankBase + (a & 0xFFFFF));
    }
    case 0x3:
        break;
    case 0x4: case 0x5: case 0x6: case 0x7:
        return video.ReadPalette(a);
    case 0xC:
        return word(bios, a & 0x1FFFF);
    case 0xD:
        return aes ? 0xFFFF : word(backup, a & 0xFFFF);
    default:
        return 0xFFFF;
    }
    switch ((a >> 16) & 0xFE) {
    case 0x30:
        InputsRead();
        if (a & 0x80) { // (300080: the test switch; bit 6 the MVS's sense line)
            return aes ? static_cast<uint16_t>(0xFF00 | 0x80)
                       : static_cast<uint16_t>(0xFF00 | 0x40 | (((system | systemHeld) & kTest) ? 0 : 0x80));
        }
        return static_cast<uint16_t>((~inputs[0] & 0xFF) << 8 | (aes ? 0xFF : dips));
    case 0x32: {
        InputsRead();
        const uint64_t bt = BoardTime(cpu.ReadTime());
        sound.RunTo(bt);
        if (aes) { // (AES has no NEO-F0, coin switches or RTC: REG_STATUS_A reads 0x00)
            return static_cast<uint16_t>(sound.Answer(bt) << 8);
        }
        rtc.Advance(RtcTime(bt));
        const uint32_t held = system | systemHeld;
        uint8_t low = 0x18 | 0x07; // (coins 3 and 4 not fitted; a one- or two-slot board)
        if (held & kCoin1) low &= ~1;
        if (held & kCoin2) low &= ~2;
        if (held & kService) low &= ~4;
        if (rtc.Tp(RtcTime(bt + kReadSample))) low |= 0x40;
        if (rtc.DataOut(RtcTime(bt + kReadSample))) low |= 0x80;
        return static_cast<uint16_t>(sound.Answer(bt) << 8 | low);
    }
    case 0x34:
        InputsRead();
        return static_cast<uint16_t>((~inputs[1] & 0xFF) << 8 | 0xFF);
    case 0x38: {
        InputsRead();
        const uint32_t held = system | systemHeld;
        uint8_t high = (aes ? 0x00 : 0x80) | 0x70 | 0x0F; // (bit 7: 1 MVS, 0 AES; no memory card; nothing pressed)
        if (held & kStart1) high &= ~0x01;
        if (held & kStart2) high &= ~0x04;
        if (held & kSelect1) high &= ~0x02;
        if (held & kSelect2) high &= ~0x08;
        return static_cast<uint16_t>(high << 8 | 0xFF);
    }
    case 0x3C:
        // (the line counter moves on as the line begins: a read whose bus cycle starts there, in an instruction begun
        // before it, sees the new line)
        return video.ReadRegister(a & 0x6, cpu.ReadTime() >= m_cpuLineStart + kLineCycles * static_cast<uint64_t>(m_activeCpuSpeed));
    default:
        return 0xFFFF;
    }
}

uint8_t NeoGeo::Read8(uint32_t address) {
    const uint32_t a = address & 0xFFFFFF;
    if (a - 0x100000 < 0x100000) {
        return ram[a & 0xFFFF];
    }
    return ReadByte(a);
}

uint16_t NeoGeo::Read16(uint32_t address) {
    return ReadWord(address);
}

uint16_t NeoGeo::Fetch16(uint32_t address) {
    return ReadWord(address);
}

// ---- writes ----

void NeoGeo::SystemLatch(uint32_t a) {
    // (an HC259 at 3A0001-3A001F, odd bytes: address bits 1-3 the output, bit 4 its value)
    const unsigned which = (a >> 1) & 7, on = (a >> 4) & 1;
    switch (which) {
    case 0: video.s.shadow = static_cast<uint8_t>(on); break;
    case 1: l.cartVectors = static_cast<uint8_t>(on); break;
    case 5: // (the cartridge's fix tiles and sound driver, or the board's; MVS only, AES always uses the cartridge's)
        if (!aes) {
            video.s.useBoardFix = static_cast<uint8_t>(!on);
            sound.RunTo(BoardTime(cpu.WriteTime()));
            sound.UseBoardRom(!on);
        }
        break;
    case 6: l.backupUnlocked = static_cast<uint8_t>(on); break;
    case 7: video.s.paletteBank = static_cast<uint8_t>(on); break;
    default: break; // (2-4: the memory card's)
    }
}

void NeoGeo::IoControl(uint32_t a, uint8_t value) {
    const unsigned offset = (a & 0xFF) >> 1;
    switch (offset & 0x78) {
    case 0x08: l.cardBank = value & 7; break;
    case 0x18: l.outputs = value; break;
    case 0x28: rtc.Write(value, RtcTime(BoardTime(cpu.WriteTime()))); break;
    default: break; // (the controller select, the slot, the coin counters and lockouts)
    }
}

void NeoGeo::Write8(uint32_t address, uint8_t value) {
    const uint32_t a = address & 0xFFFFFF;
    switch (a >> 20) {
    case 0x1:
        ram[a & 0xFFFF] = value;
        return;
    case 0x2:
        if (cart == Cart::Sma) {
            // (an SMA cartridge banks only through its own register)
            CartWrite(a, static_cast<uint16_t>(value << 8 | value));
            return;
        }
        if (cart == Cart::Kof98 && CartWrite(a, static_cast<uint16_t>((a & 1) ? value : value << 8))) {
            return;
        }
        if (a >= 0x2FFFF0) {
            const uint32_t base = ((value & 7) + 1) * 0x100000u;
            l.bankBase = base < program.size() ? base : 0x100000;
        }
        return;
    case 0x3:
        break;
    case 0x4: case 0x5: case 0x6: case 0x7:
        video.WritePalette(a, static_cast<uint16_t>(value << 8 | value), (a & 1) ? 0x00FF : 0xFF00, Pixel(cpu.WriteTime()));
        return;
    case 0xD:
        if (!aes && l.backupUnlocked) {
            if (backup[a & 0xFFFF] != value) {
                backup[a & 0xFFFF] = value;
                backupChanged = true;
            }
        }
        return;
    default:
        return;
    }
    switch ((a >> 16) & 0xFE) {
    case 0x30:
        if (a & 1) {
            l.watchdogFed = BoardTime(cpu.WriteTime());
            l.watchdogEdges = 0;
        }
        return;
    case 0x32:
        if (!(a & 1)) {
            sound.RunTo(BoardTime(cpu.WriteTime()));
            sound.Command(value);
        }
        return;
    case 0x38:
        if (a & 1) {
            IoControl(a, value);
        }
        return;
    case 0x3A:
        if (a & 1) {
            SystemLatch(a);
        }
        return;
    case 0x3C:
        // (a byte write reaches the video's registers as the byte in both halves)
        Write16(a & ~1u, static_cast<uint16_t>(value << 8 | value));
        return;
    default:
        return;
    }
}

void NeoGeo::Write16(uint32_t address, uint16_t value) {
    const uint32_t a = address & 0xFFFFFE;
    switch (a >> 20) {
    case 0x1:
        ram[a & 0xFFFF] = static_cast<uint8_t>(value >> 8);
        ram[(a & 0xFFFF) + 1] = static_cast<uint8_t>(value);
        return;
    case 0x4: case 0x5: case 0x6: case 0x7:
        video.WritePalette(a, value, 0xFFFF, Pixel(cpu.WriteTime()));
        return;
    case 0x2:
        if (cart != Cart::Plain && CartWrite(a, value)) {
            return;
        }
        Write8(a + 1, static_cast<uint8_t>(value));
        return;
    case 0xD:
        if (!aes && l.backupUnlocked) {
            Write8(a, static_cast<uint8_t>(value >> 8));
            Write8(a + 1, static_cast<uint8_t>(value));
        }
        return;
    default:
        break;
    }
    if (((a >> 16) & 0xFE) == 0x3C) {
        const uint64_t at = cpu.WriteTime();
        if (video.WriteRegister(a, value, Pixel(at))) {
            cpu.StopRun(); // (the timer's next expiry moved: the line's run looks again)
        }
        if (video.acknowledged) {
            const uint16_t ack = video.acknowledged;
            video.acknowledged = 0;
            if (ack & 1) l.irq3 = 0;
            if (ack & 2) l.timerIrq = 0;
            if (ack & 4) l.vblankIrq = 0;
            UpdateIrq();
        }
        return;
    }
    if (((a >> 16) & 0xFE) == 0x32) { // (the sound command is the high byte)
        Write8(a, static_cast<uint8_t>(value >> 8));
        return;
    }
    Write8(a, static_cast<uint8_t>(value >> 8));
    Write8(a + 1, static_cast<uint8_t>(value));
}

// ---- the frame ----

void NeoGeo::RunLine(int line) {
    const int speed = std::max(cpuSpeed, 1);
    m_activeCpuSpeed = speed;
    const uint64_t lineCpuCycles = kLineCycles * static_cast<uint64_t>(speed);
    l.lineStart = l.frameStart + static_cast<uint64_t>(line) * kLineCycles;
    m_cpuLineStart = m_cpuFrameStart + static_cast<uint64_t>(line) * lineCpuCycles;
    video.s.line = line;
    video.LineBegin();
    if (line == kWatchdogLine) {
        // (NEO-B1, as the MiSTer core has it: a 4-bit count of BNKB's rises, cleared by a write to 300001; at 8 the
        // reset goes low, and it comes back up when the count wraps, 8 rises on)
        if (++l.watchdogEdges == 8) {
            l.resetHeld = 1;
            l.resets++;
        } else if (l.watchdogEdges == 16) {
            SoftReset();
        }
    }
    if (l.resetHeld) { // (the 68000 held in reset: the line goes by without it)
        cpu.cycles = std::max(cpu.cycles, m_cpuLineStart + lineCpuCycles);
        video.s.timerCount -= NeoVideo::kLinePixels;
        sound.RunTo(l.lineStart + kLineCycles);
        video.LineEnd(line, m_picture.data(), !noPicture && !oneFrameLess);
        return;
    }
    bool blankReload = line == NeoVideo::kBlankLine;
    // (the vertical blank's interrupt: the lines go up as line kBlankLine begins, and the first instruction whose last
    // prefetch begins kIrqDelay cycles after that sees them, as fx68k does on the MiSTer core: so the CPU runs exactly
    // to there)
    const int64_t blankBoard = static_cast<int64_t>(l.blankAt) - static_cast<int64_t>(line) * static_cast<int64_t>(kLineCycles);
    const int64_t blankLead = blankBoard * speed + kIrqDelay;
    bool blankRaise = l.blankPending && blankLead < static_cast<int64_t>(lineCpuCycles);
    for (;;) {
        int64_t ev = static_cast<int64_t>(lineCpuCycles);
        bool exact = false;
        if (blankRaise) {
            ev = std::max<int64_t>(blankLead, 0);
            exact = true;
        }
        const int64_t timerAt = (video.s.timerCount + 1) * 2 * speed; // (the interrupt line follows a pixel later)
        if (timerAt < ev) {
            ev = std::max<int64_t>(timerAt, 0);
            exact = true;
        }
        if (blankReload && NeoVideo::kVblankReloadPixel * 2 * speed < ev) {
            ev = NeoVideo::kVblankReloadPixel * 2 * speed;
            exact = true;
        }
        cpu.Run(m_cpuLineStart + static_cast<uint64_t>(ev), mode, exact);
        const int64_t now = static_cast<int64_t>(cpu.cycles - m_cpuLineStart);
        if (blankRaise && now >= blankLead) {
            blankRaise = false;
            l.blankPending = 0;
            l.vblankIrq = 1;
            UpdateIrq(m_cpuFrameStart + static_cast<uint64_t>(l.blankAt) * static_cast<uint64_t>(speed));
        }
        if (blankReload && NeoVideo::kVblankReloadPixel * 2 * speed <= now) {
            blankReload = false;
            if (video.s.mode & 0x40) {
                video.s.timerCount = NeoVideo::kVblankReloadPixel + static_cast<int64_t>(video.s.timerReload) + 1;
            }
        }
        if ((video.s.timerCount + 1) * 2 * speed <= now) {
            if (video.s.mode & 0x10) {
                l.timerIrq = 1;
                cpu.SetInterruptLevel(
                    l.irq3 ? 3 : 2,
                    m_cpuLineStart + static_cast<uint64_t>(std::max<int64_t>((video.s.timerCount + 1) * 2 * speed, 0)));
            }
            // (without its reload the 32-bit counter wraps and expires again 2^32 pixels on)
            video.s.timerCount += (video.s.mode & 0x80) ? static_cast<int64_t>(video.s.timerReload) + 1 : int64_t{1} << 32;
        }
        if (now >= static_cast<int64_t>(lineCpuCycles) && (video.s.timerCount + 1) * 2 * speed > now && !blankReload) {
            break;
        }
    }
    video.s.timerCount -= NeoVideo::kLinePixels;
    sound.RunTo(l.lineStart + kLineCycles);
    video.LineEnd(line, m_picture.data(), !noPicture);
    // Slowdown detection: sample the 68000 at the end of line 238 and compare at the end of line 239 (just before
    // VBlank at line 240). If the game finished on time, it is either STOPped or spinning in its VBlank wait loop
    // (PC within a small loop, address registers unchanged, at most one data register changed).
    if (line == NeoVideo::kBlankLine - 2) {
        m_preBlankPc = cpu.pc;
        std::memcpy(m_preBlankD, cpu.d, sizeof m_preBlankD);
        std::memcpy(m_preBlankA, cpu.a, sizeof m_preBlankA);
    } else if (line == NeoVideo::kBlankLine - 1) {
        if (cpu.stopped) {
            frameLate = false;
        } else {
            const int64_t pcDiff = std::abs(static_cast<int64_t>(cpu.pc) - static_cast<int64_t>(m_preBlankPc));
            const bool aSame = std::memcmp(cpu.a, m_preBlankA, sizeof m_preBlankA) == 0;
            int dDiff = 0;
            for (int i = 0; i < 8; i++) {
                if (cpu.d[i] != m_preBlankD[i]) {
                    dDiff++;
                }
            }
            frameLate = !(pcDiff <= 32 && aSame && dDiff <= 1);
        }
    }
}

void NeoGeo::RunFrame() {
    const int speed = std::max(cpuSpeed, 1);
    frameLate = false;
    for (int line = 0; line < NeoVideo::kLines; line++) {
        if (line == NeoVideo::kBlankLine) {
            if (video.s.mode & 0x40) {
                video.s.timerCount = static_cast<int64_t>(video.s.timerReload) + 1;
            }
            UpdateIrq();
        }
        RunLine(line);
    }
    if (l.frameLength > kFrameCycles) { // (the LSPC2 started its count again: the frame's last stretch, all blank)
        const uint64_t boardEnd = l.frameStart + l.frameLength;
        const uint64_t cpuEnd = m_cpuFrameStart + static_cast<uint64_t>(l.frameLength) * static_cast<uint64_t>(speed);
        cpu.Run(cpuEnd, mode, false);
        video.s.timerCount -= static_cast<int64_t>((l.frameLength - kFrameCycles) / 2);
        sound.RunTo(boardEnd);
    }
    video.FrameEnd();
    if (oneFrameLess && !noPicture) {
        Redraw();
    }
    rtc.Advance(RtcTime(l.frameStart + l.frameLength));
    l.frameStart += l.frameLength;
    m_cpuFrameStart += static_cast<uint64_t>(l.frameLength) * static_cast<uint64_t>(speed);
    l.frameLength = static_cast<uint32_t>(kFrameCycles);
    l.blankAt = static_cast<uint32_t>(NeoVideo::kBlankLine) * kLineCycles;
    l.blankPending = 1;
    frame++;
    pictures++;
}

// ---- state ----

uint64_t NeoGeo::StateHashPart(uint32_t part, uint32_t parts) const {
    uint64_t h = 0xCBF29CE484222325ull;
    auto mix = [&](const void *p, size_t size) {
        const uint8_t *bytes = static_cast<const uint8_t *>(p);
        for (size_t i = 0; i < size; i++) {
            h = (h ^ bytes[i]) * 0x100000001B3ull;
        }
    };
    const size_t from = ram.size() * part / parts, to = ram.size() * (part + 1) / parts;
    mix(ram.data() + from, to - from);
    if (part == 0) {
        mix(cpu.d, sizeof cpu.d);
        mix(cpu.a, sizeof cpu.a);
        mix(&cpu.pc, sizeof cpu.pc);
        mix(&cpu.cycles, sizeof cpu.cycles);
    }
    return h;
}

uint64_t NeoGeo::StateHash() const {
    uint64_t h = 0xCBF29CE484222325ull;
    auto mix = [&](const void *p, size_t size) {
        const uint8_t *bytes = static_cast<const uint8_t *>(p);
        for (size_t i = 0; i < size; i++) {
            h = (h ^ bytes[i]) * 0x100000001B3ull;
        }
    };
    mix(ram.data(), ram.size());
    mix(cpu.d, sizeof cpu.d);
    mix(cpu.a, sizeof cpu.a);
    mix(&cpu.pc, sizeof cpu.pc);
    const uint16_t sr = cpu.SR();
    mix(&sr, sizeof sr);
    mix(&cpu.cycles, sizeof cpu.cycles);
    mix(video.s.vram, sizeof video.s.vram);
    mix(video.s.palette, sizeof video.s.palette);
    mix(backup.data(), backup.size());
    const uint8_t modeAes = aes ? 1 : 0;
    mix(&modeAes, sizeof modeAes);
    sound.Hash(mix);
    return h;
}

void NeoGeo::Serialize(Archive &ar) {
    ar.Mark(0x4E474D56);
    cpu.Serialize(ar);
    ar.Vec(ram);
    ar.Vec(backup);
    video.Serialize(ar);
    sound.Serialize(ar);
    ar.Pod(rtc.s);
    ar.Pod(l);
    ar.Pod(m_cpuFrameStart);
    ar.Pod(m_cpuLineStart);
    ar.Pod(frame);
    ar.Pod(pictures);
    ar.Pod(systemHeld);
    ar.Pod(featureWords);
    uint8_t modeAes = aes ? 1 : 0;
    ar.Pod(modeAes);
    if (!ar.Saving()) {
        const bool wantAes = modeAes != 0;
        if (wantAes && !HasAesBios()) {
            ar.Fail();
            return;
        }
        if (wantAes != aes) {
            aes = wantAes;
            SelectBios();
            cpu.UseNativeCode(program.data(), cpu.romSize, bios.data(), bios.size(), 0xC00000);
        }
        CartOverlay();
        UpdateIrq();
    }
}

void NeoGeo::Redraw() {
    // A state put on the board (rewind's moments, a save state, the replays' places): the picture is not kept with it,
    // so it is drawn again from the video memory as it is now, every line of a frame, by a copy of the chip (the board's
    // own is left as the state has it). What a game changes in the middle of a frame (its raster effects) is drawn as
    // the frame left it, so until the next frame runs a line or two may differ from the frame's own picture; rewind,
    // which runs no frames while it is held, shows each moment it goes back to this way
    if (noPicture) {
        return;
    }
    static NeoVideo copy;
    copy = video;
    for (int line = 0; line < NeoVideo::kLines; line++) {
        copy.s.line = line;
        copy.LineBegin();
        copy.LineEnd(line, m_picture.data(), true);
    }
    video.sceneSprites.swap(copy.sceneSprites);
    video.sceneFix.swap(copy.sceneFix);
    video.sceneBackdrop = copy.sceneBackdrop;
    if (!video.spriteOwners.empty()) {
        video.spriteOwners.swap(copy.spriteOwners);
    }
}

void NeoGeo::KeepNow(bool exact, int which) {
    m_kept[which].clear();
    Archive ar(m_kept[which], true);
    Serialize(ar);
    ar.Pod(inputs);
    ar.Pod(system);
    sound.held = !exact;
}

void NeoGeo::PutBack(int which) {
    sound.held = false;
    Archive ar(m_kept[which], false);
    Serialize(ar);
    ar.Pod(inputs);
    ar.Pod(system);
}

void NeoGeo::SetAside(Aside &to) {
    to.state.clear();
    Archive ar(to.state, true);
    Serialize(ar);
    ar.Pod(inputs);
    ar.Pod(system);
    to.picture = m_picture;
}

void NeoGeo::Trade(Aside &with, bool hold) {
    m_traded.clear();
    {
        Archive out(m_traded, true);
        Serialize(out);
        out.Pod(inputs);
        out.Pod(system);
    }
    Archive in(with.state, false);
    Serialize(in);
    in.Pod(inputs);
    in.Pod(system);
    with.state.swap(m_traded);
    m_picture.swap(with.picture);
    sound.held = hold;
}

} // namespace neogecomp
