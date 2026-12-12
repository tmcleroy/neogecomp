// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
#include "neogeo_sound.h"

#include "../runtime/native_z80.h"
#include "../runtime/state.h"
#include "../third_party/ymfm_opn.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <cstdlib>
#include <cstdio>
#include <string>

namespace neogecomp {

namespace {
    constexpr uint64_t kNever = std::numeric_limits<uint64_t>::max();
    constexpr uint64_t kSampleClocks = 144; // (the YM2610's clocks from one sample to the next)
    constexpr uint64_t kFirstSample = 104;  // (and from its reset to the first: jt10 on the MiSTer core, its timers' counts)
    constexpr uint64_t kSlice = 128;        // (the Z80 runs at most this many cycles between looks at the chip's timers)
} // namespace

// The YM2610 and its times, counted in its own clocks (8 MHz: two to each of the Z80's cycles)
struct NeoSound::Chip : public ymfm::ymfm_interface {
    std::unique_ptr<ymfm::ym2610> ym;
    NeoSound *owner = nullptr;
    uint64_t expired[2] = {};
    // The chip's outputs at 500 kHz taken down to a sample's rate: a low-pass (a Blackman-windowed sinc, 20 kHz, flat
    // below it and nothing left past 35 kHz: what is between folds back above 20 kHz, unheard) worked out once a sample
    static constexpr int kOversample = 9, kTaps = 184;
    struct Decimate {
        float taps[kTaps] = {};
        float left[2 * kTaps] = {}, right[2 * kTaps] = {}; // (each kept twice over: the newest kTaps in a row)
        int at = 0;
        Decimate() {
            const double fs = 8000000.0 / 16, cut = 20000.0 / fs;
            double sum = 0;
            for (int i = 0; i < kTaps; i++) {
                const double n = i - (kTaps - 1) / 2.0, x = 2 * M_PI * i / (kTaps - 1);
                const double sinc = n == 0 ? 2 * cut : std::sin(2 * M_PI * cut * n) / (M_PI * n);
                taps[i] = static_cast<float>(sinc * (0.42 - 0.5 * std::cos(x) + 0.08 * std::cos(2 * x)));
                sum += taps[i];
            }
            for (float &t : taps) {
                t = static_cast<float>(t / sum);
            }
        }
        void Push(float l, float r) {
            left[at] = left[at + kTaps] = l;
            right[at] = right[at + kTaps] = r;
            at = (at + 1) % kTaps;
        }
        void Take(float &l, float &r) const {
            const float *a = left + at, *b = right + at;
            float sl[8] = {}, sr[8] = {}; // (eight sums side by side: vector instructions)
            for (int i = 0; i < kTaps; i += 8) {
                for (int k = 0; k < 8; k++) {
                    sl[k] += taps[i + k] * a[i + k];
                    sr[k] += taps[i + k] * b[i + k];
                }
            }
            l = r = 0;
            for (int k = 0; k < 8; k++) {
                l += sl[k];
                r += sr[k];
            }
        }
    } decimate;
    ~Chip() override {
        if (getenv("NEOGECOMP_YM_LOG")) {
            fprintf(stderr, "ym timers expired: A %llu, B %llu; clock now %llu\n", (unsigned long long)expired[0], (unsigned long long)expired[1], (unsigned long long)t.now);
        }
    }
    struct Times {
        uint64_t now = 0;
        uint64_t timerAt[2] = {kNever, kNever};
        uint64_t busyUntil = 0;
        uint64_t sampleAt = 0;
        bool irq = false;
        uint8_t pad[7] = {};
    } t;
    void ymfm_set_timer(uint32_t tnum, int32_t duration) override {
        // (the timers count the chip's samples, as jt10 has them on the MiSTer core: a timer started between two
        // samples first counts at the next, so it runs out on a sample, the period after the sample before it)
        const uint64_t lastSample = t.sampleAt > t.now ? t.sampleAt - kSampleClocks : t.sampleAt;
        t.timerAt[tnum] = duration < 0 ? kNever : lastSample + static_cast<uint64_t>(duration);
    }
    void ymfm_set_busy_end(uint32_t clocks) override {
        t.busyUntil = t.now + clocks;
    }
    bool ymfm_is_busy() override {
        return t.now < t.busyUntil;
    }
    void ymfm_update_irq(bool asserted) override {
        t.irq = asserted;
    }
    uint8_t ymfm_external_read(ymfm::access_class type, uint32_t address) override {
        if (type == ymfm::ACCESS_ADPCM_A) {
            return address < owner->adpcmASize ? owner->adpcmA[address] : 0;
        }
        if (type == ymfm::ACCESS_ADPCM_B) {
            return address < owner->adpcmBSize ? owner->adpcmB[address] : 0;
        }
        return 0;
    }
    uint64_t NextTimer() const {
        return std::min(t.timerAt[0], t.timerAt[1]);
    }
    // The chip brought up to `now` (its clocks): its timers, and its samples
    void Run(uint64_t now, bool held, std::vector<int16_t> &out) {
        for (;;) {
            const uint64_t at = std::min({t.timerAt[0], t.timerAt[1], t.sampleAt});
            if (at > now) {
                break;
            }
            if (t.timerAt[0] == at || t.timerAt[1] == at) {
                const uint32_t which = t.timerAt[0] == at ? 0 : 1;
                t.now = at;
                t.timerAt[which] = kNever;
                m_engine->engine_timer_expired(which);
                expired[which]++;
            } else {
                if (!held) {
                    // (the chip at its finest: nine outputs to a sample, the SSG's square waves made at 500 kHz, then
                    // taken down to the sample's rate through a low-pass (Decimate). Made at a sample's rate straight
                    // away the SSG's edges fold back as a hiss above 10 kHz; the FM and ADPCM are clocked once a
                    // sample either way, so the game hears the chip exactly as before)
                    ymfm::ym2610::output_data o[kOversample];
                    ym->generate(o, kOversample);
                    for (const ymfm::ym2610::output_data &one : o) {
                        // (stereo, left then right: the FM and ADPCM channels each panned by the game, the SSG's
                        // voices in the middle of both; SSG to both)
                        // (the YM2610 core's levels, measured against jt10: FM and ADPCM at 1.0 as the chip makes them
                        // (ADPCM-A's own level and steps are in ymfm_opn.cpp), the SSG's curve and level in ymfm_ssg.cpp)
                        decimate.Push(one.data[0] + one.data[2], one.data[1] + one.data[2]);
                    }
                    float left = 0, right = 0;
                    decimate.Take(left, right);
                    out.push_back(static_cast<int16_t>(std::clamp(static_cast<int32_t>(std::lround(left)), -32768, 32767)));
                    out.push_back(static_cast<int16_t>(std::clamp(static_cast<int32_t>(std::lround(right)), -32768, 32767)));
                }
                t.sampleAt += kSampleClocks;
            }
        }
        t.now = now;
    }
};

NeoSound::NeoSound()
    : z80(*this)
    , m(std::make_unique<Chip>()) {
    m->owner = this;
}

NeoSound::~NeoSound() = default;

void NeoSound::Reset(uint64_t cpuCycles, bool powerOn) {
    m->ym = std::make_unique<ymfm::ym2610>(*m);
    // (one sample every 144 of the chip's clocks, as the chip makes them: ymfm's own default, its finest, wants one
    // every 16, and run at 144 its FM and ADPCM went at a ninth of their speed)
    m->ym->set_fidelity(ymfm::OPN_FIDELITY_MAX);
    m->ym->reset();
    const uint64_t now = cpuCycles / kCpuCyclesPerCycle;
    m->t = Chip::Times{};
    m->t.now = now * 2;
    m->t.sampleAt = now * 2 + kFirstSample;
    std::fill(std::begin(m_ram), std::end(m_ram), 0);
    const uint8_t board = m_l.board;
    m_l = Latches{};
    m_answerAt = 0;
    m_l.board = board;
    z80.Reset();
    z80.cycles = now;
    z80.SetInterruptLine(false);
    CodeMapped();
    if (powerOn) {
        out.clear();
        commands = ymWrites = 0;
    }
}

// (which pieces of translated code are the program the Z80 has mapped: runtime/native_z80.h. The board tells the Z80
// which of its two programs it has, for the entries the runs note: 0 the board's SM1, 1 the cartridge's M1)
void NeoSound::CodeMapped() {
    z80.mapTag = m_l.board ? 0 : 1;
    Z80CodeMapped(z80);
}

void NeoSound::UseBoardRom(bool board) {
    if (m_l.board != static_cast<uint8_t>(board)) {
        m_l.board = board;
        CodeMapped();
    }
}

void NeoSound::Image(std::vector<uint8_t> &image) {
    image.resize(0x10000);
    for (unsigned a = 0; a < 0x10000; a++) {
        image[a] = Read(static_cast<uint16_t>(a));
    }
}

uint8_t NeoSound::Read(uint16_t address) {
    if (address >= 0xF800) {
        return m_ram[address & 0x7FF];
    }
    const uint8_t *rom = m_l.board ? boardM1 : m1;
    const uint32_t size = m_l.board ? boardM1Size : m1Size;
    if (!rom || !size) {
        return 0xFF;
    }
    uint32_t at;
    if (address < 0x8000) {
        at = address;
    } else if (address < 0xC000) {
        at = static_cast<uint32_t>(m_l.bank[3]) * 0x4000 + (address & 0x3FFF);
    } else if (address < 0xE000) {
        at = static_cast<uint32_t>(m_l.bank[2]) * 0x2000 + (address & 0x1FFF);
    } else if (address < 0xF000) {
        at = static_cast<uint32_t>(m_l.bank[1]) * 0x1000 + (address & 0x0FFF);
    } else {
        at = static_cast<uint32_t>(m_l.bank[0]) * 0x0800 + (address & 0x07FF);
    }
    return rom[at % size];
}

void NeoSound::Write(uint16_t address, uint8_t value) {
    if (address >= 0xF800) {
        uint8_t &at = m_ram[address & 0x7FF];
        if (at != value) {
            Z80CodeWritten(z80, address, at, value);
            at = value;
        }
    }
}

void NeoSound::UpdateNmi() {
    // (the NMI is the AND of a command waiting and the driver's gate; the Z80 takes its rising edge)
    const bool up = m_l.pending && m_l.nmiEnabled;
    if (up && !m_l.nmiUp) {
        z80.Nmi();
    }
    m_l.nmiUp = up;
}

uint8_t NeoSound::In(uint16_t port) {
    const unsigned at = port & 0xFF;
    uint8_t value = 0;
    if (at >= 0x08 && at <= 0x0B) { // (a bank chosen: the address's high byte)
        const uint8_t bank = static_cast<uint8_t>(port >> 8);
        if (m_l.bank[at - 0x08] != bank) {
            m_l.bank[at - 0x08] = bank;
            // (translated code made from what was in that window, if any, is checked again)
            static constexpr uint32_t kWindow[4][2] = {{0xF000, 0xF800}, {0xE000, 0xF000}, {0xC000, 0xE000}, {0x8000, 0xC000}};
            Z80CodeMapped(z80, kWindow[at - 0x08][0], kWindow[at - 0x08][1]);
        }
        return 0;
    }
    switch (at & 0x0F) {
    case 0x00:
        m_l.pending = 0;
        value = m_l.command;
        UpdateNmi();
        break;
    case 0x04:
    case 0x05:
    case 0x06:
    case 0x07:
        m->Run(z80.cycles * 2, held, out);
        value = m->ym->read(at & 3);
        break;
    default: break;
    }
    z80.SetInterruptLine(m->t.irq);
    return value;
}

void NeoSound::Out(uint16_t port, uint8_t value) {
    const unsigned at = port & 0xFF;
    switch (at & 0x0F) {
    case 0x00:
        m_l.command = 0; // (clears the command latch)
        break;
    case 0x04:
    case 0x05:
    case 0x06:
    case 0x07:
        m->Run(z80.cycles * 2, held, out);
        m->ym->write(at & 3, value);
        ymWrites++;
        if (static FILE *log = getenv("NEOGECOMP_YM_LOG") ? fopen(getenv("NEOGECOMP_YM_LOG"), "w") : nullptr; log) {
            fprintf(log, "%llu %u %02X\n", (unsigned long long)(z80.cycles / 67584), at & 3, value);
        }
        break;
    case 0x08:
        m_l.nmiEnabled = (at & 0x10) ? 0 : 1; // (out 08: on, out 18: off)
        UpdateNmi();
        break;
    case 0x0C: {
        // (the reply latch, NEO-C1's: a 68000 read whose bus cycle begins 7 cycles or more after `ioAt` sees the byte.
        // On the MiSTer core (its whole-board simulation) every Z80 I/O cycle starts 3.5 cycles after the port's
        // (cycles + ioAt), the latch takes the byte as /SDZ80W rises 6 cycles later, and fx68k latches a read's data 3
        // cycles after its address goes out: a read beginning 6 cycles after ioAt sees the old byte, 7 the new. The
        // Last Blade 2's wait for the Z80's 1 after sound command 1 (05FE8C, as a coin goes in) is a read 5 cycles after
        // ioAt: the core goes round once more, and its whole fight run follows from that)
        m_l.oldAnswer = m_l.answer;
        m_answerAt = (z80.cycles + z80.ioAt) * kCpuCyclesPerCycle + 7;
        uint8_t reply = value;
        if (m_l.sentCommand != m_l.origCommand) {
            if (reply == m_l.sentCommand) {
                reply = m_l.origCommand;
            } else if (reply == static_cast<uint8_t>(m_l.sentCommand | 0x80)) {
                reply = static_cast<uint8_t>(m_l.origCommand | 0x80);
            }
        }
        m_l.answer = reply;
        if (static FILE *log = getenv("NEOGECOMP_CMD_LOG") ? fopen((std::string(getenv("NEOGECOMP_CMD_LOG")) + ".answer").c_str(), "w") : nullptr; log) {
            fprintf(log, "%02X\n", value);
        }
        break;
    }
    default: break;
    }
    z80.SetInterruptLine(m->t.irq);
}

void NeoSound::Command(uint8_t value, int origValue) {
    m_l.command = value;
    m_l.sentCommand = value;
    m_l.origCommand = origValue < 0 ? value : static_cast<uint8_t>(origValue);
    m_l.pending = 1;
    if (static FILE *log = getenv("NEOGECOMP_CMD_LOG") ? fopen(getenv("NEOGECOMP_CMD_LOG"), "w") : nullptr; log) {
        fprintf(log, "%llu %02X\n", (unsigned long long)(z80.cycles / 67584), value);
    }
    commands++;
    UpdateNmi();
}

void NeoSound::RunTo(uint64_t cpuCycles) {
    const uint64_t to = cpuCycles / kCpuCyclesPerCycle;
    while (z80.cycles < to) {
        const uint64_t timer = m->NextTimer();
        const uint64_t timerZ80 = timer == kNever ? kNever : (timer + 1) / 2;
        const uint64_t slice = std::max(z80.cycles + 1, std::min({to, timerZ80, z80.cycles + kSlice}));
        z80.Run(slice, z80Mode);
        m->Run(z80.cycles * 2, held, out);
        z80.SetInterruptLine(m->t.irq);
    }
}

void NeoSound::Serialize(Archive &ar) {
    ar.Mark(0x4E47534E);
    z80.Serialize(ar);
    ar.Bytes(m_ram, sizeof m_ram);
    ar.Pod(m_l);
    ar.Pod(m_answerAt);
    std::vector<uint8_t> chip;
    if (ar.Saving()) {
        ymfm::ymfm_saved_state state(chip, true);
        m->ym->save_restore(state);
    }
    ar.Vec(chip);
    if (!ar.Saving() && ar.Ok()) {
        ymfm::ymfm_saved_state state(chip, false);
        m->ym->save_restore(state);
    }
    ar.Pod(m->t);
    // (the low-pass filter's last samples: a state put back makes the same sound from it as the frames run first did, for
    // run-ahead, rewind and online play's rollback)
    ar.Bytes(m->decimate.left, sizeof m->decimate.left);
    ar.Bytes(m->decimate.right, sizeof m->decimate.right);
    ar.Pod(m->decimate.at);
    if (!ar.Saving()) {
        CodeMapped();
    }
}

} // namespace neogecomp
