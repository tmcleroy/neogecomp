// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
//
// The player's own colours (runtime/colours.h) on made-up ones: a palette the game fades or flashes is faded or flashed in the
// player's colours, another palette is left alone, and what is saved is read back as it was. No game data. Built only when asked
// for (ninja colours-test); CI runs it.
#include "../runtime/colours.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>

namespace {

using namespace neogecomp;

int failed = 0;
void Expect(bool ok, const std::string &what) {
    printf("%s: %s\n", ok ? "ok" : "FAIL", what.c_str());
    failed += !ok;
}

// Every colour part of the way (of 32) to white or to black, rounded down as a game's own steps are
void Fade(const uint16_t from[16], int part, bool white, uint16_t to[16]) {
    for (int n = 0; n < 16; n++) {
        int v[3];
        for (int c = 0; c < 3; c++) {
            const int level = colours::Level(from[n], c);
            v[c] = white ? level + (31 - level) * part / 32 : level * (32 - part) / 32;
        }
        to[n] = colours::Word(v[0], v[1], v[2]);
    }
}
int Furthest(const uint16_t a[16], const uint16_t b[16]) {
    int most = 0;
    for (int n = 1; n < 16; n++) {
        for (int c = 0; c < 3; c++) {
            most = std::max(most, std::abs(colours::Level(a[n], c) - colours::Level(b[n], c)));
        }
    }
    return most;
}

} // namespace

