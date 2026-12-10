// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// The beat-'em-ups' shared features (runtime/beat.h). All per-board state lives in Board::featureWords so save states,
// rewind, run-ahead and online rollback restore it exactly.
#include "beat.h"

#include <cstdio>
#include <fstream>
#include <string>

namespace neogecomp::beat {

namespace {
    Facts g_facts;

    enum Feature { kFreePlay, kStartStage, kInfHealth, kInfLives, kInfTime, kFeatures };
    int g_at[kFeatures];
    int Value(const std::vector<int> &values, Feature f) {
        const int at = g_at[f];
        return at >= 0 && static_cast<size_t>(at) < values.size() ? values[static_cast<size_t>(at)] : -1;
    }

    // Stored in Board::featureWords (saved and restored with every save state / rewind / rollback)
    enum Kept {
        kScoreAttack,     // 1 while a Score attack run is active
        kSeenGame,        // 1 once inGame() has become true in this Score attack run
        kPeakScore,       // highest P1 score seen during this Score attack run
        kBeatBest,        // 1 if this Score attack run has beaten the saved best score
        kTargetStagePlus, // (Start at stage) chosen stage + 1, or 0 for Off / Score attack
        kUnseenActive,    // 1 while running unseen for Begin at the stage or Score attack
        kUnseenTarget,    // target stage for unseen (0-based, or 0xFFFFFFFF for Score attack)
        kWords
    };
    static_assert(kWords <= 64, "Board::featureWords holds 64");

    // Pending mode requested by menu command / beginNow just before the board is made anew
    enum class Pending { None, BeginStage, ScoreAttack };
    Pending g_pending = Pending::None;

    // Best score persisted in SavesDir()/score_attack.txt (read once, updated when beaten)
    bool g_bestLoaded = false;
    uint32_t g_bestScore = 0;

    std::string BestPath() {
        const std::string &dir = SavesDir();
        return dir.empty() ? std::string() : dir + "/score_attack.txt";
    }
    void LoadBest() {
        if (g_bestLoaded) {
            return;
        }
        g_bestLoaded = true;
        const std::string path = BestPath();
        if (path.empty()) {
            return;
        }
        std::ifstream file(path);
        std::string line;
        while (std::getline(file, line)) {
            unsigned long v = 0;
            if (std::sscanf(line.c_str(), "best = %lu", &v) == 1) {
                g_bestScore = static_cast<uint32_t>(v);
                return;
            }
        }
    }
    void SaveBest(uint32_t score) {
        g_bestScore = score;
        const std::string path = BestPath();
        if (path.empty()) {
            return;
        }
        std::ofstream file(path, std::ios::trunc);
        if (file) {
            file << "best = " << score << "\n";
        }
    }
    std::string FormatScore(uint32_t v) {
        std::string s = std::to_string(v);
        std::string out;
        for (size_t i = 0; i < s.size(); i++) {
            if (i > 0 && (s.size() - i) % 3 == 0) {
                out.push_back(',');
            }
            out.push_back(s[i]);
        }
        return out;
    }

    // Standard MVS backup RAM credit counter for slot 1 (0xD00034 -> sram[0x34])
    constexpr size_t kMvsCreditOffset = 0x34;

    void OnStart(Board &b) {
        if (g_facts.start) {
            g_facts.start(b);
        }
        if (g_pending == Pending::ScoreAttack) {
            LoadBest();
            b.featureWords[kScoreAttack] = 1;
            b.featureWords[kSeenGame] = 0;
            b.featureWords[kPeakScore] = 0;
            b.featureWords[kBeatBest] = 0;
            b.featureWords[kTargetStagePlus] = 0;
            b.featureWords[kUnseenActive] = g_facts.unseenTo ? 1u : 0u;
            b.featureWords[kUnseenTarget] = ~0u;
            // Clear any leftover credits in MVS backup RAM so Score attack is strictly 1 credit
            if (b.backup.size() > kMvsCreditOffset) {
                b.backup[kMvsCreditOffset] = 0;
            }
        } else if (g_pending == Pending::BeginStage) {
            b.featureWords[kScoreAttack] = 0;
            b.featureWords[kUnseenActive] = g_facts.unseenTo ? 1u : 0u;
            b.featureWords[kUnseenTarget] = 0; // resolved from start_stage feature on first unseen() call
        }
        g_pending = Pending::None;
    }

    int OnUnseen(Board &b, const std::vector<int> &values) {
        if (!b.featureWords[kUnseenActive] || !g_facts.unseenTo) {
            return -1;
        }
        int target = -1;
        if (!b.featureWords[kScoreAttack]) {
            const int chosen = Value(values, kStartStage);
            target = chosen > 0 ? chosen - 1 : 0;
            b.featureWords[kTargetStagePlus] = static_cast<uint32_t>(target + 1);
        }
        const int bits = g_facts.unseenTo(b, target);
        if (bits < 0) {
            b.featureWords[kUnseenActive] = 0;
            return -1;
        }
        return bits;
    }

