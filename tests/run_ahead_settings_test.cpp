// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
//
// The Run-ahead row's settings, kept by name since Auto came right after Off (runtime/features.cpp, port/auto_ahead.h):
// a file from before (run_ahead = 0 to 4) reads as it meant, every choice written and read back is itself, an older
// build (which knows only the numbers) reads each as it meant and Auto as Off, and --features' name=N and name=id
// give the choice the old number and the id meant. No game data. Built only when asked for (ninja
// run-ahead-settings-test); CI runs it.
#include "../port/auto_ahead.h"
#include "../recomp-common/settings.h"
#include "../runtime/game.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

namespace {

int failed = 0;

void Expect(bool ok, const std::string &what) {
    printf("%s: %s\n", ok ? "ok" : "FAIL", what.c_str());
    failed += !ok;
}

std::filesystem::path TempFile() {
    return std::filesystem::temp_directory_path() / "neogecomp-run-ahead-settings-test.ini";
}

// (a settings file with these lines under [features], read again)
recomp::Ini File(const std::string &lines) {
    std::ofstream(TempFile()) << "[features]\n" << lines;
    recomp::Ini ini(TempFile());
    ini.load();
    return ini;
}

} // namespace

int main() {
    const std::vector<recomp::FeatureInfo> &all = neogecomp::AllFeatures();
    const size_t at = neogecomp::FeatureIndex(std::string("run_ahead"));
    Expect(at < all.size(), "the run_ahead row is there");
    if (at >= all.size()) {
        return 1;
    }
    const recomp::FeatureInfo &row = all[at];
    Expect(row.choices.size() == 6 && row.choices[1] == "Auto", "Auto right after Off");
    // (an older build: the same row with no ids, by number, with the choices it had)
    recomp::FeatureInfo older = row;
    older.ids.clear();
    older.numbered.clear();
    older.choices = {"Off", "1 frame", "2 frames", "3 frames", "4 frames"};
    const std::vector<recomp::FeatureInfo> olderAll = {older};

    // A file from before the ids: its numbers mean the frames they meant
    for (int number = 0; number <= 4; number++) {
        recomp::Ini ini = File("preset = custom\nrun_ahead = " + std::to_string(number) + "\n");
        const int choice = recomp::FeatureValues(ini, all)[at];
        Expect(choice != neogecomp::kRunAheadAuto && neogecomp::RunAheadFrames(choice) == number,
               "an old run_ahead = " + std::to_string(number) + " reads as " + std::to_string(number) + " frames");
    }
    // Each choice written (as the menu and the launcher write it) and read back: itself, here and in an older build
    for (int choice = 0; choice < static_cast<int>(row.choices.size()); choice++) {
        recomp::Ini ini = File("");
        recomp::SetFeature(ini, all, at, choice);
        ini.save();
        recomp::Ini again(TempFile());
        again.load();
        Expect(recomp::FeatureValues(again, all)[at] == choice, "\"" + row.choices[choice] + "\" written and read back");
        const int frames = choice == neogecomp::kRunAheadAuto ? 0 : neogecomp::RunAheadFrames(choice);
        Expect(recomp::FeatureValues(again, olderAll)[0] == frames,
               "\"" + row.choices[choice] + "\" read by an older build as " + std::to_string(frames) + " frames (run_ahead = \"" +
                   again.get("features", "run_ahead") + "\", run_ahead_id = " + again.get("features", "run_ahead_id") + ")");
    }
    // --features name=N and name=id (port/main.cpp: an id first, else the number as a choice's place)
    auto forced = [&](const std::string &text) {
        const auto id = std::find(row.ids.begin(), row.ids.end(), text);
        return id != row.ids.end() ? static_cast<int>(id - row.ids.begin()) : atoi(text.c_str());
    };
    Expect(forced("0") == 0 && forced("1") == 2 && forced("2") == 3 && forced("auto") == neogecomp::kRunAheadAuto,
           "--features run_ahead=0, 1, 2 and auto: Off, 1 frame, 2 frames, Auto");
    std::filesystem::remove(TempFile());
    printf(failed ? "run-ahead-settings-test: %d FAILED\n" : "run-ahead-settings-test: all ok\n", failed);
    return failed ? 1 : 0;
}
