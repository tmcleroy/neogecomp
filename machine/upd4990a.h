// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// The MVS board's clock (NEC uPD4990A): a serial calendar the BIOS reads and sets, and its time pulse (TP), which the
// BIOS times itself by. Counted in the 68000's cycles, so it is part of the board's state and the same in every run
// (the calendar starts at a fixed date at power on: online play and the checks need both sides alike).
// After MAME's upd1990a.cpp (BSD-3-Clause, Curt Coder, hap).
#pragma once

#include <cstdint>

namespace neogecomp {

struct Upd4990a {
    static constexpr uint64_t kHz = 12000000; // (the 68000's cycles a second)
    struct State {
        uint8_t time[6] = {0x00, 0x00, 0x12, 0x01, 0x14, 0x26}; // s m h day, month << 4 | weekday, year (BCD): 2026-01-01, a Thursday, noon
        uint8_t shift[7] = {};
        uint8_t command = 0;
        uint8_t dataIn = 0, clk = 0, stb = 0;
        uint8_t dataOut = 0;
        uint8_t held = 0;           // Time Set holds the counter
        uint8_t dataPulse = 0;      // the data line pulses at 1 Hz (Register Hold, Time Read)
        uint8_t pad[3] = {};
        uint64_t secondAt = kHz;    // the 68000's time the next second comes at
        uint64_t tpFrom = 0;        // the time pulse: its half period (0: held low) and where it started (high)
        uint64_t tpHalf = 93750;    // (64 Hz until set)
        uint64_t dataFrom = 0;
    } s;

    void Advance(uint64_t now) {
        while (!s.held && now >= s.secondAt) {
            s.secondAt += kHz;
            Tick();
        }
    }
    bool Tp(uint64_t now) const {
        return s.tpHalf ? !(((now - s.tpFrom) / s.tpHalf) & 1) : false;
    }
    bool DataOut(uint64_t now) const {
        return s.dataPulse ? !(((now - s.dataFrom) / (kHz / 2)) & 1) : s.dataOut;
    }
    // The board's control latch (REG_RTCCTRL): bit 0 data in, bit 1 clock, bit 2 strobe
    void Write(uint8_t value, uint64_t now) {
        Advance(now);
        const uint8_t data = value & 1, clk = (value >> 1) & 1, stb = (value >> 2) & 1;
        s.dataIn = data;
        if (!s.clk && clk) {
            const uint8_t in = s.shift[6] & 1;
            s.shift[6] = static_cast<uint8_t>((s.shift[6] >> 1) | (s.dataIn << 3));
            if (s.command == 1) { // Shift
                for (int i = 0; i < 6; i++) {
                    s.shift[i] = static_cast<uint8_t>(s.shift[i] >> 1);
                    s.shift[i] |= i == 5 ? static_cast<uint8_t>(in << 7) : static_cast<uint8_t>((s.shift[i + 1] << 7) & 0x80);
                }
                s.dataOut = s.shift[0] & 1;
            }
        }
        s.clk = clk;
        if (!s.stb && stb) {
            Strobe(now);
        }
        s.stb = stb;
    }

private:
    static uint8_t Bcd(uint8_t v, uint8_t max, uint8_t base) {
        // (the next BCD number, back to `base` past `max`)
        uint8_t lo = v & 15, hi = v >> 4;
        if (v >= max) {
            return base;
        }
        if (++lo > 9) {
            lo = 0;
            hi++;
        }
        return static_cast<uint8_t>(hi << 4 | lo);
    }
    void Tick() {
        uint8_t *t = s.time;
        t[0] = Bcd(t[0], 0x59, 0);
        if (t[0]) {
            return;
        }
        t[1] = Bcd(t[1], 0x59, 0);
        if (t[1]) {
            return;
        }
        t[2] = Bcd(t[2], 0x23, 0);
        if (t[2]) {
            return;
        }
        t[4] = static_cast<uint8_t>((t[4] & 0xF0) | (((t[4] & 15) + 1) % 7));
        static constexpr uint8_t kDays[13] = {0, 0x31, 0x29, 0x31, 0x30, 0x31, 0x30, 0x31, 0x31, 0x30, 0x31, 0x30, 0x31};
        const int month = t[4] >> 4;
        const uint8_t last = month >= 1 && month <= 12 ? kDays[month] : 0x31;
        t[3] = Bcd(t[3], last, 1);
        if (t[3] != 1) {
            return;
        }
        const int next = month >= 12 ? 1 : month + 1;
        t[4] = static_cast<uint8_t>(next << 4 | (t[4] & 15));
        if (next == 1) {
            t[5] = Bcd(t[5], 0x99, 0);
        }
    }
    void Strobe(uint64_t now) {
        s.command = s.shift[6] & 15;
        switch (s.command) {
        case 0: // Register Hold
            s.held = 0;
            s.dataPulse = 1;
            s.dataFrom = now;
            break;
        case 1: // Shift
            s.held = 0;
            s.dataPulse = 0;
            s.dataOut = s.shift[0] & 1;
            break;
        case 2: // Time Set
            s.held = 1;
            s.dataPulse = 0;
            for (int i = 0; i < 6; i++) {
                s.time[i] = s.shift[i];
            }
            s.dataOut = s.shift[0] & 1;
            break;
        case 3: // Time Read
            if (s.held) {
                s.held = 0;
                s.secondAt = now + kHz * 63 / 64;
            }
            for (int i = 0; i < 6; i++) {
                s.shift[i] = s.time[i];
            }
            s.dataPulse = 1;
            s.dataFrom = now;
            break;
        case 4: case 5: case 6: case 7: { // TP 64, 256, 2048, 4096 Hz
            static constexpr uint64_t kHz2[4] = {128, 512, 4096, 8192};
            s.tpHalf = kHz / kHz2[s.command - 4];
            s.tpFrom = now;
            break;
        }
        case 8: case 9: case 10: case 11: { // TP every 1, 10, 30, 60 seconds
            static constexpr uint64_t kSeconds[4] = {1, 10, 30, 60};
            s.tpHalf = kHz * kSeconds[s.command - 8] / 2;
            s.tpFrom = now;
            break;
        }
        default: break;
        }
        if (s.held && s.command != 2) {
            s.held = 0;
        }
    }
};

} // namespace neogecomp
