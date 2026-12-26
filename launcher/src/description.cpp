// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp; its shape is cps2recomp's.
//
// What neogecomp tells the launcher the recomp ports share (recomp-common/launcher/src/launcher.h): for each game,
// the words for its ROM set, the check of the player's (read and checked by checksum, as the game does), and what the
// game is started with; and, built as the collection (LAUNCHER_COLLECTION), every game in games/ under one launcher.
#include "launcher.h"

#include "../../assets/icon/icon_png.h"
#include "../../port/bindings.h"
#include "../../port/i18n.h"
#include "../../port/netplay.h"
#include "../../port/replay_file.h"
#include "../../port/replay_head.h"
#include "../../runtime/own_shader.h"
#include "../../runtime/romset.h"

#include <cctype>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <deque>
#include <filesystem>
#include <sstream>
#include <string>
#include <system_error>
#include <vector>

namespace {

#ifdef LAUNCHER_COLLECTION
// The matches a game kept (port/match_replay.h: the in-game menu's Replays tab) and the replays it recorded by hand (Capture >
// Replay slots: replay1.bin to replay99.bin in its saves folder, and those kept with
// Keep replay in its exports/replays), for the Tools tab
std::vector<launcher::SavedReplay> RecordedReplays(const std::filesystem::path &saves) {
    std::vector<launcher::SavedReplay> list;
    auto add = [&](const std::filesystem::path &path, const std::string &where) {
        port::ReplayFileHead head;
        if (!port::ReadReplayFileHead(path.string(), head)) {
            return;
        }
        launcher::SavedReplay one;
        one.path = path;
        one.when = head.when;
        std::error_code error;
        const auto written = std::filesystem::last_write_time(path, error);
        if (!one.when && !error) {
            // (C++17 has no other way from the file system's clock to the calendar's: recomp-common/scene_page.h)
            one.when = static_cast<long long>(std::time(nullptr)) -
                       std::chrono::duration_cast<std::chrono::seconds>(std::filesystem::file_time_type::clock::now() - written).count();
        }
        const int seconds = static_cast<int>(head.seconds + 0.5);
        char length[16];
        std::snprintf(length, sizeof length, "%d:%02d", seconds / 60, seconds % 60);
        char when[32] = "";
        const std::time_t at = static_cast<std::time_t>(one.when);
        if (const std::tm *local = one.when ? std::localtime(&at) : nullptr) {
            std::strftime(when, sizeof when, "%Y-%m-%d %H:%M", local);
        }
        one.detail = recomp::i18n::TrFormat("{}, {} long", {where, length});
        if (*when) {
            one.detail += std::string(" · ") + when;
        }
        list.push_back(std::move(one));
    };
    std::error_code error;
    for (int slot = 1; slot <= 99; slot++) {
        const std::filesystem::path path = saves / ("replay" + std::to_string(slot) + ".bin");
        if (std::filesystem::is_regular_file(path, error)) {
            add(path, recomp::i18n::TrFormat("Replay slot {}", {std::to_string(slot)}));
        }
    }
    const std::filesystem::path kept = saves / "exports" / "replays";
    if (std::filesystem::is_directory(kept, error)) {
        for (const auto &entry : std::filesystem::directory_iterator(kept, error)) {
            if (entry.is_regular_file(error) && entry.path().extension() == ".bin") {
                add(entry.path(), recomp::i18n::Tr("Kept replay"));
            }
        }
    }
    // The matches kept as they were played (saves/replays/*.ngr), as cps2recomp lists them: who won and how long; a match is
    // only played again by the version that kept it (the board's state is only its own build's)
    const std::filesystem::path matches = saves / "replays";
    if (std::filesystem::is_directory(matches, error)) {
        for (const auto &entry : std::filesystem::directory_iterator(matches, error)) {
            if (!entry.is_regular_file(error) || entry.path().extension() != port::kMatchExtension) {
                continue;
            }
            port::ReplayHead head;
            std::string why;
            if (!port::ReadMatchHead(entry.path().string(), head, why)) {
                continue;
            }
            launcher::SavedReplay one;
            one.path = entry.path();
            one.when = head.when;
            one.detail = port::ReplayTitle(head);
#ifdef LAUNCHER_VERSION
            if (head.version != LAUNCHER_VERSION) {
                one.playable = false;
                one.detail += "\n" + recomp::i18n::TrFormat("Kept by version {}: only the version that kept a match can play it again.", {head.version});
            }
#endif
            list.push_back(std::move(one));
        }
    }
    return list;
}
#endif

// A game's description, from its game.cfg
launcher::Description describe_game(const char *config) {
    port::AddTranslations(); // (the port's words in the player's language, beside recomp-common's)
    auto get = [config](const char *key) { return neogecomp::GameConfigValueIn(config, key); };
    // (the words are kept for as long as the launcher runs)
    static std::deque<std::string> words;
    auto keep = [](std::string s) { return words.emplace_back(std::move(s)).c_str(); };
    const std::string set = get("rom_set"), name = get("rom_name"), parents = get("rom_parent");
    // (a split set: its parents' zips beside it, which the game reads too)
    std::string beside;
#ifdef __ANDROID__
    // (each chosen set is copied by itself: the board's BIOS set has to be chosen with it, a split set's parents too)
    {
        std::istringstream names(parents);
        std::string one, list = "neogeo.zip (the board's BIOS)";
        while (names >> one) {
            if (one != "neogeo") {
                list += " and " + one + ".zip";
            }
        }
        beside = ", with " + list + " chosen at the same time unless the set has those files in it";
    }
#else
    {
        std::istringstream names(parents);
        std::string one, list;
        while (names >> one) {
            list += (list.empty() ? "" : " and ") + one + ".zip or .7z";
        }
        if (!list.empty()) {
            beside = ", with " + list + " beside it if it is a split set";
        }
    }
#endif
    // (a set the player makes, as a hack's from its patcher: how, game.cfg's rom_how)
    const std::string how = get("rom_how").empty() ? std::string() : " " + get("rom_how");
    launcher::Description d;
    d.original = "in the arcade";
    d.icon_png = kIconPng; // (assets/icon: the window's, and beside the name in the top bar)
    d.icon_png_size = kIconPngSize;
    // (the launcher shows only what is set before a game starts: port/main.cpp's --list-features marks them; the board's
    // own settings are a card on each game's page, the rest is the in-game menu's)
    d.launcher_features_only = true;
    d.board_category = "Board";
    d.features_name = "Settings";
    d.layout = launcher::Description::Layout::Tabs;
    // (the autofire, set once: the Controllers page's, not the in-game menu's)
    d.controller_features = {"autofire_1", "autofire_2", "autofire_3", "autofire_4", "autofire_5", "autofire_6",
                             "autofire_rapid_pressed", "autofire_rapid_let_go"};
    // (Set up buttons asks for the Neo Geo's own buttons, each the gamepad button the usual layout gives it: port/bindings.h)
    d.pad_setup_buttons = {{"x", "A"}, {"a", "B"}, {"y", "C"}, {"b", "D"}, {"start", "Start"}, {"back", "Select (coin)"}};
    d.file_heading = "ROM SET";
#ifdef __ANDROID__
    // (Android: the set is copied into the app's folder; the screen's controls have a Menu button, and Back opens it)
    d.file_intro = keep("Choose your own copy of the game: the arcade ROM set " + set + ".zip or .7z (" + name + ")" + beside +
                        ". Only this version works." + how + " It is copied into the app's folder.\n\nWhile playing, Back or the screen's "
                        "Menu button, or Guide (or Start and Select together) on a gamepad, opens the in-game menu.");
    d.file_empty = keep("None chosen. Choose " + set + ".zip or " + set + ".7z.");
#else
    d.file_intro = keep("Choose your own copy of the game: the arcade ROM set " + set + ".zip or .7z (" + name +
                        ")" + beside + ". Only this version works." + how +
                        " The files stay where they are: the launcher only reads them.");
    d.file_empty = keep("None chosen. Drop " + set + ".zip or .7z here, or choose it.");
#endif
    d.file_not_set_up = "The game isn't set up yet. Open the launcher (without --play) once to choose your ROM set.";
    d.file_filter = {"ROM set (zip, 7z)", "zip;7z"};
    d.file_key = "rom";
#ifdef __ANDROID__
    d.file_many = true; // (the picker takes neogeo.zip with the set: both are copied, and the one that checks good is the game's)
#endif
    // The set's zip (or a folder holding its files). Only ever read.
    d.check = [config, set, name, beside](const std::string &path) {
        launcher::FileCheck check;
        std::error_code error;
        if (path.empty() || !std::filesystem::exists(path, error)) {
            check.message = "It isn't there any more.";
            return check;
        }
        std::string message;
        neogecomp::SetLacks lacks;
        if (neogecomp::CheckSetFor(config, path, message, &lacks)) {
            check.result = launcher::FileCheck::Result::Good;
            check.message = name;
        } else if (lacks.board) {
            // (the game itself is right: say the one thing to do)
#ifdef __ANDROID__
            check.message = recomp::i18n::TrFormat("This game also needs neogeo.zip (the Neo Geo's BIOS), with {} in it. Choose neogeo.zip and "
                                                   "{}.zip together.", {lacks.file, set});
#else
            check.message = recomp::i18n::TrFormat("This game also needs neogeo.zip (the Neo Geo's BIOS), with {} in it. Put neogeo.zip in the "
                                                   "same folder as {}.", {lacks.file, std::filesystem::path(path).filename().string()});
#endif
        } else {
            check.message = "Not usable: " + message + ". This port needs the set " + set + " (" + name +
                            ")" + beside + ". Other versions of the game will not work.";
        }
        return check;
    };
    d.check_on_thread = true; // (reading and checking the set takes a moment)
    // (the set's zip or folder; a merged set: the clone's files in its parent's zip)
    d.candidates = [set, parents](const std::filesystem::path &folder) {
        std::vector<std::filesystem::path> places = {folder / (set + ".zip"), folder / (set + ".7z"), folder / set};
        std::istringstream names(parents);
        std::string one;
        while (names >> one) {
            places.push_back(folder / (one + ".zip"));
            places.push_back(folder / (one + ".7z"));
        }
        return places;
    };
#ifdef LAUNCHER_GUESTS
    const std::string own = get("id");
    const bool stages = std::string(" " LAUNCHER_GUESTS " ").find(" " + own + " ") != std::string::npos;
#endif
    d.arguments = [=](const launcher::Launch &launch) {
        std::vector<std::string> args = {"--roms", launch.file, "--settings", (launch.folder / "settings.ini").string(),
                                         "--saves", (launch.folder / "saves").string()};
#ifdef LAUNCHER_GUESTS
        // (the other games whose stages it may show, runtime/guest.h: each one's set, where the player chose it)
        std::istringstream guests(LAUNCHER_GUESTS);
        std::string id;
        while (launch.file_of && stages && guests >> id) {
            const std::string file = id == own ? std::string() : launch.file_of(id.c_str());
            if (!file.empty()) {
                args.push_back("--guest");
                args.push_back(id + "=" + file);
            }
        }
#endif
        if (launch.on("fullscreen")) {
            args.push_back("--fullscreen");
        }
        return args;
    };
    d.saves_folder = true;
    // (the custom soundtrack's files: port/soundtrack.h)
    d.folders = {{"soundtrack", "Custom soundtrack",
                  "Your own music, played in place of the board's music while the Custom soundtrack feature is on: a folder of music "
                  "files (.ogg, .flac, .mp3, .wav) plays as a playlist, or files named for the game's songs replace them. None: the "
                  "soundtrack folder in the game's own folder.",
                  "--soundtrack"}};
    // (a game whose Neo Geo CD or PlayStation 2 version has arranged music: a soundtrack made from the player's own disc,
    // port/ngcd_soundtrack.h, port/ps2_soundtrack.h; game.cfg's cd_soundtrack and ps2_soundtrack name the discs. The game
    // sees which one it was given)
    const std::string cd = get("cd_soundtrack"), ps2 = get("ps2_soundtrack");
    // (what a player should know of that disc's sound before choosing it, if anything)
    const std::string note = get("ps2_soundtrack_note").empty() ? "" : " " + get("ps2_soundtrack_note");
    if (!cd.empty() || !ps2.empty()) {
        launcher::FolderChoice &folder = d.folders.back();
        folder.make_argument = "--soundtrack-from-disc";
        if (ps2.empty()) {
            folder.make_button = "From a Neo Geo CD…";
            folder.make_folder = "Neo Geo CD soundtrack";
            folder.make_filter = {"Neo Geo CD disc (cue, chd, zip)", "cue;chd;zip;7z"};
            folder.make_detail = keep("Or make it the Neo Geo CD version's arranged music, from your own disc of it (" + cd +
                                      ": its .cue, .chd or a .zip of them). The disc is only read; after, it isn't needed.");
        } else if (cd.empty()) {
            folder.make_button = "From a PS2 disc…";
            folder.make_folder = "PlayStation 2 soundtrack";
            folder.make_filter = {"PlayStation 2 disc (iso, chd, zip)", "iso;chd;zip;bin"};
            folder.make_detail = keep("Or make it the PlayStation 2 version's arranged music, from your own disc of it (" + ps2 +
                                      ": its .iso, .chd or a .zip of it)." + note + " The disc is only read; after, it isn't needed.");
        } else {
            folder.make_button = "From a disc…";
            folder.make_folder = "Disc soundtrack";
            folder.make_filter = {"Neo Geo CD or PlayStation 2 disc (cue, iso, chd, zip)", "cue;iso;chd;zip;7z;bin"};
            folder.make_detail = keep("Or make it a home version's arranged music, from your own disc of it: the Neo Geo CD's (" + cd +
                                      ": its .cue, .chd or a .zip of them), in better sound, or the PlayStation 2's (" + ps2 +
                                      ": its .iso, .chd or a .zip of it), its songs whole." + note + " The disc is only read; after, it isn't "
                                      "needed.");
        }
    }
    // (online play: port/netplay.h; the introduction service, its lobby and waiting room are neogecomp's own: online/)
    d.online = {"--host", "--join", port::Netplay::kDefaultPort, true,
                "Two players, each on their own machine with the game, play its two-player game together: one hosts and gives "
                "the other the code their game shows; the other joins with it. Each presses Start to come in. The match has "
                "the host's board settings and the Game page's features; the training tools are off."};
    d.online.lobby = keep(std::string(port::Netplay::kService) + "/v1/lobby/" + get("id") + "?protocol=" +
                          std::to_string(port::Netplay::kLobbyProtocol));
    d.online.list_argument = "--net-list";
    d.online.name_argument = "--net-name";
    d.online.invite_argument = "--net-invite"; // (a player in the waiting room invited: Collection::room)
    d.online.invite_name_argument = "--net-invite-name";
    d.online.room = keep(std::string(port::Netplay::kService) + "/v1/room");
    d.online.room_protocol = port::Netplay::kLobbyProtocol;
    d.online.game = keep(get("id"));
    d.online.delay_argument = "--net-delay"; // (each player's own, hosting or joining: told to the other side, port/netplay.cpp)
    d.online.delay_own = true;
#ifdef RECOMP_LAUNCHER_SPECTATORS
    d.online.watch_argument = "--watch";               // (a running match whose host allows it: Watch beside Join in the lobby)
    d.online.spectators_argument = "--net-spectators"; // (hosting: viewers allowed, the Online page's Allow spectators)
    d.online.spectators_default = true;                // (players watch each other's matches: on unless switched off)
#endif
#ifndef __ANDROID__ // (a phone: its one screen, full)
#ifdef LAUNCHER_COLLECTION
    constexpr bool kOneForAll = true;  // (a collection's Full screen is one for every game: Toggle::global)
#else
    constexpr bool kOneForAll = false;  // (a one-game app keeps it where it always had it)
#endif
    d.display = {{"fullscreen", "Full screen", "F11 switches while playing.", false, nullptr, kOneForAll}};  // (a window unless asked)
    // (the Shader's Your own: the player's presets, in the shaders folder every game shares, beside launcher.ini)
    d.own_shaders = {"shader", neogecomp::kYourOwnShader};
#endif
    d.bindings = port::MakeBoundTable(2, get("buttons")).table;
    d.controls_heading = "WHILE PLAYING";
#ifdef __ANDROID__
    d.controls = {{"Touch", "A stick and the game's buttons on the screen, with Coin, Start and Menu; a thumb between two buttons side by "
                            "side presses both. "
                            "A gamepad's use hides them. Back, a gamepad's Guide, or Start and Select "
                            "together: the in-game menu (save states, speed, features, coin, reset, quit; Menu button, above: "
                            "which gamepad buttons). "
                            "Gamepads: the Controllers page says which is which player's; the rest go to players 1 and 2 "
                            "in the order they were connected."}};
#else
    d.controls = {{"Keys", "Esc, F1, a gamepad's Guide, or Start and Select together: the in-game menu (save states, speed, "
                           "features, coin, reset, quit; Menu button, above: which gamepad buttons)   F5 / F9: save and load a state   P: pause   O: a frame on   "
                           "F2: the board's test switch   F3: service   F11: full screen. "
                           "Gamepads: the Controllers page says which is which player's; the rest go to players 1 and 2 "
                           "in the order they were connected."}};
#endif
    return d;
}

} // namespace

