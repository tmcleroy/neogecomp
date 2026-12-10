// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp; from cps2recomp: https://github.com/tmcleroy/cps2recomp
//
// Match replays (cps2recomp's, which took them from sf3comp's replay.h and grew them into a viewer): every match is
// kept as a small file (the game as the match began, as a save state, and what each player held on every frame after)
// and played back from the in-game menu's Replays page, or from the launcher's Tools tab (--replay FILE). The game
// runs again from that state with those controls, so the replay is the match itself, with everything the port can draw
// over a running game: the hit boxes and the input display, each switched on for replays by itself.
//
// While one plays, the player's controls work the viewer (the bar at the bottom says how): stop and go on, a frame on
// and a frame back, rewind and fast forward while held, slow motion, the round before and after, a loop between two
// marks, the readouts switched on and off, and taking over a side: player 1 with Start, player 2 with Coin, against
// what the other side did in the match. The practice point's Back key (Backspace) then goes back to the moment the side
// was taken, to try again. The mouse works the bar too: its buttons, the timeline clicked or dragged, the picture to
// stop and play, the wheel a frame back and on.
//
// A match is a game of a fighting game (Game::playing says when a round is fought: a round's intro, fight and KO) and
// begins with its first round and ends a while after its last: offline where a player's BIOS mode changes (the loser's
// continue or game over, a second player coming in) or the next match's first round begins (Game::round: 1P on to the
// next opponent, a rematch), else after kQuiet frames with no round fought. Offline the frames are the program's own, online the
// frames both sides have the real controls for (port/netplay.h, from the board as both began the match, its character
// select included). Neogecomp's own replays, the Capture tab's Record replay, are another thing and go on beside these
// (port/replay_file.h); the Replays page and the launcher's Tools tab list both.
//
// A replay is of the build that made it: the state is only this build's (the version and the state's layout are kept,
// and another's is not played), and a hash of the game every few seconds says if a replay goes another way than the
// match did.
#pragma once

#include "replay_head.h"
#include "state_ring.h"

#include <array>
#include <cstdint>
#include <functional>
#include <future>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace port {

// The menu's tab and its page of the viewer's switches, as cps2recomp has them (the Capture tab has the hand-recorded
// replays' page of its own, in port/main.cpp)
constexpr const char *kReplays = "Replays";
constexpr const char *kReplayViewer = "Replay viewer";
constexpr const char *kSavedMatches = "Saved matches";

struct MatchReplay {
    // What each player held: the board's player 1 and 2 bits and the switches (Start and the coin), as the board is given them
    using Held = std::array<uint32_t, 3>;
    static constexpr int kMost = 60;            // files kept (the oldest go)
    static constexpr uint32_t kQuiet = 900;     // frames with no round fought after which a match is over
    static constexpr uint32_t kTail = 240;      // ... and how many of them are kept
    static constexpr uint32_t kLeast = 600;     // a match of fewer fought frames is not kept (nor one with next to no input)
    static constexpr uint32_t kLongest = 60 * 60 * 40;
    static constexpr uint32_t kHashEvery = 300;
    static constexpr uint32_t kKeepEvery = 240; // (playing: a state kept this often, packed, to go back to from anywhere)
    static constexpr size_t kRingMost = 900, kRingMostBytes = size_t{160} << 20; // (... and every frame's, the last 15 s)
    static constexpr int kJump = 300;           // frames a jump goes (the round before, with none known)
    static constexpr double kSeekMs = 22;       // time a tick may spend running frames unseen, on the way to a place
    static constexpr int kFastForward = 4;      // frames a tick while fast forward is held
    static constexpr int kRewindFrames = 2;     // ... and back, while rewind is held
    static constexpr int kHoldTicks = 16;       // a direction held this long, stopped, steps frame after frame
    static constexpr uint64_t kBarTicks = 240;  // the bar stays this long after the last press, while it plays

    enum Readout { kBoxes, kInputs, kData };
    // The controls of the viewer, as a player's bits (port/bindings.h): the stick, the four buttons, Start and the coin
    enum Key : uint32_t { kUp = 1, kDown = 2, kLeft = 4, kRight = 8, kA = 0x10, kB = 0x20, kC = 0x40, kD = 0x80, kStart = 0x100, kCoin = 0x200,
                        // (not pad bits: what the mouse presses on the bar, and what D held with a direction is)
                        kRoundBack = 0x1000, kRoundNext = 0x2000, kLoopMark = 0x4000 };
    // (the board's switches, in Held's third: Start and the coin of each side)
    static constexpr uint32_t kSwitchStart[2] = {1u << 4, 1u << 5}, kSwitchCoin[2] = {1u << 2, 1u << 3};

