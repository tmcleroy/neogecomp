// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// The shoot-'em-ups' shared features (runtime/shmup.h). All per-board state lives in Board::featureWords so save states,
// rewind, run-ahead and online rollback restore it exactly.
#include "shmup.h"

#include "hit_boxes.h"

#include <string>
#include <vector>

namespace neogecomp::shmup {

namespace {
    Facts g_facts;

    enum Feature { kFreePlay, kStartStage, kToBoss, kInvincible, kInfShips, kInfBombs, kMaxPower, kFeatures };
    int g_at[kFeatures];
    int Value(const std::vector<int> &values, Feature f) {
        const int at = g_at[f];
        return at >= 0 && static_cast<size_t>(at) < values.size() ? values[static_cast<size_t>(at)] : -1;
    }

    // Stored in Board::featureWords (saved and restored with every save state / rewind / rollback)
    enum Kept {
        kTargetStagePlus, // Start at stage choice (stage + 1), or 0 for Off
        kUnseenActive,    // 1 while running unseen for Begin at the stage
        kBossSkipActive,  // 1 while running unseen through a stage to reach its boss
        kLastStagePlus,   // last stage seen + 1 (so Straight to the boss runs once per stage entry)
        kProtected,       // 1 while invincible (cheat on or running unseen to boss)
        kWords
    };
    static_assert(kWords <= 64, "Board::featureWords holds 64");

    bool g_pendingBegin = false;

    void OnStart(Board &b) {
        if (g_facts.start) {
            g_facts.start(b);
        }
        b.featureWords[kUnseenActive] = (g_pendingBegin && g_facts.unseenTo) ? 1u : 0u;
        b.featureWords[kBossSkipActive] = 0;
        b.featureWords[kLastStagePlus] = 0;
        g_pendingBegin = false;
    }

    int OnUnseen(Board &b, const std::vector<int> &values) {
        const bool toBoss = g_facts.bossOn && Value(values, kToBoss) > 0;
        if (b.featureWords[kUnseenActive] && g_facts.unseenTo) {
            const int chosen = Value(values, kStartStage);
            const int target = chosen > 0 ? chosen - 1 : 0;
            b.featureWords[kTargetStagePlus] = static_cast<uint32_t>(target + 1);
            b.featureWords[kProtected] = toBoss ? 1u : 0u;
            const int bits = g_facts.unseenTo(b, target, toBoss);
            if (bits < 0) {
                b.featureWords[kUnseenActive] = 0;
                if (g_facts.stage) {
                    const int s = g_facts.stage(b);
                    if (s >= 0) {
                        b.featureWords[kLastStagePlus] = static_cast<uint32_t>(s + 1);
                    }
                }
                return -1;
            }
            return bits;
        }
        // Straight to the boss during normal play: once a stage begins, fast-forward unseen & invincible until bossOn()
        if (toBoss && g_facts.inStage && g_facts.stage) {
            const bool inStage = g_facts.inStage(b);
            const int curStage = inStage ? g_facts.stage(b) : -1;
            if (!inStage) {
                b.featureWords[kBossSkipActive] = 0;
                b.featureWords[kLastStagePlus] = 0;
                return -1;
            }
            const uint32_t stageKey = static_cast<uint32_t>(curStage + 1);
            if (b.featureWords[kLastStagePlus] != stageKey) {
                b.featureWords[kLastStagePlus] = stageKey;
                if (!g_facts.bossOn(b)) {
                    b.featureWords[kBossSkipActive] = 1;
                }
            }
            if (b.featureWords[kBossSkipActive]) {
                if (g_facts.bossOn(b)) {
                    b.featureWords[kBossSkipActive] = 0;
                    return -1;
                }
                b.featureWords[kProtected] = 1;
                return 0;
            }
        }
        return -1;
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

        const bool skippingToBoss =
            (b.featureWords[kUnseenActive] && g_facts.bossOn && Value(values, kToBoss) > 0) || b.featureWords[kBossSkipActive] != 0;
        const bool inv = skippingToBoss || Value(values, kInvincible) > 0;
        b.featureWords[kProtected] = inv ? 1u : 0u;

        if (g_facts.invincible) {
            g_facts.invincible(b, inv);
        }
        if ((skippingToBoss || Value(values, kInfShips) > 0) && g_facts.infiniteShips) {
            g_facts.infiniteShips(b);
        }
        if (Value(values, kInfBombs) > 0 && g_facts.infiniteBombs) {
            g_facts.infiniteBombs(b);
        }
        if (Value(values, kMaxPower) > 0 && g_facts.maxPower) {
            g_facts.maxPower(b);
        }
    }

    void OnBeginNow() {
        g_pendingBegin = true;
    }
} // namespace

int TargetStage(const Board &b) {
    return b.featureWords[kTargetStagePlus] == 0 ? -1 : static_cast<int>(b.featureWords[kTargetStagePlus]) - 1;
}

bool Protected(const Board &b) {
    return b.featureWords[kProtected] != 0;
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
            {"start_stage", kTrainingPage, "Start at stage",
             "A new game starts at the beginning of the stage chosen (Off: as the board). Use Begin at the stage above to "
             "jump straight there now.",
             recomp::kFeatureOwn, std::move(choices)});
    }
    if (facts.bossOn) {
        add(kToBoss,
            {"straight_to_boss", kTrainingPage, "Straight to the boss",
             "Runs the stage unseen with your ship out of harm and hands over control right as the stage's boss arrives.",
             0, {}});
    }
    if (facts.boxes && facts.boxKinds) {
        const std::vector<recomp::FeatureInfo> boxFeatures = hitboxes::Features(facts.boxKinds);
        game.features.insert(game.features.end(), boxFeatures.begin(), boxFeatures.end());
        game.hitBoxes = facts.boxes;
    }
    if (facts.invincible) {
        add(kInvincible, {"invincible", "Cheats", "Invincibility", "Your ship cannot be hit.", 0, {}});
    }
    if (facts.infiniteShips) {
        add(kInfShips,
            {"infinite_ships", "Cheats", "Infinite ships", "A ship lost is not counted: the game never ends for want of one.", 0, {}});
    }
    if (facts.infiniteBombs) {
        add(kInfBombs, {"infinite_bombs", "Cheats", "Infinite bombs", "Bombs are refilled as they are used.", 0, {}});
    }
    if (facts.maxPower) {
        add(kMaxPower, {"max_power", "Cheats", "Max power", "Shot power stays at maximum.", 0, {}});
    }

    game.start = OnStart;
    game.beforeFrame = OnBeforeFrame;
    if (facts.unseenTo || facts.bossOn) {
        game.unseen = OnUnseen;
        if (facts.unseenTo && !facts.stages.empty()) {
            game.beginNow = OnBeginNow;
        }
    }
    if (facts.stage) {
        game.stage = facts.stage;
    }
    return game;
}

} // namespace neogecomp::shmup
