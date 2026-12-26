// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
#include "colour_editor.h"

#include <algorithm>
#include <bitset>
#include <cmath>
#include <map>
#include <random>
#include <utility>

namespace neogecomp::colour_editor {

using namespace colours;

namespace {
    enum ColourRow { kPart, kColour, kScope, kHue, kSaturation, kBrightness, kRed, kGreen, kBlue, kLock, kPutBack, kColourRows };
    enum SetRow { kPreset, kSavePreset, kDeletePreset, kRandom, kUndo, kRedo, kCopy, kPaste, kResetSet, kPicture, kSetRows };
    enum Scope { kOne, kShades, kWholePart, kEverything, kScopes };
    constexpr const char *kScopeNames[kScopes] = {"This colour", "Its shades", "Whole part", "Everything"};
    using Entries = std::bitset<kEntries>;

    constexpr int kSaveAfter = 45, kBlinkFor = 40, kBlinkEvery = 5, kAskFor = 120; // (frames)
    constexpr size_t kMostUndo = 200;
    constexpr float kGrey = 0.14f, kDark = 0.10f; // (a colour with less saturation or brightness than these has no hue to go by)
    constexpr float kNear = 32;                   // (degrees of hue, from one shade to the next)

    struct Hsv {
        float h = 0, s = 0, v = 0; // (0 to 360, 0 to 1, 0 to 1)
    };
    Hsv ToHsv(const float (&c)[3]) {
        const float high = std::max({c[0], c[1], c[2]}), low = std::min({c[0], c[1], c[2]}), span = high - low;
        Hsv out;
        out.v = high;
        out.s = high > 0 ? span / high : 0;
        if (span > 0) {
            out.h = 60 * (high == c[0] ? (c[1] - c[2]) / span : high == c[1] ? 2 + (c[2] - c[0]) / span : 4 + (c[0] - c[1]) / span);
            out.h += out.h < 0 ? 360 : 0;
        }
        return out;
    }
    Hsv ToHsv(uint16_t c) {
        const float rgb[3] = {Level(c, 0) / 31.0f, Level(c, 1) / 31.0f, Level(c, 2) / 31.0f};
        return ToHsv(rgb);
    }
    uint16_t ToWord(const Hsv &c) {
        const float h = std::fmod(c.h + 720, 360.0f) / 60;
        const auto part = [&](float n) {
            const float k = std::fmod(n + h, 6.0f);
            return static_cast<int>((c.v - c.v * c.s * std::clamp(std::min(k, 4 - k), 0.0f, 1.0f)) * 31 + 0.5f);
        };
        return Word(part(5), part(3), part(1));
    }
    float Apart(float a, float b) {
        const float d = std::fabs(std::fmod(a - b + 540, 360.0f) - 180);
        return d;
    }
    uint32_t Shown(uint16_t c) { // (red in the low byte)
        return 0xFF000000u | static_cast<uint32_t>(Level(c, 2) * 255 / 31) << 16 | static_cast<uint32_t>(Level(c, 1) * 255 / 31) << 8 |
               static_cast<uint32_t>(Level(c, 0) * 255 / 31);
    }

    struct Before {
        int set;
        Set colours;
    };
    // What a row of sliders is changing: the colours as they were when it began, so that going back and forth loses nothing
    struct Change {
        bool on = false;
        bool levels = false; // (red, green and blue, not hue and the rest)
        Set from{};
        Hsv first, now;      // (the colour chosen's)
        int add[3] = {};
    };
    struct State {
        bool on = false;
        int character = 0, set = 0;
        int part = 0, colour = 1, scope = kShades;
        Entries locked;
        int page = kColours, row[kPages] = {0, kColour, 0, 0};
        Change change;
        std::vector<Before> undo, redo;
        int copied = -1;
        std::vector<std::string> presets;
        std::vector<Description::Part> parts = {{0, -1}};
        int preset = 0;       // (0: none; the character's own buttons, then the saved ones)
        Set beforePreset{};
        int deleteFor = 0;
        int unsaved = -1;     // frames since a change not yet written (-1: none)
        int blink = 0;
        bool compare = false;
        int wanted = -3;
        bool picture = false;
        std::string said;
        Set shown{};          // (what the picture has now)
    } g;

