// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp; from cps2recomp: https://github.com/tmcleroy/cps2recomp
// A file's whole contents
#pragma once

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace neogecomp {

inline bool ReadWholeFile(const std::string &path, std::vector<uint8_t> &data) {
    FILE *f = fopen(path.c_str(), "rb");
    if (!f) {
        return false;
    }
    fseek(f, 0, SEEK_END);
    const long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    data.resize(size > 0 ? static_cast<size_t>(size) : 0);
    const size_t got = fread(data.data(), 1, data.size(), f);
    fclose(f);
    return got == data.size();
}

} // namespace neogecomp