    void OnBeforeFrame(Board &b, const std::vector<int> &values) {
        const bool scoreAttack = b.featureWords[kScoreAttack] != 0;
        if (scoreAttack) {
            // Free play OFF (MVS DIP 7 set); Start at stage and all cheats disabled
            b.dips |= 0x40u;
            b.featureWords[kTargetStagePlus] = 0;
            // Once the Score attack credit has been inserted and unseen setup is done, block extra coins and P2 join
            if (!b.featureWords[kUnseenActive]) {
                b.system &= ~(kSysCoin1 | kSysCoin2 | kSysStart2);
                if (b.featureWords[kSeenGame] && b.backup.size() > kMvsCreditOffset) {
                    b.backup[kMvsCreditOffset] = 0;
                }
            }
            return;
        }

        // Normal play: MVS BIOS free play (DIP 7 clear when On)
        const int fp = Value(values, kFreePlay);
        if (fp <= 0) {
            b.dips &= ~0x40u;
        } else {
            b.dips |= 0x40u;
        }

        // Keep TargetStage in sync with Start at stage (for game hooks)
        if (!b.featureWords[kUnseenActive]) {
            const int chosen = Value(values, kStartStage);
            b.featureWords[kTargetStagePlus] = chosen > 0 ? static_cast<uint32_t>(chosen) : 0u;
        }

        // Cheats
        if (g_facts.infiniteHealth && Value(values, kInfHealth) > 0) {
            g_facts.infiniteHealth(b);
        }
        if (g_facts.infiniteLives && Value(values, kInfLives) > 0) {
            g_facts.infiniteLives(b);
        }
        if (g_facts.infiniteTime && Value(values, kInfTime) > 0) {
            g_facts.infiniteTime(b);
        }
    }

    void OnAfterFrame(Board &b, const std::vector<int> &) {
        if (!b.featureWords[kScoreAttack]) {
            return;
        }
        const bool inGame = g_facts.inGame && g_facts.inGame(b);
        if (inGame) {
            b.featureWords[kSeenGame] = 1;
            if (g_facts.score) {
                const uint32_t s = g_facts.score(b);
                if (s > b.featureWords[kPeakScore]) {
                    b.featureWords[kPeakScore] = s;
                }
                LoadBest();
                if (s > g_bestScore) {
                    b.featureWords[kBeatBest] = 1;
                    SaveBest(s);
                }
            }
        } else if (b.featureWords[kSeenGame]) {
            // Game over reached: end Score attack cleanly
            b.featureWords[kScoreAttack] = 0;
            b.featureWords[kSeenGame] = 0;
        }
    }

    std::string OnReadout(const Board &b) {
        if (!b.featureWords[kScoreAttack]) {
            return {};
        }
        LoadBest();
        if (b.featureWords[kBeatBest]) {
            return "SCORE ATTACK - NEW BEST " + FormatScore(b.featureWords[kPeakScore]);
        }
        if (g_bestScore > 0) {
            return "SCORE ATTACK - BEST " + FormatScore(g_bestScore);
        }
        return "SCORE ATTACK - 1 CREDIT";
    }

    void OnBeginNow() {
        g_pending = Pending::BeginStage;
    }

    void OnCommand(int which) {
        if (which == 0) {
            g_pending = Pending::ScoreAttack;
        } else {
            g_pending = Pending::None;
        }
    }
} // namespace

int TargetStage(const Board &b) {
    if (b.featureWords[kScoreAttack] || b.featureWords[kTargetStagePlus] == 0) {
        return -1;
    }
    return static_cast<int>(b.featureWords[kTargetStagePlus]) - 1;
}

bool InScoreAttack(const Board &b) {
    return b.featureWords[kScoreAttack] != 0;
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
    if (facts.infiniteHealth) {
        add(kInfHealth, {"infinite_health", "Cheats", "Infinite health", "No player's health goes down.", 0, {}});
    }
    if (facts.infiniteLives) {
        add(kInfLives, {"infinite_lives", "Cheats", "Infinite lives", "A player who goes down always has another life.", 0, {}});
    }
    if (facts.infiniteTime) {
        add(kInfTime, {"infinite_time", "Cheats", "Infinite time", "The stage's clock stands still.", 0, {}});
    }

    if (facts.score && facts.inGame) {
        game.commands.push_back(
            {kModesPage, "Start score attack",
             "One player, one credit, no continues and no cheats, from the first stage: the board's own game, for the best "
             "score (kept beside your saves). Ends at game over or Reset game."});
        game.command = OnCommand;
        game.readout = OnReadout;
    }

    game.start = OnStart;
    game.beforeFrame = OnBeforeFrame;
    game.afterFrame = OnAfterFrame;
    if (facts.unseenTo) {
        game.unseen = OnUnseen;
        if (!facts.stages.empty()) {
            game.beginNow = OnBeginNow;
        }
    }
    if (facts.stage) {
        game.stage = facts.stage;
    }
    return game;
}

} // namespace neogecomp::beat
