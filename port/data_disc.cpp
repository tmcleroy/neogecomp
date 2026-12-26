// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
#include "data_disc.h"

#include "../recomp-common/archive.h"

#include <libchdr/chd.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>

namespace port {

namespace {

constexpr uint64_t kSector = 2048;

std::string Lower(std::string text) {
    for (char &ch : text) {
        ch = static_cast<char>(tolower(static_cast<unsigned char>(ch)));
    }
    return text;
}

std::filesystem::path Path(const std::string &text) {
    return std::filesystem::path(std::u8string(text.begin(), text.end()));
}

std::string Ending(const std::string &name) {
    const auto ending = Path(name).extension().u8string();
    return Lower(std::string(ending.begin(), ending.end()));
}

uint32_t Le32(const uint8_t *p) {
    return p[0] | p[1] << 8 | p[2] << 16 | static_cast<uint32_t>(p[3]) << 24;
}

bool Seek(FILE *file, uint64_t at) {
#ifdef _WIN32
    return _fseeki64(file, static_cast<int64_t>(at), SEEK_SET) == 0;
#else
    return fseeko(file, static_cast<off_t>(at), SEEK_SET) == 0;
#endif
}

} // namespace

struct DataDisc::Source {
    FILE *file = nullptr;
    chd_file *chd = nullptr;
    uint32_t hunkBytes = 0, hunks = 0, have = UINT32_MAX;
    std::vector<uint8_t> hunk;
    recomp::Archive archive;
    std::unique_ptr<recomp::ArchiveFile> archived;
    ~Source() {
        if (chd) {
            chd_close(chd);
        }
        if (file) {
            fclose(file);
        }
    }
};

DataDisc::DataDisc() = default;
DataDisc::~DataDisc() = default;

bool DataDisc::Open(const std::string &path, std::string &error) {
    m_source = std::make_unique<Source>();
    Source &source = *m_source;
    const std::string ending = Ending(path);
    const auto image = [](const std::string &e) { return e == ".iso" || e == ".bin" || e == ".img"; };
    if (ending == ".zip") {
        if (!source.archive.Open(path)) {
            error = "It isn't a .zip that can be read.";
            return false;
        }
        const recomp::Archive::Entry *found = nullptr;
        for (const recomp::Archive::Entry &e : source.archive.entries) {
            if (image(Ending(e.name)) && (!found || e.size > found->size)) {
                found = &e;
            }
        }
        if (found) {
            source.archived = source.archive.OpenFile(*found);
        }
        if (!source.archived) {
            error = "It holds no disc image (.iso) that can be read.";
            return false;
        }
    } else if (image(ending) || ending == ".chd") {
#ifdef _WIN32
        source.file = _wfopen(Path(path).c_str(), L"rb");
#else
        source.file = fopen(Path(path).c_str(), "rb");
#endif
        if (!source.file) {
            error = "It can't be read.";
            return false;
        }
        if (ending == ".chd") {
            if (chd_open_file(source.file, CHD_OPEN_READ, nullptr, &source.chd) != CHDERR_NONE) {
                source.chd = nullptr;
                error = "It isn't a .chd that can be read.";
                return false;
            }
            const chd_header *header = chd_get_header(source.chd);
            source.hunkBytes = header->hunkbytes;
            source.hunks = header->totalhunks;
            source.hunk.resize(source.hunkBytes);
        }
    } else {
        error = "Choose the disc's .iso, a .zip holding it, or a .chd.";
        return false;
    }
    // Where a sector's data is: a DVD's or a plain image's sectors are only that; a CD's raw ones have 16 or 24 bytes
    // ahead of it, and a CD's .chd keeps 96 more after each. The disc's own description, sector 16, begins 1, "CD001".
    static constexpr uint32_t kShapes[][2] = {{2048, 0}, {2352, 24}, {2352, 16}, {2448, 0}, {2448, 24}, {2448, 16}};
    for (const auto &shape : kShapes) {
        uint8_t start[6];
        if (ReadRaw(uint64_t{16} * shape[0] + shape[1], start, sizeof start) && memcmp(start, "\1CD001", 6) == 0) {
            m_stride = shape[0];
            m_offset = shape[1];
            return true;
        }
    }
    error = "It isn't an image of a disc with files.";
    return false;
}

bool DataDisc::ReadRaw(uint64_t at, uint8_t *out, size_t count) {
    Source &source = *m_source;
    if (source.archived) {
        return at + count <= source.archived->size && source.archived->ReadAt(at, out, count);
    }
    if (!source.chd) {
        return Seek(source.file, at) && fread(out, 1, count, source.file) == count;
    }
    while (count) {
        const uint64_t which = at / source.hunkBytes;
        const size_t from = static_cast<size_t>(at % source.hunkBytes), some = std::min<size_t>(count, source.hunkBytes - from);
        if (which >= source.hunks) {
            return false;
        }
        if (which != source.have) {
            source.have = UINT32_MAX;
            if (chd_read(source.chd, static_cast<uint32_t>(which), source.hunk.data()) != CHDERR_NONE) {
                return false;
            }
            source.have = static_cast<uint32_t>(which);
        }
        memcpy(out, source.hunk.data() + from, some);
        at += some;
        out += some;
        count -= some;
    }
    return true;
}

bool DataDisc::Read(uint64_t at, size_t count, std::vector<uint8_t> &out) {
    out.resize(count);
    if (m_stride == kSector) {
        return ReadRaw(at, out.data(), count);
    }
    for (size_t done = 0; done < count;) {
        const uint64_t place = at + done;
        const size_t from = static_cast<size_t>(place % kSector), some = std::min<size_t>(count - done, kSector - from);
        if (!ReadRaw(place / kSector * m_stride + m_offset + from, out.data() + done, some)) {
            return false;
        }
        done += some;
    }
    return true;
}

// A folder is a file of records: a record's length, where the file is (its sector) at 2, its size at 10, whether it is a
// folder at 25, its name's length at 32 and the name, ";1" after it. No record crosses a sector's end.
bool DataDisc::Find(const std::string &path, File &file) {
    constexpr size_t kMostFolder = 4 << 20;
    std::vector<uint8_t> data;
    if (!m_source || !Read(16 * kSector, kSector, data)) {
        return false;
    }
    uint64_t at = Le32(&data[156 + 2]) * kSector, size = Le32(&data[156 + 10]);
    for (size_t from = 0;;) {
        const size_t slash = path.find('/', from);
        const std::string want = Lower(path.substr(from, slash == std::string::npos ? std::string::npos : slash - from));
        if (size > kMostFolder || !Read(at, static_cast<size_t>(size), data)) {
            return false;
        }
        bool found = false;
        for (size_t i = 0; i + 33 < data.size() && !found;) {
            const size_t length = data[i];
            if (length == 0) {
                i = (i / kSector + 1) * kSector;
                continue;
            }
            const size_t letters = data[i + 32];
            if (length < 34 || i + length > data.size() || 33 + letters > length) {
                return false;
            }
            std::string name(reinterpret_cast<const char *>(&data[i + 33]), letters);
            name = Lower(name.substr(0, name.find(';')));
            const bool folder = data[i + 25] & 2;
            if (name == want && folder == (slash != std::string::npos)) {
                at = Le32(&data[i + 2]) * kSector;
                size = Le32(&data[i + 10]);
                found = true;
            }
            i += length;
        }
        if (!found) {
            return false;
        }
        if (slash == std::string::npos) {
            file.at = at;
            file.size = size;
            return true;
        }
        from = slash + 1;
    }
}

} // namespace port
