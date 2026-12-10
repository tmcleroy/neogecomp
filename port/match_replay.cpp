// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp; from cps2recomp: https://github.com/tmcleroy/cps2recomp
//
// Match replays (match_replay.h): the files, keeping a match as it is played, and the viewer that plays one back.
#include "match_replay.h"

#include "../recomp-common/text.h"
#include "../runtime/game.h"

#include <zlib.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <system_error>

namespace port {

namespace {
    struct Out {
        std::vector<uint8_t> bytes;
        void Raw(const void *p, size_t size) {
            const uint8_t *b = static_cast<const uint8_t *>(p);
            bytes.insert(bytes.end(), b, b + size);
        }
        void U32(uint32_t v) {
            const uint8_t b[4] = {static_cast<uint8_t>(v), static_cast<uint8_t>(v >> 8), static_cast<uint8_t>(v >> 16), static_cast<uint8_t>(v >> 24)};
            Raw(b, 4);
        }
        void Text(const std::string &text) {
            U32(static_cast<uint32_t>(text.size()));
            Raw(text.data(), text.size());
        }
    };
    bool Pack(const std::vector<uint8_t> &raw, std::vector<uint8_t> &packed, int level) {
        uLongf size = compressBound(static_cast<uLong>(raw.size()));
        packed.resize(size);
        if (compress2(packed.data(), &size, raw.data(), static_cast<uLong>(raw.size()), level) != Z_OK) {
            return false;
        }
        packed.resize(size);
        return true;
    }
    bool Unpack(const uint8_t *packed, size_t packedSize, size_t rawSize, std::vector<uint8_t> &raw) {
        raw.resize(rawSize);
        uLongf size = static_cast<uLongf>(rawSize);
        return uncompress(raw.data(), &size, packed, static_cast<uLong>(packedSize)) == Z_OK && size == rawSize;
    }
    // (a path as text, UTF-8, to the file system's)
    std::filesystem::path U8(const std::string &text) {
        return std::filesystem::path(std::u8string(text.begin(), text.end()));
    }
    std::string Text(const std::filesystem::path &path) {
        const std::u8string text = path.u8string();
        return std::string(text.begin(), text.end());
    }
    bool ReadAll(const std::string &path, std::vector<uint8_t> &data, size_t most = SIZE_MAX) {
        std::error_code error;
        const auto size = std::filesystem::file_size(U8(path), error);
        if (error) {
            return false;
        }
#ifdef _WIN32
        FILE *f = _wfopen(U8(path).wstring().c_str(), L"rb");
#else
        FILE *f = fopen(path.c_str(), "rb");
#endif
        if (!f) {
            return false;
        }
        data.resize(std::min(static_cast<size_t>(size), most));
        const bool ok = fread(data.data(), 1, data.size(), f) == data.size();
        fclose(f);
        return ok;
    }
    FILE *WriteOpen(const std::string &path) {
#ifdef _WIN32
        return _wfopen(U8(path).wstring().c_str(), L"wb");
#else
        return fopen(path.c_str(), "wb");
#endif
    }
    std::string Upper(std::string text) {
        for (char &c : text) {
            c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
        }
        return text;
    }
    double MsSince(std::chrono::steady_clock::time_point from) {
        return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count();
    }
} // namespace

std::string MatchReplay::Length(uint32_t frames) {
    return ReplayLength(frames);
}

bool MatchReplay::Write(const std::string &to, const Data &data) const {
    Out head;
    head.Raw(kMatchMagic, 4);
    head.U32(kMatchFormat);
    head.Text(data.game);
    head.Text(data.version);
    head.Text(data.stateHeader);
    head.U32(static_cast<uint32_t>(data.when));
    head.U32(static_cast<uint32_t>(static_cast<uint64_t>(data.when) >> 32));
    head.U32(data.frames);
    head.U32(data.fought);
    head.U32(data.online ? 1 : 0);
    head.Text(data.label);
    head.U32(static_cast<uint32_t>(data.rounds.size()));
    for (const uint32_t round : data.rounds) {
        head.U32(round);
    }
    head.U32(static_cast<uint32_t>(data.features.size()));
    for (const auto &[name, value] : data.features) {
        head.Text(name);
        head.U32(static_cast<uint32_t>(value));
    }
    Out body;
    body.U32(static_cast<uint32_t>(data.state.size()));
    body.Raw(data.state.data(), data.state.size());
    body.U32(static_cast<uint32_t>(data.changes.size()));
    for (const auto &[frame, held] : data.changes) {
        body.U32(frame);
        for (const uint32_t part : held) {
            body.U32(part);
        }
    }
    body.U32(static_cast<uint32_t>(data.hashes.size()));
    for (const auto &[frame, hash] : data.hashes) {
        body.U32(frame);
        body.U32(hash);
    }
    std::vector<uint8_t> packed;
    if (!Pack(body.bytes, packed, 6)) {
        return false;
    }
    head.U32(static_cast<uint32_t>(body.bytes.size()));
    head.U32(static_cast<uint32_t>(packed.size()));
    FILE *f = WriteOpen(to);
    if (!f) {
        return false;
    }
    const bool ok = fwrite(head.bytes.data(), 1, head.bytes.size(), f) == head.bytes.size() && fwrite(packed.data(), 1, packed.size(), f) == packed.size();
    fclose(f);
    return ok;
}

bool MatchReplay::Read(const std::string &from, Data &data, bool headOnly, std::string &error) const {
    std::vector<uint8_t> bytes;
    if (!ReadAll(from, bytes, headOnly ? kMatchHeadMost : SIZE_MAX)) {
        error = "Can't read " + from;
        return false;
    }
    ReplayIn in(bytes);
    data = {};
    if (!ReadReplayHead(in, data, error)) {
        return false;
    }
    const uint32_t rawSize = in.U32(), packedSize = in.U32();
    if (!in.ok) {
        error = "The replay's file is cut short.";
        return false;
    }
    if (headOnly) {
        return true;
    }
    std::vector<uint8_t> raw;
    if (rawSize > (1u << 30) || packedSize > bytes.size() - in.at || !Unpack(bytes.data() + in.at, packedSize, rawSize, raw)) {
        error = "The replay's file is cut short.";
        return false;
    }
    ReplayIn body(raw);
    const uint32_t stateSize = body.U32();
    if (!body.ok || stateSize > raw.size() - body.at) {
        error = "The replay's file is cut short.";
        return false;
    }
    data.state.resize(stateSize);
    body.Raw(data.state.data(), data.state.size());
    const uint32_t changes = body.U32();
    for (uint32_t n = 0; n < changes && body.ok; n++) {
        const uint32_t frame = body.U32();
        Held held{};
        for (uint32_t &part : held) {
            part = body.U32();
        }
        data.changes[frame] = held;
    }
    const uint32_t hashes = body.U32();
    for (uint32_t n = 0; n < hashes && body.ok; n++) {
        const uint32_t frame = body.U32();
        data.hashes[frame] = body.U32();
    }
    if (!body.ok) {
        error = "The replay's file is cut short.";
        return false;
    }
    return true;
}

std::vector<MatchReplay::Entry> MatchReplay::List() const {
    struct Found {
        int64_t when;
        Entry entry;
    };
    std::vector<Found> found;
    std::error_code ignored;
    if (folder.empty()) {
        return {};
    }
    for (const auto &file : std::filesystem::directory_iterator(U8(folder), ignored)) {
        if (file.path().extension() != kMatchExtension) {
            continue;
        }
        Data data;
        std::string error;
        const std::string name = Text(file.path());
        if (!Read(name, data, true, error)) {
            continue;
        }
        Entry entry;
        entry.path = name;
        entry.title = ReplayTitle(data);
        entry.playable = Playable(data);
        entry.detail = entry.playable ? "Watch it, step through it and play on from it. The bar at the bottom shows the controls."
                                      : "Kept by version " + data.version + ": only the version that kept a match can play it again.";
        found.push_back({data.when, std::move(entry)});
    }
    std::sort(found.begin(), found.end(), [](const Found &a, const Found &b) { return a.when > b.when; });
    std::vector<Entry> list;
    for (Found &one : found) {
        list.push_back(std::move(one.entry));
    }
    return list;
}

// ---------------------------------------------------------------------------------------------------------------
// Keeping a match

void MatchReplay::Begin(const std::vector<uint8_t> &state, bool online, const std::string &label,
                        std::vector<std::pair<std::string, int>> features, uint64_t boardFrame) {
    made = {};
    made.game = identity.game;
    made.version = identity.version;
    made.stateHeader = identity.stateHeader;
    made.when = static_cast<int64_t>(std::time(nullptr));
    made.online = online;
    made.label = label;
    made.features = std::move(features);
    made.state = state;
    madeFrom = boardFrame;
    lastFought = 0;
    lastHeld = {};
    madeFighting = false;
    lives[0] = lives[1] = 0;
    recording = true;
    if (getenv("NEOGECOMP_REPLAY_DEBUG")) {
        fprintf(stderr, "replay: a match begins (%s) at board frame %llu\n", online ? "online" : "offline", static_cast<unsigned long long>(boardFrame));
    }
}

void MatchReplay::Frame(const Held &held, bool fighting, const int *life) {
    if (fighting && !madeFighting) {
        made.rounds.insert(made.frames);
    }
    madeFighting = fighting;
    if (made.frames == 0 || held != lastHeld) {
        made.changes[made.frames] = held;
        lastHeld = held;
    }
    if (fighting) {
        lastFought = made.frames;
        made.fought++;
        if (life) {
            lives[0] = life[0];
            lives[1] = life[1];
        }
    }
    made.frames++;
}

void MatchReplay::Hashed(uint32_t hash) {
    made.hashes[made.frames] = hash;
}

bool MatchReplay::RanOut() const {
    return made.frames - lastFought > kQuiet || made.frames >= kLongest;
}

bool MatchReplay::End(bool keep) {
    if (!recording) {
        return false;
    }
    recording = false;
    // (the match, and a moment after its last round)
    const uint32_t frames = std::min(made.frames, lastFought + kTail);
    made.frames = frames;
    made.changes.erase(made.changes.lower_bound(frames), made.changes.end());
    made.hashes.erase(made.hashes.upper_bound(frames), made.hashes.end());
    // (a match somebody played: the attract mode's fights have next to no input)
    if (!keep || folder.empty() || made.fought < kLeast || made.changes.size() < 20) {
        if (getenv("NEOGECOMP_REPLAY_DEBUG")) {
            fprintf(stderr, "replay: not kept (keep %d, folder '%s', %u frames fought, %zu changes)\n", keep, folder.c_str(), made.fought,
                    made.changes.size());
        }
        made = {};
        return false;
    }
    // Who won: the one with life left, as the last fought frame had it (a knock out leaves the other none)
    const char *result = lives[0] > lives[1] ? "P1 won" : lives[1] > lives[0] ? "P2 won" : "Draw";
    made.label = made.label.empty() ? result : made.label + "  " + result;
    std::error_code ignored;
    std::filesystem::create_directories(U8(folder), ignored);
    char stamp[32] = "";
    const std::time_t when = static_cast<std::time_t>(made.when);
    if (const std::tm *local = std::localtime(&when)) {
        std::strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", local);
    }
    std::string to = folder + stamp + kMatchExtension;
    for (int n = 2; std::filesystem::exists(U8(to), ignored); n++) {
        to = folder + stamp + "-" + std::to_string(n) + kMatchExtension; // (two in a second: online, a match ended with a reset)
    }
    const bool wrote = Write(to, made);
    if (wrote) {
        fprintf(stderr, "replay: kept %s (%s, %zu rounds, %zu changes of the controls, %s)\n", to.c_str(), Length(made.frames).c_str(),
                made.rounds.size(), made.changes.size(), result);
    } else {
        fprintf(stderr, "replay: cannot write %s\n", to.c_str());
    }
    made = {};
    // (the oldest go)
    std::vector<std::string> files;
    for (const auto &file : std::filesystem::directory_iterator(U8(folder), ignored)) {
        if (file.path().extension() == kMatchExtension) {
            files.push_back(Text(file.path()));
        }
    }
    std::sort(files.begin(), files.end()); // (named by their time)
    for (size_t n = 0; n + kMost < files.size(); n++) {
        std::filesystem::remove(U8(files[n]), ignored);
    }
    return wrote;
}

// ---------------------------------------------------------------------------------------------------------------
// Each frame of a replay played

// One frame of it, run: the controls it had (or the player's, for a side taken over), the states kept on the way, and
// where it is now. `shown` as the host's how: 0 unseen, 1 seen and heard
void MatchReplay::Before(Held &held) {
    const uint32_t sparse = kKeepEvery;
    if (!anyTaken()) {
        // A state now and then, to go back to from anywhere (packed on another thread: a state is a few hundred KB)
        if (at > 0 && at % sparse == 0 && !kept.count(at)) {
            auto raw = std::make_shared<std::vector<uint8_t>>();
            host.keep(*raw);
            const Held here = now;
            kept[at] = std::async(std::launch::async, [raw, here] {
                           Kept one;
                           one.size = raw->size();
                           one.now = here;
                           Pack(*raw, one.packed, 1);
                           return one;
                       }).share();
        }
    }
    const auto change = play.changes.find(at);
    if (change != play.changes.end()) {
        now = change->second;
    }
    held = at < play.frames ? now : Held{};
    for (int side = 0; side < 2; side++) {
        if (!Taken(side)) {
            continue;
        }
        // (the side is the player's, from the controls that took it: all but the button that took it, until let go)
        host.own(takenBy[side], side, held);
        if (startHeld[side]) {
            if (held[2] & (kSwitchStart[side] | kSwitchCoin[side])) {
                held[2] &= ~(kSwitchStart[side] | kSwitchCoin[side]);
            } else {
                startHeld[side] = false;
            }
        }
    }
    // (and every frame's state lately, for a frame back and rewind: not on the long way to a far place)
    if (!anyTaken() && skip < static_cast<int64_t>(kRingMost)) {
        StateRing::Input input;
        std::copy(held.begin(), held.end(), input.held);
        std::vector<uint8_t> state;
        host.keep(state);
        ring.Push(at, input, std::move(state), kRingMost, kRingMostBytes);
    }
}

void MatchReplay::After() {
    at++;
    const bool fighting = host.fighting();
    if (!anyTaken()) {
        if (fighting && !fightingNow) {
            play.rounds.insert(at - 1); // (online matches' rounds are found as they play)
            if (toRound && at - 1 > toRoundFrom) {
                toRound = false;
                skip = 0;
            }
        }
        const auto hash = play.hashes.find(at);
        if (hash != play.hashes.end() && hash->second != host.hash()) {
            if (!outOfStep) {
                fprintf(stderr, "replay: out of step at frame %u\n", at);
            }
            outOfStep = true;
        }
        if (loopTo > loopFrom && at >= static_cast<uint32_t>(loopTo)) {
            pendingSeek = loopFrom; // (the loop: back to its start, at the next tick)
        } else if (at == play.frames && !over) {
            // (its last frame: stopped there, to go back or to play on from)
            over = true;
            skip = 0;
            toRound = false;
            fastHeld = false;
            paused = !getenv("NEOGECOMP_HIDDEN_WINDOW"); // (a test's run goes on, with nothing held)
            fprintf(stderr, "replay: over after %u frames%s\n", at, outOfStep ? ", out of step" : ", in step");
        }
    }
    fightingNow = fighting;
}

void MatchReplay::RunFrame() {
    Held held{};
    Before(held);
    host.run(held, 1);
    After();
}

void MatchReplay::Start(const std::string &from, Data &&data, const std::vector<uint8_t> &own) {
    play = std::move(data);
    path = from;
    ownState = own;
    playing = true;
    neogecomp::SetWatching(true); // (the training readouts shown are the Replay viewer page's: runtime/game.h)
    paused = false;
    over = false;
    outOfStep = false;
    kept.clear();
    ring.Clear();
    slow = 1;
    loopFrom = loopTo = -1;
    fastHeld = rewindHeld = false;
    pendingSeek = dragTo = -1;
    pendingBack = pendingRun = 0;
    dragging = false;
    mouseHeld = mousePressed = 0;
    mouseUntil = 0;
    takenBy[0] = takenBy[1] = -1;
    retries = 0;
    Seek(0, true);
    barUntil = ticks + kBarTicks * 2;
    lastPads[0] = lastPads[1] = lastCombo = ~0u; // (what is held now is not a press)
    fprintf(stderr, "replay: playing %s (%s, %zu rounds)\n", from.c_str(), Length(play.frames).c_str(), play.rounds.size());
}

void MatchReplay::Stop() {
    if (!playing) {
        return;
    }
    playing = false;
    neogecomp::SetWatching(false);
    kept.clear();
    ring.Clear();
    play = {};
    ownState.clear();
    takenState.clear();
    takenBy[0] = takenBy[1] = -1;
    skip = 0;
    toRound = false;
    paused = false;
    zones.clear();
}

void MatchReplay::Seek(int64_t to, bool afresh) {
    const uint32_t target = static_cast<uint32_t>(std::clamp<int64_t>(to, 0, play.frames));
    takenBy[0] = takenBy[1] = -1;
    startHeld[0] = startHeld[1] = false;
    takenState.clear();
    over = false;
    toRound = false;
    pendingSeek = -1;
    // (on from here, when there is no kept state between: the frames from here run)
    auto it = kept.upper_bound(target);
    const uint32_t nearest = it == kept.begin() ? 0 : std::prev(it)->first;
    if (!afresh && target >= at && nearest <= at) {
        skip = target - at;
        return;
    }
    // (else the nearest state kept at or before it; the match's own beginning if none)
    uint32_t from = 0;
    Held was{};
    const std::vector<uint8_t> *state = &play.state;
    std::vector<uint8_t> raw;
    if (it != kept.begin()) {
        --it;
        const Kept &one = it->second.get();
        if (Unpack(one.packed.data(), one.packed.size(), one.size, raw)) {
            from = it->first;
            was = one.now;
            state = &raw;
        }
    }
    host.putBack(*state);
    if (getenv("NEOGECOMP_REPLAY_DEBUG")) {
        fprintf(stderr, "replay: put back at %u, hash %08x\n", from, host.hash());
    }
    ring.Clear();
    at = from;
    now = was;
    fightingNow = from > 0 && host.fighting();
    skip = static_cast<int64_t>(target - from);
    if (target < from + 1) {
        outOfStep = false;
    }
}

// A frame back (or `frames`): the state before the frame before it put back from the ring and that frame run again,
// drawn and unheard, so that the picture is of the frame it is now at; from further than the ring goes, a seek
bool MatchReplay::Back(int frames) {
    if (at <= 1) {
        if (at == 0) {
            return false;
        }
        Seek(0);
        return true;
    }
    const uint32_t target = at > static_cast<uint32_t>(frames) ? at - static_cast<uint32_t>(frames) : 1;
    if (ring.Empty() || ring.OldestFrame() > target - 1) {
        Seek(target);
        return true;
    }
    ring.DropFrom(target);
    StateRing::Kept one;
    if (!ring.Pop(one) || one.frame != target - 1) {
        Seek(target);
        return true;
    }
    host.putBack(one.state);
    Held held{};
    std::copy(std::begin(one.input.held), std::end(one.input.held), held.begin());
    host.run(held, 2);
    at = target;
    now = held;
    // (`now` is what was held at the frame before: the change at `at`, if any, comes next)
    over = false;
    fightingNow = host.fighting();
    return true;
}

bool MatchReplay::Retry(const uint32_t pads[2]) {
    if (!playing || takenState.empty()) {
        return false;
    }
    host.putBack(takenState);
    at = takenAt;
    now = takenNow;
    skip = 0;
    retries++;
    for (int side = 0; side < 2; side++) {
        startHeld[side] = Taken(side) && (pads[takenBy[side]] & (kStart | kCoin));
    }
    note = "RESET TO " + Length(takenAt);
    noteUntil = ticks + 120;
    paused = false;
    return true;
}

bool MatchReplay::Watch() {
    if (!playing || !anyTaken()) {
        return false;
    }
    const uint32_t from = takenAt;
    host.putBack(takenState);
    at = from;
    now = takenNow;
    takenBy[0] = takenBy[1] = -1;
    takenState.clear();
    ring.DropFrom(from);
    skip = 0;
    retries = 0;
    paused = true; // (stopped where it was taken, to look at it)
    note = "WATCHING";
    noteUntil = ticks + 120;
    barUntil = ticks + kBarTicks;
    lastPads[0] = lastPads[1] = lastCombo = ~0u;
    return true;
}

void MatchReplay::Take(int side, int by, uint32_t button) {
    if (Taken(side)) {
        return;
    }
    if (!anyTaken()) {
        host.keep(takenState);
        takenAt = at;
        takenNow = now;
        retries = 0;
    }
    takenBy[side] = by;
    startHeld[side] = (button & (kStart | kCoin)) != 0;
    over = false;
    fastHeld = rewindHeld = false;
    skip = 0;
    toRound = false;
    slow = 1;
    paused = false;
    note = side == 0 ? "PLAYING AS P1" : "PLAYING AS P2";
    noteUntil = ticks + 150;
}

// One kind of readout on or off (the Replay viewer page's switches of it), with a word about it
void MatchReplay::Switch(Readout readout, const char *what) {
    const bool on = !(host.shown && host.shown(readout));
    if (!host.show || !host.show(readout, on)) {
        note = std::string("NO ") + what + " IN THIS GAME";
    } else {
        note = std::string(what) + (on ? " ON" : " OFF");
    }
    noteUntil = ticks + 120;
    if (paused && at >= 2) {
        // (stopped: the frame drawn again with them, from two before: hit boxes are drawn a frame after they are found)
        Back(2);
        pendingRun += 2;
    }
}

void MatchReplay::Controls(const uint32_t pads[2]) {
    const uint32_t held[2] = {pads[0], pads[1]};
    const uint32_t pressed[2] = {held[0] & ~lastPads[0], held[1] & ~lastPads[1]};
    lastPads[0] = held[0];
    lastPads[1] = held[1];
    const uint32_t clicked = mousePressed, mouse = mouseHeld | mousePressed;
    mousePressed = 0;
    if (!playing) {
        mouseHeld = 0;
        return;
    }
    // Taking a side over: Start for that pad's own side, Coin for the other; either again, from the pad playing,
    // gives it back (watching again from where it was taken)
    for (int p = 0; p < 2; p++) {
        const uint32_t button = (pressed[p] & kStart) ? kStart : (pressed[p] & kCoin) ? kCoin : 0;
        if (!button) {
            continue;
        }
        if (takenBy[0] == p || takenBy[1] == p) {
            Watch();
            return;
        }
        const int side = button == kStart ? p : 1 - p;
        if (!Taken(side)) {
            Take(side, p, button);
        }
    }
    if (anyTaken()) {
        fastHeld = rewindHeld = false;
        return; // (the controls are the game's now)
    }
    // D is the one modifier: held with a direction it seeks (left: the round before, right: the next, up: the loop's marks,
    // down: the very beginning); the directions alone then do nothing. Each button else has the one job: A, B and C
    // switch the hit boxes, the input display and the frame data
    const uint32_t both = held[0] | held[1];
    const bool modifier = (both & kD) != 0;
    const uint32_t dirs = kUp | kDown | kLeft | kRight;
    const uint32_t combo = modifier ? (both & dirs) : 0;
    uint32_t any = pressed[0] | pressed[1], all = both | mouse;
    uint32_t seek = (lastCombo == ~0u ? 0 : combo & ~lastCombo) & dirs;
    lastCombo = combo;
    if (modifier) {
        any &= ~dirs; // (the stick is the seek's now)
        all &= ~dirs;
    }
    any |= clicked;
    all |= mouse;
    if (seek & kLeft) {
        any |= kRoundBack;
    }
    if (seek & kRight) {
        any |= kRoundNext;
    }
    if (seek & kUp) {
        any |= kLoopMark;
    }
    if (seek & kDown) {
        Seek(0);
        note = "FROM THE BEGINNING";
        noteUntil = ticks + 90;
    }
    if (any || (all & (kLeft | kRight)) || modifier) {
        barUntil = ticks + kBarTicks;
    }
    if (any & kDown) {
        if (over) {
            Seek(0); // (at its end: from the beginning again)
            paused = false;
        } else {
            paused = !paused;
        }
    }
    if (any & kUp) {
        slow = slow == 1 ? 2 : slow == 2 ? 4 : 1;
        note = slow == 1 ? "FULL SPEED" : slow == 2 ? "SLOW MOTION 1/2" : "SLOW MOTION 1/4";
        noteUntil = ticks + 120;
    }
    // Left and right: stopped, a frame back and on (held, frame after frame); playing, rewind and fast forward held
    for (int way = 0; way < 2; way++) {
        const uint32_t button = way == 0 ? kLeft : kRight;
        heldTicks[way] = (all & button) ? heldTicks[way] + 1 : 0;
    }
    if (paused) {
        fastHeld = rewindHeld = false;
        for (int way = 0; way < 2; way++) {
            const int count = heldTicks[way];
            if (count == 1 || (count > kHoldTicks && count % 2 == 0)) {
                if (way == 0) {
                    pendingBack++;
                } else {
                    pendingRun++;
                }
            }
        }
    } else {
        rewindHeld = (all & kLeft) && !(all & kRight);
        fastHeld = (all & kRight) && !(all & kLeft) && !over;
    }
    // The buttons: the round before (or the start of this one) and the next; the loop's marks; the readouts
    if (any & kRoundBack) {
        // (the latest round beginning before now, by more than a second: pressed early in a round, the round before)
        uint32_t to = 0;
        for (const uint32_t round : play.rounds) {
            if (round + 60 < at) {
                to = round;
            }
        }
        Seek(to);
        note = to == 0 ? "FROM THE BEGINNING" : "ROUND START";
        noteUntil = ticks + 90;
    }
    if (any & kRoundNext) {
        const auto next = play.rounds.upper_bound(at + 1);
        if (next != play.rounds.end()) {
            Seek(*next);
        } else if (at < play.frames) {
            // (no later round known yet, as for an online match's: on until one begins, or to the end)
            skip = play.frames - at;
            toRound = true;
            toRoundFrom = at;
        }
        note = "NEXT ROUND";
        noteUntil = ticks + 90;
    }
    if (any & kLoopMark) {
        if (loopFrom < 0) {
            loopFrom = at;
            note = "LOOP FROM HERE: D+UP AGAIN ENDS IT";
        } else if (loopTo < 0 && at > static_cast<uint32_t>(loopFrom) + 10) {
            loopTo = at;
            note = "LOOPING " + Length(static_cast<uint32_t>(loopFrom)) + " TO " + Length(at);
            Seek(loopFrom);
        } else {
            loopFrom = loopTo = -1;
            note = "LOOP OFF";
        }
        noteUntil = ticks + 150;
    }
    // The readouts, one to a button
    if (any & kA) {
        Switch(kBoxes, "HIT BOXES");
    }
    if (any & kB) {
        Switch(kInputs, "INPUT DISPLAY");
    }
    if (any & kC) {
        Switch(kData, "FRAME DATA");
    }
}

// A tick of a replay being played: the viewer's controls, then as many frames as it asks for (none while stopped)
void MatchReplay::Tick(const uint32_t pads[2], bool menuOpen) {
    ticks++;
    playTicks++;
    if (menuOpen) {
        mouseHeld = 0;
        return;
    }
    Controls(pads);
    if (!playing) {
        return;
    }
    if (anyTaken()) {
        RunFrame();
        return;
    }
    if (dragTo >= 0 && (dragTo >= at || skip <= 0 || skip > static_cast<int64_t>(kKeepEvery))) {
        // (the timeline clicked or dragged: not while it is still on its way back to the last place asked for, or a drag
        // would never show one)
        const int64_t to = dragTo;
        dragTo = -1;
        if (loopTo >= 0 && (to < loopFrom || to >= loopTo)) {
            loopFrom = loopTo = -1; // (out of the loop: it is over)
            note = "LOOP OFF";
            noteUntil = ticks + 90;
        }
        if (to != at) {
            Seek(to);
            if (skip == 0) {
                pendingRun = 1; // (a kept state put back has no picture until a frame runs)
            }
        }
    }
    if (pendingSeek >= 0) {
        const int64_t to = pendingSeek;
        Seek(to);
    }
    if (skip > 0) {
        // (on the way to a place: unheard, as many frames as a tick has time for; drawn: a tick's first, to see it go by,
        // and the last few, as hit boxes are drawn a frame after they are found)
        const auto began = std::chrono::steady_clock::now();
        bool first = true;
        while (skip > 0 && playing && !anyTaken() && (MsSince(began) < kSeekMs || skip == 1)) {
            skip--;
            Held held{};
            Before(held);
            host.run(held, first || skip < 3 || toRound ? 2 : 0);
            first = false;
            After();
        }
        if (skip == 0) {
            toRound = false;
        }
        return;
    }
    if (pendingBack > 0) {
        pendingBack--;
        Back(1);
        return;
    }
    if (rewindHeld) {
        if (!Back(kRewindFrames)) {
            note = "THE BEGINNING";
            noteUntil = ticks + 60;
        }
        return;
    }
    if (paused) {
        if (pendingRun > 0) {
            pendingRun--;
            if (at < play.frames) {
                RunFrame();
            }
        }
        return;
    }
    if (fastHeld) {
        for (int n = 0; n < kFastForward && !over && playing; n++) {
            Held held{};
            Before(held);
            host.run(held, n == kFastForward - 1 ? 1 : 0);
            After();
        }
        return;
    }
    if (slow > 1 && playTicks % static_cast<uint64_t>(slow) != 0) {
        return;
    }
    RunFrame();
}

// ---------------------------------------------------------------------------------------------------------------
// The bar at the bottom: where it is in the match, and the controls; and the mouse on it

namespace {
    using recomp::text::Canvas;
    using recomp::text::Color;

