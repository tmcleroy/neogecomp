// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
//
// A disc's files, from an image the player dumped: an .iso (or a CD's raw .bin), a .zip holding one, read in place, or a
// .chd (read with libchdr). Only read. Used for a custom soundtrack made from a PlayStation 2 disc (port/ps2_soundtrack.h).
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace port {

class DataDisc {
public:
    struct File {
        uint64_t at = 0; // (its first byte, counted in the disc's 2048-byte sectors of data)
        uint64_t size = 0;
    };
    DataDisc();
    ~DataDisc();
    // False, with `error` saying why, if it is not an image with files that this reads
    bool Open(const std::string &path, std::string &error);
    // A file by its whole path on the disc, small and capital letters alike ("ADX/BGM.AFS")
    bool Find(const std::string &path, File &file);
    // `count` bytes from `at` (as File::at counts). A zip is unpacked as it is read: reads that go forward are quick.
    // One thread at a time.
    bool Read(uint64_t at, size_t count, std::vector<uint8_t> &out);

private:
    struct Source;
    bool ReadRaw(uint64_t at, uint8_t *out, size_t count);
    std::unique_ptr<Source> m_source;
    uint32_t m_stride = 2048, m_offset = 0; // (a raw sector's size, and where its data is in it)
};

} // namespace port
