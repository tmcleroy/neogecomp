// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp (adapted from cps2recomp).
//
// A custom soundtrack: the game's music played from the player's own files (an arranged soundtrack, say) in place
// of the board's. This is the machine's part of it; port/soundtrack.h plays the files.
//
// On the Neo Geo, the 68000 sends one-byte sound commands to the Z80 through $320000 (NeoSound::Command).
// Most games use SNK's sound driver (Ver 1.x or MAKOTO Ver 3.0), which has a per-command type table in the M1 ROM
// where type 2 is music and 0x20 is the built-in silent "stop BGM" track; other drivers (Psikyo, Nazca, Data East)
// use a command range or a two-byte prefix.
//
// When the game asks for a piece of music the player has a file for, the command is changed to the driver's stop-BGM
// command before the Z80 sees it (and NeoSound maps the Z80's reply back to the original byte so the 68000 sees the
// exact handshake it expected), so the board's music stops while sound effects and voices play as usual. What is
// playing (the song, how long since it started, fades) is counted in the game's frames and kept with save states, so
// save states, run-ahead, rewind and rollback leave it where the game is.
#pragma once

#include <cstdint>
#include <vector>

namespace neogecomp {

class Archive;

class Soundtrack {
public:
    enum class Driver : uint8_t {
        None = 0,
        SnkTable, // SNK Ver 1.x (tableBase = 0x20) & MAKOTO Ver 3.0 (tableBase = 0x00): type == 2 is BGM, 0x20 stops BGM
        Range,    // Psikyo (s1945p): [musicFrom, musicBelow) is BGM, stopCmd stops BGM
        Nazca,    // Nazca (turfmast): prefix < 0x20 sets category; prefix == 0x00 + cmd >= 0x20 plays BGM, 0x06 stops BGM
        DataEast, // Data East (wjammers): 2-byte pairs; 0x16/0x17 + song plays BGM, 0x15 stops BGM, 0x16 0x00 stops BGM
    };

    struct Config {
        Driver driver = Driver::None;
        uint32_t table = 0;       // M1 offset of the command-type table (SnkTable), or pointer/table address (Nazca, DataEast)
        uint32_t tableBase = 0;   // first command in table (0x20 for SNK Ver 1.x, 0x00 for MAKOTO 3.0)
        uint16_t musicFrom = 0;   // Range: first BGM command (inclusive)
        uint16_t musicBelow = 0;  // Range: past last BGM command (exclusive)
        uint8_t stopCmd = 0x20;   // command that stops BGM on the board
        uint8_t fadeCmd = 0x0A;   // SnkTable: 2-byte fade-out command (0: none)
    };

    // Inspect the cartridge's decrypted M1 ROM and build the list of music song numbers.
    // (Not kept with save states: the port sets them.)
    void FindMusic(const std::vector<uint8_t> &m1, const Config &config);
    bool Configured() const {
        return m_config.driver != Driver::None && !m_songs.empty();
    }
    bool IsMusic(uint16_t song) const {
        return song < m_music.size() && m_music[song];
    }
    const std::vector<uint16_t> &MusicSongs() const {
        return m_songs;
    }

    // The songs the player's files are for (the port sets it; empty: the board plays all its music)
    void Replace(std::vector<bool> songs) {
        m_replaced = std::move(songs);
    }
    bool Replaced(uint16_t song) const {
        return song < m_replaced.size() && m_replaced[song];
    }
    bool AnyReplaced() const {
        for (bool b : m_replaced) {
            if (b) {
                return true;
            }
        }
        return false;
    }

    static constexpr uint32_t kFull = 0x10000;
    struct State {
        int32_t song = -1;         // the song a file is playing for (-1: none; the board's music, if any, is heard)
        uint32_t serial = 0;       // counts the starts: the same song asked for again starts again
        uint32_t frames = 0;       // frames since it started
        uint32_t level = kFull;    // its volume, with the game's music fades (kFull: as loud as it goes)
        int32_t step = 0;          // ... and how much that changes in a frame (0: it stays)
        uint32_t target = kFull;
        uint32_t allLevel = kFull; // everything's fade
        int32_t allStep = 0;
        // Multi-byte command tracking (kept in save states so rollback/load-state stays aligned)
        uint8_t pending = 0;       // SnkTable: parameter bytes to skip; DataEast: 1 when expecting 2nd byte
        uint8_t prefix = 0;        // Nazca: last < 0x20 category; DataEast: 1st byte of pair; SnkTable: command taking param
        uint8_t pad[2] = {};
    };
    State state;

    // The 68000 wrote `code` to $320000: returns the byte the Z80 should receive instead.
    // (NEOGECOMP_SOUNDTRACK_LOG: each piece of music asked for, and each stop/fade, to stderr with the frame)
    uint8_t Request(uint8_t code, uint64_t frame);
    // A frame has passed
    void Frame();
    void Reset() {
        state = State{};
    }
    void Serialize(Archive &ar);

private:
    Config m_config;
    std::vector<bool> m_music, m_replaced;
    std::vector<uint16_t> m_songs;
};

} // namespace neogecomp
