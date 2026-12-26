// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
#include "ogg_writer.h"

#include <vorbis/vorbisenc.h>

#include <algorithm>
#include <fstream>

namespace port {

namespace {
constexpr float kQuality = 0.5f; // (Vorbis's quality, about 160 kbit/s for this music)
}

bool WriteOgg(const std::filesystem::path &path, const int16_t *pcm, size_t samples, int rate,
              const std::vector<std::pair<std::string, std::string>> &tags) {
    std::ofstream file(path, std::ios::binary);
    if (!file) {
        return false;
    }
    vorbis_info info;
    vorbis_info_init(&info);
    if (vorbis_encode_init_vbr(&info, 2, rate, kQuality) != 0) {
        vorbis_info_clear(&info);
        return false;
    }
    vorbis_comment comment;
    vorbis_comment_init(&comment);
    vorbis_comment_add_tag(&comment, "ENCODER", "neogecomp");
    for (const auto &[key, value] : tags) {
        vorbis_comment_add_tag(&comment, key.c_str(), value.c_str());
    }
    vorbis_dsp_state dsp;
    vorbis_block block;
    vorbis_analysis_init(&dsp, &info);
    vorbis_block_init(&dsp, &block);
    ogg_stream_state stream;
    ogg_stream_init(&stream, 0x4E47 + static_cast<int>(samples & 0xFFFF)); // (any serial number)
    ogg_page page;
    ogg_packet packet;
    auto writePage = [&] {
        file.write(reinterpret_cast<const char *>(page.header), page.header_len);
        file.write(reinterpret_cast<const char *>(page.body), page.body_len);
    };
    {
        ogg_packet head, headComment, headCode;
        vorbis_analysis_headerout(&dsp, &comment, &head, &headComment, &headCode);
        ogg_stream_packetin(&stream, &head);
        ogg_stream_packetin(&stream, &headComment);
        ogg_stream_packetin(&stream, &headCode);
        while (ogg_stream_flush(&stream, &page)) {
            writePage();
        }
    }
    constexpr size_t kStep = 4096;
    for (size_t at = 0;; at += kStep) {
        const size_t count = at < samples ? std::min(kStep, samples - at) : 0;
        if (count) {
            float **buffer = vorbis_analysis_buffer(&dsp, static_cast<int>(count));
            for (size_t i = 0; i < count; i++) {
                buffer[0][i] = pcm[2 * (at + i)] / 32768.0f;
                buffer[1][i] = pcm[2 * (at + i) + 1] / 32768.0f;
            }
        }
        vorbis_analysis_wrote(&dsp, static_cast<int>(count)); // (0: the end)
        while (vorbis_analysis_blockout(&dsp, &block) == 1) {
            vorbis_analysis(&block, nullptr);
            vorbis_bitrate_addblock(&block);
            while (vorbis_bitrate_flushpacket(&dsp, &packet)) {
                ogg_stream_packetin(&stream, &packet);
                while (ogg_stream_pageout(&stream, &page)) {
                    writePage();
                }
            }
        }
        if (!count) {
            break;
        }
    }
    while (ogg_stream_flush(&stream, &page)) {
        writePage();
    }
    ogg_stream_clear(&stream);
    vorbis_block_clear(&block);
    vorbis_dsp_clear(&dsp);
    vorbis_comment_clear(&comment);
    vorbis_info_clear(&info);
    return static_cast<bool>(file);
}

} // namespace port
