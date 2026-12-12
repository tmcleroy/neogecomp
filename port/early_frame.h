// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp; from cps2recomp.
//
// Early frame (the Game page's Input latency): a press starts the next frame at once, before the board's own read of
// the controls. What is meant together lands a few milliseconds apart, though: two buttons (KOF roll/CD, SamSho AB/CD),
// or a fireball's button and its last forward. So until the board would have read the controls, that frame is put back
// and run again with what has come since, and shown in place of the one before. A frame with a button's change in it
// then has what the board would have read, directions and all: the buttons and what they are pressed with are never
// apart where the board has them together. A direction after a direction, with no button, is not added: each has its
// own frame, so a motion is never shortened.
#pragma once

#include <cstdint>

namespace port {

// The buttons and the directions (machine/inputs.h: kInButton1..4, kInUp..kInRight) a frame is run again for
inline constexpr uint16_t kEarlyDirections = 0x0Fu, kEarlyButtons = 0xF0u;

// A player's controls for a frame run early with `read` (the frame before it with `before`), now that `held` is held:
// `read` itself where there is nothing to run it again for. A button the frame had that is let go again is a tap, which
// the next frame ends.
inline constexpr uint16_t EarlyAmended(uint16_t before, uint16_t read, uint16_t held) {
    const uint16_t had = static_cast<uint16_t>((before ^ read) & kEarlyButtons);
    const uint16_t since = static_cast<uint16_t>((read ^ held) & (kEarlyButtons | kEarlyDirections));
    return (had || (since & kEarlyButtons)) && !(had & since) ? static_cast<uint16_t>(read ^ since) : read;
}

// ... both players' (16 bits each: P1 in bits 0..15, P2 in bits 16..31)
template <uint16_t (*Rule)(uint16_t, uint16_t, uint16_t) = EarlyAmended>
constexpr uint64_t EarlyAmendedAll(uint64_t before, uint64_t read, uint64_t held) {
    uint64_t all = 0;
    for (int at = 0; at < 32; at += 16) {
        all |= static_cast<uint64_t>(Rule(static_cast<uint16_t>(before >> at), static_cast<uint16_t>(read >> at),
                                          static_cast<uint16_t>(held >> at))) << at;
    }
    return all;
}

// Pack two players' controls (low 8 bits each: directions + A/B/C/D)
inline constexpr uint64_t PackEarlyControls(uint32_t p1, uint32_t p2) {
    return static_cast<uint64_t>(p1 & 0xFFu) | (static_cast<uint64_t>(p2 & 0xFFu) << 16);
}

// What a look at the controls, in the wait for the next frame, says to do
enum class EarlyStep { Wait, Again, Start };

// The last frame's controls (`read`, the frame's before it `before`) and those held now. `pending`: the last frame can
// be run again, until the first look that is `due` (the board would have read its controls by now, and the next frame
// may start), and for that one too: what it sees may have come before, since the look before it or while the frame was
// run and shown. Then the frame is settled, run again or not.
// `may`: a frame can be run again now, without which none is started early.
template <uint16_t (*Rule)(uint16_t, uint16_t, uint16_t) = EarlyAmended>
constexpr EarlyStep EarlyLook(uint64_t before, uint64_t read, uint64_t held, bool pending, bool due, bool may) {
    if (pending && EarlyAmendedAll<Rule>(before, read, held) != read) {
        return EarlyStep::Again;
    }
    return due && may && held != read ? EarlyStep::Start : EarlyStep::Wait;
}

} // namespace port
