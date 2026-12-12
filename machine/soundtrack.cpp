// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp (adapted from cps2recomp).
#include "soundtrack.h"

#include "../runtime/state.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace neogecomp {

void Soundtrack::FindMusic(const std::vector<uint8_t> &m1, const Config &config) {
    m_config = config;
    m_music.assign(256, false);
    m_songs.clear();
    if (m1.empty() || config.driver == Driver::None) {
        return;
    }
    switch (config.driver) {
    case Driver::SnkTable:
        for (uint32_t cmd = 0x21; cmd < 0x100; cmd++) {
            if (cmd < config.tableBase) {
                continue;
            }
            const uint32_t at = config.table + (cmd - config.tableBase);
            if (at < m1.size() && m1[at] == 2) {
                m_music[cmd] = true;
                m_songs.push_back(static_cast<uint16_t>(cmd));
            }
        }
        break;
    case Driver::Range:
        for (uint32_t cmd = config.musicFrom; cmd < config.musicBelow && cmd < 0x100; cmd++) {
            m_music[cmd] = true;
            m_songs.push_back(static_cast<uint16_t>(cmd));
        }
        break;
    case Driver::Nazca: {
        // config.table holds the pointer address in M1 (e.g. 0x0084) to the 4-byte-per-entry BGM table
        if (config.table + 2 > m1.size()) {
            break;
        }
        const uint32_t base = static_cast<uint32_t>(m1[config.table]) | (static_cast<uint32_t>(m1[config.table + 1]) << 8);
        for (uint32_t cmd = 0x20; cmd < 0x80; cmd++) {
            const uint32_t at = base + (cmd - 0x20) * 4;
            if (at + 3 > m1.size()) {
                break;
            }
            if ((m1[at] | m1[at + 1] | m1[at + 2]) != 0) {
                m_music[cmd] = true;
                m_songs.push_back(static_cast<uint16_t>(cmd));
            }
        }
        break;
    }
    case Driver::DataEast:
        // config.table is the 3-byte-per-entry BGM table in M1 (e.g. 0x7100); 00 00 00 is silence
        for (uint32_t song = 1; song < 0x40; song++) {
            const uint32_t at = config.table + song * 3;
            if (at + 3 > m1.size()) {
                break;
            }
            if ((m1[at] | m1[at + 1] | m1[at + 2]) != 0) {
                m_music[song] = true;
                m_songs.push_back(static_cast<uint16_t>(song));
            }
        }
        break;
    case Driver::None:
        break;
    }
}

