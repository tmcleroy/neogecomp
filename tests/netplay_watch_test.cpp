// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
//
// Spectating (port/netplay.h, docs/ONLINE.md): a host and a guest play a made-up game over loopback UDP, with lag,
// jitter and lost packets, and viewers join the running match, one early and one late. Everything runs in this one
// process (three or four Netplay objects, each with its own copy of the game, taken a turn at a time), through the real
// packets and the real rollback; the game is a small deterministic one that has a set to win, a rematch and a Reset
// game. No game data, no window.
//
// What is checked: the players still agree (their hashes, frame for frame); each viewer's game hash is the host's at
// every frame it ran, from the frame it began at to the last, with the same controls; its set's score is the host's;
// a viewer with another build is turned away; and a viewer that goes is let go by the host, and the match goes on.
// Built only when asked for (ninja netplay-watch-test); CI runs it.
#include "../port/netplay.h"
#include "../runtime/game.h"

#include <chrono>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <thread>

using namespace port;
using namespace neogecomp;

namespace {

int failed = 0;

void Expect(bool ok, const char *what) {
    printf("%s: %s\n", ok ? "ok" : "FAIL", what);
    failed += !ok;
}

uint64_t NowMs() {
    return static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
}

// A game that is a counter and a mixing of both players' controls, with a game won every 240 frames (player 1 three in
// four times), so a set is won now and then. Reset game starts it again from nothing.
struct ToyGame : NetGame {
    struct State {
        uint64_t frame = 0;
        uint32_t mix = 0x1234abcd, pad = 0;
    } state;
    State kept[2];
    uint32_t build = 0x600d;
    std::vector<int> features = std::vector<int>(AllFeatures().size(), 0);
    int steps = 0;

    std::string GameId() const override { return "toy"; }
    std::string Title() const override { return "Toy"; }
    uint32_t Build() const override { return build; }
    void KeepState(std::vector<uint8_t> &out) override {
        out.resize(sizeof(State));
        memcpy(out.data(), &state, sizeof(State));
    }
    bool PutBackState(const std::vector<uint8_t> &in) override {
        if (in.size() != sizeof(State)) {
            return false;
        }
        memcpy(&state, in.data(), sizeof(State));
        return true;
    }
    void MatchComing() override {}
    void Reset(int) override { state = State(); }
    int Feature(size_t index) const override { return index < features.size() ? features[index] : 0; }
    void SetFeatureForNow(size_t index, int value) override {
        if (index < features.size()) {
            features[index] = value;
        }
    }
    void Keep(int which) override { kept[which] = state; }
    void BackTo(int which) override { state = kept[which]; }
    void Drop(int) override {}
    void Step(const uint16_t players[2], bool) override {
        state.mix = state.mix * 1664525u + 1013904223u + players[0] * 31u + players[1] * 17u + static_cast<uint32_t>(state.frame);
        state.frame++;
        steps++;
    }
    uint32_t StateHash() override { return state.mix ^ static_cast<uint32_t>(state.frame * 2654435761u); }
    double FrameSeconds() const override { return 1 / 60.0; }
    int MostAhead() const override { return 8; }
    bool CountsSets() const override { return true; }
    FirstTo::Frame SetFrame() override {
        FirstTo::Frame now;
        now.versus = true;
        const uint64_t phase = state.frame % 240, game = state.frame / 240;
        now.result = phase < 180 ? 0 : game % 4 == 3 ? 2 : 1;
        return now;
    }
};

// Made-up controls of a side at a frame (the stick and buttons), the rematch bit once the set is won
uint16_t Pad(int side, uint64_t frame) {
    uint64_t x = (frame + 1) * 0x9E3779B97F4A7C15ull + static_cast<uint64_t>(side + 1) * 0xD1B54A32D192ED03ull;
    x ^= x >> 29;
    x *= 0xBF58476D1CE4E5B9ull;
    x ^= x >> 32;
    return static_cast<uint16_t>(x & 0x3FF);
}

struct Side {
    std::unique_ptr<ToyGame> game = std::make_unique<ToyGame>();
    std::unique_ptr<Netplay> net;
    FILE *log = nullptr;
    std::string path;
    bool on = false; // (the match is on for it)
    std::string error;
    ~Side() {
        if (log) {
            fclose(log);
        }
    }
    void Open(const Netplay::Settings &settings, const char *name) {
        net = std::make_unique<Netplay>(settings);
        path = std::string("netplay_watch_") + name + ".log";
        log = fopen(path.c_str(), "w+");
        net->controlsLog = log;
        if (!net->Begin(*game, error)) {
            printf("%s: Begin: %s\n", name, error.c_str());
        }
    }
    // The wait: 1 when the match is on, -1 when it did not go
    int Wait() {
        if (on) {
            return 1;
        }
        const int state = net->Waiting(*game, error);
        on = state > 0;
        return state;
    }
};

// A log's lines: the frame, and the rest of the line (both players' controls and the game's hash)
std::map<uint64_t, std::string> Lines(FILE *file) {
    std::map<uint64_t, std::string> lines;
    fflush(file);
    rewind(file);
    char text[256];
    while (fgets(text, sizeof text, file)) {
        const uint64_t frame = strtoull(text, nullptr, 10);
        const char *rest = strchr(text, ' ');
        lines[frame] = rest ? rest : "";
    }
    return lines;
}

// A viewer's lines against the host's: every one of the viewer's is in the host's, alike. Returns how many it has
size_t Against(const std::map<uint64_t, std::string> &host, const std::map<uint64_t, std::string> &viewer, uint64_t &first, uint64_t &differ) {
    first = viewer.empty() ? 0 : viewer.begin()->first;
    differ = 0;
    for (const auto &[frame, line] : viewer) {
        const auto there = host.find(frame);
        if (there == host.end() || there->second != line) {
            differ++;
        }
    }
    return viewer.size();
}

} // namespace