    // The transport's little pictures, 7 dots tall, drawn from (x, y), a dot `s` pixels
    enum class Icon { Start, Back, Rewind, Play, Pause, Forward, Step, Next };
    void DrawIcon(const Canvas &c, float x, float y, float s, Icon icon, Color ink) {
        const auto fill = [&](float dx, float dy, float w, float h) { c.Fill(x + dx * s, y + dy * s, w * s, h * s, ink); };
        const auto tri = [&](float dx, bool right) { // (pointing right or left)
            for (int row = 0; row < 7; row++) {
                const float len = static_cast<float>((row <= 3 ? row : 6 - row) + 1);
                fill(right ? dx : dx + 4 - len, static_cast<float>(row), len, 1);
            }
        };
        switch (icon) {
        case Icon::Start: fill(0, 0, 1, 7); tri(1, false); tri(4, false); break;
        case Icon::Back: fill(5, 0, 1, 7); tri(0, false); break;
        case Icon::Rewind: tri(0, false); tri(4, false); break;
        case Icon::Play: tri(0, true); break;
        case Icon::Pause: fill(0, 0, 2, 7); fill(3, 0, 2, 7); break;
        case Icon::Forward: tri(0, true); tri(4, true); break;
        case Icon::Step: tri(0, true); fill(4, 0, 1, 7); break;
        case Icon::Next: tri(0, true); tri(4, true); fill(8, 0, 1, 7); break;
        }
    }
    float IconWidth(Icon icon) {
        switch (icon) {
        case Icon::Start: case Icon::Next: return 9;
        case Icon::Rewind: case Icon::Forward: return 8;
        case Icon::Back: return 6;
        default: return 5;
        }
    }
    // A box that lets the picture show through, as the hud's own panels do: where nothing is drawn yet it is made
    // see-through (the alpha in the pixel), over what is drawn it blends
    void Shade(const Canvas &c, float x, float y, float w, float h, Color col) {
        const int x0 = std::max(0, static_cast<int>(x)), y0 = std::max(0, static_cast<int>(y));
        const int x1 = std::min(c.width, static_cast<int>(x + w)), y1 = std::min(c.height, static_cast<int>(y + h));
        for (int py = y0; py < y1; py++) {
            uint32_t *row = c.pixels + static_cast<size_t>(py) * c.width;
            for (int px = x0; px < x1; px++) {
                if ((row[px] >> 24) == 0) {
                    row[px] = (static_cast<uint32_t>(col.a) << 24) | (static_cast<uint32_t>(col.b) << 16) | (static_cast<uint32_t>(col.g) << 8) | col.r;
                } else {
                    const uint32_t under = row[px];
                    const uint32_t r = ((under & 0xFF) * (255 - col.a) + col.r * col.a) / 255;
                    const uint32_t g = (((under >> 8) & 0xFF) * (255 - col.a) + col.g * col.a) / 255;
                    const uint32_t b = (((under >> 16) & 0xFF) * (255 - col.a) + col.b * col.a) / 255;
                    row[px] = 0xFF000000u | (b << 16) | (g << 8) | r;
                }
            }
        }
    }
    // The bar's letters: small, or the larger ones (a CRT's), a dot `s` pixels
    struct Letters {
        const Canvas &c;
        bool big;
        float s;
        float Width(const std::string &t) const {
            return big ? recomp::text::TextWidth(t.c_str(), s) : recomp::text::SmallTextWidth(t.c_str(), s);
        }
        void Draw(float x, float y, Color ink, const std::string &t) const {
            if (big) {
                c.Text(x, y, s, 0, ink, t.c_str());
            } else {
                c.SmallText(x, y, s, ink, t.c_str());
            }
        }
    };
    // "KEY: what it does", the key in a colour of its own
    struct Hint {
        std::string key, what;
        MatchReplay::Click click;
        bool lit = false;
    };
    constexpr Color kWhite{255, 255, 255, 255}, kDim{150, 156, 170, 255}, kLit{255, 214, 64, 255}, kRed{235, 64, 64, 255},
        kPanel{12, 14, 22, 200}, kKeyInk{110, 200, 255, 255}, kUnder{110, 200, 255, 70};
} // namespace

// A place on the picture a click does something at, lit up while the mouse is over it
void MatchReplay::Place(uint32_t *px, int W, int H, float x, float y, float w, float h, Click click) const {
    zones.push_back({x, y, w, h, click});
    if (ticks < mouseUntil && click != Click::Timeline && mouseX >= x && mouseX < x + w && mouseY >= y && mouseY < y + h) {
        Shade(Canvas{px, W, H}, x, y, w, h, kUnder);
    }
}

std::string MatchReplay::BarKey() const {
    if (!playing) {
        return {};
    }
    // (everything the bar's picture is made of; a frame number changes it every frame it plays)
    const bool shown = barChoice == 1 || paused || ticks < barUntil || skip > 0 || over;
    std::string key = std::to_string(at) + "," + std::to_string(shown) + "," + std::to_string(paused) + "," + std::to_string(over) + "," +
                      std::to_string(slow) + "," + std::to_string(fastHeld) + std::to_string(rewindHeld) + "," + std::to_string(skip > 0) + "," +
                      std::to_string(loopFrom) + "," + std::to_string(loopTo) + "," + std::to_string(outOfStep) + "," +
                      std::to_string(takenBy[0]) + std::to_string(takenBy[1]) + "," + std::to_string(retries) + "," +
                      std::to_string(host.shown && host.shown(kBoxes)) + std::to_string(host.shown && host.shown(kInputs)) +
                      std::to_string(host.shown && host.shown(kData)) + std::to_string(host.high && host.high()) + "," + std::to_string(barChoice) + "," + std::to_string(toRound);
    if (ticks < noteUntil) {
        key += "," + note;
    }
    if (ticks < mouseUntil) {
        key += "," + std::to_string(static_cast<int>(mouseX)) + "," + std::to_string(static_cast<int>(mouseY)) + "," + std::to_string(dragging);
    }
    return key;
}

void MatchReplay::Bar(uint32_t *px, int W, int H, float dot, bool large) const {
    zones.clear();
    if (!playing) {
        return;
    }
    const Canvas c{px, W, H};
    // On a CRT the larger letters and nothing in the picture's edges, which a television hides
    const bool big = large;
    const float s = dot;
    const Letters letters{c, big, s};
    const float width = static_cast<float>(W), sideEdge = big ? std::round(width * 0.05f) : 8 * s, lowEdge = big ? 12.0f * s : 0.0f;
    // (the frame data and its meter are along the bottom: the bar then goes up, under the life bars, out of their way)
    const bool high = host.high && host.high();
    // (up, the bar goes below the life bars and the portraits under them: a Neo Geo fighter's go further down the
    // picture than a CPS-2 one's, so lower than cps2recomp's 42)
    constexpr float kHighTop = 74.0f;
    const float noteY = (high ? (big ? 126.0f : 116.0f) : 28.0f) * s;
    if (ticks < noteUntil && !note.empty()) {
        const float wn = recomp::text::TextWidth(note.c_str(), s);
        Shade(c, (width - wn) / 2 - 3 * s, noteY, wn + 6 * s, 12 * s, kPanel);
        c.Text((width - wn) / 2, noteY + 2 * s, s, 0, kLit, note.c_str());
    }
    // (a row of them, centred, each to click)
    const auto hints = [&](float y, const std::vector<Hint> &row, float gap) {
        const auto widthOf = [&](const Hint &hint) { return letters.Width(hint.key + ": " + hint.what); };
        float total = -gap;
        for (const Hint &hint : row) {
            total += widthOf(hint) + gap;
        }
        float x = std::max(2.0f, std::round((width - total) / 2));
        for (const Hint &hint : row) {
            const float w = widthOf(hint);
            Place(px, W, H, x - gap / 2 + 1, y - 2 * s, w + gap - 2, big ? 12.0f * s : 9.0f * s, hint.click);
            letters.Draw(x, y, kKeyInk, hint.key);
            letters.Draw(x + letters.Width(hint.key), y, hint.lit ? kLit : big ? kWhite : kDim, ": " + hint.what);
            x += w + gap;
        }
    };
    const std::string a = host.button ? host.button(0) : "A", b = host.button ? host.button(1) : "B", cc = host.button ? host.button(2) : "C",
                      d = host.button ? host.button(3) : "D";
    if (anyTaken()) {
        // Playing on from the replay: who, and how to stop
        std::string line = Taken(0) && Taken(1) ? "PLAYING BOTH SIDES" : Taken(0) ? "PLAYING AS P1" : "PLAYING AS P2";
        line += "   FROM " + Length(takenAt);
        if (retries) {
            line += "   RESETS " + std::to_string(retries);
        }
        // (the button that stops it: Start for the pad's own side, Coin for the other)
        const int side = Taken(0) ? 0 : 1;
        const float w1 = recomp::text::TextWidth(line.c_str(), s);
        const float y = high ? (kHighTop + 3) * s : static_cast<float>(H) - 24 * s - lowEdge;
        Shade(c, 0, y - 3 * s, width, big ? 27.0f * s : 24.0f * s, kPanel);
        c.Fill((width - w1) / 2 - 10 * s, y, 7 * s, 7 * s, kRed);
        c.Text((width - w1) / 2, y, s, 0, kWhite, line.c_str());
        hints(y + 12 * s, {{takenBy[side] == side ? "START" : "COIN", big ? "STOP" : "STOP PLAYING", Click::StopPlaying},
                           {"BACKSPACE / L1", "RESET", Click::Reset}, {"ESC", "MENU", Click::Menu}}, big ? 12.0f * s : 18.0f * s);
        return;
    }
    const auto xIn = [this](float left, float across, int64_t where) {
        return left + across * (play.frames ? static_cast<float>(std::min<int64_t>(where, play.frames)) / static_cast<float>(play.frames) : 0);
    };
    if (barChoice == 2 || !(barChoice == 1 || paused || ticks < barUntil || skip > 0 || over)) {
        // (out of the way: a thin line of where it is, at the very bottom)
        if (barChoice != 2 && play.frames) {
            const float left = big ? sideEdge : 0, across = width - 2 * left, y = high ? (kHighTop - 2) * s : static_cast<float>(H) - 2 * s - lowEdge;
            Shade(c, left, y, across, 2 * s, Color{0, 0, 0, 120});
            Shade(c, left, y, xIn(left, across, at) - left, 2 * s, Color{235, 64, 64, 200});
        }
        return;
    }
    const float tall = big ? 48.0f * s : 38.0f * s, top = high ? kHighTop * s : static_cast<float>(H) - tall - lowEdge;
    Shade(c, 0, top, width, tall, kPanel);
    const bool stopped = paused || over;
    std::string state = skip > 0 ? "SEEKING" : over ? "END" : paused ? "STOPPED" : rewindHeld ? "REWIND" : fastHeld ? "FAST x4" : "PLAYING";
    if (slow > 1 && !stopped) {
        state += slow == 2 ? " 1/2" : " 1/4";
    }
    if (outOfStep) {
        state = big ? "OUT OF STEP" : state + "  OUT OF STEP";
    }
    const std::string where = Length(at) + (big ? "/" : " / ") + Length(play.frames);
    const float stateW = recomp::text::TextWidth(state.c_str(), s), whereW = recomp::text::TextWidth(where.c_str(), s);
    // The timeline: the rounds' beginnings marked, the loop shaded, where it is now (dragged: where it is taken to)
    const float rowY = top + (big ? 22.0f : 12.0f) * s;
    const float left = big ? sideEdge + whereW + 8 * s : sideEdge;
    const float right = big ? width - sideEdge - 11 * static_cast<float>(recomp::text::kCharWidth) * s - 8 * s : width - sideEdge;
    const float across = right - left, lineY = top + (big ? 9.0f : 5.0f) * s, thick = (big ? 4.0f : 3.0f) * s;
    const int64_t here = dragging && dragAt >= 0 ? dragAt : at;
    c.Fill(left, lineY, across, thick, Color{70, 74, 88, 255});
    if (loopFrom >= 0) {
        const float from = xIn(left, across, loopFrom), to = xIn(left, across, loopTo >= 0 ? loopTo : at);
        Shade(c, from, lineY - 2 * s, std::max(1.0f, to - from), thick + 4 * s, Color{80, 150, 255, 140});
    }
    c.Fill(left, lineY, xIn(left, across, here) - left, thick, kRed);
    int number = 0;
    for (const uint32_t round : play.rounds) {
        const float x = xIn(left, across, round);
        c.Fill(x, lineY - 2 * s, s, thick + 4 * s, kWhite);
        number++;
        if (!big) {
            c.SmallText(x + 2 * s, lineY - 7 * s, s, kDim, ("R" + std::to_string(number)).c_str());
        }
    }
    c.Fill(xIn(left, across, here) - s, lineY - 3 * s, 3 * s, thick + 6 * s, kWhite);
    timelineLeft = left;
    timelineAcross = across;
    Place(px, W, H, left - 4 * s, top - 3 * s, across + 8 * s, (big ? 21.0f : 14.0f) * s, Click::Timeline);
    if (ticks < mouseUntil && (dragging || Under(mouseX, mouseY) == Click::Timeline)) {
        // (the time the mouse is at, over it)
        const std::string text = Length(static_cast<uint32_t>(TimeAt(mouseX)));
        const float w = recomp::text::TextWidth(text.c_str(), s);
        const float x = std::clamp(mouseX - w / 2, left, std::max(left, right - w));
        Shade(c, x - 2 * s, top - 12 * s, w + 3 * s, 11 * s, kPanel);
        c.Text(x, top - 10 * s, s, 0, kWhite, text.c_str());
    }
    // Where it is, and how it plays: beside the timeline, or under it at the ends
    const float wordsY = big ? top + 7 * s : rowY;
    c.Text(sideEdge, wordsY, s, 0, kWhite, where.c_str());
    c.Text(width - sideEdge - stateW, wordsY, s, 0, over || outOfStep ? kLit : kWhite, state.c_str());
    if (!big) {
        c.SmallText(sideEdge, rowY + 10 * s, s, kDim, ("FRAME " + std::to_string(at)).c_str());
        const std::string label = Upper(play.label);
        c.SmallText(width - sideEdge - recomp::text::SmallTextWidth(label.c_str(), s), rowY + 10 * s, s, kDim, label.c_str());
    }
    // The transport, in the middle: each picture, or a word where no picture says it, and its control under it (large:
    // beside it); lit, what is going on
    struct Button {
        Icon icon;
        const char *word; // (nullptr: the picture)
        std::string key;
        bool lit;
        Click click;
    };
    const Button buttons[] = {
        {Icon::Start, nullptr, d + "+<", false, Click::RoundStart},
        {stopped ? Icon::Back : Icon::Rewind, nullptr, "<", rewindHeld, Click::Back},
        {stopped ? Icon::Play : Icon::Pause, nullptr, "v", stopped, Click::Play},
        {stopped ? Icon::Step : Icon::Forward, nullptr, ">", fastHeld, Click::On},
        {Icon::Next, nullptr, d + "+>", toRound, Click::NextRound},
        {Icon::Play, slow == 2 ? "1/2" : slow == 4 ? "1/4" : "SLOW", "^", slow > 1, Click::Slow},
        {Icon::Play, "LOOP", d + "+^", loopFrom >= 0, Click::Loop},
    };
    const float scale = big ? 2.0f * s : s;
    const auto faceOf = [&](const Button &bt) { return bt.word ? letters.Width(bt.word) : IconWidth(bt.icon) * scale; };
    const auto cellOf = [&](const Button &bt) {
        return big ? std::max(40.0f * s, letters.Width(bt.key) + 4 * s + faceOf(bt) + 8 * s)
                   : bt.word ? std::max(24.0f * s, faceOf(bt) + 10 * s) : 24.0f * s;
    };
    float cells = 0;
    for (const Button &bt : buttons) {
        cells += cellOf(bt);
    }
    float x = std::round((width - cells) / 2);
    for (const Button &bt : buttons) {
        const float cell = cellOf(bt), face = faceOf(bt), key = letters.Width(bt.key);
        Place(px, W, H, x, rowY - 2 * s, cell, 18 * s, bt.click);
        const Color ink = bt.lit ? kLit : kWhite, keyInk = bt.lit ? kLit : kKeyInk;
        const float faceX = std::round(big ? x + (cell - key - 4 * s - face) / 2 + key + 4 * s : x + (cell - face) / 2);
        if (bt.word) {
            letters.Draw(faceX, rowY + (big ? 3.0f : 1.0f) * s, ink, bt.word);
        } else {
            DrawIcon(c, faceX, rowY, scale, bt.icon, ink);
        }
        letters.Draw(big ? faceX - key - 4 * s : std::round(x + (cell - key) / 2), rowY + (big ? 3.0f : 10.0f) * s, keyInk, bt.key);
        x += cell;
    }
    // The readouts' switches and taking over, along the bottom
    hints(top + (big ? 39.0f : 31.0f) * s,
          {{a, big ? "BOXES" : "HIT BOXES", Click::Boxes, host.shown && host.shown(kBoxes)},
           {b, "INPUTS", Click::Inputs, host.shown && host.shown(kInputs)},
           {cc, big ? "DATA" : "FRAME DATA", Click::Data, host.shown && host.shown(kData)},
           {"START", big ? "PLAY P1" : "PLAY AS P1", Click::TakeP1}, {"COIN", big ? "PLAY P2" : "PLAY AS P2", Click::TakeP2}},
          big ? 6.0f * s : 12.0f * s);
}

MatchReplay::Click MatchReplay::Under(float x, float y) const {
    for (const Zone &zone : zones) {
        if (x >= zone.x && x < zone.x + zone.w && y >= zone.y && y < zone.y + zone.h) {
            return zone.click;
        }
    }
    return Click::None;
}

int64_t MatchReplay::TimeAt(float x) const {
    if (timelineAcross <= 0) {
        return 0;
    }
    const float part = std::clamp((x - timelineLeft) / timelineAcross, 0.0f, 1.0f);
    return std::lround(part * static_cast<float>(play.frames));
}

// The mouse, at a place on the picture as Bar was given it. A button of the bar does what its control does (held for
// rewind and fast forward); the timeline goes where it is clicked, and follows a drag; the picture itself stops and
// plays; the wheel steps a frame. True when the in-game menu is asked for.
bool MatchReplay::MouseAt(Mouse what, float x, float y, int wheel) {
    if (!playing) {
        return false;
    }
    if (what != Mouse::Up) {
        barUntil = mouseUntil = ticks + kBarTicks;
    }
    mouseX = x;
    mouseY = y;
    switch (what) {
    case Mouse::Move:
        if (dragging) {
            dragTo = dragAt = TimeAt(x);
        }
        return false;
    case Mouse::Up:
        mouseHeld = 0;
        if (dragging) {
            dragging = false;
            paused = dragPaused;
        }
        return false;
    case Mouse::Wheel:
        if (!anyTaken()) {
            paused = true;
            (wheel < 0 ? pendingRun : pendingBack) = std::min((wheel < 0 ? pendingRun : pendingBack) + std::abs(wheel), 10);
        }
        return false;
    case Mouse::Down: break;
    }
    Click click = Under(x, y);
    if (click == Click::None && !anyTaken()) {
        click = Click::Play; // (the picture)
    }
    uint32_t button = 0;
    switch (click) {
    case Click::None: break;
    case Click::Timeline:
        dragging = true;
        dragPaused = paused;
        dragTo = dragAt = TimeAt(x);
        paused = true;
        break;
    case Click::RoundStart: button = kRoundBack; break;
    case Click::Back: button = kLeft; break;
    case Click::Play: button = kDown; break;
    case Click::On: button = kRight; break;
    case Click::NextRound: button = kRoundNext; break;
    case Click::Slow: button = kUp; break;
    case Click::Loop: button = kLoopMark; break;
    case Click::Boxes: Switch(kBoxes, "HIT BOXES"); break;
    case Click::Inputs: Switch(kInputs, "INPUT DISPLAY"); break;
    case Click::Data: Switch(kData, "FRAME DATA"); break;
    // (a side taken with the mouse is played with the first player's controls)
    case Click::TakeP1: Take(0, 0, 0); break;
    case Click::TakeP2: Take(1, 0, 0); break;
    case Click::StopPlaying: Watch(); break;
    case Click::Reset: {
        const uint32_t none[2] = {0, 0};
        Retry(none);
        break;
    }
    case Click::Menu: return true;
    }
    mousePressed |= button; // (pressed and let go between two ticks, it is still a press)
    mouseHeld = button;
    return false;
}

} // namespace port
