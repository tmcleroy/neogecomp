// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// The game.cfg of the game this program is built for, and every game's (put in by the build from games/*/game.cfg)
#include "romset.h"

#include "../machine/neogeo.h"

#include <memory>

namespace neogecomp {

const char *BuiltInGameConfig() {
    return
#include "game_cfg.inc"
        ;
}

std::string GameConfigValue(const char *key) {
    static const GameConfig config = [] {
        GameConfig c;
        ParseGameConfig(BuiltInGameConfig(), c);
        return c;
    }();
    const auto it = config.find(key);
    return it == config.end() ? std::string() : it->second;
}

const char *BuiltInGameConfigText() {
    return BuiltInGameConfig();
}

std::string GameConfigValueIn(const char *text, const char *key) {
    GameConfig config;
    ParseGameConfig(text, config);
    const auto it = config.find(key);
    return it == config.end() ? std::string() : it->second;
}

bool CheckSetFor(const char *text, const std::string &path, std::string &message) {
    GameConfig config;
    ParseGameConfig(text, config);
    auto board = std::make_unique<NeoGeo>();
    return LoadSet(path, config, *board, message);
}

const std::vector<GameEntry> &AllGames() {
    static const std::vector<GameEntry> games = {
#include "all_games.inc"
    };
    return games;
}

} // namespace neogecomp
