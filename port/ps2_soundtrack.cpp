// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
#include "ps2_soundtrack.h"

#include "adx.h"
#include "data_disc.h"
#include "ogg_writer.h"

#include <zlib.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <thread>

namespace port {

namespace {

std::filesystem::path Path(const std::string &text) {
    return std::filesystem::path(std::u8string(text.begin(), text.end()));
}

std::string Hex(uint16_t number) {
    char text[8];
    snprintf(text, sizeof text, "%02X", number);
    return text;
}

std::string Lower(std::string text) {
    for (char &ch : text) {
        ch = static_cast<char>(tolower(static_cast<unsigned char>(ch)));
    }
    return text;
}

uint32_t Le32(const uint8_t *p) {
    return p[0] | p[1] << 8 | p[2] << 16 | static_cast<uint32_t>(p[3]) << 24;
}

// An archive of files (AFS) at a place on the disc: "AFS", 0 and how many it holds; where each is and its size; then
// where the list of their names is (48 bytes each, the name in the first 32). The music's is in some archives the first
// file of another (KOF's), or of another's first (The Last Blade's). The files by their names, in small letters and without a folder, and by
// their places ("#40"), as some archives' names are not the files' own.
bool ReadArchive(DataDisc &disc, DataDisc::File archive, std::map<std::string, DataDisc::File> &files) {
    constexpr uint32_t kMostFiles = 4096;
    files.clear();
    for (int depth = 0; depth < 3; depth++) {
        std::vector<uint8_t> head, list, names;
        if (archive.size < 24 || !disc.Read(archive.at, 8, head) || memcmp(head.data(), "AFS", 4) != 0) {
            return false;
        }
        const uint32_t count = Le32(&head[4]);
        if (count == 0 || count > kMostFiles || !disc.Read(archive.at + 8, (size_t{count} + 1) * 8, list)) {
            return false;
        }
        const auto place = [&](uint32_t i, DataDisc::File &file) {
            const uint32_t at = Le32(&list[size_t{i} * 8]), size = Le32(&list[size_t{i} * 8 + 4]);
            file = {archive.at + at, size};
            return uint64_t{at} + size <= archive.size;
        };
        DataDisc::File first, named;
        if (!place(0, first)) {
            return false;
        }
        if (disc.Read(first.at, 4, head) && memcmp(head.data(), "AFS", 4) == 0) {
            archive = first;
            continue;
        }
        if (!place(count, named) || named.size < size_t{count} * 48 || !disc.Read(named.at, size_t{count} * 48, names)) {
            return false;
        }
        for (uint32_t i = 0; i < count; i++) {
            const char *text = reinterpret_cast<const char *>(&names[size_t{i} * 48]);
            std::string name = Lower(std::string(text, strnlen(text, 32)));
            name = name.substr(name.find_last_of('/') + 1);
            DataDisc::File file;
            if (!place(i, file)) {
                return false;
            }
            files.emplace(name, file);
            files.emplace("#" + std::to_string(i), file);
        }
        return true;
    }
    return false;
}

uint32_t Checksum(const std::vector<uint8_t> &data) {
    return static_cast<uint32_t>(crc32(0, data.data(), static_cast<uInt>(data.size())));
}

} // namespace

bool IsPs2Disc(const neogecomp::Ps2Soundtrack &ps2, const std::string &disc) {
    DataDisc image;
    DataDisc::File archive;
    std::string error;
    return ps2.archive && image.Open(disc, error) && image.Find(ps2.archive, archive);
}

bool MakePs2Soundtrack(const neogecomp::Ps2Soundtrack &ps2, const std::vector<neogecomp::Song> &songs, const std::string &disc,
                       const std::string &folder, const std::function<void(const std::string &)> &say, std::string &error) {
    if (!ps2.archive) {
        error = "This game has no PlayStation 2 soundtrack.";
        return false;
    }
    DataDisc image;
    if (!image.Open(disc, error)) {
        return false;
    }
    DataDisc::File place;
    if (!image.Find(ps2.archive, place)) {
        error = std::string("This isn't the disc it needs: ") + ps2.disc + " (PlayStation 2, Japan).";
        return false;
    }
    say("Reading the disc");
    std::map<std::string, DataDisc::File> files, originals;
    if (!ReadArchive(image, place, files)) {
        error = "The disc's music can't be read: the image is damaged.";
        return false;
    }
    if (ps2.original && (!image.Find(ps2.original, place) || !ReadArchive(image, place, originals))) {
        originals.clear();
    }

    struct Piece {
        uint16_t number;
        DataDisc::File file;
        bool looped = false, made = false;
    };
    std::vector<Piece> pieces;
    std::map<uint16_t, uint32_t> boards; // (the original music's checksums, of the songs whose files are as long in both)
    for (const neogecomp::Song &song : songs) {
        std::string name = Lower(ps2.prefix + Hex(song.number) + ".adx");
        const auto own = std::find_if(ps2.files.begin(), ps2.files.end(), [&](const auto &f) { return f.number == song.number; });
        if (own != ps2.files.end()) {
            if (!own->name) {
                continue;
            }
            name = Lower(own->name);
        }
        const auto file = files.find(name);
        if (file == files.end()) {
            continue;
        }
        pieces.push_back({song.number, file->second});
        const auto original = originals.find(name);
        if (original != originals.end() && original->second.size == file->second.size) {
            std::vector<uint8_t> data;
            if (image.Read(original->second.at, static_cast<size_t>(original->second.size), data)) {
                boards[song.number] = Checksum(data);
            }
        }
    }
    if (pieces.empty()) {
        error = "The disc has none of the game's songs.";
        return false;
    }
    std::error_code ec;
    std::filesystem::create_directories(Path(folder), ec);
    if (!std::filesystem::is_directory(Path(folder), ec)) {
        error = "The folder " + folder + " can't be made.";
        return false;
    }

    // Each song read in the disc's order (a zip's is unpacked only once so), then made and written, a few at a time
    std::sort(pieces.begin(), pieces.end(), [](const Piece &a, const Piece &b) { return a.file.at < b.file.at; });
    size_t next = 0;
    std::atomic<bool> stop{false};
    int done = 0;
    std::mutex reading, telling;
    std::string failed;
    const auto fail = [&](const std::string &why) {
        std::lock_guard<std::mutex> hold(telling);
        failed = why;
        stop = true;
    };
    const auto work = [&] {
        while (!stop) {
            std::vector<uint8_t> data;
            Piece *piece = nullptr;
            {
                std::lock_guard<std::mutex> hold(reading);
                if (next == pieces.size()) {
                    return;
                }
                piece = &pieces[next++];
                if (!image.Read(piece->file.at, static_cast<size_t>(piece->file.size), data)) {
                    fail("The disc's song " + Hex(piece->number) + " can't be read.");
                    return;
                }
            }
            const std::string name = "PS2 " + Hex(piece->number) + ".ogg";
            const auto board = boards.find(piece->number);
            const bool same = board != boards.end() && board->second == Checksum(data);
            if (!same) {
                Adx song;
                if (!DecodeAdx(data, song)) {
                    fail("The disc's song " + Hex(piece->number) + " can't be read.");
                    return;
                }
                std::vector<std::pair<std::string, std::string>> tags;
                size_t samples = song.pcm.size() / 2;
                piece->looped = song.looped;
                if (song.looped) {
                    samples = song.loopEnd;
                    tags = {{"LOOPSTART", std::to_string(song.loopStart)}, {"LOOPLENGTH", std::to_string(song.loopEnd - song.loopStart)}};
                }
                const std::filesystem::path path = Path(folder) / name;
                std::filesystem::path part = path;
                part += ".part";
                const bool wrote = WriteOgg(part, song.pcm.data(), samples, song.rate, tags);
                std::error_code rename;
                if (wrote) {
                    std::filesystem::rename(part, path, rename);
                }
                if (!wrote || rename) {
                    std::filesystem::remove(part, rename);
                    fail("The file " + name + " can't be written in " + folder + ".");
                    return;
                }
                piece->made = true;
            }
            std::lock_guard<std::mutex> hold(telling);
            done++;
            say((same ? "The board's own: song " + Hex(piece->number) : "Made " + name) + " (" + std::to_string(done) + " of " +
                std::to_string(pieces.size()) + ")");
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
    std::sort(pieces.begin(), pieces.end(), [](const Piece &a, const Piece &b) { return a.number < b.number; });
    std::ofstream ini(Path(folder) / "soundtrack.ini", std::ios::binary);
    ini << "; The PlayStation 2 version's arranged soundtrack, made from the disc " << ps2.disc << ".\n"
        << "; Each section is a music command of the game's (songs.txt lists them), with the file it plays; the files'\n"
        << "; loops are in their tags. Made by the launcher's From a disc: made again, this file is written over.\n"
        << "volume = " << ps2.volume << "\n";
    for (const Piece &piece : pieces) {
        if (piece.made) {
            ini << "\n[" << Hex(piece.number) << "]\nfile = PS2 " << Hex(piece.number) << ".ogg\nloop = " << (piece.looped ? "yes" : "no")
                << "\n";
        }
    }
    ini.close();
    if (!ini) {
        error = "soundtrack.ini can't be written in " + folder + ".";
        return false;
    }
    return true;
}

} // namespace port