    struct Data : ReplayHead {
        std::vector<uint8_t> state;
        std::map<uint32_t, Held> changes;    // what the players held from each frame it changed at
        std::map<uint32_t, uint32_t> hashes; // the game after so many frames
    };
    // A file, as the menu lists it
    struct Entry {
        std::string path, title, detail;
        bool playable = false;
    };
    // What this build is, for a file to be its own: the game, the version, the board's state layout
    struct Identity {
        std::string game, version, stateHeader;
    };
    // What the program does for the viewer
    struct Host {
        std::function<void(std::vector<uint8_t> &)> keep;          // the game as it is, as a state
        std::function<void(const std::vector<uint8_t> &)> putBack; // a state put back (its picture drawn, no sound left)
        // A frame run with these controls: 0 unseen and unheard (no picture made), 1 seen and heard, 2 seen, not heard
        std::function<void(const Held &, int how)> run;
        std::function<uint32_t()> hash;     // the game's, as the match's hashes are
        std::function<bool()> fighting;     // a round is being fought
        std::function<void(int pad, int side, Held &held)> own; // a pad's own controls given to a side of `held`
        std::function<std::string(int which)> button;           // (the name of a viewer button, "A"; 0 to 3)
        // The readouts' switches (the Replay viewer page's: kBoxes, kInputs, kData): whether one is on, and set on or off
        // (false: the game has no such readout)
        std::function<bool(int readout)> shown;
        std::function<bool(int readout, bool on)> show;
        std::function<bool()> high; // the frame meter or the frame data is shown, along the bottom: the bar goes up, out of its way
    };
    Host host;
    Identity identity;
    std::string folder; // where they are kept (the saves folder's replays/; "": nowhere)

    // --- a match being kept ---
    bool recording = false, wasFighting = false, madeFighting = false;
    Data made;
    uint32_t lastFought = 0;
    Held lastHeld{};
    uint64_t madeFrom = 0; // (the board's frame it began at: offline, a frame run on another is the game gone another way)
    int lives[2] = {0, 0}; // (each side's life as the last fought frame left it, for who won)

    // --- a replay being played ---
    bool playing = false;
    std::string path;
    Data play;
    uint32_t at = 0; // frames of it run
    Held now{};      // what its players hold at `at`
    bool paused = false;
    // A side taken over: by whose controls (-1: not taken; 0 or 1, the pad)
    int takenBy[2] = {-1, -1};
    bool startHeld[2] = {false, false}; // (the button that took it, still held: not the game's)
    bool Taken(int side) const {
        return takenBy[side] >= 0;
    }
    bool anyTaken() const {
        return Taken(0) || Taken(1);
    }
    std::vector<uint8_t> takenState; // the game as the first side was taken (the restart key goes back to it)
    uint32_t takenAt = 0;
    Held takenNow{};
    int retries = 0;
    // Going about in it
    int64_t skip = 0;       // frames to run unseen, on the way to a place
    bool toRound = false;   // (... or until the next round begins, after toRoundFrom)
    uint32_t toRoundFrom = 0;
    int64_t pendingSeek = -1; // (the loop's way back, done at the next tick)
    int pendingBack = 0, pendingRun = 0; // (stopped: frames back and on asked for)
    bool outOfStep = false; // a hash was not the match's
    bool over = false;      // its last frame has been played
    int slow = 1;           // a frame every `slow` ticks (1, 2, 4)
    bool fastHeld = false, rewindHeld = false;
    int heldTicks[2] = {}; // (stopped: how long left and right have been held)
    int64_t loopFrom = -1, loopTo = -1; // the loop's marks (-1: none)
    uint64_t barUntil = 0;  // the tick the bar is shown until (while it plays)
    int barChoice = 0;      // the Controls bar feature: 0 shows itself as it is used, 1 always, 2 never
    std::string note;       // a word about the last thing done ("HIT BOXES ON"), until noteUntil
    uint64_t noteUntil = 0;
    uint32_t lastPads[2] = {~0u, ~0u}; // (the controls' edges)
    uint32_t lastCombo = ~0u;          // (D held with a direction: its edge)
    uint64_t ticks = 0, playTicks = 0;
    // The mouse: what the bar's places do when clicked, where Bar last drew them, in the hud's pixels
    enum class Mouse { Move, Down, Up, Wheel };
    enum class Click { None, Timeline, RoundStart, Back, Play, On, NextRound, Slow, Loop, Boxes, Inputs, Data, TakeP1, TakeP2, StopPlaying, Reset, Menu };
    struct Zone {
        float x, y, w, h;
        Click click;
    };
    mutable std::vector<Zone> zones;
    mutable float timelineLeft = 0, timelineAcross = 0;
    float mouseX = -1, mouseY = -1;
    uint64_t mouseUntil = 0;                   // (the tick what is under it is lit until: moved lately)
    uint32_t mouseHeld = 0, mousePressed = 0;  // (the bar's button held with it, as its control; those pressed since the last tick)
    bool dragging = false, dragPaused = false; // (the timeline held; whether the replay was stopped before)
    int64_t dragTo = -1, dragAt = -1;          // (the frame to go to, at the next tick, and the last one asked for)
    bool fightingNow = false; // (Game::playing as the last frame left it: rounds found as they play)
    bool menuAsked = false;   // (the bar's Menu button: the in-game menu is wanted)
    // (the game before it: put back when it is stopped)
    std::vector<uint8_t> ownState;
    // (states kept on the way, to go back to: packed on another thread)
    struct Kept {
        std::vector<uint8_t> packed;
        size_t size = 0;
        Held now{};
    };
    std::map<uint32_t, std::shared_future<Kept>> kept;
    // (and every frame's lately, as the differences from one to the next: for a frame back, and rewind)
    StateRing ring;