    const std::vector<Description::Part> &Parts() {
        return g.parts;
    }
    int PartRow() {
        return Parts()[static_cast<size_t>(g.part)].row;
    }
    size_t At() {
        return static_cast<size_t>(PartRow() * kInRow + g.colour);
    }
    const Set &Now(const Board &b) {
        return OwnSet(b, g.character, g.set);
    }

    // Palettes that have the same colours as `row`, at the same places or others: a character's poses are often drawn in a
    // second palette nearly the first's, and what is changed in one is wanted in all
    bool Alike(const Set &game, int row, int other) {
        int same = 0;
        for (int n = 1; n < kInRow; n++) {
            const uint16_t *from = &game[static_cast<size_t>(row) * kInRow];
            same += std::find(from + 1, from + kInRow, game[static_cast<size_t>(other * kInRow + n)]) != from + kInRow;
        }
        return same >= 6;
    }
    // Whether colour b, the next after a, is a shade darker of the same
    bool Darker(const Hsv &a, const Hsv &b) {
        if (b.v > a.v + 0.02f) {
            return false;
        }
        const bool greyA = a.s < kGrey, greyB = b.s < kGrey;
        if (b.v < 0.28f) { // (a shadow, whose hue says little)
            return !greyA || greyB || b.v < kDark || Apart(a.h, b.h) < 60;
        }
        return greyA == greyB && (greyA || Apart(a.h, b.h) <= kNear);
    }
    // Which of a palette's colours are shades of one thing, a number each. The artists put them one after another from the
    // lightest down, at the same places in every button's set: so where most of the sets go on to a darker shade, it goes on
    std::array<int, kInRow> Ramps(const Board &b, int row) {
        std::array<int, kInRow> ramp{};
        const int sets = std::min(Sets(g.character), 4);
        std::array<Set, 4> all;
        for (int n = 0; n < sets; n++) {
            all[static_cast<size_t>(n)] = GameSet(b, g.character, n);
        }
        for (int n = 2; n < kInRow; n++) {
            int on = 0; // (twice each set's word, and once more for the first set's, which decides a tie)
            for (int set = 0; set < sets; set++) {
                const uint16_t *at = &all[static_cast<size_t>(set)][static_cast<size_t>(row * kInRow + n)];
                on += Darker(ToHsv(at[-1]), ToHsv(at[0])) ? (set ? 2 : 3) : 0;
            }
            ramp[static_cast<size_t>(n)] = ramp[static_cast<size_t>(n) - 1] + (on > sets ? 0 : 1);
        }
        return ramp;
    }
    // Every entry a change is made to, going by the game's own colours, so that it is the same whatever has been changed
    Entries Reach(const Board &b, int scope) {
        Entries out;
        const Set game = GameSet(b, g.character, g.set);
        const int row = PartRow();
        const size_t at = At();
        const std::array<int, kInRow> ramp = Ramps(b, row);
        for (int n = 1; n < kInRow; n++) {
            const size_t e = static_cast<size_t>(row * kInRow + n);
            out[e] = scope >= kWholePart || e == at || (scope == kShades && ramp[static_cast<size_t>(n)] == ramp[static_cast<size_t>(g.colour)]);
        }
        const Entries here = out;
        for (const Description::Part &part : Parts()) {
            if (part.row == row || (scope != kEverything && !Alike(game, row, part.row))) {
                continue;
            }
            for (int n = 1; n < kInRow; n++) {
                const size_t e = static_cast<size_t>(part.row * kInRow + n);
                bool same = scope == kEverything;
                for (int m = 1; m < kInRow && !same; m++) {
                    const size_t from = static_cast<size_t>(row * kInRow + m);
                    same = here[from] && game[from] == game[e];
                }
                out[e] = out[e] || same;
            }
        }
        return out;
    }
    Entries Changed(const Board &b) {
        return Reach(b, g.scope) & ~g.locked;
    }

