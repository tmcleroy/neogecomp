// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// The run-and-gun games' shared features (runtime/runngun.h). All per-board state lives in Board::featureWords so save
// states, rewind, run-ahead and online rollback restore it exactly.
#include "runngun.h"

#include "hit_boxes.h"

#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

namespace neogecomp::runngun {

namespace {
    Facts g_facts;

    enum Feature {
        kFreePlay,
        kStartStage,
        kToBoss,
        kInvincible,
        kInfHealth,
        kInfLives,
        kInfBombs,
        kInfTime,
        kFeatures
    };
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
        kTargetStagePlus, // Start at stage choice (stage + 1), or 0 for Off / Score attack
        kUnseenActive,    // 1 while running unseen for Begin at the stage or Score attack
        kBossSkipActive,  // 1 while running unseen through a stage to reach its boss
        kLastStagePlus,   // last stage seen + 1 (so Straight to the boss runs once per stage entry)
        kProtected,       // 1 while invincible (cheat on or running unseen to boss)
        kWords
    };
    static_assert(kWords <= 64, "Board::featureWords holds 64");

    enum class Pending { None, BeginStage, ScoreAttack };
    Pending g_pending = Pending::None;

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

    // Standard MVS backup RAM credit counter for slot 1 (0xD00034 -> backup[0x34])
    constexpr size_t kMvsCreditOffset = 0x34;

    void OnStart(Board &b) {
        if (g_facts.start) {
            g_facts.start(b);
        }
        b.featureWords[kBossSkipActive] = 0;
        b.featureWords[kLastStagePlus] = 0;
        b.featureWords[kProtected] = 0;
        if (g_pending == Pending::ScoreAttack) {
            LoadBest();
            b.featureWords[kScoreAttack] = 1;
            b.featureWords[kSeenGame] = 0;
            b.featureWords[kPeakScore] = 0;
            b.featureWords[kBeatBest] = 0;
            b.featureWords[kTargetStagePlus] = 0;
            b.featureWords[kUnseenActive] = g_facts.unseenTo ? 1u : 0u;
            if (b.backup.size() > kMvsCreditOffset) {
                b.backup[kMvsCreditOffset] = 0;
            }
        } else if (g_pending == Pending::BeginStage) {
            b.featureWords[kScoreAttack] = 0;
            b.featureWords[kUnseenActive] = g_facts.unseenTo ? 1u : 0u;
        } else {
            b.featureWords[kUnseenActive] = 0;
        }
        g_pending = Pending::None;
    }

    int OnUnseen(Board &b, const std::vector<int> &values) {
        const bool scoreAttack = b.featureWords[kScoreAttack] != 0;
        const bool toBoss = !scoreAttack && g_facts.bossOn && Value(values, kToBoss) > 0;
        if (b.featureWords[kUnseenActive] && g_facts.unseenTo) {
            int target = -1;
            if (!scoreAttack) {
                const int chosen = Value(values, kStartStage);
                target = chosen > 0 ? chosen - 1 : 0;
                b.featureWords[kTargetStagePlus] = static_cast<uint32_t>(target + 1);
            }
            b.featureWords[kProtected] = toBoss ? 1u : 0u;
            const int bits = g_facts.unseenTo(b, target, toBoss);
            if (bits < 0) {
                b.featureWords[kUnseenActive] = 0;
                if (!scoreAttack && g_facts.stage) {
                    const int s = g_facts.stage(b);
                    if (s >= 0) {
                        b.featureWords[kLastStagePlus] = static_cast<uint32_t>(s + 1);
                    }
                }
                return -1;
            }
            return bits;
        }
        // Straight to the boss during normal play: once a stage begins, fast-forward unseen & protected until bossOn()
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
        const bool scoreAttack = b.featureWords[kScoreAttack] != 0;
        if (scoreAttack) {
            b.dips |= 0x40u;
            b.featureWords[kTargetStagePlus] = 0;
            b.featureWords[kProtected] = 0;
            if (g_facts.invincible) {
                g_facts.invincible(b, false);
            }
            if (!b.featureWords[kUnseenActive]) {
                b.system &= ~(kSysCoin1 | kSysCoin2 | kSysStart2);
                if (b.featureWords[kSeenGame] && b.backup.size() > kMvsCreditOffset) {
                    b.backup[kMvsCreditOffset] = 0;
                }
            }
            return;
        }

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
        if ((skippingToBoss || Value(values, kInfHealth) > 0) && g_facts.infiniteHealth) {
            g_facts.infiniteHealth(b);
        }
        if ((skippingToBoss || Value(values, kInfLives) > 0) && g_facts.infiniteLives) {
            g_facts.infiniteLives(b);
        }
        if (Value(values, kInfBombs) > 0 && g_facts.infiniteBombs) {
            g_facts.infiniteBombs(b);
        }
        if ((skippingToBoss || Value(values, kInfTime) > 0) && g_facts.infiniteTime) {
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
        g_pending = (which == 0) ? Pending::ScoreAttack : Pending::None;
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
             "Runs the stage unseen with your player out of harm and hands over control right as the stage's boss arrives.",
             0, {}});
    }
    if (facts.boxes && facts.boxKinds) {
        const std::vector<recomp::FeatureInfo> boxFeatures = hitboxes::Features(facts.boxKinds);
        game.features.insert(game.features.end(), boxFeatures.begin(), boxFeatures.end());
        game.hitBoxes = facts.boxes;
    }
    if (facts.invincible) {
        add(kInvincible, {"invincible", "Cheats", "Invincibility", "Your character cannot be hit.", 0, {}});
    }
    if (facts.infiniteHealth) {
        add(kInfHealth, {"infinite_health", "Cheats", "Infinite health", "No player's health goes down.", 0, {}});
    }
    if (facts.infiniteLives) {
        add(kInfLives, {"infinite_lives", "Cheats", "Infinite lives", "A player who goes down always has another life.", 0, {}});
    }
    if (facts.infiniteBombs) {
        add(kInfBombs, {"infinite_bombs", "Cheats", "Infinite bombs", "Bombs are refilled as they are used.", 0, {}});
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

} // namespace neogecomp::runngun