// netplay-watch-test [LAG [JITTER [LOSS]]]: each packet sent LAG ms late, give or take JITTER, LOSS in a hundred lost
int main(int argc, char **argv) {
    AddProgramFeatures({{"online_first_to", "Online", "Set format", "", 0, {"Casual", "FT3", "FT5", "FT10"}}});
    const size_t formatAt = FeatureIndex("online_first_to");

    constexpr uint64_t kFrames = 2600;
    const int port = 7931;
    Netplay::Settings hosting;
    hosting.hosting = true;
    hosting.spectators = true;
    hosting.port = port;
    hosting.service = "off";
    hosting.name = "HOST";
    hosting.delay = 2;
    hosting.relay = -1;
    hosting.forward = false;
    hosting.fakeLag = argc > 1 ? atoi(argv[1]) : 12, hosting.fakeJitter = argc > 2 ? atoi(argv[2]) : 6, hosting.fakeLoss = argc > 3 ? atoi(argv[3]) : 3;
    Netplay::Settings joining = hosting;
    joining.hosting = joining.spectators = false;
    joining.address = "127.0.0.1:" + std::to_string(port);
    joining.name = "GUEST";
    joining.port = Netplay::kDefaultPort;
    Netplay::Settings watching = joining;
    watching.watching = true;
    watching.name = "VIEWER";

    Side host, guest;
    if (formatAt < host.game->features.size()) {
        host.game->features[formatAt] = 1; // (FT3)
    }
    host.Open(hosting, "host");
    guest.Open(joining, "guest");
    for (int tries = 0; tries < 20000 && !(host.on && guest.on); tries++) {
        if (host.Wait() < 0 || guest.Wait() < 0) {
            break;
        }
        if (guest.on && !host.on) {
            guest.net->KeepAlive(); // (as the game's boot run unseen does: the host hears that the guest has the game)
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    Expect(host.on && guest.on, "the host and the guest begin the match");
    if (!(host.on && guest.on)) {
        return 1;
    }
    // (both begin from the board's reset, the toy's frame 0)
    host.game->Reset(0);
    guest.game->Reset(0);

    // Viewers: one comes in early, one in late, one of another build is turned away, one leaves
    Side early, late, wrongBuild;
    const uint64_t earlyAt = 500, lateAt = 1500, wrongAt = 900, leaveAt = 2000, resetAt = 1100;
    bool earlyBegun = false, lateBegun = false, wrongBegun = false, resetAsked = false, earlyLeft = false;
    int wrongResult = 0;
    uint64_t guard = NowMs();
    while (host.net->Frames() < kFrames && NowMs() - guard < 120000) {
        const uint64_t frame = host.net->Frames();
        if (!earlyBegun && frame >= earlyAt) {
            early.Open(watching, "early");
            earlyBegun = true;
        }
        if (!wrongBegun && frame >= wrongAt) {
            wrongBegun = true;
            wrongBuild.game->build = 0xbad;
            wrongBuild.Open(watching, "wrong");
        }
        if (!lateBegun && frame >= lateAt) {
            late.Open(watching, "late");
            lateBegun = true;
        }
        if (!resetAsked && frame >= resetAt) {
            resetAsked = host.net->AskReset(); // (a Reset game in the middle: every viewer does it at the same frame)
        }
        if (earlyBegun && !earlyLeft && !early.on) {
            early.Wait();
        }
        if (wrongBegun && !wrongResult) {
            const int state = wrongBuild.Wait();
            wrongResult = state < 0 ? -1 : state > 0 ? 1 : 0;
        }
        if (lateBegun && !late.on) {
            late.Wait();
        }
        // (the players: a turn each; the rematch bit is asked as soon as a set is won)
        for (Side *side : {&host, &guest}) {
            const int me = side == &host ? 0 : 1;
            if (side->net->Ready()) {
                uint16_t pad = Pad(me, side->net->Frames());
                if (side->net->Set().Winner() >= 0) {
                    pad |= Netplay::kRematchBit;
                }
                side->net->Frame(*side->game, pad);
            }
            if (!side->net->ended.empty()) {
                printf("a player's match ended: %s\n", side->net->ended.c_str());
                failed++;
                return 1;
            }
        }
        for (Side *viewer : {&early, &late}) {
            if (viewer->net && viewer->on && viewer->net->ended.empty() && viewer->net->Ready()) {
                viewer->net->Frame(*viewer->game, 0);
            }
        }
        if (earlyBegun && !earlyLeft && frame >= leaveAt) {
            earlyLeft = true;
            early.net->Leave(); // (the early viewer goes: the host lets it go, and the match goes on)
            early.net.reset();
        }
        std::this_thread::sleep_for(std::chrono::microseconds(500));
    }
    Expect(host.net->Frames() >= kFrames, "the match ran its frames with viewers coming and going");
    Expect(wrongResult == -1 && wrongBuild.error.find("same game and build") != std::string::npos,
           "a viewer with another build is turned away, and told why");
    Expect(resetAsked, "a Reset game was asked for in the middle");

    // (what is left in flight: the viewers are given a moment to reach the host's last confirmed frame)
    uint64_t lastFrames = 0, quiet = NowMs();
    while (NowMs() - quiet < 1500) {
        if (host.net->Ready()) {
            // (the host and guest go on a little: the viewers' frames are those confirmed so far)
        }
        bool moved = false;
        for (Side *viewer : {&late}) {
            while (viewer->net && viewer->on && viewer->net->ended.empty() && viewer->net->Ready()) {
                viewer->net->Frame(*viewer->game, 0);
                moved = true;
            }
        }
        if (moved || late.net->Frames() != lastFrames) {
            lastFrames = late.net->Frames();
            quiet = NowMs();
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    // The players agree, frame for frame
    const auto hostLines = Lines(host.log), guestLines = Lines(guest.log);
    uint64_t first = 0, differ = 0;
    // (a frame only one of them has confirmed when the match was stopped is not compared)
    size_t players = 0;
    differ = 0;
    for (const auto &[frame, line] : guestLines) {
        const auto there = hostLines.find(frame);
        if (there != hostLines.end()) {
            players++;
            differ += there->second != line;
        }
    }
    Expect(players > kFrames - 100 && differ == 0, "the host's and the guest's hashes and controls are alike at every frame");
    printf("  players: %zu frames compared, %llu differ\n", players, static_cast<unsigned long long>(differ));

    // Each viewer's lines are the host's
    for (Side *viewer : {&early, &late}) {
        const char *name = viewer == &early ? "the early viewer" : "the late viewer";
        if (!viewer->log) {
            continue;
        }
        const auto lines = Lines(viewer->log);
        const size_t count = Against(hostLines, lines, first, differ);
        printf("  %s: %zu frames from frame %llu, %llu differ, ended: %s\n", name, count, static_cast<unsigned long long>(first),
               static_cast<unsigned long long>(differ), viewer->net ? viewer->net->ended.c_str() : "(left)");
        char what[160];
        snprintf(what, sizeof what, "%s joined in the middle of the match (frame %llu) and has its game's hashes alike to the host's, frame for frame", name,
                 static_cast<unsigned long long>(first));
        Expect(count > 400 && first > 0 && differ == 0 && (!viewer->net || viewer->net->ended.empty()), what);
    }
    if (early.log) {
        const auto lines = Lines(early.log);
        Expect(!lines.empty() && lines.rbegin()->first >= leaveAt - 300, "the early viewer ran on until it left");
    }
    if (late.net) {
        Expect(late.net->Frames() + 400 > host.net->Frames() && late.net->Frames() > lateAt, "the late viewer is caught up with the match");
        Expect(late.net->Set().Score(0) == host.net->Set().Score(0) && late.net->Set().Score(1) == host.net->Set().Score(1) &&
                   late.net->Set().Winner() == host.net->Set().Winner(),
               "the late viewer's set has the host's score");
        printf("  set: host %d-%d (winner %d, %d rematches), late viewer %d-%d (winner %d, %d rematches)\n", host.net->Set().Score(0),
               host.net->Set().Score(1), host.net->Set().Winner(), host.net->Rematches(), late.net->Set().Score(0), late.net->Set().Score(1),
               late.net->Set().Winner(), late.net->Rematches());
        Expect(host.net->Rematches() > 0, "a set was won and a rematch made in the match");
        Expect(host.net->Viewers() == 1, "the host has the one viewer left");
        Expect(guest.net->SpectatorCount() == 1 && host.net->SpectatorCount() == 1, "the guest is told the host's spectator count in its controls");
    }
    printf("%s\n", failed ? "FAILED" : "all ok");
    return failed ? 1 : 0;
}