    void Say(std::string words) {
        g.said = std::move(words);
    }
    void Put(const Board &b, const Set &colours) {
        colours::Change(b, g.character, g.set, colours);
        g.unsaved = 0;
        g.blink = 0;
    }
    void Remember(const Board &b) {
        g.undo.push_back({g.set, Now(b)});
        if (g.undo.size() > kMostUndo) {
            g.undo.erase(g.undo.begin());
        }
        g.redo.clear();
    }
    // Something else is chosen: the next slider begins from the colours as they are
    void Settle() {
        g.change = Change();
    }
    void Took(const Board &) {
        Settle();
        g.blink = kBlinkFor;
        g.deleteFor = 0;
    }
    void TakePart(const Board &b, int part, bool show) {
        g.part = part;
        if (show) {
            g.wanted = Parts()[static_cast<size_t>(part)].animation;
        }
        Took(b);
    }

    // The colours with a slider's change made to them
    void MakeChange(const Board &b) {
        const Change &c = g.change;
        Set out = c.from;
        const Entries to = Changed(b);
        for (size_t e = 0; e < out.size(); e++) {
            if (!to[e]) {
                continue;
            }
            if (c.levels) {
                out[e] = Word(std::clamp(Level(c.from[e], 0) + c.add[0], 0, 31), std::clamp(Level(c.from[e], 1) + c.add[1], 0, 31),
                              std::clamp(Level(c.from[e], 2) + c.add[2], 0, 31));
                continue;
            }
            // (its shades keep their places by it: their hue as far from its own, their saturation and brightness in proportion)
            Hsv v = ToHsv(c.from[e]);
            if (e == At()) {
                v = c.now;
            } else {
                const bool wasGrey = v.s < 0.02f;
                v.h = wasGrey ? c.now.h : v.h + c.now.h - c.first.h;
                v.s = std::clamp(c.first.s > 0.05f ? v.s * c.now.s / c.first.s : v.s + c.now.s - c.first.s, 0.0f, 1.0f);
                v.v = std::clamp(c.first.v > 0.05f ? v.v * c.now.v / c.first.v : v.v + c.now.v - c.first.v, 0.0f, 1.0f);
            }
            out[e] = ToWord(v);
        }
        Put(b, out);
    }
    void Slide(const Board &b, int row, int by) {
        const bool levels = row >= kRed;
        if (g.locked[At()]) {
            Say("LOCKED: UNLOCK IT TO CHANGE IT");
            return;
        }
        if (!g.change.on || g.change.levels != levels) {
            // (a colour gone grey or black keeps the hue it had)
            const Hsv last = g.change.now;
            const bool had = g.change.on && !g.change.levels;
            Remember(b);
            g.change = Change();
            g.change.on = true;
            g.change.levels = levels;
            g.change.from = Now(b);
            g.change.first = g.change.now = ToHsv(g.change.from[At()]);
            if (had && g.change.first.s < 0.02f) {
                g.change.first.h = g.change.now.h = last.h;
            }
        }
        Hsv &now = g.change.now;
        switch (row) {
        case kHue: now.h = std::fmod(now.h + 5.0f * static_cast<float>(by) + 360, 360.0f); break;
        case kSaturation: now.s = std::clamp(now.s + 0.04f * static_cast<float>(by), 0.0f, 1.0f); break;
        case kBrightness: now.v = std::clamp(now.v + 0.04f * static_cast<float>(by), 0.0f, 1.0f); break;
        default: {
            const int part = row - kRed, from = Level(g.change.from[At()], part);
            g.change.add[part] = std::clamp(from + g.change.add[part] + by, 0, 31) - from;
        }
        }
        MakeChange(b);
    }

