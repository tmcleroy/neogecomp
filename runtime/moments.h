// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// The training tools' memory of a small board (the Neo Geo's whole state is about 350 KB): a moment of play is the
// whole board written out (Board::Serialize), and the moments of the last minute or so are kept as the 4 KB pages of
// it that changed from one to the next. The board need not be the same size each time: a moment keeps the size it
// was then too, and a page of another size, or that only one of the two has, counts as changed.
#pragma once

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <deque>
#include <vector>

namespace neogecomp {

class Moments {
public:
    size_t limitMoments = 900;
    size_t limitBytes = 256u << 20;

    void Clear() {
        m_begun = false;
        m_moments.clear();
        m_bytes = 0;
        m_frames = 0;
    }
    // A frame was run since the last moment
    void Note() {
        m_frames++;
    }
    // A moment kept now: `state` is the board as it is
    void Keep(const std::vector<uint8_t> &state) {
        if (!m_begun) {
            Clear();
            m_last = state;
            m_begun = true;
            return;
        }
        Moment m;
        m.size = m_last.size();
        // (a page is kept as it was when it differs, or is of another size now: the last page of either, and every
        // page that only one of them has)
        const size_t most = std::max(m.size, state.size());
        size_t bytes = 0;
        for (size_t at = 0; at < most; at += kPage) {
            const size_t was = PageSize(m.size, at), is = PageSize(state.size(), at);
            if (was != is || std::memcmp(&m_last[at], &state[at], was) != 0) {
                m.pages.push_back(static_cast<uint32_t>(at / kPage));
                bytes += was;
            }
        }
        m.pages.shrink_to_fit();
        // (the pages as they were, in one allocation of just their size)
        m.before.resize(bytes);
        size_t to = 0;
        for (uint32_t page : m.pages) {
            const size_t at = static_cast<size_t>(page) * kPage, was = PageSize(m.size, at);
            if (was) {
                std::memcpy(&m.before[to], &m_last[at], was);
            }
            to += was;
        }
        m_last.resize(state.size());
        for (uint32_t page : m.pages) {
            const size_t at = static_cast<size_t>(page) * kPage, is = PageSize(state.size(), at);
            if (is) {
                std::memcpy(&m_last[at], &state[at], is);
            }
        }
        m_frames = 0;
        m_bytes += m.Bytes();
        m_moments.push_back(std::move(m));
        while (!m_moments.empty() && (m_moments.size() > limitMoments || Bytes() > limitBytes)) {
            // (the oldest goes: the timeline begins at the moment after it now)
            m_bytes -= m_moments.front().Bytes();
            m_moments.pop_front();
        }
    }
    // Back to the last moment kept; from there, to the one before it. The board as it was then, or nullptr when
    // there is none further back
    const std::vector<uint8_t> *StepBack() {
        if (!m_begun || (!m_frames && m_moments.empty())) {
            return nullptr;
        }
        if (!m_frames) {
            const Moment &m = m_moments.back();
            m_last.resize(m.size);
            size_t from = 0;
            for (uint32_t page : m.pages) {
                const size_t at = static_cast<size_t>(page) * kPage, was = PageSize(m.size, at);
                if (was) {
                    std::memcpy(&m_last[at], &m.before[from], was);
                }
                from += was;
            }
            m_bytes -= m.Bytes();
            m_moments.pop_back();
        }
        m_frames = 0;
        return &m_last;
    }
    bool Begun() const {
        return m_begun;
    }
    uint32_t Frames() const {
        return m_frames;
    }
    size_t Count() const {
        return m_moments.size();
    }
    // What is held, all told (limitBytes is of this): the moments as allocated, and the board at the last
    size_t Bytes() const {
        return m_bytes + m_last.capacity();
    }

private:
    static constexpr size_t kPage = 0x1000;
    // (the bytes of the page at `at` in a state of `size`: none past its end)
    static size_t PageSize(size_t size, size_t at) {
        return at < size ? std::min(kPage, size - at) : 0;
    }
    struct Moment {
        size_t size = 0;             // the board's size then
        std::vector<uint32_t> pages; // the pages that differ from the moment before
        std::vector<uint8_t> before; // (as they were then)
        size_t Bytes() const {       // (as allocated)
            return sizeof(Moment) + pages.capacity() * 4 + before.capacity();
        }
    };
    bool m_begun = false;
    uint32_t m_frames = 0;       // (frames run since the last moment)
    std::vector<uint8_t> m_last; // the board at the last moment
    std::deque<Moment> m_moments;
    size_t m_bytes = 0;
};

} // namespace neogecomp
