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
    std::filesystem::remove_all(folder);
    return failed ? 1 : 0;
}
