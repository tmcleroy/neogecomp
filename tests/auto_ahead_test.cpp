// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
//
// Run-ahead's Auto (port/auto_ahead.h) on made-up frame times: up a level after 3 s when the next fits, not when it
// does not, down at once on a stretch of late frames, not for a stray one, and a step up taken back waits longer
// before the next. No game data. Built only when asked for (ninja auto-ahead-test); CI runs it.
#include "../port/auto_ahead.h"

#include <cstdio>

namespace {

int failed = 0;

void Expect(bool ok, const char *what) {
    printf("%s: %s\n", ok ? "ok" : "FAIL", what);
    failed += !ok;
}

// (n frames of `host` ms, `board` ms of it a board frame's work, the rest the frame's other work)
void Run(neogecomp::AutoAhead &a, int n, double host, double board) {
    for (int i = 0; i < n; i++) {
        a.Frame(host, host - board, board);
    }
}

} // namespace

int main() {
    constexpr double kFrame = 16.7;
    {
        // (a fast machine: 1 ms of other work, 2 of a board frame: 1 + 2x2 and 1 + 3x2 fit in 14.2)
        neogecomp::AutoAhead a(kFrame);
        a.Reset();
        Run(a, 179, 3, 2);
        Expect(a.Level() == 0, "no step up before 3 s");
        Run(a, 1, 3, 2);
        Expect(a.Level() == 1, "up to 1 after 3 s, the next fitting");
        Run(a, 180, 5, 2);
        Expect(a.Level() == 2, "up to 2 after 3 s more");
        Run(a, 1000, 5, 2);
        Expect(a.Level() == 2, "never past 2");
        // (a heavy stretch: frames over 16.7 ms)
        Run(a, 2, 20, 9);
        Expect(a.Level() == 2, "two late frames: still 2");
        Run(a, 1, 20, 9);
        Expect(a.Level() == 1, "the third in half a second: down to 1");
        Run(a, 3, 20, 9);
        Expect(a.Level() == 0, "three more: down to 0");
        Run(a, 400, 15, 9);
        Expect(a.Level() == 0, "heavy, under the board's frame: 1 + 2x9 does not fit, stays at 0");
        Expect(a.Ups() == 2 && a.Downs() == 2, "two up, two down");
    }
    {
        // (stray late frames, one every 40 frames: no step down)
        neogecomp::AutoAhead a(kFrame);
        a.Reset();
        Run(a, 360, 3, 2);
        Expect(a.Level() == 2, "at 2");
        for (int i = 0; i < 40; i++) {
            Run(a, 39, 4, 2);
            Run(a, 1, 25, 2);
        }
        Expect(a.Level() == 2, "a late frame every 40: stays at 2");
    }
    {
        // (6 ms a board frame: 1 + 2x6 = 13 fits, 1 + 3x6 = 19 does not)
        neogecomp::AutoAhead a(kFrame);
        a.Reset();
        Run(a, 2000, 7, 6);
        Expect(a.Level() == 1, "6 ms a board frame: 1, never 2");
    }
    {
        // (a step up taken back within 10 s: the next waits twice as long, and again)
        neogecomp::AutoAhead a(kFrame);
        a.Reset();
        Run(a, 180, 3, 2);
        Expect(a.Level() == 1 && a.Hold() == 180, "up to 1");
        Run(a, 3, 20, 9);
        Expect(a.Level() == 0 && a.Hold() == 360, "taken back: the wait 6 s");
        Run(a, 359, 3, 2);
        Expect(a.Level() == 0, "not up before 6 s");
        Run(a, 1, 3, 2);
        Expect(a.Level() == 1, "up after 6 s");
        Run(a, 3, 20, 9);
        Expect(a.Hold() == 720, "taken back again: 12 s");
        for (int i = 0; i < 10; i++) {
            Run(a, a.Hold(), 3, 2);
            Run(a, 3, 20, 9);
        }
        Expect(a.Hold() == neogecomp::AutoAhead::kHoldMost, "the wait at most 30 s");
        Run(a, 3600, 3, 2);
        Expect(a.Level() == 2, "back up to 2 once nothing is late");
        Run(a, 3600, 3, 2);
        Expect(a.Hold() == 180, "a minute settled: the wait back to 3 s");
    }
    {
        // (the frame's own time over the board's while the board frames are cheap: the frame's other work, the GPU say)
        neogecomp::AutoAhead a(kFrame);
        a.Reset();
        Run(a, 1000, 13, 2);
        Expect(a.Level() == 0, "11 ms of other work: 11 + 2x2 does not fit, stays at 0");
    }
    printf(failed ? "auto-ahead-test: %d FAILED\n" : "auto-ahead-test: all ok\n", failed);
    return failed ? 1 : 0;
}
