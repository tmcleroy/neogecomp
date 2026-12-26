// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
#include "colours.h"

#include <algorithm>
#include <bit>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <sstream>

namespace neogecomp::colours {

namespace {
    Description g_d;
    std::vector<std::string> g_names;
    size_t g_at = 0; // (the feature's place)
    bool g_on = true;
    const Set *g_preview = nullptr;
    int g_previewOf = -1; // (its character)
    // What the player has, by character and set, once read; `read`: the character's file was looked for
    struct Character {
        bool read = false;
        std::map<int, Set> sets;
    };
    std::map<int, Character> g_own;

    // A UTF-8 name as a path (a folder with an accent, on Windows)
    std::filesystem::path PathOf(const std::string &text) {
        return std::filesystem::path(std::u8string(text.begin(), text.end()));
    }
    std::string NameOf(int character) {
        std::string name = character >= 0 && character < static_cast<int>(g_names.size()) ? g_names[static_cast<size_t>(character)] : "";
        while (!name.empty() && (name.back() == '.' || name.back() == ' ')) {
            name.pop_back(); // (Windows will not have them at the end)
        }
        return name;
    }
    std::string PresetFolder(int character) {
        return Folder() + "presets/" + NameOf(character) + "/";
    }

    // The lines of a set in a file: up to the last palette that is the characters'
    int Lines() {
        return std::bit_width(g_d.rows);
    }

    uint64_t RowsOf(int side) {
        return side ? g_d.rows & ~g_d.notSecond : g_d.rows;
    }

    int Digit(char c) {
        return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
    }
    // "#RRGGBB" or "#RGB" to the nearest of the board's 32 levels each
    std::optional<uint16_t> Parse(const std::string &word) {
        if ((word.size() != 7 && word.size() != 4) || word[0] != '#') {
            return std::nullopt;
        }
        int v[3];
        for (size_t part = 0; part < 3; part++) {
            const bool two = word.size() == 7;
            const int high = Digit(word[two ? 1 + 2 * part : 1 + part]), low = two ? Digit(word[2 + 2 * part]) : high;
            if (high < 0 || low < 0) {
                return std::nullopt;
            }
            v[part] = ((high << 4 | low) * 31 + 127) / 255;
        }
        return Word(v[0], v[1], v[2]);
    }
    std::vector<std::string> Words(const std::string &line) {
        std::vector<std::string> list;
        std::istringstream in(line);
        for (std::string word; in >> word;) {
            if (word[0] == '#' && !Parse(word)) {
                break; // (a remark)
            }
            list.push_back(word);
        }
        return list;
    }
    void ReadRow(const std::vector<std::string> &list, Set &set, int row) {
        for (size_t n = 0; n < list.size() && n < kInRow; n++) {
            if (const auto colour = Parse(list[n])) {
                // (one the same as is there, but for the board's finer steps, is left as it is)
                uint16_t &at = set[static_cast<size_t>(row) * kInRow + n];
                at = Text(at) == Text(*colour) ? at : *colour;
            }
        }
    }
    std::string RowText(const Set &set, const Set *game, int row) {
        std::string line;
        bool any = false;
        for (int n = 0; n < kInRow; n++) {
            const size_t at = static_cast<size_t>(row * kInRow + n);
            const bool same = n == 0 || (game && (*game)[at] == set[at]);
            any = any || !same;
            line += (n ? " " : "") + (same ? std::string("-") : Text(set[at]));
        }
        return any ? line : "-";
    }

    Character &Read(const Board &b, int character) {
        Character &c = g_own[character];
        if (c.read) {
            return c;
        }
        c.read = true;
        std::ifstream in(PathOf(Folder() + NameOf(character) + ".txt"));
        int set = -1, row = 0;
        for (std::string line; std::getline(in, line);) {
            const std::vector<std::string> list = Words(line);
            if (list.empty()) {
                continue;
            }
            if (list[0][0] == '[') {
                const size_t from = line.find('[') + 1;
                const std::string name = line.substr(from, line.find(']') - from); // (one may have a space in it)
                set = -1;
                row = 0;
                for (int n = 0; n < Sets(character); n++) {
                    if (name == g_d.sets[static_cast<size_t>(n)]) {
                        set = n;
                        c.sets[n] = GameSet(b, character, n);
                    }
                }
                if (set < 0) {
                    fprintf(stderr, "custom colours: %s has no set called %s\n", NameOf(character).c_str(), name.c_str());
                }
            } else if (set >= 0 && row < Lines()) {
                ReadRow(list, c.sets[set], row++);
            }
        }
        return c;
    }