    void SetButton(const Board &b, int set) {
        g.set = set;
        g.preset = 0;
        Settle();
        g.blink = 0;
        (void)b;
    }
    void Swap(const Board &b, std::vector<Before> &from, std::vector<Before> &to, const char *none, const char *done) {
        if (from.empty()) {
            Say(none);
            return;
        }
        const Before last = from.back();
        from.pop_back();
        SetButton(b, last.set);
        to.push_back({g.set, Now(b)});
        Put(b, last.colours);
        Say(done);
    }

    // The colours to choose from on the Preset row: the character's own buttons as the game has them, then those saved
    std::vector<std::string> Sources() {
        std::vector<std::string> list;
        for (int n = 0; n < Sets(g.character); n++) {
            list.push_back(std::string("Game's ") + TheDescription().sets[static_cast<size_t>(n)]);
        }
        list.insert(list.end(), g.presets.begin(), g.presets.end());
        return list;
    }
    void StepPreset(const Board &b, int by) {
        const std::vector<std::string> list = Sources();
        const int count = static_cast<int>(list.size()) + 1;
        if (!g.preset) {
            g.beforePreset = Now(b);
            Remember(b);
        }
        g.preset = ((g.preset + by) % count + count) % count;
        Settle();
        Set out = g.beforePreset;
        if (g.preset > Sets(g.character)) {
            if (!ReadPreset(g.character, list[static_cast<size_t>(g.preset) - 1], out)) {
                Say("CANNOT READ IT");
            }
        } else if (g.preset) {
            out = GameSet(b, g.character, g.preset - 1);
        }
        Put(b, out);
        if (!g.preset && !g.undo.empty()) {
            g.undo.pop_back(); // (back to what it was: nothing done)
        }
    }

