// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// The arcade sports / 1v1 versus games' shared features (runtime/sports.h). All per-board state lives in
// Board::featureWords so save states, rewind, run-ahead and online rollback restore it exactly.
#include "sports.h"

#include "hit_boxes.h"

#include <string>
#include <vector>

namespace neogecomp::sports {

namespace {
    Facts g_facts;

    enum Feature { kFreePlay, kStartStage, kInfTime, kEndlessSet, kFeatures };
    int g_at[kFeatures];
    int Value(const std::vector<int> &values, Feature f) {
        const int at = g_at[f];
        return at >= 0 && static_cast<size_t>(at) < values.size() ? values[static_cast<size_t>(at)] : -1;
    }

    // Stored in Board::featureWords (saved and restored with every save state / rewind / rollback)
    enum Kept {
        kTargetStagePlus, // Start at court choice (stage + 1), or 0 for Off
        kUnseenActive,    // 1 while running unseen for Begin at the stage
        kWords
    };
    static_assert(kWords <= 64, "Board::featureWords holds 64");

    bool g_pendingBegin = false;

    void OnStart(Board &b) {
        if (g_facts.start) {
            g_facts.start(b);
        }
        b.featureWords[kUnseenActive] = (g_pendingBegin && g_facts.unseenTo) ? 1u : 0u;
        g_pendingBegin = false;
    }

    int OnUnseen(Board &b, const std::vector<int> &values) {
        if (!b.featureWords[kUnseenActive] || !g_facts.unseenTo) {
            return -1;
        }
        const int chosen = Value(values, kStartStage);
        const int target = chosen > 0 ? chosen - 1 : 0;
        b.featureWords[kTargetStagePlus] = static_cast<uint32_t>(target + 1);
        const int bits = g_facts.unseenTo(b, target);
        if (bits < 0) {
            b.featureWords[kUnseenActive] = 0;
            return -1;
        }
        return bits;
    }

    void OnBeforeFrame(Board &b, const std::vector<int> &values) {
        // MVS BIOS free play (DIP 7 clear when On)
        const int fp = Value(values, kFreePlay);
        if (fp <= 0) {
            b.dips &= ~0x40u;
        } else {
            b.dips |= 0x40u;
        }

        if (!b.featureWords[kUnseenActive]) {
            const int chosen = Value(values, kStartStage);
            b.featureWords[kTargetStagePlus] = chosen > 0 ? static_cast<uint32_t>(chosen) : 0u;
        }

        if (g_facts.infiniteTime && Value(values, kInfTime) > 0) {
            g_facts.infiniteTime(b);
        }
        if (g_facts.endlessSet && Value(values, kEndlessSet) > 0) {
            g_facts.endlessSet(b);
        }
    }

    void OnBeginNow() {
        g_pendingBegin = true;
    }
} // namespace

int TargetStage(const Board &b) {
    return b.featureWords[kTargetStagePlus] == 0 ? -1 : static_cast<int>(b.featureWords[kTargetStagePlus]) - 1;
}

Game MakeGame(const Facts &facts) {
    g_facts = facts;
    for (int &a : g_at) {
        a = -1;
    }
    Game game;
    const auto add = [&](Feature slot, recomp::FeatureInfo info) {
        g_at[slot] = static_cast<int>(game.features.size());
        game.features.push_back(std::move(info));
    };

    add(kFreePlay,
        {"free_play", "Game", "Free play",
         "No coins: Start begins a game, and a second player joins with their own Start. The board's own free play, its "
         "BIOS's: the game is as an arcade set to free play.",
         0, {"On", "Off"}});

    if (!facts.stages.empty()) {
        std::vector<std::string> choices = {"Off"};
        choices.insert(choices.end(), facts.stages.begin(), facts.stages.end());
        add(kStartStage,
            {"start_stage", kTrainingPage, facts.stageLabel ? facts.stageLabel : "Start at court",
             "A new game starts on the court chosen (Off: as the board). Use Begin at the stage above to jump straight "
             "there now.",
             recomp::kFeatureOwn, std::move(choices)});
    }
    if (facts.infiniteTime) {
        add(kInfTime,
            {"infinite_time", kTrainingPage, "Infinite time",
             "Holds the match clock still for rally practice (solo or two players).", 0, {}});
    }
    if (facts.endlessSet) {
        add(kEndlessSet,
            {"endless_set", kTrainingPage, "Endless set",
             "Keeps points from ending the set so you can keep rallying and practising shots without interruption.", 0, {}});
    }
    if (facts.boxes && facts.boxKinds) {
        const std::vector<recomp::FeatureInfo> boxFeatures = hitboxes::Features(facts.boxKinds);
        game.features.insert(game.features.end(), boxFeatures.begin(), boxFeatures.end());
        game.hitBoxes = facts.boxes;
    }

    game.start = OnStart;
    game.beforeFrame = OnBeforeFrame;
    if (facts.unseenTo) {
        game.unseen = OnUnseen;
        if (!facts.stages.empty()) {
            game.beginNow = OnBeginNow;
        }
    }
    if (facts.stage) {
        game.stage = facts.stage;
    }
    if (facts.playing) {
        game.playing = facts.playing;
    }
    if (facts.lives) {
        game.lives = facts.lives;
    }
    if (facts.round) {
        game.round = facts.round;
    }
    if (facts.match) {
        game.match = facts.match;
    }
    if (facts.givenToPerson) {
        game.givenToPerson = facts.givenToPerson;
    }
    return game;
}

} // namespace neogecomp::sports