    // Where on the board a palette of a side's set is
    size_t BoardPalette(int side, int place, int character, int set, int row) {
        return g_d.boardPalette ? g_d.boardPalette(character, set, row) : static_cast<size_t>(g_d.firstPalette[side] + place * g_d.placeSize + row);
    }

    // --- The check's words (tools/check_colours.sh: NEOGECOMP_REPORT_COLOURS=1) ---
    // Every set shown with its red and blue the other way round, and said as it changes: "colours: SIDE CHARACTER SET FOUND
    // OTHER", the last two the palettes of the set that are on the board as the game's own or a shade of it, and those
    // that are something else there (a bit each; a palette of a single colour is neither)
    bool Reporting() {
        static const bool report = getenv("NEOGECOMP_REPORT_COLOURS") != nullptr;
        return report;
    }
    Set Swapped(Set set) {
        for (uint16_t &c : set) {
            c = Word(Level(c, 2), Level(c, 1), Level(c, 0));
        }
        return set;
    }
    void Report(const Board &b, int side, int character, int set, const Set &game) {
        static std::array<uint64_t, 4> last[2];
        std::array<uint64_t, 4> now{static_cast<uint64_t>(character), static_cast<uint64_t>(set), 0, 0};
        for (int row = 0; row < Lines(); row++) {
            const uint16_t *at = &game[static_cast<size_t>(row) * kInRow];
            if (!(RowsOf(side) >> row & 1) || std::all_of(at + 1, at + kInRow, [&](uint16_t c) { return c == at[1]; })) {
                continue;
            }
            uint16_t out[kInRow];
            const uint16_t *shown = &b.video.s.palette[b.video.s.paletteBank][BoardPalette(side, 0, character, set, row) * kInRow];
            now[NeoVideo::Repaint(at, at, shown, out) ? 2 : 3] |= uint64_t{1} << row;
        }
        if (now != last[side]) {
            last[side] = now;
            printf("colours: %d %d %d %llX %llX\n", side, character, set, static_cast<unsigned long long>(now[2]), static_cast<unsigned long long>(now[3]));
        }
    }

    // --- The set that is on the board, told by its palettes (Description::who) ---
    struct Known {
        int character = -1, set = 0;
    };
    const uint16_t *Shown(const Board &b, int side, int place, int row) {
        return &b.video.s.palette[b.video.s.paletteBank][(g_d.firstPalette[side] + place * g_d.placeSize + row) * kInRow];
    }
    // How many of a set's palettes are there: as they are, and as a shade of it
    struct Likeness {
        int same = 0, shades = 0, all = 0;
    };
    Likeness Like(const Board &b, int side, int place, const Set &game) {
        Likeness l;
        for (int row = 0; row < Lines(); row++) {
            const uint16_t *at = &game[static_cast<size_t>(row) * kInRow];
            if (!(RowsOf(side) >> row & 1) || std::all_of(at + 1, at + kInRow, [&](uint16_t c) { return c == at[1]; })) {
                continue;
            }
            uint16_t out[kInRow];
            const uint16_t *shown = Shown(b, side, place, row);
            l.all++;
            l.same += std::equal(at + 1, at + kInRow, shown + 1);
            l.shades += NeoVideo::Repaint(at, at, shown, out);
        }
        return l;
    }
    // Every set, by its first palette (the body)
    const std::multimap<std::array<uint16_t, kInRow - 1>, Known> &Bodies(const Board &b) {
        static const std::multimap<std::array<uint16_t, kInRow - 1>, Known> bodies = [&] {
            std::multimap<std::array<uint16_t, kInRow - 1>, Known> all;
            for (int character = 0; character < static_cast<int>(g_names.size()); character++) {
                for (int set = 0; set < Sets(character); set++) {
                    uint16_t row[kInRow];
                    if (g_d.palette(b, character, set, std::countr_zero(g_d.rows), row)) {
                        std::array<uint16_t, kInRow - 1> key;
                        std::copy_n(row + 1, key.size(), key.begin());
                        all.insert({key, {character, set}});
                    }
                }
            }
            return all;
        }();
        return bodies;
    }
    bool ByPalettes(const Board &b, int side, int place, int &character, int &set) {
        struct Place {
            Known known;
            int who = -1;
            std::array<uint16_t, kInRow - 1> body{};
        };
        static std::map<int, Place> places;
        Place &p = places[place * 2 + side];
        int who = -1;
        if (!g_d.who || !g_d.who(b, side, place, who)) {
            who = -1;
        }
        std::array<uint16_t, kInRow - 1> body;
        std::copy_n(Shown(b, side, place, std::countr_zero(g_d.rows)) + 1, body.size(), body.begin());
        if (body != p.body || who != p.who || p.known.character < 0) {
            p.body = body;
            p.who = who;
            // (as it is: of several alike, the character it should be, then the one with the most of its others there,
            // then the one it was)
            const auto [from, to] = Bodies(b).equal_range(body);
            int best = -1;
            Known found;
            for (auto at = from; at != to; ++at) {
                const Known &k = at->second;
                const int worth = (k.character == who ? 1000 : 0) + 2 * Like(b, side, place, GameSet(b, k.character, k.set)).same +
                                  (k.character == p.known.character && k.set == p.known.set);
                if (worth > best) {
                    best = worth;
                    found = k;
                }
            }
            if (best >= 0) {
                p.known = found;
            } else if (who >= 0 && who != p.known.character) {
                // (not yet seen as it is: the set of the character's it is a shade of, the most of its palettes)
                p.known = {};
                int most = 0;
                for (int n = 0; n < Sets(who); n++) {
                    const Likeness l = Like(b, side, place, GameSet(b, who, n));
                    if (l.shades > most && 2 * l.shades > l.all) {
                        most = l.shades;
                        p.known = {who, n};
                    }
                }
            } else if (who < 0 && p.known.character >= 0) {
                const Likeness l = Like(b, side, place, GameSet(b, p.known.character, p.known.set));
                if (2 * l.shades < l.all) {
                    p.known = {}; // (something else is there now)
                }
            }
        }
        character = p.known.character;
        set = p.known.set;
        return character >= 0;
    }

