// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
//
// Writes an Ogg Vorbis file: a custom soundtrack made from a disc (port/ngcd_soundtrack.h, port/ps2_soundtrack.h).
#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

namespace port {

// `samples` stereo samples (left, right, 16-bit) at `rate`, with the tags given (LOOPSTART, LOOPLENGTH). False if the
// file cannot be written.
bool WriteOgg(const std::filesystem::path &path, const int16_t *pcm, size_t samples, int rate,
              const std::vector<std::pair<std::string, std::string>> &tags);

} // namespace port