uint8_t Soundtrack::Request(uint8_t code, uint64_t frame) {
    if (m_config.driver == Driver::None) {
        return code;
    }
    static const bool log = getenv("NEOGECOMP_SOUNDTRACK_LOG") != nullptr;

    auto startSong = [&](uint16_t song, uint8_t replacement) -> uint8_t {
        if (!IsMusic(song)) {
            return code;
        }
        if (log) {
            fprintf(stderr, "soundtrack: frame %llu %s %02X\n", static_cast<unsigned long long>(frame),
                    Replaced(song) ? "music (file)" : "music", song);
        }
        if (!Replaced(song)) {
            state.song = -1; // (the board's own)
            return code;
        }
        state.song = song;
        state.serial++;
        state.frames = 0;
        state.level = state.target = kFull;
        state.step = 0;
        state.allLevel = kFull;
        state.allStep = 0;
        return replacement;
    };

    auto stopMusic = [&]() {
        if (log && state.song >= 0) {
            fprintf(stderr, "soundtrack: frame %llu stop (%02X)\n", static_cast<unsigned long long>(frame), code);
        }
        state.song = -1;
        state.level = state.target = kFull;
        state.step = 0;
        state.allLevel = kFull;
        state.allStep = 0;
    };

    switch (m_config.driver) {
    case Driver::SnkTable:
        if (code == 0x01 || code == 0x03) {
            // (reset / slot switch: cancels any pending parameter byte too)
            state.pending = 0;
            state.prefix = 0;
            stopMusic();
            return code;
        }
        if (state.pending > 0) {
            state.pending--;
            if (state.prefix == m_config.fadeCmd && m_config.fadeCmd != 0 && state.song >= 0) {
                // Fade out over ~1.5-3 seconds depending on parameter
                const int frames = std::clamp(static_cast<int>(code) * 4, 45, 240);
                state.target = 0;
                state.step = -static_cast<int32_t>(std::max<uint32_t>(1, kFull / static_cast<uint32_t>(frames)));
                if (log) {
                    fprintf(stderr, "soundtrack: frame %llu fade %02X (%d frames)\n", static_cast<unsigned long long>(frame), code, frames);
                }
            }
            if (state.pending == 0) {
                state.prefix = 0;
            }
            return code;
        }
        if (code == 0x00) {
            return code;
        }
        if (code == 0x04 || code == 0x06 || code == m_config.stopCmd) {
            stopMusic();
            return code;
        }
        // SNK Ver 1.x / MAKOTO 3.0 control commands that consume a following parameter byte
        if (code == m_config.fadeCmd && m_config.fadeCmd != 0) {
            state.pending = 1;
            state.prefix = code;
            return code;
        }
        if (m_config.tableBase == 0x20 && (code == 0x14 || code == 0x15 || code == 0x19)) {
            state.pending = 1;
            state.prefix = code;
            return code;
        }
        return startSong(code, m_config.stopCmd);

    case Driver::Range:
        if (code == 0x01 || code == 0x03 || code == 0x04 || code == 0x05 || code == m_config.stopCmd) {
            stopMusic();
            return code;
        }
        return startSong(code, m_config.stopCmd);

    case Driver::Nazca:
        if (code < 0x20) {
            if (code != 0x0F) {
                state.prefix = code;
            }
            if (code == 0x01 || code == 0x03 || code == 0x04 || code == m_config.stopCmd) {
                stopMusic();
            }
            return code;
        }
        if (state.prefix == 0x00) {
            return startSong(code, m_config.stopCmd);
        }
        return code;

    case Driver::DataEast:
        if (state.pending == 0) {
            if (code == 0x01 || code == 0x03 || code == m_config.stopCmd) {
                stopMusic();
                return code;
            }
            if (code == 0x00 || code == 0x1C) {
                return code;
            }
            state.pending = 1;
            state.prefix = code;
            return code;
        }
        state.pending = 0;
        if (state.prefix == 0x16 || state.prefix == 0x17) {
            state.prefix = 0;
            if (code == 0x00) {
                stopMusic();
                return code;
            }
            // Entry 0x00 in Data East's BGM table is 00 00 00 (calls stop-BGM and returns silent)
            return startSong(code, 0x00);
        }
        state.prefix = 0;
        return code;

    case Driver::None:
        return code;
    }
    return code;
}

void Soundtrack::Frame() {
    if (state.song >= 0) {
        state.frames++;
    }
    if (state.step) {
        const int64_t level = static_cast<int64_t>(state.level) + state.step;
        if ((state.step < 0 && level <= state.target) || (state.step > 0 && level >= state.target)) {
            state.level = state.target;
            state.step = 0;
            if (state.level == 0) {
                state.song = -1;
            }
        } else {
            state.level = static_cast<uint32_t>(level);
        }
    }
    if (state.allStep) {
        const int64_t level = static_cast<int64_t>(state.allLevel) + state.allStep;
        state.allLevel = static_cast<uint32_t>(std::clamp<int64_t>(level, 0, kFull));
        if (state.allLevel == kFull) {
            state.allStep = 0;
        }
    }
}

void Soundtrack::Serialize(Archive &ar) {
    ar.Mark(0x534F4E47);
    ar.Pod(state);
}

} // namespace neogecomp