    // What of a set is not as the game has it, put in the list
    void Add(NeoVideo::Recolour &r, uint8_t palette, const Set &game, const Set &own, int row) {
        const size_t at = static_cast<size_t>(row) * kInRow;
        if (!std::equal(&game[at] + 1, &game[at] + kInRow, &own[at] + 1)) {
            NeoVideo::Recolour::Palette &p = r.palettes.emplace_back();
            p.palette = palette;
            std::copy_n(&game[at], kInRow, p.game);
            std::copy_n(&own[at], kInRow, p.own);
        }
    }

    // The player's colours on a darker stage: each as far from its own as the game's is from its
    Set Darker(const Set &game, const Set &own, const uint16_t dark[], int row) {
        Set out = game;
        for (int n = 0; n < kInRow; n++) {
            const size_t at = static_cast<size_t>(row * kInRow + n);
            int part[3];
            for (int p = 0; p < 3; p++) {
                const auto level = [&](uint16_t c) { return (c >> (8 - 4 * p) & 15) << 1 | (c >> (14 - p) & 1); };
                part[p] = std::clamp(level(own[at]) + level(dark[n]) - level(game[at]), 0, 31);
            }
            out[at] = own[at] == game[at] ? dark[n] : Word(part[0], part[1], part[2]);
        }
        return out;
    }