    // A scheme of its own: each thing's shades sent to another hue together, and the same colours in the other palettes to
    // the same ones. What is white or grey stays so
    void Randomise(const Board &b) {
        static std::mt19937 random{std::random_device{}()};
        const auto between = [&](float low, float high) { return std::uniform_real_distribution<float>(low, high)(random); };
        Remember(b);
        Settle();
        const Set game = GameSet(b, g.character, g.set);
        struct Thing {
            float turn, saturation, brightness;
        };
        std::map<uint16_t, Thing> known; // (by the game's colour)
        Set out = Now(b);
        for (const Description::Part &part : Parts()) {
            const std::array<int, kInRow> ramp = Ramps(b, part.row);
            Thing thing{};
            for (int n = 1; n < kInRow; n++) {
                const size_t e = static_cast<size_t>(part.row * kInRow + n), at = static_cast<size_t>(n);
                const Hsv own = ToHsv(game[e]);
                if (n == 1 || ramp[at] != ramp[at - 1]) {
                    const auto same = known.find(game[e]);
                    thing = same != known.end() ? same->second : Thing{between(0, 360), between(0.6f, 1.25f), between(0.8f, 1.2f)};
                }
                known.emplace(game[e], thing);
                if (!g.locked[e]) {
                    out[e] = ToWord({own.h + thing.turn, std::min(own.s * thing.saturation, 1.0f), std::min(own.v * thing.brightness, 1.0f)});
                }
            }
        }
        Put(b, out);
        Say("RANDOM COLOURS: B PUTS THE LAST ONES BACK");
    }
    void PutBackGames(const Board &b, const Entries &which) {
        Remember(b);
        Settle();
        const Set game = GameSet(b, g.character, g.set);
        Set out = Now(b);
        for (size_t e = 0; e < out.size(); e++) {
            out[e] = which[e] ? game[e] : out[e];
        }
        Put(b, out);
    }
    void WriteFile(const Board &b) {
        if (g.unsaved < 0) {
            return;
        }
        g.unsaved = -1;
        if (!Save(b, g.character)) {
            Say("NOT SAVED: CANNOT WRITE TO THE PALETTES FOLDER");
        }
    }
} // namespace

bool On() {
    return g.on;
}
void Begin(const Board &b, int character) {
    if (g.on && character == g.character) {
        return;
    }
    if (g.on) {
        WriteFile(b);
    }
    // (what is kept from one character to the next: where the panel is, and the colour copied)
    State next;
    if (g.on) {
        next.page = g.page;
        std::copy(std::begin(g.row), std::end(g.row), next.row);
        next.scope = g.scope;
        next.copied = g.copied;
        next.set = std::min(g.set, Sets(character) - 1);
    }
    next.on = true;
    next.character = character;
    next.presets = Presets(character);
    if (TheDescription().parts) {
        next.parts = TheDescription().parts(b, character);
    }
    g = std::move(next);
}
void End(const Board &b) {
    if (g.on) {
        WriteFile(b);
        g = State();
        Preview(nullptr);
    }
}

Page ShownPage() {
    return static_cast<Page>(g.page);
}
void NextPage() {
    g.page = (g.page + 1) % kPages;
    g.preset = 0;
}
int Row() {
    return g.row[g.page];
}
void Down(int by) {
    constexpr int kCounts[kPages] = {kFighterRows, kColourRows, kSetRows, 1};
    g.row[g.page] = (g.row[g.page] + by + kCounts[g.page]) % kCounts[g.page];
    g.deleteFor = 0;
}
void StepButton(const Board &b, int by) {
    const int count = Sets(g.character);
    SetButton(b, (g.set + by + count) % count);
}

void Across(const Board &b, int by, bool again) {
    if (g.page == kColours) {
        const int row = g.row[kColours];
        switch (row) {
        case kPart: TakePart(b, (g.part + by + static_cast<int>(Parts().size())) % static_cast<int>(Parts().size()), true); break;
        case kColour:
            g.colour = (g.colour - 1 + by + kInRow - 1) % (kInRow - 1) + 1;
            Took(b);
            break;
        case kScope:
            g.scope = (g.scope + by + kScopes) % kScopes;
            Took(b);
            break;
        case kLock:
            if (!again) {
                Act(b);
            }
            break;
        case kPutBack: break;
        default: Slide(b, row, by); break;
        }
    } else if (g.page == kSet && g.row[kSet] == kPreset) {
        StepPreset(b, by);
    }
}

bool Act(const Board &b) {
    if (g.page == kColours) {
        const Entries reach = Reach(b, g.scope);
        if (g.row[kColours] == kLock) {
            g.locked = g.locked[At()] ? g.locked & ~reach : g.locked | reach;
            Settle();
            return true;
        }
        if (g.row[kColours] == kPutBack) {
            PutBackGames(b, reach & ~g.locked);
            return true;
        }
        return false;
    }
    const int asked = g.deleteFor;
    g.deleteFor = 0;
    switch (g.row[kSet]) {
    case kPreset: break;
    case kSavePreset: {
        std::string name;
        const bool saved = SavePreset(b, g.character, g.set, name);
        g.presets = Presets(g.character);
        Say(saved ? "SAVED AS PRESET: " + name : "NOT SAVED");
        break;
    }
    case kDeletePreset: {
        const int which = g.preset - Sets(g.character) - 1;
        if (which < 0) {
            Say("CHOOSE A SAVED PRESET ON THE PRESET ROW FIRST");
        } else if (!asked) {
            g.deleteFor = kAskFor;
            Say("DELETE " + g.presets[static_cast<size_t>(which)] + "? A AGAIN");
        } else {
            const std::string name = g.presets[static_cast<size_t>(which)];
            Say(RemovePreset(g.character, name) ? "DELETED: " + name : "NOT DELETED");
            g.presets = Presets(g.character);
            g.preset = 0; // (its colours stay on the character)
        }
        break;
    }
    case kRandom: Randomise(b); break;
    case kUndo: Undo(b); break;
    case kRedo: Swap(b, g.redo, g.undo, "NOTHING TO REDO", "DONE AGAIN"); break;
    case kCopy:
        g.copied = Now(b)[At()];
        Say("COPIED " + Text(static_cast<uint16_t>(g.copied)));
        break;
    case kPaste:
        if (g.copied < 0) {
            Say("COPY A COLOUR FIRST");
        } else if (g.locked[At()]) {
            Say("LOCKED: UNLOCK IT TO CHANGE IT");
        } else {
            Remember(b);
            g.change = Change();
            g.change.from = Now(b);
            g.change.first = ToHsv(g.change.from[At()]);
            g.change.now = ToHsv(static_cast<uint16_t>(g.copied));
            MakeChange(b);
            Settle();
        }
        break;
    case kResetSet:
        PutBackGames(b, Entries().set());
        Say("THE GAME'S COLOURS: B UNDOES IT");
        break;
    case kPicture: g.picture = true; break;
    default: break;
    }
    if (g.row[kSet] != kPreset && g.row[kSet] != kSavePreset && g.row[kSet] != kPicture && g.row[kSet] != kDeletePreset) {
        g.preset = 0;
    }
    return true;
}
void Undo(const Board &b) {
    Swap(b, g.undo, g.redo, "NOTHING TO UNDO", "UNDONE");
}
void Compare(bool on) {
    g.compare = on;
}

int Chosen() {
    return static_cast<int>(At());
}
void Choose(const Board &b, int entry) {
    for (size_t n = 0; n < Parts().size(); n++) {
        if (Parts()[n].row == entry / kInRow) {
            g.colour = entry % kInRow;
            TakePart(b, static_cast<int>(n), false);
        }
    }
}
bool Point(const Board &b, int entry) {
    const bool own = entry % kInRow &&
                     std::any_of(Parts().begin(), Parts().end(), [&](const Description::Part &p) { return p.row == entry / kInRow; });
    if (own && entry != Chosen()) {
        Choose(b, entry);
    }
    return own;
}

int WantedAnimation() {
    return std::exchange(g.wanted, -3);
}
std::string Said() {
    return std::exchange(g.said, std::string());
}
bool WantsPicture() {
    return std::exchange(g.picture, false);
}

void Frame(const Board &b) {
    if (g.unsaved >= 0 && ++g.unsaved > kSaveAfter) {
        WriteFile(b);
    }
    g.deleteFor = std::max(g.deleteFor - 1, 0);
    g.shown = g.compare ? GameSet(b, g.character, g.set) : Now(b);
    if (g.blink > 0) {
        // (what a change would reach, seen on the character)
        if (!g.compare && g.page == kColours && g.blink / kBlinkEvery % 2) {
            const Entries reach = Changed(b);
            for (size_t e = 0; e < g.shown.size(); e++) {
                if (reach[e]) {
                    const uint16_t c = g.shown[e];
                    g.shown[e] = 2 * Level(c, 0) + 3 * Level(c, 1) + Level(c, 2) > 90 ? Word(0, 0, 0) : Word(31, 31, 31);
                }
            }
        }
        g.blink--;
    }
    Preview(&g.shown, g.character);
}

void Fill(const Board &b, model::Panel &p, std::vector<model::Panel::Row> viewer) {
    p.tabs = {"Fighter", "Colours", "Set"};
    p.tab = g.page;
    p.chosen = g.row[g.page];
    const Set &now = Now(b);
    const Set game = GameSet(b, g.character, g.set);
    const std::string button = TheDescription().sets[static_cast<size_t>(g.set)];
    const Entries reach = Reach(b, g.scope);
    if (g.page == kFighter) {
        p.rows = std::move(viewer);
        p.rows[kButton] = {button.size() == 1 ? "Button" : "Colours", button, false, false, g.set != 0};
        return;
    }
    if (g.page == kSet) {
        const std::vector<std::string> list = Sources();
        p.rows.resize(kSetRows);
        p.rows[kPreset] = {"Preset", g.preset ? list[static_cast<size_t>(g.preset) - 1] : "-", false, false, g.preset != 0};
        p.rows[kSavePreset] = {"Save as a preset", ""};
        p.rows[kDeletePreset] = {"Delete preset", "", g.preset <= Sets(g.character)};
        p.rows[kRandom] = {"Random colours", "", false, true};
        p.rows[kUndo] = {"Undo", "", g.undo.empty()};
        p.rows[kRedo] = {"Redo", "", g.redo.empty()};
        p.rows[kCopy] = {"Copy the colour", "", false, true};
        p.rows[kPaste] = {"Paste the colour", "", g.copied < 0};
        p.rows[kResetSet] = {(button.size() == 1 ? "Reset button " : "Reset ") + button, "", now == game, true};
        p.rows[kPicture] = {"Save picture", ""};
        p.rows[kCopy].chip = Shown(now[At()]);
        p.rows[kPaste].chip = g.copied >= 0 ? Shown(static_cast<uint16_t>(g.copied)) : 0;
        return;
    }
    const uint16_t colour = now[At()];
    const Description::Part &part = Parts()[static_cast<size_t>(g.part)];
    const bool sliding = g.change.on && !g.change.levels;
    const Hsv hsv = sliding ? g.change.now : ToHsv(colour);
    p.rows.resize(kColourRows);
    p.rows[kPart] = {"Part", std::string(g.part == 0 ? "Body" : part.animation == -2 ? "In play" : "Effect") + "  " + std::to_string(g.part + 1) + "/" +
                                 std::to_string(Parts().size())};
    p.rows[kColour] = {"Colour", std::to_string(g.colour) + "/15"};
    p.rows[kScope] = {"Change", kScopeNames[g.scope]};
    const auto percent = [](float v) { return std::to_string(static_cast<int>(v * 100 + 0.5f)); };
    p.rows[kHue] = {"Hue", std::to_string(static_cast<int>(hsv.h + 0.5f) % 360), false, true};
    p.rows[kSaturation] = {"Saturation", percent(hsv.s)};
    p.rows[kBrightness] = {"Brightness", percent(hsv.v)};
    p.rows[kRed] = {"Red", std::to_string(Level(colour, 0))};
    p.rows[kGreen] = {"Green", std::to_string(Level(colour, 1))};
    p.rows[kBlue] = {"Blue", std::to_string(Level(colour, 2))};
    // (each slider's bar: the colour as it would be all the way along)
    constexpr int kCells = 24;
    for (int cell = 0; cell < kCells; cell++) {
        const float along = static_cast<float>(cell) / (kCells - 1);
        const int level = static_cast<int>(along * 31 + 0.5f);
        p.rows[kHue].bar.push_back(Shown(ToWord({along * 359, std::max(hsv.s, 0.6f), std::max(hsv.v, 0.7f)})));
        p.rows[kSaturation].bar.push_back(Shown(ToWord({hsv.h, along, std::max(hsv.v, 0.3f)})));
        p.rows[kBrightness].bar.push_back(Shown(ToWord({hsv.h, hsv.s, along})));
        p.rows[kRed].bar.push_back(Shown(Word(level, Level(colour, 1), Level(colour, 2))));
        p.rows[kGreen].bar.push_back(Shown(Word(Level(colour, 0), level, Level(colour, 2))));
        p.rows[kBlue].bar.push_back(Shown(Word(Level(colour, 0), Level(colour, 1), level)));
    }
    p.rows[kHue].at = hsv.h / 360;
    p.rows[kSaturation].at = hsv.s;
    p.rows[kBrightness].at = hsv.v;
    for (int n = 0; n < 3; n++) {
        p.rows[static_cast<size_t>(kRed + n)].at = static_cast<float>(Level(colour, n)) / 31;
    }
    p.rows[kLock] = {"Locked", g.locked[At()] ? "Yes" : "No", false, true, g.locked[At()]};
    p.rows[kPutBack] = {"Game's colour back", "", ((reach & ~g.locked).none())};
    // The part's colours, and the one chosen beside the game's
    p.swatchesAfter = kColour;
    for (int n = 1; n < kInRow; n++) {
        const size_t e = static_cast<size_t>(PartRow() * kInRow + n);
        p.swatches.push_back({Shown(now[e]), reach[e], g.locked[e]});
    }
    p.swatch = g.colour - 1;
    p.was = Shown(game[At()]);
    p.now = Shown(colour);
    p.colour = Text(colour);
}

} // namespace neogecomp::colour_editor
