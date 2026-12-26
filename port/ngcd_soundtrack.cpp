// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
#include "ngcd_soundtrack.h"

#include "cd_audio.h"
#include "ogg_writer.h"

#include <zlib.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <set>
#include <thread>

namespace port {

namespace {

constexpr int kRate = 44100;

std::filesystem::path Path(const std::string &text) {
    return std::filesystem::path(std::u8string(text.begin(), text.end()));
}

std::string TrackFile(int number) {
    char name[32];
    snprintf(name, sizeof name, "Track %02d.ogg", number);
    return name;
}

// The second (`n` samples) after a loop's end, faded into the second after its start, so that the music goes on
// where the loop goes back: out[k] = cos(a) * g(k) * end[k] + sin(a) * start[k], a going from 0 to pi/2 over the n
// samples (the two at one loudness when they are unrelated music). With `level`, g brings the end's side, as it is
// heard against the start's, to the loudness that goes smoothly from the end's own to the start's: from each 25 ms's
// loudness of the two and how alike they are (r), the g for which
//   g^2 wo^2 Pe + 2 r g wo wi sqrt(Pe Ps) + wi^2 Ps = (1 - wi^2) Pe + wi^2 Ps
// (two copies of the same music, r = 1: a fade at one loudness; unrelated music, r = 0: g = 1), held within 9 dB.
// Without, g is 1.
std::vector<int16_t> JoinLoop(const std::vector<int16_t> &pcm, size_t end, size_t start, size_t n, bool level) {
    const double kPi = 3.14159265358979323846;
    std::vector<double> gain(n, 1.0);
    if (level) {
        const size_t window = std::max<size_t>(n / 40, 1);
        const size_t windows = (n + window - 1) / window;
        std::vector<double> points(windows);
        for (size_t w = 0; w < windows; w++) {
            double pe = 0, ps = 0, both = 0;
            const size_t from = w * window, to = std::min(n, from + window);
            for (size_t k = from; k < to; k++) {
                for (size_t c = 0; c < 2; c++) {
                    const double e = pcm[2 * (end + k) + c], s = pcm[2 * (start + k) + c];
                    pe += e * e;
                    ps += s * s;
                    both += e * s;
                }
            }
            const double count = static_cast<double>(to - from);
            pe = std::max(pe / count, 1.0);
            ps = std::max(ps / count, 1.0);
            const double r = std::clamp(both / count / std::sqrt(pe * ps), -1.0, 1.0);
            const double middle = (static_cast<double>(from + to) / 2.0 + 0.5) / static_cast<double>(n) * (kPi / 2);
            const double wo = std::cos(middle), wi = std::sin(middle);
            const double target = (1 - wi * wi) * pe + wi * wi * ps;
            const double a = wo * wo * pe, b = r * wo * wi * std::sqrt(pe * ps), c = wi * wi * ps - target;
            double g = a > 0 ? (-b + std::sqrt(std::max(b * b - a * c, 0.0))) / a : 2.818;
            points[w] = std::clamp(g, 1 / 2.818, 2.818);
        }
        for (size_t k = 0; k < n; k++) { // (between the windows' middles, a straight line)
            const double at = (static_cast<double>(k) + 0.5) / static_cast<double>(window) - 0.5;
            const size_t w = static_cast<size_t>(std::clamp(at, 0.0, static_cast<double>(windows - 1)));
            const size_t next = std::min(w + 1, windows - 1);
            const double f = std::clamp(at - static_cast<double>(w), 0.0, 1.0);
            gain[k] = points[w] + (points[next] - points[w]) * f;
        }
    }
    std::vector<int16_t> out(2 * n);
    for (size_t k = 0; k < n; k++) {
        const double a = (static_cast<double>(k) + 0.5) / static_cast<double>(n) * (kPi / 2);
        for (size_t c = 0; c < 2; c++) {
            const double v = std::cos(a) * gain[k] * pcm[2 * (end + k) + c] + std::sin(a) * pcm[2 * (start + k) + c];
            out[2 * k + c] = static_cast<int16_t>(std::lround(std::clamp(v, -32768.0, 32767.0)));
        }
    }
    return out;
}

} // namespace

bool MakeCdSoundtrack(const neogecomp::CdSoundtrack &cd, const std::string &disc, const std::string &folder,
                      const std::function<void(const std::string &)> &say, std::string &error) {
    using Join = neogecomp::CdSoundtrack::Join;
    if (cd.songs.empty()) {
        error = "This game has no Neo Geo CD soundtrack.";
        return false;
    }
    CdAudio image;
    if (!image.Open(disc, error)) {
        return false;
    }
    // The tracks the songs play, each checked: one of another length is another disc's (or another version's)
    std::set<int> wanted;
    std::map<int, bool> looped;
    for (const auto &song : cd.songs) {
        wanted.insert(song.track);
        looped[song.track] = looped[song.track] || !song.once;
    }
    const std::string which = std::string("It needs the Neo Geo CD disc ") + cd.disc + " (or another region's with the same music).";
    std::set<int> needed = wanted; // (and the second tracks of the songs in two)
    for (const auto &next : cd.next) {
        needed.insert(next.with);
    }
    for (int number : needed) {
        const auto expected = std::find_if(cd.tracks.begin(), cd.tracks.end(), [&](const auto &t) { return t.number == number; });
        const CdAudio::Track *track = image.Find(number);
        if (!track || !track->audio) {
            error = "This disc has no music track " + std::to_string(number) + ". " + which;
            return false;
        }
        if (expected != cd.tracks.end() && track->sectors * 588 != expected->samples) {
            error = "This disc's track " + std::to_string(number) + " isn't the game's. " + which;
            return false;
        }
    }
    std::error_code ec;
    std::filesystem::create_directories(Path(folder), ec);
    if (!std::filesystem::is_directory(Path(folder), ec)) {
        error = "The folder " + folder + " can't be made.";
        return false;
    }

    // Each track read, joined and written, a few at a time (a track is up to 120 MB of samples while it is made)
    const std::vector<int> tracks(wanted.begin(), wanted.end());
    std::atomic<size_t> next{0};
    std::atomic<int> done{0};
    std::mutex lock;
    std::string failed;
    std::vector<int> unlike; // (tracks of the right length whose checksum is not the one listed: another dump)
    auto work = [&] {
        for (size_t i = next++; i < tracks.size(); i = next++) {
            const int number = tracks[i];
            std::vector<int16_t> pcm;
            if (!image.Read(number, pcm)) {
                std::lock_guard<std::mutex> hold(lock);
                failed = "This disc's track " + std::to_string(number) + " can't be read.";
                return;
            }
            // (whether a track's samples are the ones listed)
            const auto listed = [&](int track, const std::vector<int16_t> &data) {
                const auto expected = std::find_if(cd.tracks.begin(), cd.tracks.end(), [&](const auto &t) { return t.number == track; });
                return expected == cd.tracks.end() ||
                       expected->crc == static_cast<uint32_t>(crc32(0, reinterpret_cast<const Bytef *>(data.data()),
                                                                    static_cast<uInt>(data.size() * sizeof(int16_t))));
            };
            bool alike = listed(number, pcm);
            const auto second = std::find_if(cd.next.begin(), cd.next.end(), [&](const auto &n) { return n.track == number; });
            if (second != cd.next.end()) {
                std::vector<int16_t> rest;
                if (!image.Read(second->with, rest) || 2 * size_t{second->at} > pcm.size() || 2 * size_t{second->from} > rest.size()) {
                    std::lock_guard<std::mutex> hold(lock);
                    failed = "This disc's track " + std::to_string(second->with) + " can't be read.";
                    return;
                }
                alike = listed(second->with, rest) && alike;
                pcm.resize(2 * size_t{second->at});
                pcm.insert(pcm.end(), rest.begin() + static_cast<std::ptrdiff_t>(2 * size_t{second->from}), rest.end());
            }
            const size_t samples = pcm.size() / 2;
            const auto loop = std::find_if(cd.loops.begin(), cd.loops.end(), [&](const auto &l) { return l.track == number; });
            std::vector<std::pair<std::string, std::string>> tags;
            size_t keep = samples;
            std::vector<int16_t> joined;
            if (looped[number] && loop != cd.loops.end() && loop->end <= samples && loop->start < loop->end) {
                const size_t n = static_cast<size_t>(std::lround(cd.blend * kRate));
                const int64_t shift = loop->join == Join::Copy ? loop->shift : 0;
                const int64_t from = static_cast<int64_t>(loop->end) + shift;
                const bool blend = loop->join != Join::Cut && n && from >= 0 && static_cast<size_t>(from) + n <= samples &&
                                   loop->start + n <= loop->end;
                if (blend) {
                    joined = JoinLoop(pcm, static_cast<size_t>(from), loop->start, n, loop->join != Join::Blend);
                    keep = loop->end;
                    tags = {{"LOOPSTART", std::to_string(loop->start + n)}, {"LOOPLENGTH", std::to_string(loop->end - loop->start)}};
                } else {
                    keep = loop->end;
                    tags = {{"LOOPSTART", std::to_string(loop->start)}, {"LOOPLENGTH", std::to_string(loop->end - loop->start)}};
                }
            }
            if (!joined.empty()) {
                pcm.resize(2 * keep);
                pcm.insert(pcm.end(), joined.begin(), joined.end());
                keep = pcm.size() / 2;
            }
            const std::filesystem::path path = Path(folder) / TrackFile(number);
            std::filesystem::path part = path;
            part += ".part";
            const bool wrote = WriteOgg(part, pcm.data(), keep, kRate, tags);
            std::error_code rename;
            if (wrote) {
                std::filesystem::rename(part, path, rename);
            }
            std::lock_guard<std::mutex> hold(lock);
            if (!wrote || rename) {
                std::filesystem::remove(part, rename);
                failed = "The file " + TrackFile(number) + " can't be written in " + folder + ".";
                return;
            }
            if (!alike) {
                unlike.push_back(number);
            }
            say("Made " + TrackFile(number) + " (" + std::to_string(++done) + " of " + std::to_string(tracks.size()) + ")");
        }
    };
    const unsigned threads = std::clamp(std::thread::hardware_concurrency() / 2, 1u, 4u);
    std::vector<std::thread> pool;
    for (unsigned t = 0; t < threads; t++) {
        pool.emplace_back(work);
    }
    for (std::thread &t : pool) {
        t.join();
    }
    if (!failed.empty()) {
        error = failed;
        return false;
    }

    // soundtrack.ini: which music command plays which file (port/soundtrack.h)
    std::ofstream ini(Path(folder) / "soundtrack.ini", std::ios::binary);
    ini << "; The Neo Geo CD version's soundtrack, made from the disc " << cd.disc << ".\n"
        << "; Each section is a music command of the game's (songs.txt lists them), with the file it plays; the files'\n"
        << "; loops are in their tags. Made by the launcher's From a Neo Geo CD: made again, this file is written over.\n"
        << "volume = " << cd.volume << "\n";
    for (const auto &song : cd.songs) {
        char section[16];
        snprintf(section, sizeof section, "%02X", song.number);
        ini << "\n[" << section << "]\nfile = " << TrackFile(song.track) << "\n";
        if (song.once) {
            ini << "loop = no\n";
        }
    }
    ini.close();
    if (!ini) {
        error = "soundtrack.ini can't be written in " + folder + ".";
        return false;
    }
    if (!unlike.empty()) {
        std::string list;
        for (int number : unlike) {
            list += (list.empty() ? "" : ", ") + std::to_string(number);
        }
        say("Note: tracks " + list + " are another dump's (their checksums differ): their loops may be a little off.");
    }
    return true;
}

} // namespace port