    // --- Every character's palettes on the board at once (Description::boardPalette) ---
    // The sets by when their body was last drawn, the latest first (of one picture, the one more to the left)
    struct Drawn {
        Known known;
        uint64_t when = 0;
        int across = 0;
        bool most = false; // (one of the two palettes with the most tiles: a stage may have some in a third's)
    };
    std::vector<Drawn> g_drawn;
    void LookForBodies(const Board &b) {
        struct Seen {
            int tiles = 0, across = 0;
        };
        std::array<Seen, 256> seen{};
        const auto &vram = b.video.s.vram;
        int height = 0, x = 0;
        for (size_t sprite = 1; sprite <= 380; sprite++) {
            const uint16_t place = vram[0x8200 + sprite];
            if (place & 0x40) {
                x = (x + (vram[0x8000 + sprite] >> 8 & 15) + 1) & 0x1FF;
            } else {
                height = place & 0x3F;
                x = vram[0x8400 + sprite] >> 7;
            }
            if (x >= NeoVideo::kWidth && x < 0x1F0) {
                continue;
            }
            for (int tile = 0; tile < std::min(height, 32); tile++) {
                Seen &s = seen[vram[sprite * 64 + 2 * static_cast<size_t>(tile) + 1] >> 8];
                s.tiles++;
                s.across += x >= 0x1F0 ? x - 0x200 : x;
            }
        }
        if (g_drawn.empty()) {
            for (int character = 0; character < static_cast<int>(g_names.size()); character++) {
                for (int set = 0; set < Sets(character); set++) {
                    g_drawn.push_back({{character, set}});
                }
            }
        }
        for (Drawn &d : g_drawn) {
            // (a tile or two may be a mark in the same palette)
            const uint8_t body = g_d.boardPalette(d.known.character, d.known.set, 0);
            uint16_t game[kInRow], out[kInRow];
            if (const uint8_t dark = g_d.darkPalette ? g_d.darkPalette(b, d.known.character, d.known.set, 0, game) : 0; dark && seen[dark].tiles > 2) {
                seen[body].tiles += seen[dark].tiles;
                seen[body].across += seen[dark].across;
            }
            // (and in its colours: a game may put one of several characters in the same place)
            if (const Seen &s = seen[body]; s.tiles > 2 && g_d.palette(b, d.known.character, d.known.set, 0, game) &&
                                            NeoVideo::Repaint(game, game, &b.video.s.palette[b.video.s.paletteBank][body * kInRow], out)) {
                d.when = b.frame + 1;
                d.across = s.across / s.tiles;
            }
        }
        int first = 0, second = 0; // (their tiles)
        const auto tiles = [&](const Drawn &d) { return seen[g_d.boardPalette(d.known.character, d.known.set, 0)].tiles; };
        uint8_t firstAt = 0;
        for (int pass = 0; pass < 2; pass++) {
            for (const Drawn &d : g_drawn) {
                const uint8_t at = g_d.boardPalette(d.known.character, d.known.set, 0);
                if (d.when != b.frame + 1) {
                    continue;
                }
                if (pass == 0 && tiles(d) > first) {
                    first = tiles(d);
                    firstAt = at;
                } else if (pass == 1 && at != firstAt) {
                    second = std::max(second, tiles(d));
                }
            }
        }
        for (Drawn &d : g_drawn) {
            d.most = d.when == b.frame + 1 && tiles(d) >= (second ? second : first);
        }
        // (two whose colours are one and the same: the one the player has made some for)
        const auto made = [&](const Known &k) { return Read(b, k.character).sets.contains(k.set); };
        std::stable_sort(g_drawn.begin(), g_drawn.end(), [&](const Drawn &x, const Drawn &y) {
            return x.when != y.when ? x.when > y.when : x.most != y.most ? x.most : x.across != y.across ? x.across < y.across : made(x.known) && !made(y.known);
        });
        // (the editor's own first: a stage may have empty tiles in another's palette)
        if (g_preview) {
            std::stable_partition(g_drawn.begin(), g_drawn.end(), [](const Drawn &d) { return d.known.character == g_previewOf; });
        }
    }
    void ReadyByDrawn(const Board &b, NeoVideo::Recolour &r) {
        LookForBodies(b);
        std::array<bool, 256> had{};
        int nth = 0;
        for (const Drawn &d : g_drawn) {
            const auto [character, set] = d.known;
            Set swapped;
            const Set *own = nullptr;
            if (Reporting()) {
                swapped = GameSet(b, character, set);
                if (nth < 2 && d.when == b.frame + 1) {
                    Report(b, nth, character, set, swapped);
                }
                own = &(swapped = Swapped(swapped));
            } else if (nth == 0 && g_preview) {
                own = g_preview;
            } else if (g_on) {
                const Character &c = Read(b, character);
                const auto at = c.sets.find(set);
                own = at != c.sets.end() ? &at->second : nullptr;
            }
            const Set game = own ? GameSet(b, character, set) : Set{};
            nth++;
            for (int row = 0; row < Lines(); row++) {
                // (one that two sets share is as the set last drawn has it)
                const uint8_t palette = g_d.boardPalette(character, set, row);
                if (palette && !had[palette]) {
                    had[palette] = true;
                    if (own) {
                        Add(r, palette, game, *own, row);
                        uint16_t dark[kInRow];
                        if (const uint8_t at = g_d.darkPalette ? g_d.darkPalette(b, character, set, row, dark) : 0) {
                            Set there = game;
                            std::copy_n(dark, kInRow, &there[static_cast<size_t>(row) * kInRow]);
                            Add(r, at, there, Darker(game, *own, dark, row), row);
                        }
                    }
                }
            }
        }
    }