const launcher::Description &launcher::describe() {
    static const Description about = describe_game(neogecomp::BuiltInGameConfigText());
    return about;
}

#ifdef LAUNCHER_COLLECTION
const launcher::Collection &launcher::describe_collection() {
    static const Collection about = [] {
        port::AddTranslations();
        Collection c;
        c.subtitle = "Neo Geo games, native";
#ifdef __ANDROID__
        // (Android: the sets are chosen with the system's picker and copied into the app's folder: recomp-common's
        // launcher, App::choose_folder)
        c.intro = "Each game needs your own copy of it: its arcade ROM set. Add the sets from your phone or a drive: they are "
                  "copied into the app's folder.\n\n"
                  "While playing, Back or the screen's Menu button, or Guide (or Start and Select together) on a gamepad, opens "
                  "the in-game menu.";
        c.find_title = "Add your sets";
        c.find_detail = "Choose the ROM sets, as many as you like at once, by the set's name (kof97.zip or kof97.7z, say), and neogeo.zip, the board's BIOS, with them. Each goes to its game.";
#else
        c.intro = "Each game needs your own copy of it: its arcade ROM set. Show the launcher the folder you keep them in, or "
                  "drop a set (or the folder) on this window. The sets stay where they are: the launcher only reads them.\n\n"
                  "While playing, Esc or F1 on the keyboard, or Guide (or Start and Select together) on a gamepad, opens the "
                  "in-game menu.";
        c.find_title = "Look in a folder";
        c.find_detail = "Finds each game's ROM set in a folder of them, and in the folders inside it, by the set's name (kof97.zip or kof97.7z, say).";
#endif
        static std::deque<std::string> words;
        for (const neogecomp::GameEntry &game : neogecomp::AllGames()) {
            const char *name = words.emplace_back(neogecomp::GameConfigValueIn(game.config, "name")).c_str();
            std::string env = std::string(game.id) + "_HOME";
            for (char &ch : env) {
                ch = static_cast<char>(toupper(static_cast<unsigned char>(ch)));
            }
            const char *home = words.emplace_back(env).c_str();
            launcher::CollectionGame one{game.id, name, game.id, home, describe_game(game.config), nullptr};
            // (for the Games page's sort and its choice of hardware: when it came out, and the board it ran on)
            const std::string released = neogecomp::GameConfigValueIn(game.config, "released");
            one.released = released.empty() ? nullptr : words.emplace_back(released).c_str();
            // (for the Date added sort: the day it went into Neogecomp)
            const std::string added = neogecomp::GameConfigValueIn(game.config, "added");
            one.added = added.empty() ? nullptr : words.emplace_back(added).c_str();
            one.hardware = "Neo Geo MVS";
            // (the Library's grouping: the series it is of (a pill), the game it is another version or a mod of (folded
            // into that game's tile), a mod's maker and the page its patch is had from)
            const auto value = [&](const char *key) -> const char * {
                const std::string text = neogecomp::GameConfigValueIn(game.config, key);
                return text.empty() ? nullptr : words.emplace_back(text).c_str();
            };
            one.series = value("series");
            one.version_of = value("version_of");
            one.mod_of = value("mod_of");
            one.mod_author = value("mod_author");
            one.mod_url = value("mod_url");
            one.cover_name = value("cover"); // (its box at covers_url, below: Pictures > Cover)
            c.games.push_back(std::move(one));
        }
        c.bindings = c.games.front().description.bindings;
        c.file_name = "ROM set";
        // (covers, Filter & Sort > Pictures > Cover: each game's flyers, downloaded for the player from the libretro project's
        // thumbnails, by its game.cfg's cover; none is shipped)
        c.covers_url = "https://raw.githubusercontent.com/libretro-thumbnails/SNK_-_Neo_Geo/master/Named_Boxarts/"; // (the cartridges' boxes: a better picture than MAME's flyers, which for KOF '97 is its instruction card)
        c.covers_from = "the libretro project's arcade flyers";
#ifndef __ANDROID__
        // (Filter & Sort > Pictures > Title screen: each game's title, made by the Tools tab's Title screens into its saves
        // folder; Cover is what the Library shows until the player chooses otherwise)
        c.title_picture = "title.png";
        c.default_pictures = "cover";
#endif
#ifndef __ANDROID__
        // (the scene diorama, tools/diorama/diorama.html, cps2recomp's: shipped beside the games, opened in the browser)
        c.tools = {{"Scene diorama",
                    "Opens the scenes and clips you save in the games (Game > Scene export) in your browser as 3D cut-outs, to turn, "
                    "pull apart and photograph.",
                    "Open diorama", "diorama.html"},
                   // (each game run unseen to its title, --make-title-here, two at a time: port/main.cpp)
                   {"Title screens",
                    "Makes every game's title screen picture from your ROM sets, two games at a time, for Filter & Sort > Pictures > "
                    "Title screen. A game whose picture is made already is passed over.",
                    "Make title screens", nullptr, {"--make-title-here"}, 2, 2}};
        // (the Tools tab's list of every game's saved scenes and clips, each opened in the diorama: port/scene.h)
        c.scene_viewer = "diorama.html";
        c.scenes_hint = "Save one in a game: the in-game menu's Capture tab has Save scene and Record clip (or Shift+F12). They open in "
                        "your browser as 3D cut-outs, to turn, pull apart and photograph.";
#endif
        // (the Tools tab's list of every game's replays, each watched in its game: --replay)
        c.replays = RecordedReplays;
        c.replay_argument = "--replay";
        c.export_argument = "--export-video"; // (a kept match made into a video: port/main.cpp)
        c.replays_hint = "Turn on Keep my matches (the in-game menu's Replays tab) and play a match: it's kept when it's over. A replay you record by hand (the Capture tab's Replay slots, or F8) is listed too.";
        // (online play's lobby, every game's, and the waiting room: neogecomp's own service, its lobby and room asked
        // with the protocol said, Netplay::kLobbyProtocol)
        static const std::string lobby = std::string(port::Netplay::kService) + "/v1/lobby?protocol=" + std::to_string(port::Netplay::kLobbyProtocol);
        c.lobby = lobby.c_str();
        static const std::string lookup = std::string(port::Netplay::kService) + "/v1/code/";
        c.code_lookup = lookup.c_str();
        static const std::string room = std::string(port::Netplay::kService) + "/v1/room";
        c.room = room.c_str();
        c.room_protocol = port::Netplay::kLobbyProtocol;
        c.online_features = "Online"; // (the ping, the input delay, the names and streaks on the screen: port/online.h)
        c.online_host_features = "online_first_to"; // (the set's format, under Host: port/main.cpp's OnlineFeatures)
        c.online_intro = "Play a game's two-player mode with someone on another machine: join a match a player is hosting, or host one in "
                         "any of your games for others to join, or invite someone from the waiting room. A game's own page has its Online "
                         "card too, for a match with a code only the people you give it to know.";
        // (where the players talk: the Discord, at the top of the Online page)
        c.community_url = "https://discord.gg/cyVJBEgvbE";
        c.community_title = "Join us on Discord";
        c.community_detail = "Find players for a match, tell us what to fix or add, and hear about new versions first.";
        c.community_button = "Open Discord";
        return c;
    }();
    return about;
}
#endif
