// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp; from cps2recomp: https://github.com/tmcleroy/cps2recomp
//
// A match replay's file (.ngr, port/match_replay.h) as far as its start: what it is of, when, how long, whom against.
// The game lists its own from it, and the launcher's Tools tab every game's. Header only, C++17 (the launcher's).
#pragma once

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace port {

constexpr char kMatchMagic[4] = {'N', 'G', 'M', 'R'};
constexpr uint32_t kMatchFormat = 1;
constexpr const char *kMatchExtension = ".ngr";
constexpr size_t kMatchHeadMost = 65536; // (a head is never longer)

struct ReplayHead {
    std::string game, version, label;
    std::string stateHeader; // (the board's state layout, Hw::kStateHeader and the game: a state is only its own build's)
    int64_t when = 0;
    uint32_t frames = 0, fought = 0;
    bool online = false;
    std::vector<std::pair<std::string, int>> features;
    std::set<uint32_t> rounds; // the frames rounds began at
};

// Whether a file is a match replay (by its first bytes): the launcher's one --replay argument opens either kind
inline bool IsMatchFile(const std::string &path) {
    FILE *f = fopen(path.c_str(), "rb");
    if (!f) {
        return false;
    }
    char magic[4] = {};
    const bool is = fread(magic, 1, 4, f) == 4 && memcmp(magic, kMatchMagic, 4) == 0;
    fclose(f);
    return is;
}

struct ReplayIn {
    const std::vector<uint8_t> &bytes;
    size_t at = 0;
    bool ok = true;
    explicit ReplayIn(const std::vector<uint8_t> &from) : bytes(from) {
    }
    bool Raw(void *p, size_t size) {
        if (!ok || size > bytes.size() - at) {
            ok = false;
            return false;
        }
        if (size) {
            memcpy(p, bytes.data() + at, size);
        }
        at += size;
        return true;
    }
    uint32_t U32() {
        uint8_t b[4] = {};
        Raw(b, 4);
        return b[0] | (b[1] << 8) | (b[2] << 16) | (static_cast<uint32_t>(b[3]) << 24);
    }
    std::string Text() {
        const uint32_t size = U32();
        if (!ok || size > bytes.size() - at) {
            ok = false;
            return {};
        }
        std::string text(reinterpret_cast<const char *>(bytes.data() + at), size);
        at += size;
        return text;
    }
};

// (false, and why: not a match replay, or cut short)
inline bool ReadReplayHead(ReplayIn &in, ReplayHead &head, std::string &error) {
    char magic[4] = {};
    in.Raw(magic, 4);
    if (!in.ok || memcmp(magic, kMatchMagic, 4) != 0 || in.U32() != kMatchFormat) {
        error = "Not a match replay this version reads.";
        return false;
    }
    head = {};
    head.game = in.Text();
    head.version = in.Text();
    head.stateHeader = in.Text();
    const uint64_t low = in.U32(), high = in.U32();
    head.when = static_cast<int64_t>(low | (high << 32));
    head.frames = in.U32();
    head.fought = in.U32();
    head.online = in.U32() != 0;
    head.label = in.Text();
    const uint32_t rounds = in.U32();
    for (uint32_t n = 0; n < rounds && in.ok && n < 1000; n++) {
        head.rounds.insert(in.U32());
    }
    const uint32_t features = in.U32();
    for (uint32_t n = 0; n < features && in.ok; n++) {
        std::string name = in.Text();
        head.features.push_back({std::move(name), static_cast<int>(in.U32())});
    }
    if (!in.ok) {
        error = "The replay's file is cut short.";
    }
    return in.ok;
}

// (a frame is a 60th of a second to the Neo Geo: its board runs at 59.18 Hz, close enough for a clock on a list)
inline std::string ReplayLength(uint32_t frames) { // "1:35"
    const uint32_t seconds = frames / 60;
    char text[24];
    snprintf(text, sizeof(text), "%u:%02u", seconds / 60, seconds % 60);
    return text;
}

// "Dec 03 21:40  1:35  Online vs Ann  P1 won  3 rounds"
inline std::string ReplayTitle(const ReplayHead &head) {
    char stamp[32] = "";
    const std::time_t when = static_cast<std::time_t>(head.when);
    if (const std::tm *local = std::localtime(&when)) {
        std::strftime(stamp, sizeof(stamp), "%b %d %H:%M", local);
    }
    const size_t rounds = head.rounds.size();
    return std::string(stamp) + "  " + ReplayLength(head.frames) + (head.label.empty() ? "" : "  " + head.label) +
           (rounds ? "  " + std::to_string(rounds) + (rounds == 1 ? " round" : " rounds") : "");
}

// The head of a match replay file, read from its first bytes (the launcher's list)
inline bool ReadMatchHead(const std::string &path, ReplayHead &head, std::string &error) {
    FILE *f = fopen(path.c_str(), "rb");
    if (!f) {
        error = "Can't read " + path;
        return false;
    }
    std::vector<uint8_t> bytes(kMatchHeadMost);
    bytes.resize(fread(bytes.data(), 1, bytes.size(), f));
    fclose(f);
    ReplayIn in(bytes);
    return ReadReplayHead(in, head, error);
}

} // namespace port