    void Ready(void *of, NeoVideo::Recolour &r) {
        r.palettes.clear();
        if (!g_on && !g_preview) {
            return;
        }
        const Board &b = *static_cast<const Board *>(of);
        if (g_d.boardPalette) {
            ReadyByDrawn(b, r);
            return;
        }
        for (int which = 0; which < 2 * g_d.places; which++) {
            const int side = which & 1, place = which >> 1;
            int character = 0, set = 0;
            if (g_d.loaded ? !g_d.loaded(b, side, character, set) : !ByPalettes(b, side, place, character, set)) {
                continue;
            }
            const Set *own = nullptr;
            Set swapped;
            if (Reporting()) {
                const Set game = GameSet(b, character, set);
                if (!place) {
                    Report(b, side, character, set, game);
                }
                swapped = Swapped(game);
                own = &swapped;
            } else if (side == 0 && g_preview) {
                own = g_preview;
            } else if (g_on) {
                const Character &c = Read(b, character);
                const auto at = c.sets.find(set);
                own = at != c.sets.end() ? &at->second : nullptr;
            }
            if (!own) {
                continue;
            }
            const Set game = GameSet(b, character, set);
            for (int row = 0; row < Lines(); row++) {
                if (RowsOf(side) >> row & 1) {
                    Add(r, static_cast<uint8_t>(BoardPalette(side, place, character, set, row)), game, *own, row);
                }
            }
        }
    }
} // namespace

const Description &TheDescription() {
    return g_d;
}
bool InProgram(const Board &b, uint32_t at, uint16_t out[kInRow]) {
    if (at + 2 * kInRow > b.program.size()) {
        return false;
    }
    for (uint32_t n = 0; n < kInRow; n++) {
        out[n] = static_cast<uint16_t>(b.program[at + 2 * n] << 8 | b.program[at + 2 * n + 1]);
    }
    return true;
}
int EntryOf(int entry, const Board *b) {
    if (g_d.boardPalette) {
        for (int row = 0; row < Lines() && !g_drawn.empty(); row++) {
            if (const int first = g_d.boardPalette(g_drawn[0].known.character, g_drawn[0].known.set, row) * kInRow; first && entry >= first && entry < first + kInRow) {
                return row * kInRow + entry - first;
            }
            uint16_t dark[kInRow];
            if (const int first = g_d.darkPalette && b ? g_d.darkPalette(*b, g_drawn[0].known.character, g_drawn[0].known.set, row, dark) * kInRow : 0;
                first && entry >= first && entry < first + kInRow) {
                return row * kInRow + entry - first;
            }
        }
        return -1;
    }
    const int own = entry - g_d.firstPalette[0] * kInRow, team = g_d.placeSize * kInRow;
    return g_d.places > 1 && own >= 0 && own < g_d.places * team ? own % team : own;
}
std::string Folder() {
    return (SavesDir().empty() ? std::string(".") : SavesDir()) + "/palettes/";
}
std::string Text(uint16_t colour) {
    char text[8];
    snprintf(text, sizeof text, "#%02X%02X%02X", (Level(colour, 0) * 255 + 15) / 31, (Level(colour, 1) * 255 + 15) / 31, (Level(colour, 2) * 255 + 15) / 31);
    return text;
}

int Sets(int character) {
    const int all = static_cast<int>(g_d.sets.size());
    return g_d.setsOf ? std::clamp(g_d.setsOf(character), 1, all) : all;
}
Set GameSet(const Board &b, int character, int set) {
    Set out{};
    for (int row = 0; row < Lines(); row++) {
        uint16_t *at = &out[static_cast<size_t>(row) * kInRow];
        if (!(g_d.rows >> row & 1) || !g_d.palette(b, character, set, row, at)) {
            std::fill_n(at, kInRow, uint16_t{0});
        }
    }
    return out;
}
const Set &OwnSet(const Board &b, int character, int set) {
    Character &c = Read(b, character);
    const auto at = c.sets.find(set);
    return at != c.sets.end() ? at->second : c.sets[set] = GameSet(b, character, set);
}
void Change(const Board &b, int character, int set, const Set &colours) {
    Read(b, character).sets[set] = colours;
}
void Reload() {
    g_own.clear();
}
void Preview(const Set *colours, int character) {
    g_preview = colours;
    g_previewOf = character;
}

bool Save(const Board &b, int character) {
    const Character &c = Read(b, character);
    std::string text;
    for (const auto &[set, colours] : c.sets) {
        const Set game = GameSet(b, character, set);
        std::string rows;
        bool any = false;
        for (int row = 0; row < Lines(); row++) {
            const std::string line = RowText(colours, &game, row);
            any = any || line != "-";
            rows += line + "\n";
        }
        if (any) {
            text += std::string("\n[") + g_d.sets[static_cast<size_t>(set)] + "]\n" + rows;
        }
    }
    const std::string path = Folder() + NameOf(character) + ".txt";
    std::error_code error;
    if (text.empty()) {
        std::filesystem::remove(PathOf(path), error);
        return !error;
    }
    std::filesystem::create_directories(PathOf(Folder()), error);
    // (written whole beside it first, so that a crash in the middle loses nothing)
    {
        std::ofstream out(PathOf(path + ".new"));
        out << "# " << NameOf(character) << ": colours made in the colour editor. A [name] for each button's set, then a line for each of\n"
            << "# its " << Lines() << " palettes: 16 colours as #RRGGBB or #RGB, or - for the game's own.\n"
            << text;
        out.flush();
        if (!out) {
            return false;
        }
    }
    std::filesystem::rename(PathOf(path + ".new"), PathOf(path), error);
    return !error;
}

std::vector<std::string> Presets(int character) {
    std::vector<std::string> names;
    std::error_code error;
    for (std::filesystem::directory_iterator at(PathOf(PresetFolder(character)), error), end; !error && at != end; at.increment(error)) {
        if (at->path().extension() == ".txt") {
            const std::u8string name = at->path().stem().u8string();
            names.emplace_back(name.begin(), name.end());
        }
    }
    // (Mine 2 before Mine 10)
    std::sort(names.begin(), names.end(), [](const std::string &x, const std::string &y) {
        const auto number = [](const std::string &s) {
            const size_t at = s.find_last_not_of("0123456789") + 1;
            return std::pair{s.substr(0, at), at < s.size() && s.size() - at < 9 ? std::stoi(s.substr(at)) : 0};
        };
        return number(x) < number(y);
    });
    return names;
}
bool SavePreset(const Board &b, int character, int set, std::string &name) {
    std::error_code error;
    std::filesystem::create_directories(PathOf(PresetFolder(character)), error);
    for (int n = 1;; n++) {
        name = "Mine " + std::to_string(n);
        if (!std::filesystem::exists(PathOf(PresetFolder(character) + name + ".txt"), error)) {
            break;
        }
    }
    std::ofstream out(PathOf(PresetFolder(character) + name + ".txt"));
    out << "# " << NameOf(character) << ": a set of colours for any of the character's buttons: " << Lines() << " lines, a palette each.\n";
    for (int row = 0; row < Lines(); row++) {
        out << RowText(OwnSet(b, character, set), nullptr, row) << "\n";
    }
    out.flush();
    return static_cast<bool>(out);
}
bool ReadPreset(int character, const std::string &name, Set &colours) {
    std::ifstream in(PathOf(PresetFolder(character) + name + ".txt"));
    int row = 0;
    for (std::string line; row < Lines() && std::getline(in, line);) {
        const std::vector<std::string> list = Words(line);
        if (!list.empty() && list[0][0] != '[') {
            ReadRow(list, colours, row++);
        }
    }
    return row > 0;
}
bool RemovePreset(int character, const std::string &name) {
    std::error_code error;
    return std::filesystem::remove(PathOf(PresetFolder(character) + name + ".txt"), error);
}

void Attach(Board &b) {
    b.video.recolour.of = &b;
    b.video.recolour.ready = Ready;
}
void BeforeFrame(const std::vector<int> &values) {
    g_on = g_at >= values.size() || values[g_at] == 0;
}
void Register(const Description &description, const std::vector<const char *> &names, Game &game) {
    g_d = description;
    g_names.assign(names.begin(), names.end());
    g_drawn.clear();
    g_at = game.features.size();
    game.features.push_back({kFeature, "Display", "Custom colours",
                             "Characters in the colours you have made for them in the colour editor (Alternative modes). Only the picture "
                             "changes: online you see your colours, and the other player their own.",
                             0, {"On", "Off"}});
}

} // namespace neogecomp::colours