    // ---- the files
    bool Write(const std::string &path, const Data &data) const;
    // (headOnly: all but the state and the controls, for the list)
    bool Read(const std::string &path, Data &data, bool headOnly, std::string &error) const;
    std::vector<Entry> List() const;
    bool Playable(const ReplayHead &head) const {
        return head.game == identity.game && head.version == identity.version && head.stateHeader == identity.stateHeader;
    }
    static std::string Length(uint32_t frames); // "1:35"

    // ---- keeping a match (the program calls these: offline for every frame it runs, online for every frame both
    // sides have the real controls for)
    // Begins a match from `state` (the game as it begins), with the features that change play, and a word for the list
    void Begin(const std::vector<uint8_t> &state, bool online, const std::string &label, std::vector<std::pair<std::string, int>> features,
               uint64_t boardFrame);
    // A frame of it: what the players held, whether a round is fought, and each side's life
    void Frame(const Held &held, bool fighting, const int *life);
    // (a hash of the game after the frame just given)
    void Hashed(uint32_t hash);
    bool RanOut() const;
    // The match over (the file written if it was one worth keeping and `keep`); true: it was kept
    bool End(bool keep = true);

    // ---- playing one
    // The replay in `data` begins to play (its state is put back by the caller: Seek(0, true) does)
    void Start(const std::string &from, Data &&data, const std::vector<uint8_t> &own);
    void Stop();
    // One tick of the viewer: the controls (each pad's, as Key bits), and what it asks of the game
    void Tick(const uint32_t pads[2], bool menuOpen);
    void Seek(int64_t to, bool afresh = false);
    bool Back(int frames);
    bool Retry(const uint32_t pads[2]);
    bool Watch();
    void Take(int side, int by, uint32_t button);
    // The bar at the bottom of the hud's picture (`dot`: the size of a letter's dot) and the mouse on it
    void Bar(uint32_t *px, int W, int H, float dot, bool large) const;
    // What the bar draws changes with this (the hud's picture is drawn again when it does)
    std::string BarKey() const;
    bool MouseAt(Mouse what, float x, float y, int wheel = 0); // (true: the in-game menu asked for)
    Click Under(float x, float y) const; // (what a click there does)
    int64_t TimeAt(float x) const;       // (the frame at that place on the timeline)

private:
    void RunFrame();
    void Before(Held &held);
    void After();
    void Controls(const uint32_t pads[2]);
    void Switch(Readout readout, const char *what);
    void Place(uint32_t *px, int W, int H, float x, float y, float w, float h, Click click) const;
};

} // namespace port