int main() {
    uint16_t game[16], own[16], other[16], now[16], out[16], wanted[16];
    for (int n = 0; n < 16; n++) {
        game[n] = colours::Word(31 - n, (n * 7) % 32, 2 * n);
        own[n] = colours::Word(n, 31 - 2 * n, (n * 5) % 32);
        other[n] = colours::Word((n * 13 + 5) % 32, (n * 19 + 3) % 32, 31 - (n * 11) % 32);
    }
    Expect(NeoVideo::Repaint(game, own, game, out) && Furthest(out, own) == 0, "the game's palette shown in the player's colours");
    Expect(!NeoVideo::Repaint(game, own, other, out), "another palette left alone");
    for (const bool white : {false, true}) {
        int worst = 0;
        bool all = true;
        for (int part = 0; part <= 32; part++) {
            Fade(game, part, white, now);
            Fade(own, part, white, wanted);
            all = all && NeoVideo::Repaint(game, own, now, out);
            worst = std::max(worst, Furthest(out, wanted));
        }
        Expect(all && worst <= 2, std::string("a fade to ") + (white ? "white" : "black") + ", within 2 levels of 32 at every step (" + std::to_string(worst) + ")");
    }
    std::copy_n(game, 16, now);
    now[5] = colours::Word(31, 0, 31);
    std::copy_n(own, 16, wanted);
    wanted[5] = now[5];
    Expect(NeoVideo::Repaint(game, own, now, out) && Furthest(out, wanted) == 0, "one colour that glows by itself leaves the rest the player's");
    std::fill_n(now, 16, colours::Word(31, 0, 0));
    Expect(NeoVideo::Repaint(game, own, now, out) && Furthest(out, now) == 0, "a flash of one colour is that colour");

    // The files, for a made-up character of two sets
    const auto folder = std::filesystem::temp_directory_path() / "neogecomp-colours-test";
    std::filesystem::remove_all(folder);
    std::filesystem::create_directories(folder);
    SetSavesDir(folder.string());
    const auto b = std::make_unique<Board>();
    b->program.assign(0x1000, 0);
    for (size_t n = 0; n < b->program.size(); n++) {
        b->program[n] = static_cast<uint8_t>(n * 37 >> 3) & 0x7F;
    }
    colours::Description d;
    d.sets = {"A", "B"};
    d.palette = [](const Board &board, int, int set, int row, uint16_t out[]) { return colours::InProgram(board, static_cast<uint32_t>(0x200 * set + 32 * row), out); };
    Game none;
    colours::Register(d, {"Mr. Test."}, none);
    colours::Set mine = colours::GameSet(*b, 0, 1);
    for (size_t n = 1; n < 256; n += 3) {
        mine[n] = n % 16 ? colours::Word(static_cast<int>(n) % 32, 7, 30) : mine[n];
    }
    colours::Change(*b, 0, 1, mine);
    const auto file = folder / "palettes" / "Mr. Test.txt";
    Expect(colours::Save(*b, 0) && std::filesystem::exists(file), "the character's file is written");
    colours::Reload();
    Expect(colours::OwnSet(*b, 0, 1) == mine, "and read back the same");
    Expect(colours::OwnSet(*b, 0, 0) == colours::GameSet(*b, 0, 0), "a set not changed is the game's");
    std::string name;
    colours::Set preset{};
    Expect(colours::SavePreset(*b, 0, 1, name) && name == "Mine 1" && colours::ReadPreset(0, name, preset) &&
               std::equal(mine.begin() + 1, mine.begin() + 16, preset.begin() + 1, [](uint16_t x, uint16_t y) { return colours::Text(x) == colours::Text(y); }),
           "a preset saved and read");
    colours::Change(*b, 0, 1, colours::GameSet(*b, 0, 1));
    Expect(colours::Save(*b, 0) && !std::filesystem::exists(file), "the file goes with the last change");
    std::ofstream(file) << "junk\n[Z]\n#FFF\n[A]\n- #FFF #123456 what # a remark\n-\n[B\n[]\n";
    colours::Reload();
    Expect(colours::OwnSet(*b, 0, 0)[1] == colours::Word(31, 31, 31), "a file made by hand, mistakes and all");
    std::filesystem::remove(file);

    // Two characters told by the palettes on the board, two of a team loaded at once on each side
    auto &board = b->video.s.palette[b->video.s.paletteBank];
    const auto load = [&](int palette, int character, int set) {
        const colours::Set from = colours::GameSet(*b, character, set);
        std::copy_n(from.begin(), 32, &board[palette * 16]);
    };
    const auto shown = [&](int palette) {
        NeoVideo::Recolour &r = b->video.recolour;
        r.ready(r.of, r);
        return std::any_of(r.palettes.begin(), r.palettes.end(), [&](const auto &p) { return p.palette == palette; });
    };
    colours::Description team;
    team.sets = {"A", "B"};
    team.palette = [](const Board &from, int character, int set, int row, uint16_t out[]) {
        return colours::InProgram(from, static_cast<uint32_t>(0x480 * character + 0x200 * set + 32 * row), out);
    };
    team.firstPalette[0] = 0x10;
    team.firstPalette[1] = 0x40;
    team.places = 2;
    team.placeSize = 0x10;
    team.rows = 3;
    colours::Register(team, {"One", "Two"}, none);
    colours::Reload();
    colours::Attach(*b);
    load(0x10, 0, 0);
    load(0x20, 1, 1);
    load(0x40, 1, 0);
    load(0x50, 0, 1);
    colours::Set two = colours::GameSet(*b, 1, 1);
    two[1] = two[1] ^ 0x0F0F;
    colours::Change(*b, 1, 1, two);
    Expect(shown(0x20) && !shown(0x10) && !shown(0x40) && !shown(0x50), "a team's fighter known by its palettes");
    load(0x20, 0, 0);
    load(0x40, 1, 1);
    Expect(!shown(0x20) && shown(0x40), "and again on the other side");

    // Every character's on the board all the time: the one drawn, in the set drawn
    colours::Description all;
    all.sets = {"A", "B"};
    all.palette = team.palette;
    all.boardPalette = [](int character, int set, int row) { return static_cast<uint8_t>(row ? 0x70 : 0x60 + 2 * character + set); };
    all.rows = 3;
    colours::Register(all, {"One", "Two"}, none);
    colours::Reload();
    for (int n = 0; n < 4; n++) {
        load(0x60 + n, n / 2, n % 2);
    }
    const auto draw = [&](int palette) {
        auto &vram = b->video.s.vram;
        for (size_t tile = 0; tile < 8; tile++) {
            vram[64 + 2 * tile + 1] = static_cast<uint16_t>(palette << 8);
        }
        vram[0x8201] = 8;
        vram[0x8401] = 100 << 7;
        shown(0);
    };
    colours::Set one = colours::GameSet(*b, 0, 1);
    one[1] = one[1] ^ 0x0F0F;
    one[17] = one[17] ^ 0x0F0F;
    colours::Change(*b, 0, 1, one);
    draw(0x61);
    Expect(shown(0x61) && !shown(0x60) && shown(0x70) && colours::EntryOf(0x61 * 16 + 5) == 5 && colours::EntryOf(0x70 * 16 + 5) == 21,
           "a palette two sets share is as the set drawn has it");
    b->frame++;
    draw(0x62);
    Expect(shown(0x61) && !shown(0x70) && colours::EntryOf(0x61 * 16) == -1, "and the game's own once another is drawn");

    // A darker stage's copy of them, 10 on: the player's colours as much darker
    all.darkPalette = [](const Board &, int character, int set, int row, uint16_t out[]) {
        if (row) {
            return uint8_t{0};
        }
        for (int n = 0; n < 16; n++) {
            out[n] = colours::Word(4, 5, 6);
        }
        return static_cast<uint8_t>(0x90 + 2 * character + set);
    };
    colours::Register(all, {"One", "Two"}, none);
    colours::Reload();
    one = colours::GameSet(*b, 0, 1);
    colours::Change(*b, 0, 1, one);
    one[1] = colours::Word(31, 0, 0);
    colours::Change(*b, 0, 1, one);
    b->frame++;
    draw(0x91);
    const auto &made = b->video.recolour.palettes;
    const auto dark = std::find_if(made.begin(), made.end(), [](const auto &p) { return p.palette == 0x91; });
    Expect(dark != made.end() && dark->game[2] == colours::Word(4, 5, 6) && dark->own[2] == dark->game[2] && dark->own[1] != dark->game[1] &&
               colours::EntryOf(0x91 * 16 + 5, b.get()) == 5,
           "a darker stage's copy has the player's colours too");
    std::filesystem::remove_all(folder);
    return failed ? 1 : 0;
}
