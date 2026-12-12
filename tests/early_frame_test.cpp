// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
//
// Early frame (port/early_frame.h): buttons and directions pressed together are read together (KOF roll A+B, CD,
// fireball direction + button), pure direction motions are never shortened, and a released tap is kept for the next
// frame. No game data. Built only when asked for (ninja early-frame-test).
#include "../machine/inputs.h"
#include "../port/early_frame.h"

#include <cstdio>

namespace {

int failed = 0;

void Expect(bool ok, const char *what) {
    printf("%s: %s\n", ok ? "ok" : "FAIL", what);
    failed += !ok;
}

} // namespace

int main() {
    using namespace neogecomp;
    using namespace port;

    // 1. Two-button chord (A then A+B before due): amended to A+B
    Expect(EarlyAmended(0, kInButton1, kInButton1 | kInButton2) == (kInButton1 | kInButton2),
           "A then A+B amends to A+B (roll)");
    // 2. Three-button chord (A then A+B+C): amended to A+B+C (KOF MAX / BC)
    Expect(EarlyAmended(0, kInButton1, kInButton1 | kInButton2 | kInButton3) == (kInButton1 | kInButton2 | kInButton3),
           "A then A+B+C amends to A+B+C");
    // 3. Button first, then direction (A then A+Right): amended to A+Right (throw / command normal)
    Expect(EarlyAmended(0, kInButton1, kInButton1 | kInRight) == (kInButton1 | kInRight),
           "A then A+Right amends to A+Right");
    // 4. Direction first, then button (Right then Right+A): amended to Right+A (fireball end)
    Expect(EarlyAmended(kInDown, kInRight, kInRight | kInButton1) == (kInRight | kInButton1),
           "Right then Right+A amends to Right+A");
    // 5. Pure direction motion (Down -> Down+Right -> Right, no buttons): NEVER amended (motion not shortened)
    Expect(EarlyAmended(0, kInDown, kInDown | kInRight) == kInDown,
           "Down then Down+Right (no button) does not amend");
    Expect(EarlyAmended(kInDown, kInDown | kInRight, kInRight) == (kInDown | kInRight),
           "Down+Right then Right (no button) does not amend");
    // 6. Tap released before due (0 -> A -> 0): NOT amended (the tap stays in this frame, next frame releases it)
    Expect(EarlyAmended(0, kInButton1, 0) == kInButton1,
           "A released before due keeps A in this frame");
    // 7. EarlyLook state transitions
    const uint64_t p0 = 0, pA = PackEarlyControls(kInButton1, 0), pAB = PackEarlyControls(kInButton1 | kInButton2, 0);
    Expect(EarlyLook(p0, pA, pAB, true, false, true) == EarlyStep::Again,
           "pending + chord before due -> Again");
    Expect(EarlyLook(p0, pA, pAB, true, true, true) == EarlyStep::Again,
           "pending + chord at due -> Again");
    Expect(EarlyLook(p0, pA, pA, false, true, true) == EarlyStep::Wait,
           "settled + unchanged at due -> Wait");
    Expect(EarlyLook(p0, p0, pA, false, true, true) == EarlyStep::Start,
           "settled + new press at due -> Start");
    Expect(EarlyLook(p0, p0, pA, false, false, true) == EarlyStep::Wait,
           "not due + new press -> Wait (never more than 1 frame early)");
    Expect(EarlyLook(p0, p0, pA, false, true, false) == EarlyStep::Wait,
           "may=false + new press at due -> Wait");

    printf(failed ? "early-frame-test: %d FAILED\n" : "early-frame-test: all ok\n", failed);
    return failed ? 1 : 0;
}
