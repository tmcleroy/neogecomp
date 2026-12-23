// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// The game.cfg of the game this program is built for, and every game's (put in by the build from games/*/game.cfg)
#include "romset.h"

#include "../machine/neogeo.h"

#include <memory>

#ifndef NEOGECOMP_DEFAULT_GAME
#define NEOGECOMP_DEFAULT_GAME "mslug"
#endif

namespace neogecomp {

namespace {

const char *DefaultGameConfig() {
    return
#include "game_cfg.inc"
        ;
}

std::string g_selectedId = NEOGECOMP_DEFAULT_GAME;
const char *g_selectedConfig = nullptr;

} // namespace

const char *BuiltInGameConfig() {
    return g_selectedConfig ? g_selectedConfig : DefaultGameConfig();
}

bool SetSelectedGame(const std::string &id) {
    if (id.empty()) {
        g_selectedId = NEOGECOMP_DEFAULT_GAME;
        g_selectedConfig = nullptr;
        return true;
    }
    for (const GameEntry &game : AllGames()) {
        if (id == game.id) {
            g_selectedId = id;
            g_selectedConfig = game.config;
            return true;
        }
    }
    return false;
}

const std::string &SelectedGameId() {
    return g_selectedId;
}

std::string GameConfigValue(const char *key) {
    static std::string cachedId;
    static GameConfig cachedConfig;
    if (cachedId != g_selectedId) {
        cachedConfig.clear();
        ParseGameConfig(BuiltInGameConfig(), cachedConfig);
        cachedId = g_selectedId;
    }
    const auto it = cachedConfig.find(key);
    return it == cachedConfig.end() ? std::string() : it->second;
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
