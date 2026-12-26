// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// The game in a window: the board's picture each frame, the keyboard and gamepads as the cabinet's controls.
// What is the board's own way (its picture, its training tools' memory, its battery RAM and sound) is in
// port/hw_neogeo.h. The picture is the GPU renderer's (port/gpu_neo.h); --software shows the software renderer's
// through SDL's renderer instead.
//
//   <game> --roms SET.zip|SET.7z|FOLDER [--settings settings.ini] [--saves FOLDER] [--fullscreen]
// (the launcher starts it so; game.cfg is built in)
//
// Keys: arrows and Z X C V (player 1's stick and buttons), Enter start, 5 coin, F2 the board's test switch, F3 or 9
// service, Esc or F1 the in-game menu (save states, speed, features, coin, reset, quit; Tab too if no control has
// it), F5 / F9 save and load a state, F6 / F7 the slot before and after, P pause, O a frame on while paused (as do
// Tab and a gamepad's right trigger, fast forward's, while paused), - and = slower and faster, F11 or Alt+Enter full
// screen, F12 a screenshot (the saves folder's screenshots/). A key a control has been given (the launcher's
// Controllers page) does only that. Gamepads: the Controllers page says which is which player's (or Not used), the rest
// go, in the order they were connected, to the players without one; Guide or Start and Select together
// opens the menu and closes it (the launcher's Menu button can add the left stick's click, or leave only Start and
// Select: recomp-common/menu_buttons.h). The menu's own controls and the mouse: recomp-common/menu_sdl.h.
//
// Input lag (docs/LAG.md): the host's devices are read when the game reads its ports (once a frame, in its vertical
// sync interrupt), not at the top of the host's loop, and each frame is shown as soon as it is done.
#include "../recomp-common/start_launcher.h"
#include "auto_ahead.h"
#include "early_frame.h"
#include "keep_awake.h"
#include "../machine/read_file.h"
#include "../machine/board.h"
#include "../recomp-common/arcade_screen.h"
#include "../recomp-common/borderless.h"
#include "../recomp-common/crt_picture.h"
#include "../recomp-common/gamepads.h"
#include "../recomp-common/hotkey.h"
#include "../recomp-common/idle_cursor.h"
#include "../recomp-common/button_panel.h"
#include "../recomp-common/menu.h"
#include "../recomp-common/menu_layout.h"
#include "../recomp-common/menu_sdl.h"
#include "../recomp-common/menu_theme_file.h"
#include "../recomp-common/menu_turn.h"
#include "../recomp-common/own_shaders.h"
#include "../recomp-common/state_slots.h"
#include "../assets/icon/icon_png.h"
#include "../runtime/board_settings.h"
#include "../runtime/game.h"
#include "../runtime/guest.h"
#include "../runtime/model_panel.h"
#include "../runtime/hit_boxes.h"
#include "../runtime/romset.h"
#include "../runtime/score_table.h"
#include "../runtime/state.h"
#include "bindings.h"
#include "twin_stick.h"
#include "build_note.h"
#include "crash_log.h"
#include "host_time.h"
#include "hud.h"
#include "i18n.h"
#include "match_replay.h"
#include "online.h"
#include "png_write.h"
#include "replay_file.h"
#include "shading.h"
#include "mono_sound.h"
#include "sound_filter.h"
#include "soundtrack.h"
#include "state_file.h"
#include "ngcd_soundtrack.h"
#include "ps2_soundtrack.h"
#include "backdrop.h"
#include "gadgets.h"
#include "loading.h"
#include "side_art.h"
#include "touch.h"
#include "user_cheats.h"
#include "video_record.h"
#ifdef __ANDROID__
#include "android.h"
#endif
#include "hw_neogeo.h"
#include "view3d.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h> // (on Android the game is a library: its main is called by its activity, port/android.cpp)

#include <algorithm>
#include <array>
#include <deque>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <sstream>
#include <iterator>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include <zlib.h>

using namespace neogecomp;

namespace {
// The window's icon: assets/icon's picture (icon_png.h, without its tile). recomp-common's icon.h does this once this
// repository's copy of it is synced past recomp-common #109
void SetWindowIcon(SDL_Window *window) {
    SDL_Surface *loaded = window ? SDL_LoadPNG_IO(SDL_IOFromConstMem(kIconPng, kIconPngSize), true) : nullptr;
    if (!loaded) {
        return;
    }
    if (SDL_Surface *icon = SDL_ConvertSurface(loaded, SDL_PIXELFORMAT_RGBA32)) {
        SDL_SetWindowIcon(window, icon);
        SDL_DestroySurface(icon);
    }
    SDL_DestroySurface(loaded);
}

// A player's controls as the board's input is made from them: its stick and buttons, and Rapid shot (made into
// presses of the first button by Autofire, never given to the board as itself)
constexpr uint32_t kBoardBits = 0xFFu | port::kRapidBit | kInAim;
static_assert(port::kRapidBit == kInRapidShot, "Rapid shot's bit, the same in the port and in Autofire");

// (the Game page's Scene export page: port/scene.h; its Clip length is a toolkit feature, runtime/features.cpp)
constexpr const char *kScenePage = "Scene export";
// (the Capture tab's page of the replays recorded by hand, in slots; the matches kept have the Replays tab: port/match_replay.h)
constexpr const char *kReplaysPage = "Replay slots";

using port::Hw;

// The features the launcher has and the in-game menu leaves out, so that the menu is what a player changes while
// playing (the user's playtest of cps2recomp, 2026-11-29): the settings that are set once. --list-features marks them
// for the launcher's Settings page (the board's own settings are the card on a game's page, the match's readouts the
// Online page's; the autofire is the Controllers page's too, and kept in the menu)
constexpr const char *kInLauncher[] = {
    "renderer",                                                                          // how the picture is drawn
    "crt_output", "crt_display",                                                         // the arcade monitor's mode
    "online_ping", "online_delay", "online_hide_names", "online_hide_streak",            // how a match shows
    "online_first_to",                                                                   // set before hosting (under Host)
    "screen", "menu_orientation", "scanline_direction",                                  // how the monitor stands
    "boot", "keep_awake",                                                                // how the game starts and runs
    "scene_clip_length", "video_size", "video_replay",                                   // export sizes
    "display_borderless",                                                                // how full screen is made
};
// ... and those both have: the shader, chosen in the menu while playing and on the launcher's Settings page, where
// Your own's preset is chosen from the shaders folder it opens (a tester, 2026-12-07: "impossible to find" there)
constexpr const char *kInBoth[] = {"widescreen", "widescreen_walls", "shader", "slowdown", "start_in", "online_stats", "system_mode", "region", "online_side"};
bool InGameMenu(const recomp::FeatureInfo &feature) {
    const std::string name = feature.name, category = feature.category;
    if (category == recomp::layout::kBoard || category == "Arcade monitor") {
        return false; // (the board's operator settings: the launcher's Board card; the CRT: its Settings)
    }
    return std::none_of(std::begin(kInLauncher), std::end(kInLauncher), [&name](const char *one) { return name == one; });
}
// The online match's Training tab (port/online.h): the training session's options, the host's for both (Netplay's Shared
// has them so), and the input display, each player's own
const char *const kOnlineTrainingRows[] = {"training_clock", "training_health", "training_power", "training_combo", "training_history",
                                           "training_frame_data", "training_frame_meter", "hit_boxes", "input_display"};
// The order a page's rows come in: those most often changed first (the rest after them, as the game lists them)
int MenuRank(const std::string &name) {
    static const char *const kOrder[] = {
        "free_play", "system_mode", "region", "slowdown", "start_in", "select_time", "run_ahead", "early_frame", "one_frame_less", "twin_stick", "autofire_1", "autofire_2", "autofire_3", "autofire_4", "autofire_5", "autofire_6", // Game
        "shader", "widescreen", "widescreen_walls", "aspect", "overscan", "scaling", "display_vsync", "overlay_opacity", "overlay_text", "fps_counter", "input_lag", "speed_readout", "gadgets", "side_art", "side_art_picture", "side_art_size", "side_art_blur", // Display
        "custom_soundtrack", "custom_soundtrack_volume", "mono_sound", "sound_filter",                                                          // Sound
        "training_clock", "training_health", "training_power", "training_combo", "training_history", "input_display",
        "training_frame_data", "training_frame_meter", "hit_boxes",                                  // Training: the fighting
        "dummy_does", "dummy_coin_keys", "dummy_slot", "dummy_record_start", "dummy_replay_start", "dummy_guard", "dummy_reversal",
        "dummy_reversal_random",
        "practice_point", "rewind", "rewind_countdown", "fast_forward", "readouts",    //   page; then every game's
    };
    const std::string ranked = name.rfind("gadget_", 0) == 0 ? "gadgets" : name;
    for (size_t i = 0; i < std::size(kOrder); i++) {
        if (ranked == kOrder[i]) {
            return static_cast<int>(i);
        }
    }
    return static_cast<int>(std::size(kOrder));
}

// The board's picture for an arcade monitor (recomp-common/arcade_sdl.h and arcade_screen.h): its columns and lines as
// it sends them, a game made for a monitor on its side too (the monitor is turned as the cabinet's was), and its frame
// rate: the Neo Geo's 320 x 224 at 59.19 Hz
const recomp::sdl::ArcadeBoard kArcadeBoard{Hw::kWidth, Hw::kHeight, 1e9 / static_cast<double>(Hw::kFrameTime.count())};

// The Arcade monitor page, the game program's own features (runtime/game.h: AddProgramFeatures), as cps2recomp has
// it: two, set on the launcher (kFeatureLauncherOnly) so that a mode the monitor may not take is never chosen in the menu
// while playing. CRT output (off, a TV or an arcade monitor) and CRT screen (Auto finds the CRT by its desktop); the rest
// follows: full screen on that screen, a super resolution of the game's own lines at its exact rate made by Switchres on
// Windows (nothing to install; else a mode the system lists, else the desktop's own), the frames synced to the screen with
// the frame delay, the menu compact. The board's numbers are each game's own (kArcadeBoard)
std::vector<recomp::FeatureInfo> ArcadeFeatures() {
    using namespace recomp::sdl;
    static const std::string output = CrtOutputDescription(kArcadeBoard);
    std::vector<recomp::FeatureInfo> list;
    list.push_back({"crt_output", "Arcade monitor", "CRT output", output.c_str(), kFeatureLauncherOnly,
                    std::vector<std::string>(std::begin(kCrtOutputNames), std::end(kCrtOutputNames))});
    list.push_back({"crt_display", "Arcade monitor", "CRT screen", kCrtScreenDescription, kFeatureLauncherOnly,
                    std::vector<std::string>(std::begin(kCrtScreenNames), std::end(kCrtScreenNames))});
#ifndef __ANDROID__
    // (the Display page's Full screen as: recomp-common/borderless.h; set on the launcher (kInLauncher), not on a phone)
    static const std::string borderless = BorderlessDescription("F11 and Alt+Enter", true);
    list.push_back({kBorderlessFeature, "Display", kBorderlessName, borderless.c_str(), 0,
                    std::vector<std::string>(std::begin(kBorderlessChoices), std::end(kBorderlessChoices))});
#endif
    return list;
}

// The board's picture turned `degrees` clockwise and drawn `outW` x `outH` (each pixel the nearest board pixel's: the
// Aspect feature's shape can make the two directions' scales unlike). `cropX` pixels are cropped off each horizontal
// side (the Neo Geo's 8-pixel CRT overscan margins: 304 x 224 visible out of 320 x 224).
void TurnTo(const uint32_t *in, int degrees, int outW, int outH, std::vector<uint32_t> &out, int cropX = 0, int fullW = Hw::kWidth) {
    const int w = fullW - 2 * cropX, h = Hw::kHeight;
    const int tw = degrees % 180 ? h : w, th = degrees % 180 ? w : h;
    out.resize(static_cast<size_t>(outW) * outH);
    for (int oy = 0; oy < outH; oy++) {
        for (int ox = 0; ox < outW; ox++) {
            const int tx = static_cast<int>(static_cast<int64_t>(ox) * tw / outW), ty = static_cast<int>(static_cast<int64_t>(oy) * th / outH);
            int x = tx, y = ty;
            switch (degrees) {
            case 90: x = ty; y = h - 1 - tx; break;
            case 180: x = w - 1 - tx; y = h - 1 - ty; break;
            case 270: x = w - 1 - ty; y = tx; break;
            default: break;
            }
            out[static_cast<size_t>(oy) * outW + ox] = in[static_cast<size_t>(y) * fullW + (x + cropX)];
        }
    }
}

// ... at `scale` times its size in both directions
void Turn(const uint32_t *in, int degrees, int scale, std::vector<uint32_t> &out, int &outW, int &outH, int cropX = 0) {
    const int w = Hw::kWidth - 2 * cropX;
    outW = (degrees % 180 ? Hw::kHeight : w) * scale;
    outH = (degrees % 180 ? w : Hw::kHeight) * scale;
    TurnTo(in, degrees, outW, outH, out, cropX);
}

// The boxes of the frame on show: the board shows a frame's picture some frames after the code that made it ran
// (Hw::kPictureLag: the Neo Geo's sprites are drawn from what the game wrote the frame before), so the
// boxes are kept by the board's frame and those of the frame the picture is from given (a frame not kept, after a
// rewind or a state loaded: the boxes as they are now)
const std::vector<HitBox> &ShownHitBoxes(const Board &board) {
    struct Kept {
        uint64_t frame = ~0ull;
        std::vector<HitBox> boxes;
    };
    static Kept kept[8];
    Kept &now = kept[board.frame % 8];
    now.frame = board.frame;
    now.boxes.clear();
    ThisGame().hitBoxes(board, now.boxes);
    const uint64_t picLag = board.oneFrameLess ? 0 : Hw::kPictureLag;
    const Kept &then = kept[(board.frame - picLag) % 8];
    return then.frame == board.frame - picLag ? then.boxes : now.boxes;
}

// A slanted hit box (HitBox::slant), its corners x and y in the tools' picture: drawn a row of it at a time
void MarkSlanted(port::Hud &hud, const float (&x)[4], const float (&y)[4], uint32_t fill, uint32_t edge) {
    const int top = std::max(0, static_cast<int>(std::floor(*std::min_element(y, y + 4))));
    const int bottom = std::min(hud.height, static_cast<int>(std::ceil(*std::max_element(y, y + 4))));
    const int line = std::max(1, hud.height / Hw::kHeight);
    // (where the shape begins and ends on a row; false: not on it)
    auto across = [&](float row, float &left, float &right) {
        left = 1e9f, right = -1e9f;
        for (int i = 0; i < 4; i++) {
            const int j = (i + 1) % 4;
            if ((y[i] <= row) != (y[j] <= row)) {
                const float at = x[i] + (x[j] - x[i]) * (row - y[i]) / (y[j] - y[i]);
                left = std::min(left, at), right = std::max(right, at);
            }
        }
        return left <= right;
    };
    for (int row = top; row < bottom; row += line) {
        float l = 0, r = 0, al = 0, ar = 0, bl = 0, br = 0;
        if (!across(static_cast<float>(row) + static_cast<float>(line) / 2, l, r)) {
            continue;
        }
        const int x0 = static_cast<int>(std::floor(l)), x1 = std::max(x0 + 1, static_cast<int>(std::ceil(r)));
        const int y1 = std::min(row + line, hud.height);
        // (the outline: as far in as the rows above and below begin and end, all of it at the shape's top and bottom)
        const bool above = across(static_cast<float>(row) - static_cast<float>(line) / 2, al, ar);
        const bool below = across(static_cast<float>(row) + static_cast<float>(line) * 1.5f, bl, br);
        const int in0 = !above || !below ? x1 : std::clamp(std::max({x0 + line, static_cast<int>(std::ceil(al)), static_cast<int>(std::ceil(bl))}), x0, x1);
        const int in1 = !above || !below ? x1 : std::clamp(std::min({x1 - line, static_cast<int>(std::floor(ar)), static_cast<int>(std::floor(br))}), in0, x1);
        hud.Mark(x0, row, in0, y1, edge, 0);
        if (in1 > in0) {
            hud.Mark(in0, row, in1, y1, fill, 0);
        }
        if (x1 > in1) {
            hud.Mark(in1, row, x1, y1, edge, 0);
        }
    }
}

// The game's hit boxes (Game::hitBoxes) drawn on the tools' picture: turned as the picture is, at its scale, each kind
// in the colour the Hit boxes page gives it (runtime/hit_boxes.h)
void MarkHitBoxes(port::Hud &hud, const Board &board, int degrees, const std::vector<int> &features, int cropX = 0) {
    const std::vector<HitBox> &boxes = ShownHitBoxes(board);
    const float w = cropX < 0 ? NeoVideo::kWideWidth : Hw::kWidth - 2 * cropX, h = Hw::kHeight;
    // (the tools' picture is the picture's shape as shown: its scale across and down may differ, the Aspect feature)
    const float sx = hud.width / (degrees % 180 ? h : w), sy = hud.height / (degrees % 180 ? w : h);
    uint32_t fill[HitBox::kKinds], edge[HitBox::kKinds];
    bool shown[HitBox::kKinds];
    for (int k = 0; k < HitBox::kKinds; k++) {
        const size_t at = FeatureIndex(hitboxes::Kind(static_cast<HitBox::Kind>(k)).name);
        shown[k] = hitboxes::Style(static_cast<HitBox::Kind>(k), at < features.size() ? features[at] : 0, fill[k], edge[k]);
    }
    for (const HitBox &b : boxes) {
        if (b.kind >= HitBox::kKinds || !shown[b.kind]) {
            continue;
        }
        if (b.slant > 0 && b.y1 - b.y0 >= 4) { // (a smaller one, a bullet's, is the dot it would be in any game)
            const float across = (b.x1 - b.x0) * b.slant, down = (b.y1 - b.y0) * b.slant;
            const float cx[4] = {b.x0 + across, b.x1, b.x1 - across, b.x0}, cy[4] = {b.y0, b.y1 - down, b.y1, b.y0 + down};
            float x[4], y[4];
            for (int i = 0; i < 4; i++) {
                const float bx = cx[i] - static_cast<float>(cropX), by = cy[i];
                x[i] = sx * (degrees == 90 ? h - by : degrees == 180 ? w - bx : degrees == 270 ? by : bx);
                y[i] = sy * (degrees == 90 ? bx : degrees == 180 ? h - by : degrees == 270 ? w - bx : by);
            }
            uint32_t inside = fill[b.kind], outline = edge[b.kind];
            hitboxes::StyleOf(b, inside, outline);
            MarkSlanted(hud, x, y, inside, outline);
            continue;
        }
        // (the box's corners where Turn puts the board's pixels)
        const int origin = cropX < 0 ? board.video.viewLeft : cropX;
        const float bx0 = b.x0 - origin, bx1 = b.x1 - origin;
        float x0 = bx0, y0 = b.y0, x1 = bx1, y1 = b.y1;
        switch (degrees) {
        case 90: x0 = h - b.y1; x1 = h - b.y0; y0 = bx0; y1 = bx1; break;
        case 180: x0 = w - bx1; x1 = w - bx0; y0 = h - b.y1; y1 = h - b.y0; break;
        case 270: x0 = b.y0; x1 = b.y1; y0 = w - bx1; y1 = w - bx0; break;
        default: break;
        }
        int px0 = static_cast<int>(std::floor(x0 * sx)), py0 = static_cast<int>(std::floor(y0 * sy));
        int px1 = std::max(px0 + 1, static_cast<int>(std::ceil(x1 * sx))), py1 = std::max(py0 + 1, static_cast<int>(std::ceil(y1 * sy)));
        if (px1 - px0 < 3 && py1 - py0 < 3) {
            // (a point: a dot a board pixel across about it, to be seen over the sprite)
            px0 = (px0 + px1) / 2 - 1;
            py0 = (py0 + py1) / 2 - 1;
            px1 = px0 + 3;
            py1 = py0 + 3;
        }
        uint32_t inside = fill[b.kind], outline = edge[b.kind];
        hitboxes::StyleOf(b, inside, outline);
        hud.Mark(px0, py0, px1, py1, inside, outline);
    }
}

// The Display page's Shader's presets, in the order of its choices after Off (the folders and files of RetroArch's
// slang-shaders, copied to shaders/ beside the program by tools/shaders.py; cps2recomp's list, so the ports' menus
// match, with CRT Newpixie among the CRTs), then Your own (kYourOwnShader, runtime/own_shader.h), which has none. A
// choice is kept by name (kShaderIds there), so this order is free.
const char *const kShaderPresets[] = {
    "crt/crt-geom-mini.slangp", "crt/crt-lottes.slangp", "crt/crt-royale.slangp", "crt/crt-guest-advanced-fast.slangp",
    "crt/zfast-crt.slangp", "crt/newpixie-crt.slangp",
    "retro-crisis/crt-dos-clean.slangp", "retro-crisis/crt-dos-dirty.slangp",
    "retro-crisis/crt-dos-scanlines.slangp",
    "scanlines/scanline-fract.slangp",
    "pixel-art-scaling/sharp-bilinear-scanlines.slangp", "scanlines/ossc.slangp",
    "scanlines/integer-scaling-scanlines.slangp", "edge-smoothing/xbrz/xbrz-freescale-multipass.slangp",
    "edge-smoothing/scalefx/scalefx.slangp",
};
static_assert(std::size(kShaderPresets) + 2 == kShaderCount, "a preset for every choice but Off and Your own");

// Your own's presets (recomp-common/own_shaders.h): the shaders folder every game shares, in the launcher's folder
// (named so; the launcher says where in RECOMP_SHADERS), and this game's own, beside its settings.ini
constexpr const char *kLauncherName = "Neogecomp";
struct OwnShaderFolders {
    std::filesystem::path game, shared;
};
OwnShaderFolders OwnShaderFoldersOf(const std::string &settingsPath) {
    if (settingsPath.empty()) {
        return {{}, recomp::shaders::SharedFolder({}, kLauncherName)}; // (RECOMP_SHADERS, if any)
    }
    const std::filesystem::path folder = recomp::shaders::PathOf(settingsPath).parent_path();
    return {recomp::shaders::GameFolder(folder), recomp::shaders::SharedFolder(folder, kLauncherName)};
}

// The player's own cheats (port/user_cheats.h), for the set this program plays: files in the cheats folder every game
// shares, in the launcher's folder (made, so that it is there to be found), and in this game's own, beside its
// settings.ini, which come first. Their rows are the program's own features, on the Cheats page
neogecomp::cheats::InPlay g_userCheats;
std::vector<std::string> g_userCheatNames; // (each one's feature)

void LoadUserCheats(const std::string &settingsPath) {
    if (settingsPath.empty()) {
        return;
    }
    const std::filesystem::path own = recomp::shaders::PathOf(settingsPath).parent_path() / "cheats";
    std::filesystem::path shared = recomp::shaders::SharedFolder(own.parent_path(), kLauncherName);
    if (!shared.empty()) {
        shared = shared.parent_path() / "cheats";
        std::error_code error;
        if (std::filesystem::is_directory(shared.parent_path(), error)) {
            std::filesystem::create_directory(shared, error);
        }
    }
    const std::string set = GameConfigValue("rom_set").empty() ? GameConfigValue("id") : GameConfigValue("rom_set");
    std::vector<std::string> log;
    g_userCheats.Set(neogecomp::cheats::ReadFolders({own, shared}, set, log));
    for (const std::string &line : log) {
        fprintf(stderr, "cheats: %s\n", line.c_str());
    }
    std::vector<recomp::FeatureInfo> rows;
    std::set<std::string> taken;
    for (const neogecomp::cheats::Cheat &cheat : g_userCheats.Cheats()) {
        // (kept in settings.ini by its title's letters and digits)
        std::string base = "user_";
        for (const char c : cheat.title) {
            if (isalnum(static_cast<unsigned char>(c))) {
                base += static_cast<char>(tolower(static_cast<unsigned char>(c)));
            } else if (base.back() != '_') {
                base += '_';
            }
        }
        std::string name = base;
        for (int n = 2; !taken.insert(name).second; n++) {
            name = base + "_" + std::to_string(n);
        }
        g_userCheatNames.push_back(name);
        std::vector<std::string> choices;
        if (cheat.choices.size() > 1) {
            choices.push_back("Off");
            for (const neogecomp::cheats::Choice &choice : cheat.choices) {
                choices.push_back(choice.label);
            }
        }
        // (one that does its work once, as it is chosen, is off again the next time the game starts)
        rows.push_back({name, recomp::layout::kCheats, cheat.title, cheat.description, cheat.Once() ? +recomp::kFeatureSession : 0u, choices});
    }
    AddProgramFeatures(std::move(rows));
}

// The port's own shaders: beside the program, or in a macOS app its Resources; NEOGECOMP_SHADERS for another folder
std::filesystem::path BuiltInShaders() {
    namespace fs = std::filesystem;
    if (const char *folder = getenv("NEOGECOMP_SHADERS")) {
        return fs::path(folder);
    }
    std::error_code error;
    const char *base = SDL_GetBasePath();
    const fs::path program = base ? fs::path(base) : fs::path(".");
    for (const fs::path &at : {program / "shaders", program / ".." / "Resources" / "shaders"}) {
        if (fs::is_directory(at, error)) {
            return at;
        }
    }
    return program / "shaders";
}

// The preset file the Shader feature's choice `value` names; "" for none (Off; or Your own with none, and `why`).
// Your own: the player's preset named `own` ("": the first found), in this game's shaders folder or the shared one
std::string ShaderPreset(int value, const std::string &settingsPath, const std::string &own, std::string &why) {
    why.clear();
    if (value == kYourOwnShader) {
        const OwnShaderFolders folders = OwnShaderFoldersOf(settingsPath);
        const std::vector<recomp::shaders::Preset> found = recomp::shaders::Find(folders.game, folders.shared);
        const recomp::shaders::Preset *preset = recomp::shaders::Pick(found, own, why);
        if (!preset) {
            why += " (" + recomp::shaders::Utf8(folders.shared) + ")";
        }
        return preset ? recomp::shaders::Utf8(preset->file) : "";
    }
    const int entry = value - 1; // (kShaderPresets' entry)
    if (value < 1 || entry >= static_cast<int>(std::size(kShaderPresets))) {
        return "";
    }
    return (BuiltInShaders() / kShaderPresets[entry]).string();
}

// A preset made for RetroArch's folders (a pack whose paths lead to RetroArch's shaders_slang, as Retro Crisis'),
// drawn from where the player put it: its files looked for in the player's shaders folders, then the port's own
// (recomp-common own_shaders.h's Resolve). `why`: the first one found nowhere.
std::string ResolvedPreset(const std::string &file, const std::string &settingsPath, std::string &why) {
    why.clear();
    if (file.empty()) {
        return file;
    }
    const OwnShaderFolders folders = OwnShaderFoldersOf(settingsPath);
    std::string missing;
    const std::filesystem::path made =
        recomp::shaders::Resolve(recomp::shaders::PathOf(file), {folders.shared, folders.game, BuiltInShaders()}, missing);
    if (!missing.empty()) {
        why = recomp::i18n::TrFormat("{} wasn't found. A pack made for RetroArch needs RetroArch's slang-shaders in the shaders folder too",
                                     {missing});
    }
    return recomp::shaders::Utf8(made);
}

// What the frontend reads the host's devices into, when the game asks
struct Controls {
    Board *board = nullptr;
    const port::BoundTable *table = nullptr;
    const recomp::Bindings *bindings = nullptr;
    SDL_Gamepad *pads[recomp::kBindMaxPlayers] = {}; // (each player's, given out by the frontend; nullptr: none)
    port::TouchControls *touch = nullptr; // (a touch screen's: player 1's, beside the keys and player 1's gamepad)
    bool readThisFrame = false;
    bool coinHeld = false, testHeld = false;
    int coinFrames = 0, testFrames = 0;
    // (a press of the test switch, a tap of F2 or the menu's command, is held at least this long: a game may look for
    // it held for a while, and a change of screen on the way can start the count again. With 300 frames the test menu
    // opens, and stays open while the switch is still held)
    static constexpr int kTestPressFrames = 300;
    bool nineService = true; // (9 is the service switch too, unless a control has been given it)
    uint32_t scripted[2] = {0, 0}, scriptedSystem = 0; // (checks: --press and --system)
    uint64_t reads = 0;
    // What was pressed to close the menu (the button that chose Load state, say) is not the game's until let go: each
    // player's bits kept back. Only that press: the stick's ways, and a button already held as the menu was last shown
    // (the shot held ready, the menu then closed with Esc), are the game's at once. Start and the coin are kept back
    // either way (Start and Select together close the menu)
    uint32_t heldOver[2] = {0, 0}, menuHeld[2] = {0, 0};
    // (Twin stick, the Controls page: the right stick as the way to shoot, port/twin_stick.h)
    uint32_t Aim(int player) const {
        static const size_t at = FeatureIndex("twin_stick");
        return features && at < features->size() && (*features)[at] ? port::AimHeld(pads[player]) : 0u;
    }
    uint32_t HostBits(int player) const {
        return port::BoundBits(*table, *bindings, player, SDL_GetKeyboardState(nullptr), pads[player]) | Aim(player);
    }
    uint32_t HeldNow(int player) const { return HostBits(player) | (player == 0 && touch ? touch->Held() : 0u); }
    void MenuClosed() {
        for (int player = 0; player < 2; player++) {
            const uint32_t ready = (menuHeld[player] & ~(port::kStartBit | port::kCoinBit)) | kInUp | kInDown | kInLeft | kInRight | kInAim;
            heldOver[player] = HeldNow(player) & ~ready;
        }
    }
    // (once round the loop, for when the game reads nothing: the countdown after the menu, stopped, the boot unseen)
    void FollowHeldOver() {
        if (heldOver[0] | heldOver[1]) {
            heldOver[0] &= HeldNow(0);
            heldOver[1] &= HeldNow(1);
        }
    }

    // The controls given instead of the host's (a replay, a game run unseen): players 1 and 2, then the switches
    const uint32_t *forced = nullptr;
    // The features (autofire's, the Controls page: runtime/board_settings.h)
    const std::vector<int> *features = nullptr;
    // (forced controls as held: autofire put in as the frame reads them, as for the host's own. Run-ahead's kept frames)
    bool forcedAutofire = false;

    // The controls as Read would make them now, with nothing changed (the coin's pulse, the test switch's hold): the
    // players' as held (before autofire) and the switches. True when nothing but the players' sticks and buttons is
    // held or under way (no coin, Start, test or service): only then may run-ahead keep its frames
    bool Sample(uint32_t out[3]) const {
        SDL_PumpEvents();
        const bool *keys = SDL_GetKeyboardState(nullptr);
        if (touch && touch->Shown()) {
            return false; // (the touch screen's controls are read once a frame, a tap lasting some frames: not asked twice)
        }
        const uint32_t p1 = (port::BoundBits(*table, *bindings, 0, keys, pads[0]) & ~heldOver[0]) | Aim(0);
        const uint32_t p2 = (port::BoundBits(*table, *bindings, 1, keys, pads[1]) & ~heldOver[1]) | Aim(1);
        out[0] = (p1 & kBoardBits) | scripted[0];
        out[1] = (p2 & kBoardBits) | scripted[1];
        out[2] = scriptedSystem;
        const bool switches = ((p1 | p2) & (port::kStartBit | port::kCoinBit)) || coinHeld || coinFrames > 0 || testFrames > 0 ||
                              keys[SDL_SCANCODE_F2] || keys[SDL_SCANCODE_F3] || (nineService && keys[SDL_SCANCODE_9]);
        return !switches && out[2] == 0;
    }

    void Read() {
        if (readThisFrame) {
            return;
        }
        readThisFrame = true;
        reads++;
        if (forced) {
            board->inputs[0] = forced[0];
            board->inputs[1] = forced[1];
            board->system = forced[2];
            if (forcedAutofire && features) {
                board->inputs[0] = Autofire(board->inputs[0], board->frame, *features);
                board->inputs[1] = Autofire(board->inputs[1], board->frame, *features);
            } else {
                // (Rapid shot is never the board's: controls given as they are, the boot's scripted ones, without it)
                board->inputs[0] &= ~kInRapidShot;
                board->inputs[1] &= ~kInRapidShot;
            }
            return;
        }
        SDL_PumpEvents();
        const bool *keys = SDL_GetKeyboardState(nullptr);
        uint32_t p1 = port::BoundBits(*table, *bindings, 0, keys, pads[0]);
        if (touch) {
            touch->Feed(); // (the fingers as they are now, as the keys are: no frame later)
            p1 |= touch->Read(false);
        }
        uint32_t p2 = port::BoundBits(*table, *bindings, 1, keys, pads[1]);
        heldOver[0] &= p1;
        heldOver[1] &= p2;
        p1 = (p1 & ~heldOver[0]) | Aim(0);
        p2 = (p2 & ~heldOver[1]) | Aim(1);
        board->inputs[0] = (p1 & kBoardBits) | scripted[0];
        board->inputs[1] = (p2 & kBoardBits) | scripted[1];
        if (!features) {
            board->inputs[0] &= ~kInRapidShot;
            board->inputs[1] &= ~kInRapidShot;
        }
        // (autofire: the buttons it is on for let go on some frames while held, by the board's frame number, so a
        // replay of what was read, rewind and run-ahead's frames have the same)
        if (features) {
            board->inputs[0] = Autofire(board->inputs[0], board->frame, *features);
            board->inputs[1] = Autofire(board->inputs[1], board->frame, *features);
        }
        uint32_t system = scriptedSystem;
        system |= (p1 & port::kStartBit) ? kSysStart1 : 0;
        system |= (p2 & port::kStartBit) ? kSysStart2 : 0;
        // (in AES home console mode, Coin is the controller's Select button, held directly; in MVS, a 4-frame coin pulse)
        if (board->aes) {
            if (p1 & port::kCoinBit) {
                system |= NeoGeo::kSelect1;
            }
            if (p2 & port::kCoinBit) {
                system |= NeoGeo::kSelect2;
            }
            coinHeld = false;
            coinFrames = 0;
        } else {
            const bool coin = ((p1 | p2) & port::kCoinBit) != 0;
            if (coin && !coinHeld) {
                coinFrames = 4;
            }
            coinHeld = coin;
            if (coinFrames > 0) {
                coinFrames--;
                system |= kSysCoin1;
            }
        }
        const bool test = keys[SDL_SCANCODE_F2];
        if (test && !testHeld) {
            testFrames = kTestPressFrames;
        }
        testHeld = test;
        if (test || testFrames > 0) {
            system |= kSysTest;
            testFrames -= testFrames > 0;
        }
        if (keys[SDL_SCANCODE_F3] || (nineService && keys[SDL_SCANCODE_9])) {
            system |= kSysService;
        }
        board->system = system;
    }
};

} // namespace

// The sound device's buffer, frames: small, so that little waits there (docs/LAG.md's Sound). On Android it is a
// whole number of the device's own blocks (GameActivity.java's RECOMP_AUDIO_BURST, often 192 or 240), at least
// 10 ms of them: 256, the size elsewhere, is no multiple of those, and AAudio given it (with room for only two) ran
// short at a steady beat, a crackle every half second or so (a Retroid Pocket 5, cps2recomp). NEOGECOMP_AUDIO_FRAMES
// sets it.
static int AudioFrames() {
    if (const char *forced = getenv("NEOGECOMP_AUDIO_FRAMES"); forced && atoi(forced) > 0) {
        return atoi(forced);
    }
#ifdef __ANDROID__
    const char *burstText = getenv("RECOMP_AUDIO_BURST");
    const char *rateText = getenv("RECOMP_AUDIO_RATE");
    const int burst = burstText ? atoi(burstText) : 0;
    const int rate = rateText && atoi(rateText) > 0 ? atoi(rateText) : 48000;
    if (burst <= 0) {
        return rate / 50; // (not told: 20 ms, SDL's own choice on Android)
    }
    const int least = rate / 100;
    return std::max(1, (least + burst - 1) / burst) * burst;
#else
    return 256;
#endif
}

// Online play's own features (port/netplay.h), the game program's: the set's format, the host's choice under Host on the
// launcher's Online page (Collection::online_host_features), and whether the win streaks are shown
std::vector<recomp::FeatureInfo> OnlineFeatures() {
    return {{"online_first_to", "Online", "Set format",
             "The host chooses Casual, or a set of first to 3, 5 or 10 games, before hosting. A game counts when one player beats "
             "the other in versus play (not a draw, not the computer). Both players see the score at the top of the picture (in "
             "Casual, the games each has won). When a set is won its winner is shown; the match's menu (Esc) then has "
             "Rematch, which starts the set again from 0-0 once both players have chosen it. Offline play is unchanged.",
             0, {"Casual", "FT3", "FT5", "FT10"}},
            {"online_side", "Online", "Preferred side",
             "The side you play in a match of two, hosting or joining. If only one player picks a side, they get it; if both "
             "pick the same one, it's chosen at random. With No preference on both, the host is player 1.",
             0, {"No preference", "Player 1", "Player 2"}},
            {"online_hide_streak", "Online", "Hide win streak",
             "In an online match, a player who has won two or more games in a row against the other has it said by their "
             "name (STREAK 3): this hides it.",
             0, {}}};
}

int main(int argc, char **argv) {
    AddProgramFeatures(OnlineFeatures());
#ifdef __ANDROID__
    port::StartOnAndroid();
#else
    port::KeepLogOnCrash(); // (the output written as it goes, so a crash keeps logs/game.log: port/crash_log.h)
    AddProgramFeatures(ArcadeFeatures()); // (not on a phone: it has no arcade monitor)
#endif
    std::string configPath, romFolder = "rom", savesFolder, settingsPath, forcedFeatures;
    int windowSizeW = 0, windowSizeH = 0; // (--window-size)
    std::string shaderFile; // (--shader FILE: that preset, whatever the Shader feature says)
    bool fullscreen = false, mute = false, softwareOnly = false, checkVideo = false, rollbackTest = false;
    uint64_t stopAfter = 0, frameCount = 0, netMenuHostAt = 0, beginNowAt = 0, commandAt = 0, exportAt = 0;
    int commandAtWhich = 0;
    // (checks: --real-time, a run of --frames paced as play is, with its sound; --speed, the Speed row's place;
    // --step-test FRAME:N, stopped at FRAME and then N frames on one at a time, then on as before)
    bool realTime = false;
    int speedAtStart = -1;
    int cpuSpeedOverride = 0;
    uint64_t stepTestAt = 0, stepTestLeft = 0;
    bool play3d = false;    // --play-3d: Play in 3D from the start
    std::string viewKeys;   // --view3d-keys KEYS: the 3D view's own keys pressed in the window, one every half a second
    std::string view3dTest; // --view3d-test PREFIX: the last picture's View in 3D, from the front and turned (port/view3d.h)
    std::map<uint64_t, bool> sceneShots; // (--save-scene FRAME, --record-clip FRAME: the scene export at a frame)
    std::map<uint64_t, std::string> shots, windowShots, gpuWindowShots; // (--window-shot: the window's own pixels, as scaled)
    std::map<uint64_t, std::string> ramDumps;           // (--dump-ram FRAME:file: main RAM as the board holds it, for finding a game's facts)
    std::string windowShotNow, pictureLog; // (--picture-log FILE: a line per frame, the frame and a hash of the picture shown)
    std::string soundLog; // (--sound-log FILE: the sound as the board made it, each frame's, raw: checks)
    std::string startState; // (--load-state FILE: the board as a headless runner's state, at the start)
    std::string sideArtOut; // (--make-side-art FOLDER: the run through game.cfg's side art moments, unseen: port/side_art.h)
    bool hiddenWindow = false, sideArtHere = false, titleHere = false;
    int sideArtRun = -1;
    std::string inputLog; // (--input-log FILE: a line per frame, the board's frame and the controls the game was given: checks)
    std::string stateLog; // (--state-log FILE: a line per game frame, the board's frame and its state's hash after it: checks)
    // (--record-replay FRAME:FILE, --play-replay FRAME:FILE: a replay file recorded from FRAME until the program ends,
    // or played from FRAME: checks)
    std::string replayRecordFile, replayPlayFile;
    uint64_t replayRecordAt = 0, replayPlayAt = 0;
    bool replayAtLaunch = false; // (--replay FILE: the player has played nothing yet, so nothing of theirs is written first)
    // (--record-video FILE: the whole run recorded, from its first frame; --export-video FILE, with --replay: the kept
    // match made into a video with no window, as fast as the machine goes, then the program ends: the launcher's Export)
    std::string recordVideoFile, exportVideoFile;
    std::string soundtrackFolder; // (--soundtrack DIR: custom soundtrack folder; empty: soundtrack beside settings.ini)
    std::string cdDisc, cdFolder; // (--soundtrack-from-disc DISC FOLDER)
    uint64_t saveReplayAt = 0; // (--save-replay FRAME: the Video page's Save replay chosen at that frame: checks)
    struct Held {
        uint64_t from, count;
        uint32_t bits;
        int player;
    };
    std::vector<Held> held;
    // (checks: --drag FRAME:COUNT:X0,Y0:X1,Y1[:HOLD], a finger on the touch screen put down at FRAME at X0,Y0 (the
    // window's width and height 1), moved evenly to X1,Y1 over COUNT frames, held there HOLD frames and lifted; each
    // frame's steering logged)
    struct Drag {
        uint64_t from, count, hold;
        float x0, y0, x1, y1;
    };
    std::vector<Drag> drags;
    struct MenuTest {
        uint64_t frame;
        std::string keys, shot;
    };
    std::vector<MenuTest> menuTests, netMenuTests;
    // --setup-test FRAME:EVENTS:PREFIX (checks): the menu's Set up buttons opened at that frame and EVENTS (comma-separated)
    // sent to it as a player's would be: kKEY (a key down and up, SDL's name: kZ, kReturn), dKEY (down only: held), bNAME
    // (a gamepad button down and up, SDL's name: a, dpup, leftshoulder, start), shotNAME
    // (PREFIX-NAME.png of the panel), proofKEY (the game's own reading of the controls with that key held: what the
    // bindings now make of it), feedKEY (and the game is given those controls from the next frame on)
    struct SetupTest {
        uint64_t frame;
        std::string events, prefix;
    };
    std::vector<SetupTest> setupTests;
    port::OnlineOptions online; // (--host, --join, --net-*: port/online.h)
    for (int i = 1; i < argc; i++) {
        if (online.Take(argc, argv, i)) {
            continue;
        }
        const std::string a = argv[i];
        if (a == "--list-features") {
            if (!BoardSettingsProblem().empty()) {
                fprintf(stderr, "%s\n", BoardSettingsProblem().c_str()); // (game.cfg's board options: runtime/board_settings.h)
                return 1;
            }
            fputs(port::LauncherFeatureList().c_str(), stdout); // (the launcher's Settings page, and its note)
            return 0;
        }
        if (a == "--list-songs") {
            fputs(port::NamedSongs().c_str(), stdout);
            return 0;
        }
        if (a == "--game" && i + 1 < argc) {
            configPath = argv[++i];
        } else if (a == "--roms" && i + 1 < argc) {
            romFolder = argv[++i];
        } else if (a == "--guest" && i + 1 < argc) { // (another game's ROM set, for its stages: ID=PATH, runtime/guest.h)
            const std::string set = argv[++i];
            if (const size_t eq = set.find('='); eq != std::string::npos) {
                guest::SetFor(set.substr(0, eq), set.substr(eq + 1));
            }
        } else if (a == "--settings" && i + 1 < argc) {
            settingsPath = argv[++i];
        } else if (a == "--saves" && i + 1 < argc) {
            savesFolder = argv[++i];
        } else if (a == "--soundtrack" && i + 1 < argc) {
            soundtrackFolder = argv[++i];
        } else if (a == "--soundtrack-from-disc" && i + 2 < argc) {
            cdDisc = argv[++i]; // (the launcher's From a disc: a custom soundtrack made in FOLDER from it, port/ngcd_soundtrack.h, port/ps2_soundtrack.h)
            cdFolder = argv[++i];
        } else if (a == "--fullscreen") {
            fullscreen = true;
        } else if (a == "--mute") {
            mute = true;
        } else if (a == "--software") {
            softwareOnly = true; // (the software model's picture through SDL's renderer: the reference)
        } else if (a == "--check-video") {
            checkVideo = true; // (the software model run beside the GPU, and the two pictures compared each frame)
        } else if (a == "--frames" && i + 1 < argc) {
            stopAfter = strtoull(argv[++i], nullptr, 0); // (checks: quit after this many frames)
        } else if (a == "--shot" && i + 1 < argc) {
            const std::string v = argv[++i]; // FRAME:file.png (the picture as the window shows it)
            shots[strtoull(v.substr(0, v.find(':')).c_str(), nullptr, 0)] = v.substr(v.find(':') + 1);
        } else if (a == "--gpu-window-shot" && i + 1 < argc) {
            const std::string v = argv[++i]; // FRAME:file.png (checks: the whole window as the GPU draws it, backdrop and layers too)
            gpuWindowShots[strtoull(v.substr(0, v.find(':')).c_str(), nullptr, 0)] = v.substr(v.find(':') + 1);
        } else if (a == "--save-scene" && i + 1 < argc) {
            sceneShots[strtoull(argv[++i], nullptr, 0)] = false; // (checks: Save scene at this frame)
        } else if (a == "--record-clip" && i + 1 < argc) {
            sceneShots[strtoull(argv[++i], nullptr, 0)] = true; // (checks: Record clip from this frame)
        } else if (a == "--play-3d") {
            play3d = true;
        } else if (a == "--view3d-keys" && i + 1 < argc) {
            viewKeys = argv[++i]; // (checks, with a window: v View in 3D opened from the menu, else a key's own letter, or 1 Escape, 2 F12, 3 Tab, 5 F5, 9 F9)
        } else if (a == "--view3d-test" && i + 1 < argc) {
            view3dTest = argv[++i]; // (checks: PREFIX-front.png and others, and how long each took; no window needed)
        } else if (a == "--dump-ram" && i + 1 < argc) {
            const std::string v = argv[++i];
            ramDumps[strtoull(v.substr(0, v.find(':')).c_str(), nullptr, 0)] = v.substr(v.find(':') + 1);
        } else if (a == "--picture-log" && i + 1 < argc) {
            pictureLog = argv[++i];
        } else if (a == "--sound-log" && i + 1 < argc) {
            soundLog = argv[++i];
        } else if (a == "--load-state" && i + 1 < argc) {
            startState = argv[++i]; // (checks, profiling: the board from a state the headless runner saved, --save-state)
        } else if (a == "--input-log" && i + 1 < argc) {
            inputLog = argv[++i];
        } else if (a == "--state-log" && i + 1 < argc) {
            stateLog = argv[++i];
        } else if ((a == "--replay" || a == "--match-replay") && i + 1 < argc) {
            replayPlayAt = 1; // (the launcher's Tools tab, Watch: a replay file played from the start, nothing played before it)
            replayPlayFile = argv[++i];
            replayAtLaunch = true;
        } else if ((a == "--record-replay" || a == "--play-replay") && i + 1 < argc) {
            const std::string v = argv[++i];
            (a == "--record-replay" ? replayRecordAt : replayPlayAt) = strtoull(v.substr(0, v.find(':')).c_str(), nullptr, 0);
            (a == "--record-replay" ? replayRecordFile : replayPlayFile) = v.substr(v.find(':') + 1);
        } else if (a == "--window-shot" && i + 1 < argc) {
            const std::string v = argv[++i];
            windowShots[strtoull(v.substr(0, v.find(':')).c_str(), nullptr, 0)] = v.substr(v.find(':') + 1);
        } else if ((a == "--press" || a == "--system") && i + 1 < argc) {
            unsigned long long from = 0, count = 1;
            unsigned bits = 0;
            int player = 1;
            sscanf(argv[++i], "%llu:%llu:%i:%d", &from, &count, &bits, &player); // (checks: FRAME:COUNT:BITS[:PLAYER])
            held.push_back({from, count, bits, a == "--system" ? -1 : (player == 2 ? 1 : 0)});
        } else if (a == "--drag" && i + 1 < argc) {
            Drag d{};
            unsigned long long from = 0, count = 1, hold = 0;
            sscanf(argv[++i], "%llu:%llu:%f,%f:%f,%f:%llu", &from, &count, &d.x0, &d.y0, &d.x1, &d.y1, &hold);
            d.from = from;
            d.count = std::max(1ull, count);
            d.hold = hold;
            drags.push_back(d);
        } else if (a == "--menu" && i + 1 < argc) {
            const std::string v = argv[++i]; // FRAME:KEYS:shot.png (u d l r c b n p: the menu's buttons, n and p the tab after and before; w the window shot; 0-9 a finger's tap at that tenth of the way down), for checks
            const size_t c1 = v.find(':'), c2 = v.find(':', c1 + 1);
            menuTests.push_back({strtoull(v.substr(0, c1).c_str(), nullptr, 0), v.substr(c1 + 1, c2 - c1 - 1), v.substr(c2 + 1)});
        } else if (a == "--net-menu" && i + 1 < argc) {
            const std::string v = argv[++i]; // FRAME:KEYS (online: the match's menu opened at that frame and its buttons pressed, u d l r c b n p as --menu's, x closes it; left open unless it closes), for checks
            const size_t c1 = v.find(':');
            netMenuTests.push_back({strtoull(v.substr(0, c1).c_str(), nullptr, 0), c1 == std::string::npos ? "" : v.substr(c1 + 1), ""});
        } else if (a == "--setup-test" && i + 1 < argc) {
            const std::string v = argv[++i];
            const size_t c1 = v.find(':'), c2 = v.find(':', c1 + 1);
            setupTests.push_back({strtoull(v.substr(0, c1).c_str(), nullptr, 0), v.substr(c1 + 1, c2 - c1 - 1), v.substr(c2 + 1)});
        } else if (a == "--rollback-test") {
            rollbackTest = true; // (checks: every frame run first with other controls, and put back: online play's rollback)
        } else if (a == "--shader" && i + 1 < argc) {
            shaderFile = argv[++i]; // (a RetroArch shader preset, .slangp)
        } else if (a == "--net-menu-host" && i + 1 < argc) {
            netMenuHostAt = strtoull(argv[++i], nullptr, 0); // (tests: the menu's Host a match chosen at this frame)
        } else if (a == "--real-time") {
            realTime = true;
        } else if (a == "--speed" && i + 1 < argc) {
            speedAtStart = atoi(argv[++i]);
        } else if (a == "--cpu-speed" && i + 1 < argc) {
            cpuSpeedOverride = atoi(argv[++i]);
        } else if (a == "--step-test" && i + 1 < argc) {
            unsigned long long at = 0, count = 0;
            sscanf(argv[++i], "%llu:%llu", &at, &count);
            stepTestAt = at;
            stepTestLeft = count;
        } else if (a == "--record-video" && i + 1 < argc) {
            recordVideoFile = argv[++i];
        } else if (a == "--save-replay" && i + 1 < argc) {
            saveReplayAt = strtoull(argv[++i], nullptr, 0);
        } else if (a == "--export-video" && i + 1 < argc) {
            exportVideoFile = argv[++i];
        } else if (a == "--export-pictures" && i + 1 < argc) {
            exportAt = strtoull(argv[++i], nullptr, 0); // (tests: the Capture tab's Export pictures chosen at this frame)
        } else if (a == "--begin-now" && i + 1 < argc) {
            beginNowAt = strtoull(argv[++i], nullptr, 0); // (tests: the menu's Begin at the stage chosen at this frame)
        } else if (a == "--command" && i + 1 < argc) {
            // (tests: the game's menu command N, an alternative mode's row, at FRAME)
            sscanf(argv[++i], "%llu:%d", reinterpret_cast<unsigned long long *>(&commandAt), &commandAtWhich);
        } else if (a == "--window-size" && i + 1 < argc) {
            sscanf(argv[++i], "%dx%d", &windowSizeW, &windowSizeH); // (checks: the window's size in points, WxH)
        } else if (a == "--make-side-art" && i + 1 < argc) {
            sideArtOut = argv[++i];
        } else if (a == "--make-side-art-here") {
            sideArtHere = true; // (the launcher's Make side art: into the saves folder's side-art/, unless made already)
        } else if (a == "--make-title-here") {
            titleHere = true; // (the launcher's Title screens: the title picture into the saves folder, unless made already)
        } else if (a == "--side-art-run" && i + 1 < argc) {
            sideArtRun = atoi(argv[++i]); // (--make-side-art's: only the moments of this run of theirs, port/side_art.h)
        } else if (a == "--features" && i + 1 < argc) {
            forcedFeatures = argv[++i]; // name=N (or a choice by name),name,-name whatever settings.ini says (checks)
        }
    }
    if (!exportVideoFile.empty()) {
        if (replayPlayFile.empty()) {
            fprintf(stderr, "--export-video: needs --replay FILE\n");
            return 1;
        }
        // (no window shown, no sound played, as fast as the machine goes: a check's run, which ends when the replay does)
        hiddenWindow = true;
        mute = true;
        softwareOnly = true;
        stopAfter = UINT64_MAX / 2;
    }
    if (port::kInterpretedBuild) {
        fprintf(stderr, "%s\n", port::kInterpretedLog); // (the game runs on the interpreters: port/build_note.h)
    }
    if (sideArtOut.empty() && !sideArtHere && !titleHere) {
        LoadUserCheats(settingsPath); // (before the features are first asked for)
    }
    GameConfig config;
    std::string error;
    auto board = std::make_unique<Board>();
    Hw hw(board);
    bool ok = true;
    if (configPath.empty()) {
        ParseGameConfig(BuiltInGameConfig(), config);
        if (config.count("id") && recomp::StartLauncher(argc, config.at("id"), "neogecomp-launcher")) {
            return 0;
        }
    } else {
        ok = ReadGameConfig(configPath, config, error);
    }
    if (ok && !BoardSettingsProblem().empty()) {
        error = BoardSettingsProblem(); // (a declaration in game.cfg that could not be read: runtime/board_settings.h)
        ok = false;
    }
    if (ok && !cdDisc.empty()) {
        // (no set, no window: the folder made, a line for each step, and the game ends: 0 made, 2 no such soundtrack)
        const auto &cd = ThisGame().cd;
        const auto &ps2 = ThisGame().ps2;
        if (cd.songs.empty() && !ps2.archive) {
            fprintf(stderr, "This game has no soundtrack made from a disc.\n");
            return 2;
        }
        const auto say = [](const std::string &line) {
            printf("%s\n", line.c_str());
            fflush(stdout);
        };
        // (a game with both: the PlayStation 2's if that is the disc, or the image can only be one, an .iso having no
        // music tracks; the Neo Geo CD's otherwise)
        const bool iso = cdDisc.size() > 4 && SDL_strcasecmp(cdDisc.c_str() + cdDisc.size() - 4, ".iso") == 0;
        const bool isPs2 = ps2.archive && (cd.songs.empty() || iso || port::IsPs2Disc(ps2, cdDisc));
        if (!(isPs2 ? port::MakePs2Soundtrack(ps2, ThisGame().songs, cdDisc, cdFolder, say, error)
                    : port::MakeCdSoundtrack(cd, cdDisc, cdFolder, say, error))) {
            fprintf(stderr, "%s\n", error.c_str());
            return 1;
        }
        printf("Made the %s soundtrack in %s\n", isPs2 ? "PlayStation 2" : "Neo Geo CD", cdFolder.c_str());
        return 0;
    }
    guest::SetsIn(romFolder);
    guest::Look();
    if (!ok || !LoadSet(romFolder, config, *board, error)) {
        fprintf(stderr, "%s\n", error.c_str());
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "neogecomp", error.c_str(), nullptr);
        return 1;
    }
    const int rotate = atoi(config["rotate"].c_str());
    const std::string gameId = config.count("id") ? config["id"] : "neogeo";
    // Side art's moments (port/side_art.h); with --make-side-art the run is theirs: from the power on with the board's
    // settings as a new board has them, free play and the moments' features and controls, no window shown, no sound,
    // and each moment's picture written; then the program ends
    const port::SideArtPlan sideArtPlan = port::ReadSideArtPlan(config);
    std::multimap<uint64_t, const port::SideArtMoment *> sideArtAt; // (several may share a frame)
    size_t sideArtSaved = 0;
    const std::vector<std::string> sideArtRuns = sideArtPlan.Runs();
    // The title screen picture (the launcher's Title screens, Filter & Sort > Pictures > Title screen): the game run unseen
    // and unheard from power-on to game.cfg's title_screen frame (no controls but title_press's, as --system and --press
    // have them: FRAME:COUNT:BITS, "s" before one for the system's), its picture written to the saves folder's title.png
    if (titleHere) {
        const std::string out = (savesFolder.empty() ? std::string(".") : savesFolder) + "/title.png";
        const uint64_t at = config.count("title_screen") ? strtoull(config["title_screen"].c_str(), nullptr, 0) : 0;
        if (at == 0) {
            printf("title: this game has no title_screen\n");
            return 0;
        }
        if (FILE *made = fopen(out.c_str(), "rb")) {
            fclose(made);
            printf("title: made already in %s\n", out.c_str());
            return 0;
        }
        std::error_code folderError;
        std::filesystem::create_directories(std::filesystem::path(out).parent_path(), folderError);
        settingsPath.clear();
        // (free play on: its first choice, 0; as side art's run, run-ahead off: its scripted controls are read as the frames run)
        forcedFeatures = "free_play=0,-run_ahead";
        mute = true;
        softwareOnly = true;
        hiddenWindow = true;
        held.clear();
        std::stringstream presses(config.count("title_press") ? config["title_press"] : std::string());
        for (std::string p; presses >> p;) {
            const bool system = p[0] == 's';
            unsigned long long from = 0, count = 1;
            unsigned bits = 0;
            sscanf(p.c_str() + (system ? 1 : 0), "%llu:%llu:%i", &from, &count, &bits);
            held.push_back({from, count, bits, system ? -1 : 0});
        }
        shots[at] = out;
        stopAfter = std::max(stopAfter, at + 1);
    }
    if (sideArtHere) {
        sideArtOut = (savesFolder.empty() ? std::string(".") : savesFolder) + "/side-art";
        if (!sideArtPlan.moments.empty() && port::SideArtMade(sideArtOut, sideArtPlan)) {
            printf("side art: made already in %s\n", sideArtOut.c_str());
            return 0;
        }
    }
    if (!sideArtOut.empty()) {
        if (sideArtPlan.moments.empty()) {
            fprintf(stderr, "side art: none for this game (game.cfg has no side_art_1)\n");
            return 2;
        }
        // (a pixel's shape, which a run of several writes in .pixel-shape for the one making them)
        auto pixelShape = [&]() {
            double aspect = 1;
            if (FILE *f = fopen((sideArtOut + "/.pixel-shape").c_str(), "r")) {
                if (fscanf(f, "%lf", &aspect) != 1) {
                    aspect = 1;
                }
                fclose(f);
            }
            return aspect;
        };
        if (sideArtRuns.size() > 1 && sideArtRun < 0) {
            // (moments that need runs of their own: this program run again for each, one after another, then
            // side-art.txt once every picture is made)
            std::vector<std::string> args = {argv[0], "--make-side-art", sideArtOut, "--side-art-run", "0"};
            if (romFolder != "rom") {
                args.insert(args.end(), {"--roms", romFolder});
            }
            if (!configPath.empty()) {
                args.insert(args.end(), {"--game", configPath});
            }
            for (size_t r = 0; r < sideArtRuns.size(); r++) {
                args[4] = std::to_string(r);
                std::vector<const char *> list;
                for (const std::string &arg : args) {
                    list.push_back(arg.c_str());
                }
                list.push_back(nullptr);
                SDL_Process *run = SDL_CreateProcess(list.data(), false);
                int code = 1;
                if (!run || !SDL_WaitProcess(run, true, &code) || code != 0) {
                    fprintf(stderr, "side art: run %zu of %zu failed\n", r + 1, sideArtRuns.size());
                    if (run) {
                        SDL_DestroyProcess(run);
                    }
                    return 1;
                }
                SDL_DestroyProcess(run);
                port::FinishSideArt(sideArtOut, sideArtPlan, pixelShape(), r + 1 == sideArtRuns.size()); // (the game shows them so far)
            }
            printf("side art: %zu pictures in %zu runs in %s\n", sideArtPlan.moments.size(), sideArtRuns.size(), sideArtOut.c_str());
            return 0;
        }
        const size_t run = sideArtRun < 0 ? 0 : static_cast<size_t>(sideArtRun);
        if (run >= sideArtRuns.size()) {
            fprintf(stderr, "side art: there is no run %zu\n", run);
            return 2;
        }
        const port::SideArtMoment *first = nullptr;
        for (const port::SideArtMoment &m : sideArtPlan.moments) {
            if (m.Run() == sideArtRuns[run] && !first) {
                first = &m;
            }
        }
        settingsPath.clear();
        // (run-ahead off: the run's scripted controls are read as the frames run, none run again)
        forcedFeatures = "free_play=0,-run_ahead" + // (free play on: its first choice, 0)
                         (sideArtPlan.features.empty() ? std::string() : "," + sideArtPlan.features) +
                         (first->features.empty() ? std::string() : "," + first->features);
        mute = true;
        softwareOnly = true;
        hiddenWindow = true;
        held.clear();
        std::stringstream presses(first->press);
        for (std::string p; presses >> p;) {
            const bool system = p[0] == 's';
            unsigned long long from = 0, count = 1;
            unsigned bits = 0;
            int player = 1;
            unsigned long long every = 0, until = 0; // (:EVERY:UNTIL: pressed again every EVERY frames up to UNTIL)
            sscanf(p.c_str() + (system ? 1 : 0), "%llu:%llu:%i:%d:%llu:%llu", &from, &count, &bits, &player, &every, &until);
            for (unsigned long long at = from; at == from || (every && at <= until); at += every ? every : 1) {
                held.push_back({at, count, bits, system ? -1 : (player == 2 ? 1 : 0)});
            }
        }
        for (const port::SideArtMoment &m : sideArtPlan.moments) {
            if (m.Run() == sideArtRuns[run]) {
                sideArtAt.emplace(m.frame, &m);
                stopAfter = std::max(stopAfter, m.frame + 1);
            }
        }
    }

    // The features, as settings.ini (from the launcher) has them
    SetSavesDir(savesFolder);
    std::vector<int> features(AllFeatures().size(), 0);
    // The features as the game's tools have them: the player's own; but while a kept match is watched (Watching()), the
    // training readouts that only show things are the Replay viewer page's switches' (replay_hit_boxes, ...), whatever the
    // Training page says, as cps2recomp's FeatureValue has them. A readout the training page has "On" first has On at 0
    std::vector<int> viewed;
    std::vector<std::pair<size_t, size_t>> viewing; // (each readout's feature and its switch's place)
    const auto hooked = [&]() -> const std::vector<int> & {
        if (!Watching()) {
            return features;
        }
        if (viewing.empty()) {
            for (const char *shown : kReplayShown) {
                const size_t to = FeatureIndex(shown), from = FeatureIndex(std::string("replay_") + shown);
                if (to < features.size() && from < features.size()) {
                    viewing.push_back({to, from});
                }
            }
        }
        viewed = features;
        for (const auto &[to, from] : viewing) {
            const recomp::FeatureInfo &f = AllFeatures()[to];
            const bool onFirst = f.choices.size() == 2 && f.choices[0] == "On";
            viewed[to] = onFirst ? (features[from] ? 0 : 1) : features[from];
        }
        return viewed;
    };
    // (the menu's colours, its cog: one choice for the collection's games, kept beside the launcher's settings)
#ifdef __ANDROID__
    recomp::KeepTheme(settingsPath); // (no desktop to show the themes' folder on)
#else
    recomp::KeepTheme(settingsPath, recomp::sdl::OpenFolder);
#endif
    if (!settingsPath.empty()) {
        recomp::Ini ini(settingsPath);
        ini.load();
        // (a file from before a choice was kept by name, the Shader's: made over once, recomp-common/settings.h)
        if (recomp::MigrateFeatures(ini, AllFeatures())) {
            ini.save();
        }
        // (a file from before the dummy's six switches (Stands, Crouches, Jumps, Record, Replay, Replay any slot) were one
        // choice, "Dummy does": the one that was on is the choice, and the old keys emptied)
        {
            static const char *const kOld[] = {"dummy_stand", "dummy_crouch", "dummy_jump", "dummy_record", "dummy_replay", "dummy_replay_any"};
            bool had = false;
            int chosen = 0;
            for (size_t n = 0; n < std::size(kOld); n++) {
                if (const std::string old = ini.get("features", kOld[n]); !old.empty()) {
                    had = true;
                    if (!chosen && !recomp::SettingOff(old)) {
                        chosen = static_cast<int>(n) + 1;
                    }
                    ini.set("features", kOld[n], "");
                }
            }
            if (had) {
                if (ini.get("features", "dummy_does").empty() && chosen) {
                    ini.set("features", "dummy_does", std::to_string(chosen));
                }
                ini.save();
            }
        }
        features = recomp::FeatureValues(ini, AllFeatures());
    } else {
        for (size_t i = 0; i < features.size(); i++) {
            features[i] = (AllFeatures()[i].flags & recomp::kFeatureEnhanced) ? 1 : 0;
        }
    }
    // (name=N, or a choice by its name: shader=crt-newpixie)
    for (size_t from = 0; !forcedFeatures.empty() && from <= forcedFeatures.size();) {
        const size_t comma = forcedFeatures.find(',', from);
        std::string name = forcedFeatures.substr(from, comma == std::string::npos ? std::string::npos : comma - from);
        int value = 1;
        if (!name.empty() && name[0] == '-') {
            name.erase(0, 1);
            value = 0;
        }
        std::string text;
        if (const size_t equals = name.find('='); equals != std::string::npos) {
            text = name.substr(equals + 1);
            value = atoi(text.c_str());
            name.resize(equals);
        }
        if (const size_t at = FeatureIndex(name); at < features.size()) {
            const std::vector<std::string> &ids = AllFeatures()[at].ids;
            if (const auto id = std::find(ids.begin(), ids.end(), text); !text.empty() && id != ids.end()) {
                value = static_cast<int>(id - ids.begin());
            }
            features[at] = value;
        }
        if (comma == std::string::npos) {
            break;
        }
        from = comma + 1;
    }
    // The Renderer setting (Display page): the software model's picture in place of the GPU's. Read here once: the
    // window and the picture's whole path are made for one or the other, so a change in the menu waits for the next
    // start (said when it is made). --software chooses Software whatever the setting says
    const size_t rendererAt = FeatureIndex("renderer");
    const size_t systemModeAt = FeatureIndex("system_mode");
    const size_t regionAt = FeatureIndex("region");
    auto regionChosen = [&features, regionAt]() {
        return regionAt < features.size() ? static_cast<Board::Region>(std::clamp(features[regionAt], 0, 3)) : Board::Region::Bios;
    };
    const bool aesAtStart = !online.wanted && systemModeAt < features.size() && features[systemModeAt] == 1 && board->HasAesBios();
    // Start in (Training: the game's command begun at once, as the menu's Start training), unless the program was
    // started for something else: online play, AES home console mode (unless the command's board is an MVS's), a replay,
    // a state, a check's own command
    if (ThisGame().startCommand && !online.wanted && !replayPlayAt && !replayRecordAt && startState.empty() && !commandAt &&
        !beginNowAt) {
        if (const int which = ThisGame().startCommand(features);
            which >= 0 && (!aesAtStart || (ThisGame().commandOnMvs && ThisGame().commandOnMvs(which)))) {
            commandAt = 1;
            commandAtWhich = which;
        }
    }
    const int rendererAtStart = rendererAt < features.size() ? features[rendererAt] : 0;
    if (rendererAtStart == 1 && !softwareOnly) {
        softwareOnly = true;
        printf("renderer: software (the Renderer setting)\n");
    } else if (softwareOnly) {
        printf("renderer: software (--software)\n");
    }
    fflush(stdout);

    // The Arcade monitor page's two choices and what follows from them (none on a phone: all off)
    auto arcadeChoices = [&]() {
        auto value = [&](const char *name) {
            const size_t at = FeatureIndex(name);
            return at < features.size() ? features[at] : 0;
        };
        recomp::sdl::ArcadeChoices choices;
        const int output = std::clamp(value("crt_output"), 0, 2);
        choices.mode = recomp::sdl::CrtMode(output);
        choices.screen = recomp::sdl::CrtScreen(value("crt_display"), output);
        choices.switchres = recomp::sdl::SwitchresBuilt() && output != 0;
        choices.monitor = recomp::sdl::CrtMonitorPreset(output);
        choices.boardPace = false; // (synced to the screen in an arcade mode: at the board's rate where Switchres made it)
        return choices;
    };
    // The arcade monitor (recomp-common/arcade_screen.h): the window's full screen in the board's mode, the frames
    // synced to the screen's refreshes there with a frame delay, and the desktop's mode put back at the end
    recomp::sdl::ArcadeScreen arcade(kArcadeBoard);
    // Full screen as the Display page's "Full screen as" says: SDL's full screen, or a window with no edges as large as
    // the screen (recomp-common/borderless.h). Never with the arcade monitor's modes, which always take the screen over
    recomp::sdl::BorderlessWindow borderless;
    auto isFullScreen = [&](SDL_Window *w) { return borderless.IsFullScreen(w); };
#ifdef __ANDROID__
    auto goFullScreen = [&](SDL_Window *, bool) {}; // (a phone: its one screen, full)
    auto borderlessChosen = [&]() { return false; };
#else
    auto borderlessChosen = [&]() {
        const size_t at = FeatureIndex(recomp::sdl::kBorderlessFeature);
        return at < features.size() && features[at] == 1 && arcadeChoices().mode == recomp::sdl::ArcadeMode::Off;
    };
    // Full screen (`full`) or a window again, either way as chosen now; the arcade mode given or taken back with it
    auto goFullScreen = [&](SDL_Window *w, bool full) {
        borderless.Go(w, full, borderlessChosen(), recomp::sdl::BorderlessWindow::DisplayOf(w), [&](SDL_Window *at, bool entering) {
            if (entering || recomp::sdl::SwitchresActive()) {
                arcade.SetFullscreen(at, arcadeChoices(), entering); // (a window again: the desktop's own mode back)
            }
        });
    };
#endif

    // The EEPROM (the game's settings and scores): from the saves folder when there, written back when it changes
    // (a country chosen that is not the BIOS's own, the Region feature, has a battery RAM of its own, as another board would:
    // the BIOS keeps there each game's settings, which many cartridges have different for each country, as it first saw them)
    if (regionChosen() != Board::Region::Bios) {
        board->region = regionChosen();
        board->Reset();
    }
    auto eepromPathNow = [&]() -> std::string {
        if (savesFolder.empty()) {
            return {};
        }
        const Board::Region region = board->region == board->BiosRegion() ? Board::Region::Bios : board->region;
        return savesFolder + (region == Board::Region::Japan    ? "/eeprom-japan.bin"
                              : region == Board::Region::Usa    ? "/eeprom-usa.bin"
                              : region == Board::Region::Europe ? "/eeprom-europe.bin"
                                                                : "/eeprom.bin");
    };
    auto loadEeprom = [&]() {
        std::vector<uint8_t> data;
        size_t size = 0;
        uint8_t *saved = hw.Saved(size);
        if (const std::string path = eepromPathNow(); !path.empty() && ReadWholeFile(path, data) && data.size() == size) {
            std::memcpy(saved, data.data(), size);
            // (a game locked on its copied board warning by 0.2.0's overclock at its first start: let go)
            if (board->ClearCopyNote()) {
                printf("battery RAM: the game's note of a copied board taken out (its first start was overclocked)\n");
            }
        }
    };
    loadEeprom();
    // ... and the home console's memory card (System mode: AES), where its games save (memcard.bin: 2 KB, as the MiSTer
    // core keeps it)
    const std::string cardPath = savesFolder.empty() ? std::string() : savesFolder + "/memcard.bin";
    if (!cardPath.empty()) {
        std::vector<uint8_t> data;
        if (ReadWholeFile(cardPath, data) && data.size() == board->card.size()) {
            board->card = data;
        }
    }
    // ... and a board's flash memory, the blocks the game has written (Hw::kFlashFile: none on the Neo Geo)
    const std::string flashPath = savesFolder.empty() || !Hw::kFlashFile ? std::string() : savesFolder + "/" + Hw::kFlashFile;
    std::vector<uint8_t> flashOnDisk, flashSeen; // (as last read or written; as the last look found it)
    if (!flashPath.empty() && ReadWholeFile(flashPath, flashOnDisk) && !flashOnDisk.empty() && !hw.PutFlash(flashOnDisk)) {
        // (not whole, or not this board's: put aside, never written over, and the game begins with its flash as new)
        fprintf(stderr, "%s cannot be used: kept as %s.bad\n", flashPath.c_str(), Hw::kFlashFile);
        ReplaceFileWith(flashPath, flashPath + ".bad");
        flashOnDisk.clear();
    }
    // ... and the score table of a game whose board forgets it (scores.bin: runtime/score_table.h)
    ScoreTable scores;
    const std::string scoresPath = savesFolder.empty() ? std::string() : savesFolder + "/scores.bin";
    uint32_t scoreBase = 0;
    if (!scoresPath.empty() && hw.ScoreRam(scoreBase)) {
        if (!scores.Declare(config.count("score_table") ? config["score_table"] : "", config.count("score_high") ? config["score_high"] : "")) {
            fprintf(stderr, "game.cfg: score_table cannot be read\n");
        }
        std::vector<uint8_t> data;
        if (scores.Any() && ReadWholeFile(scoresPath, data) && !scores.Read(data)) {
            fprintf(stderr, "%s cannot be used: kept as scores.bin.bad\n", scoresPath.c_str());
            ReplaceFileWith(scoresPath, scoresPath + ".bad");
        }
    }
    bool scoresOff = false; // (in an online match)
    bool replayShown = false; // (a replay playing: the board is the replay's, and nothing of it is kept)
    // Before every frame the board runs, shown or not: the score table put back, then the game's own
    auto beforeFrame = [&]() {
        if (cpuSpeedOverride > 0) {
            board->SetCpuSpeed(cpuSpeedOverride);
        } else {
            const size_t slowAt = FeatureIndex(ToolkitFeature::Slowdown);
            hw.SetTiming(slowAt < features.size() ? features[slowAt] : 0);
        }
        const size_t oneLessAt = FeatureIndex(ToolkitFeature::OneFrameLess);
        board->oneFrameLess = oneLessAt < features.size() && features[oneLessAt] != 0;
        if (scores.Any() && !scoresOff) {
            scores.BeforeFrame(hw.ScoreRam(scoreBase), scoreBase);
        }
        if (ThisGame().beforeFrame) {
            ThisGame().beforeFrame(*board, hooked());
        }
        // (the player's own cheats: never in an online match, nor in a Score attack; and not before the BIOS has the game
        // running, its mode at 10FD80 being 82 then in every game: the board and then the game test the work RAM as they
        // start, and a value held in it would fail the test and stop the game there)
        if (!g_userCheatNames.empty() && board->ram[0xFD80] == 0x82 && !scoresOff && !(ThisGame().noCheats && ThisGame().noCheats(*board))) {
            static const std::vector<size_t> at = [] {
                std::vector<size_t> places;
                for (const std::string &name : g_userCheatNames) {
                    places.push_back(FeatureIndex(name));
                }
                return places;
            }();
            static std::vector<int> chosen;
            chosen.clear();
            for (const size_t i : at) {
                chosen.push_back(i < features.size() ? features[i] : 0);
            }
            g_userCheats.BeforeFrame(board->ram.data(), board->frame, chosen);
        }
    };
    auto saveScores = [&]() {
        if (!scores.Any() || scoresOff || replayShown || !scores.Look(hw.ScoreRam(scoreBase), scoreBase)) {
            return;
        }
        const std::vector<uint8_t> data = scores.File();
        const std::string temp = scoresPath + ".new";
        if (FILE *f = OpenFile(temp, "wb")) {
            const bool wrote = fwrite(data.data(), 1, data.size(), f) == data.size();
            if (fclose(f) == 0 && wrote) {
                ReplaceFileWith(temp, scoresPath);
            }
        }
    };
    // The Board page's settings (runtime/board_settings.h): put in over the board's own as the board is made, and the
    // board's own kept in the saves folder. A store the game has never written (before the game's first power on) has the game's first power on run unseen first, on a board of its own, so that the game's own settings
    // are there to be changed and the game does not write them over
    BoardSettingsInPlay boardSettings;
    auto boardSettingsLoaded = [&]() {
        boardSettings.Loaded(hw.Store());
        if (!BoardSettingsInPlay::AnyChosen(features) || !StoreBlank(hw.Store())) {
            return;
        }
        auto first = std::make_unique<Board>();
        std::string why;
        if (LoadSet(romFolder, config, *first, why)) {
            if (board->region != Board::Region::Bios) {
                first->region = board->region;
                first->Reset();
            }
            Hw firstHw(first);
            Hw::StartCpu(*first);
            // (written once what it holds has stood for two seconds: an EEPROM's every word, a battery RAM's settings,
            // the rest of it being the game's work)
            auto look = [&]() {
                const SettingsStore store = firstHw.Store();
                std::vector<uint32_t> now;
                if (store.words) {
                    now.assign(store.words, store.words + store.wordCount);
                } else {
                    for (const BoardSetting &setting : BoardSettings()) {
                        now.push_back(SettingValue(store, setting));
                    }
                }
                return now;
            };
            std::vector<uint32_t> before;
            uint64_t still = 0, ran = 0;
            auto written = [&]() {
                return !StoreBlank(firstHw.Store()) && std::any_of(before.begin(), before.end(), [](uint32_t v) { return v != 0; });
            };
            for (; ran < 3600 && (!written() || still < 120); ran++) {
                first->RunFrame();
                std::vector<uint32_t> now = look();
                still = now == before ? still + 1 : 0;
                before.swap(now);
            }
            size_t size = 0, firstSize = 0;
            uint8_t *saved = hw.Saved(size);
            const uint8_t *firstSaved = firstHw.Saved(firstSize);
            if (written() && firstSize == size) {
                std::memcpy(saved, firstSaved, size);
                printf("board settings: the game's own written at its first power on (%llu frames, unseen)\n", static_cast<unsigned long long>(ran));
            }
        }
        boardSettings.Loaded(hw.Store());
    };
    boardSettingsLoaded();
    {
        SettingsStore store = hw.Store();
        boardSettings.Apply(store, features);
    }
    bool netGuest = false; // (in another's online match: the EEPROM is the host's, never written here)
    // (in play the flash is written out once two looks, five seconds apart, find it the same: a game erases a block and
    // then programs its pages over some frames, and half of that is no use; at the end it is written as it is)
    auto saveFlash = [&](bool atEnd) {
        if (flashPath.empty() || netGuest || replayShown) {
            return;
        }
        std::vector<uint8_t> now = hw.Flash();
        if (now.empty() || now == flashOnDisk) {
            return;
        }
        if (!atEnd && now != flashSeen) {
            flashSeen = std::move(now);
            return;
        }
        const std::string temp = flashPath + ".new";
        if (FILE *f = OpenFile(temp, "wb")) {
            const bool wrote = fwrite(now.data(), 1, now.size(), f) == now.size();
            if (fclose(f) == 0 && wrote && ReplaceFileWith(temp, flashPath)) {
                flashOnDisk = std::move(now);
            }
        }
    };
    auto saveCard = [&]() {
        if (cardPath.empty() || !board->cardChanged || netGuest || replayShown) {
            return;
        }
        const std::string temp = cardPath + ".new";
        if (FILE *f = OpenFile(temp, "wb")) {
            const bool wrote = fwrite(board->card.data(), 1, board->card.size(), f) == board->card.size();
            if (fclose(f) == 0 && wrote && ReplaceFileWith(temp, cardPath)) {
                board->cardChanged = false;
            }
        }
    };
    auto saveKept = [&]() {
        saveCard();
        const std::string eepromPath = eepromPathNow();
        if (eepromPath.empty() || !hw.SavedChanged() || netGuest || replayShown) {
            return;
        }
        const std::string temp = eepromPath + ".new";
        if (FILE *f = OpenFile(temp, "wb")) {
            size_t size = 0;
            hw.Saved(size);
            // (the board's own settings where the Board page's were put in)
            const std::vector<uint8_t> kept = boardSettings.Kept(hw.Store());
            const bool wrote = kept.size() == size && fwrite(kept.data(), 1, size, f) == size;
            fclose(f);
            if (wrote && ReplaceFileWith(temp, eepromPath)) {
                hw.SavedChanged() = false;
            }
        }
    };
    bool aesMissingAtStart = false;
    if (!online.wanted && systemModeAt < features.size() && features[systemModeAt] == 1) {
        if (board->HasAesBios()) {
            board->aes = true;
            board->Reset();
        } else {
            aesMissingAtStart = true;
            fprintf(stderr, "system mode: AES chosen, but no AES BIOS (neo-epo.bin, neo-po.bin or aes.rom) was found; starting in MVS mode\n");
        }
    }
    Hw::StartCpu(*board);

#ifdef __ANDROID__
    // (a game made for a monitor on its side may be played with the phone upright too, its controls under the picture:
    // port/touch.h; the app's own hint, AndroidManifest.xml, is sideways only)
    SDL_SetHintWithPriority(SDL_HINT_ORIENTATIONS, rotate % 180 ? "Portrait LandscapeLeft LandscapeRight" : "LandscapeLeft LandscapeRight",
                            SDL_HINT_OVERRIDE);
#endif
    // (the sound device asked for small buffers, as cps2recomp asks: little waits there; docs/LAG.md's Sound)
    const int audioFrames = AudioFrames();
    SDL_SetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES, std::to_string(audioFrames).c_str());
#if defined(__linux__) && !defined(__ANDROID__)
    // (started by Steam, as on a Steam Deck in Game Mode: the Deck's own controller through Steam Input's pad, not SDL's
    // HIDAPI driver for it, which every 200 updates feeds the controller's watchdog with feature reports that wait on
    // the device: a frame of about 8 ms in every 50 or 100, issue #18. Steam Input has the controls, Guide and the
    // paddles as it is set up; the port uses no gyro or rumble. SDL_JOYSTICK_HIDAPI_STEAMDECK set by hand wins)
    if ((getenv("SteamGameId") || getenv("SteamAppId")) && !getenv(SDL_HINT_JOYSTICK_HIDAPI_STEAMDECK)) {
        SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_STEAMDECK, "0");
    }
    if (const char *deck = SDL_GetHint(SDL_HINT_JOYSTICK_HIDAPI_STEAMDECK)) {
        printf("input: SDL_JOYSTICK_HIDAPI_STEAMDECK=%s%s\n", deck, getenv(SDL_HINT_JOYSTICK_HIDAPI_STEAMDECK) ? " (set by hand)" : " (started by Steam)");
    }
#endif
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD | SDL_INIT_AUDIO)) {
        fprintf(stderr, "SDL: %s\n", SDL_GetError());
        return 1;
    }
    // The menu's language (port/i18n.h): RECOMP_LANGUAGE, which the launcher sets to the one chosen there, else the
    // system's
    port::AddTranslations();
    {
        std::vector<std::string> preferred = recomp::i18n::FromEnvironment();
        int count = 0;
        if (SDL_Locale **locales = SDL_GetPreferredLocales(&count)) {
            for (int i = 0; i < count; i++) {
                preferred.push_back(std::string(locales[i]->language ? locales[i]->language : "") +
                                    (locales[i]->country ? std::string("-") + locales[i]->country : std::string()));
            }
            SDL_free(locales);
        }
        recomp::i18n::SetLanguage(recomp::i18n::Resolve("", preferred));
    }
    const std::string title = config.count("title") ? config["title"] : "neogecomp";
    // The window; an OpenGL window for a shader (port/shading.h: nothing else draws to it), where it was and as large
    auto makeWindow = [&](bool opengl, int x, int y, int w, int h, bool full) {
        const SDL_PropertiesID properties = SDL_CreateProperties();
        SDL_SetStringProperty(properties, SDL_PROP_WINDOW_CREATE_TITLE_STRING, title.c_str());
        SDL_SetNumberProperty(properties, SDL_PROP_WINDOW_CREATE_X_NUMBER, x);
        SDL_SetNumberProperty(properties, SDL_PROP_WINDOW_CREATE_Y_NUMBER, y);
        SDL_SetNumberProperty(properties, SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER, w);
        SDL_SetNumberProperty(properties, SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER, h);
        // (an arcade resolution: made a window, given its mode, then made full screen; with the CRT output on, always full
        // screen on it: a window there would be larger than its few lines)
        // (a borderless window: made a window, then made to cover the screen)
        const recomp::sdl::ArcadeChoices choices = arcadeChoices();
        full = full || choices.mode != recomp::sdl::ArcadeMode::Off;
        const bool covered = full && borderlessChosen();
        const bool fullNow = full && choices.mode == recomp::sdl::ArcadeMode::Off && !covered;
        SDL_SetNumberProperty(properties, SDL_PROP_WINDOW_CREATE_FLAGS_NUMBER,
                              SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | (fullNow ? SDL_WINDOW_FULLSCREEN : 0) |
                                  (opengl ? SDL_WINDOW_OPENGL : 0) | (getenv("NEOGECOMP_HIDDEN_WINDOW") || hiddenWindow ? SDL_WINDOW_HIDDEN : 0));
        SDL_Window *made = SDL_CreateWindowWithProperties(properties);
        SDL_DestroyProperties(properties);
#ifndef __ANDROID__
        SetWindowIcon(made); // (assets/icon: the task bar's, the dock's, a Linux desktop's)
        if (made) {
            arcade.SetFullscreen(made, choices, full && !covered);
            if (covered) {
                // (made again, for or without a shader: as large as the screen again, where it was before kept)
                if (borderless.On()) {
                    recomp::sdl::BorderlessWindow::Cover(made, recomp::sdl::BorderlessWindow::DisplayOf(made));
                } else {
                    goFullScreen(made, true);
                }
            } else if (full && !fullNow) {
                SDL_SetWindowFullscreen(made, true);
                SDL_SyncWindow(made);
            }
        }
#endif
        return made;
    };
    // The Shader feature's preset (or --shader's), "" for none or when librashader is not there to draw it
    const size_t shaderAt = FeatureIndex(ToolkitFeature::Shader), linesAt = FeatureIndex(ToolkitFeature::ScanlineDirection);
    const bool canShade = strcmp(SDL_GetCurrentVideoDriver(), "dummy") != 0;
    // (Your own's preset, by name: settings.ini's [shader] own, which the launcher and the menu choose; and why a
    // preset could not be drawn, to be said over the picture and in the menu, as well as in the log)
    std::string ownShader;
    if (!settingsPath.empty()) {
        recomp::Ini ini(settingsPath);
        ini.load();
        ownShader = recomp::shaders::Chosen(ini);
    }
    std::string shaderProblem;
    auto presetNow = [&]() -> std::string {
        std::string why;
        std::string file = !canShade ? "" : !shaderFile.empty() ? shaderFile : ShaderPreset(features[shaderAt], settingsPath, ownShader, why);
        if (!why.empty()) {
            fprintf(stderr, "shader: Your own: %s; the picture is drawn without it\n", why.c_str());
            shaderProblem = recomp::i18n::TrFormat("Your own shader: {}", {why});
        }
        if (!file.empty() && !port::Shading::Available(why)) {
            fprintf(stderr, "shader: %s; the picture is drawn without it\n", why.c_str());
            shaderProblem = recomp::i18n::TrFormat("No shader: {}", {why});
            file.clear();
        }
        file = ResolvedPreset(file, settingsPath, why);
        if (!why.empty()) {
            fprintf(stderr, "shader: %s: %s\n", file.c_str(), why.c_str());
            shaderProblem = recomp::i18n::TrFormat("Your own shader: {}", {why});
        }
        return file;
    };
    std::string preset = presetNow();
    int shaderValue = features[shaderAt];
    std::string shaderOwn = ownShader; // (the name the preset was found by)
    // The picture as the window is to show it: the Screen feature's turn. With an arcade monitor's resolution chosen,
    // never stood up: the picture as the board sends it, its lines the monitor's, for a monitor on its side as the
    // cabinet's was (As the cabinet, top to the right: the half turn, for one turned the other way)
    auto turnNow = [&]() {
        const int screen = features[FeatureIndex(ToolkitFeature::Screen)];
        if (arcadeChoices().mode != recomp::sdl::ArcadeMode::Off) {
            return screen == 2 ? 180 : 0;
        }
        return screen == 1 ? 0 : screen == 2 ? 180 : rotate;
    };
    // The Menu orientation feature's turn of the menu and the tools' writing on the window, in degrees clockwise
    // (recomp-common/menu_turn.h): Auto, as the game's picture stands, so with the picture shown as the board sends it
    // for a monitor on its side they turn with it; Upright, never turned (as before); or a turn chosen
    const size_t menuTurnAt = FeatureIndex("menu_orientation");
    auto menuTurnNow = [&]() { return recomp::turn::MenuTurn(menuTurnAt < features.size() ? features[menuTurnAt] : 0, turnNow(), rotate); };
    // ... and its shape, in board pixels on its long side (the other side as the shape makes it): the Aspect feature's.
    // As the cabinet: the 4:3 of the board's monitor (3:4 turned), whatever the board's own pixel count (a PGM's 448 x
    // 224 was drawn across a 4:3 monitor, its pixels narrower than tall); Square pixels: the board's pixels as they are
    const size_t aspectAt = FeatureIndex("aspect");
    const size_t overscanAt = FeatureIndex("overscan");
    auto cropNow = [&]() -> int {
        if (arcadeChoices().mode != recomp::sdl::ArcadeMode::Off) {
            return 0; // (a real 15 kHz CRT takes the full 320 x 224 signal and hides overscan itself)
        }
        return overscanAt < features.size() && features[overscanAt] == 1 ? 0 : 8;
    };
    const size_t wideAt = FeatureIndex("widescreen");
    auto wideNow = [&]() {
        return wideAt < features.size() && features[wideAt] && !board->video.widePicture.empty() &&
               arcadeChoices().mode == recomp::sdl::ArcadeMode::Off;
    };
    auto shapeNow = [&](float &sw, float &sh) {
        const bool sideways = turnNow() % 180 != 0;
        if (wideNow()) {
            // 400 x 225 is the nearest exact 16:9 shape to the board's 224 lines.
            sw = sideways ? 225 : 400;
            sh = sideways ? 400 : 225;
            return;
        }
        const float visW = static_cast<float>(Hw::kWidth - 2 * cropNow());
        const float pw = sideways ? Hw::kHeight : visW, ph = sideways ? visW : Hw::kHeight;
        if (aspectAt < features.size() && features[aspectAt] == 1) {
            sw = pw;
            sh = ph;
        } else if (pw >= ph) {
            sw = pw;
            sh = std::round(pw * (sideways ? 4.0f / 3 : 3.0f / 4));
        } else {
            sh = ph;
            sw = std::round(ph * (sideways ? 3.0f / 4 : 4.0f / 3));
        }
    };
    // (the tools' writing and the menu are drawn on a picture of that shape, three times the board's size: their words
    // keep their own shape, whatever the picture's)
    auto canvasSize = [&](int &w, int &h) {
        float sw = 0, sh = 0;
        shapeNow(sw, sh);
        w = static_cast<int>(sw) * port::Hud::kScale;
        h = static_cast<int>(sh) * port::Hud::kScale;
    };
    // The window's size for that shape (in the display's points): `height` tall if given and that fits, else the most
    // of the display it may take, kept to the shape
    auto windowSizeFor = [&](int height, int &w, int &h) {
        float sw = 0, sh = 0;
        shapeNow(sw, sh);
        SDL_Rect usable{0, 0, 1280, 800};
        SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &usable);
        const float most = std::min(usable.w * 0.9f / sw, usable.h * 0.9f / sh);
        const float scale = std::min(height > 0 ? height / sh : 960.0f / std::max(sw, sh), most);
        w = static_cast<int>(std::lround(sw * scale));
        h = static_cast<int>(std::lround(sh * scale));
    };
    int startW = 720, startH = 960;
    windowSizeFor(0, startW, startH);
    // (side art on: the window wide, 16:9, as tall, or the most of the display it may take, for the room beside the
    // picture it is drawn in)
    auto featureOn = [&](const char *name) { return FeatureIndex(name) < features.size() && features[FeatureIndex(name)] != 0; };
    if ((featureOn("widescreen") || featureOn("side_art") || AnyGadget(features)) && startW * 9 < startH * 16) {
        SDL_Rect usable{0, 0, 1280, 800};
        SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &usable);
        const float scale = std::min({1.0f, usable.w * 0.9f / (startH * 16 / 9.0f), usable.h * 0.9f / startH});
        startH = static_cast<int>(std::lround(startH * scale));
        startW = startH * 16 / 9;
    }
#ifdef __linux__
    // (gamescope, the Steam Deck's and Steam Machine's Game Mode: it scales any window to the screen with bars of its
    // own, so a window shaped like the picture has no room beside it; full screen there is the screen's own shape)
    if (const char *desktop = getenv("XDG_CURRENT_DESKTOP"); (desktop && strcmp(desktop, "gamescope") == 0) || getenv("GAMESCOPE_WAYLAND_DISPLAY")) {
        fullscreen = fullscreen || sideArtOut.empty(); // (not side art's run, hidden)
    }
#endif
    if (windowSizeW > 0 && windowSizeH > 0) {
        startW = windowSizeW;
        startH = windowSizeH;
    }
#ifdef __ANDROID__
    fullscreen = true; // (a phone: its one screen, all of it, the system's bars hidden)
#endif
    // (on the CRT screen: the one found by its desktop, or another than the main one chosen)
    int startX = SDL_WINDOWPOS_UNDEFINED, startY = SDL_WINDOWPOS_UNDEFINED;
#ifndef __ANDROID__
    if (const int screen = arcadeChoices().screen; screen != 0) { // (Auto, kAutoScreen, is -1)
        startX = startY = static_cast<int>(SDL_WINDOWPOS_CENTERED_DISPLAY(recomp::sdl::ChosenDisplay(screen)));
    }
#endif
    SDL_Window *window = makeWindow(!preset.empty(), startX, startY, startW, startH, fullscreen);
    if (!window) {
        fprintf(stderr, "SDL: %s\n", SDL_GetError());
        return 1;
    }
    // The controls on a touch screen (port/touch.h), drawn over the whole window
    port::TouchControls touch(config.count("buttons") ? config["buttons"] : "");
    std::vector<uint32_t> touchPicture;
    int touchW = 0, touchH = 0;
    SDL_Texture *touchTexture = nullptr; // (with SDL's renderer: the window layer, the touch controls' or the side art's)
    // The gadgets (port/gadgets.h): in the window layer's place while the touch controls show nothing.
    // layerStale: the gadgets'/side art's picture to be handed on at the next present; layerIsSideArt: what the layer shows now
    port::Gadgets gadgets;
    bool layerStale = false, layerIsSideArt = false, layerIn3d = false;
    bool showing3d = false; // (the 3D view is what is being shown now)
    // Side art (port/side_art.h): in the window layer's place while the touch controls show nothing. Its pictures are in the
    // game's folder; made, where there are none for game.cfg's moments yet, by this program run again unseen
    port::SideArt sideArt;
    SDL_Process *sideArtMaking = nullptr;
    bool sideArtTried = false, sideArtNoCover = false; // (looked for; said that the game has no cover)
    std::filesystem::file_time_type sideArtListed{}; // (side-art.txt as last read while they are made)
    const std::string sideArtFolder = (savesFolder.empty() ? std::string(".") : savesFolder) + "/side-art";
    const size_t touchAt = FeatureIndex("touch_controls");
    // The picture: the native renderer, or (--software, or no GPU that will do) the software model's through SDL's
    // renderer; or either's through a shader preset (port/shading.h), the native renderer then with no window of its
    // own. SDL is shut down after the renderer has let go of its device: `hw` (and its renderer) was made before this
    // and so would be destroyed after it, once SDL_Quit had unloaded the Vulkan driver it calls (a crash at every
    // quit on Linux; Metal is never unloaded)
    // View in 3D and Play in 3D (port/view3d.h): nothing of it is made or done until it is asked for
    port::View3D view3d;
    bool onlineNow = false; // (a match, or one waited for, as the loop last saw)
    bool splitLearnt = false; // (hw.split has just learnt whose each palette is, unseen: takeScene)
    struct QuitSdl {
        Hw &hw;
        port::View3D &view3d;
        ~QuitSdl() {
            view3d.Release();
            hw.gpu.Shutdown();
            SDL_Quit();
        }
    } quitSdl{hw, view3d};
    const bool useGpu = hw.Init(preset.empty() ? window : nullptr, softwareOnly, checkVideo);
    SDL_Renderer *renderer = nullptr;
    SDL_Texture *texture = nullptr;
    int textureW = 0, textureH = 0, lastBackdropW = 0, lastBackdropH = 0, lastBackdropStrength = 0;
    std::unique_ptr<port::Shading> shading;
    // Side art's Blurred game in SDL's renderer (the GPU's and the shader's draw it themselves, port/backdrop.h): the
    // picture halved by linear filtering into small textures, down to about 20 to 80 across (Side art blur), and the
    // last stretched to cover the window, dimmed; nothing is read back
    bool rendererBackdrop = false;
    int backdropStrength = 0; // (Side art blur's choice: port/backdrop.h)
    unsigned sideArtPolls = 0; // (side-art.txt looked at every 30th time while the pictures are made)
    // (after Show side art folder: the player's own pictures looked at every 30th time, shown as soon as one is put there)
    bool sideArtWatch = false;
    unsigned sideArtWatchPolls = 0;
    std::string sideArtOwnStamp;
    std::vector<SDL_Texture *> backdropTextures;
    bool overlayStale = false; // (the shader's overlay to be given the tools' writing again)
    bool rendererVsync = false; // (SDL's renderer waits for the screen's refresh: setVsync)
    // The window made again, for OpenGL or not, where it is and as large
    auto remakeWindow = [&](bool opengl) {
        int x = 0, y = 0, w = 0, h = 0;
        SDL_GetWindowPosition(window, &x, &y);
        SDL_GetWindowSize(window, &w, &h);
        const bool full = isFullScreen(window);
        SDL_DestroyWindow(window);
        window = makeWindow(opengl, x, y, w, h, full);
        return window != nullptr;
    };
    // The preset's own settings (the menu's Shader settings page, recomp-common/shader_params.h): kept for each preset in
    // settings.ini by its key, the Shader's choice ("crt-newpixie"), Your own's preset by its name or --shader's file;
    // set in the chain each time a preset is loaded. shaderValues: each parameter's value now, in Parameters()' order
    std::vector<float> shaderValues;
    bool shaderRowsStale = false; // (the menu's rows to be made again for another preset, after what the menu is doing now)
    auto shaderKey = [&]() -> std::string {
        if (!shaderFile.empty()) {
            return "file:" + recomp::shaders::Utf8(recomp::shaders::PathOf(shaderFile).filename());
        }
        const int value = features[shaderAt];
        if (value == kYourOwnShader) {
            return "own:" + (ownShader.empty() ? recomp::shaders::Utf8(recomp::shaders::PathOf(preset).filename()) : ownShader);
        }
        return value >= 0 && value < static_cast<int>(kShaderCount) ? kShaderIds[value] : "";
    };
    auto applyShaderSettings = [&]() {
        shaderValues.clear();
        shaderRowsStale = true;
        if (!shading) {
            return;
        }
        recomp::Ini ini(settingsPath);
        if (!settingsPath.empty()) {
            ini.load();
        }
        const std::vector<recomp::shaders::Parameter> &parameters = shading->Parameters();
        shaderValues = recomp::shaders::Values(ini, shaderKey(), parameters);
        for (size_t i = 0; i < parameters.size(); i++) {
            if (shaderValues[i] != parameters[i].initial) {
                shading->SetParameter(parameters[i].name, shaderValues[i]);
            }
        }
    };
    // The picture's way into the window: through `preset` if there is one and it can be made (else as without one, in
    // a window that is not OpenGL's), or the GPU's own, or SDL's renderer
    auto openPresenter = [&]() {
        if (!preset.empty()) {
            auto made = std::make_unique<port::Shading>();
            std::string why;
            if (made->Open(window, why) && made->Load(preset, why)) {
                made->framesPerSecond = 1e9f / static_cast<float>(Hw::kFrameTime.count());
                shading = std::move(made);
                overlayStale = true;
                applyShaderSettings();
                return true;
            }
            fprintf(stderr, "shader %s: %s; the picture is drawn without it\n", preset.c_str(), why.c_str());
            shaderProblem = recomp::i18n::TrFormat("The shader {} didn't load: {}", {recomp::shaders::Utf8(recomp::shaders::PathOf(preset).filename()), why});
            made.reset();
            preset.clear();
            if (!remakeWindow(false)) {
                return false;
            }
        }
        if (useGpu) {
            return hw.SetWindow(window);
        }
        renderer = SDL_CreateRenderer(window, nullptr);
        if (renderer) {
            SDL_SetRenderVSync(renderer, 0); // (a frame is shown when it is done, not held for the display)
            rendererVsync = false;
        }
        return renderer != nullptr;
    };
    auto closePresenter = [&]() {
        view3d.Release(); // (what it has on the GPU is the presenter's device's)
        shading.reset();
        shaderValues.clear();
        shaderRowsStale = true;
        touch.Stale(); // (the next presenter is given the controls' picture again)
        layerStale = true;
        if (touchTexture) {
            SDL_DestroyTexture(touchTexture);
            touchTexture = nullptr;
        }
        if (texture) {
            SDL_DestroyTexture(texture);
            texture = nullptr;
        }
        if (renderer) {
            SDL_DestroyRenderer(renderer);
            renderer = nullptr;
        }
        hw.SetWindow(nullptr);
    };
    if (!openPresenter()) {
        fprintf(stderr, "SDL: %s\n", SDL_GetError());
        return 1;
    }
    // Whether each picture shown waits for the screen's refresh: only paced by the screen, in full screen at an arcade
    // monitor's mode (recomp-common/arcade_screen.h); otherwise shown the moment it is done (docs/LAG.md)
    auto setVsync = [&](bool on) {
        if (shading) {
            shading->SetVsync(on);
        } else if (useGpu) {
            hw.gpu.SetVsync(on);
        } else if (renderer && on != rendererVsync) {
            SDL_SetRenderVSync(renderer, on ? 1 : 0);
            rendererVsync = on;
        }
    };
    hw.Attach();
    hw.SelfTest();
    // The Shader feature changed in the menu: another preset in the same window, or the window made again for OpenGL
    // or without it
    bool running = true;
    auto followShader = [&]() {
        // (or Your own's preset chosen by another name, while it is chosen)
        if ((features[shaderAt] == shaderValue && (shaderValue != kYourOwnShader || ownShader == shaderOwn)) || !shaderFile.empty() ||
            !canShade) {
            return;
        }
        shaderValue = features[shaderAt];
        shaderOwn = ownShader;
        const std::string next = presetNow();
        if (next == preset) {
            return;
        }
        if (!next.empty() && shading) {
            std::string why;
            if (shading->Load(next, why)) {
                preset = next;
                applyShaderSettings();
            } else {
                fprintf(stderr, "shader %s: %s; the one before is kept\n", next.c_str(), why.c_str());
                while (!why.empty() && why.back() == '.') {
                    why.pop_back(); // (librashader's ends with one)
                }
                shaderProblem = recomp::i18n::TrFormat("The shader {} didn't load: {}. The one before is kept.",
                                                       {recomp::shaders::Utf8(recomp::shaders::PathOf(next).filename()), why});
            }
            return;
        }
        closePresenter();
        preset = next;
        if (!remakeWindow(!preset.empty()) || !openPresenter()) {
            fprintf(stderr, "SDL: %s\n", SDL_GetError());
            running = false;
        }
    };
    // Where in the window the picture goes, in the shape shapeNow gives. The Scaling feature: 0 the largest whole
    // multiple that fits, 1 as large as fits, 2 up a fixed multiple. A multiple is of the shape's long side, which is
    // the board's own pixels (with the PGM's 4:3 the short side is then stretched to the shape, its pixels whole
    // where the multiple is even); a board whose pixels are square is a whole multiple both ways
    auto place = [&]() {
        // (full screen at an arcade monitor's mode: the picture fills it, the monitor giving it its shape; a mode of
        // more lines than the board's, a super resolution of 240 for the PGM's 224, has them one for one in its middle)
        if (arcade.OnArcade(window)) {
            int ow = 0, oh = 0;
            SDL_GetWindowSizeInPixels(window, &ow, &oh);
            return recomp::sdl::ArcadeLines(SDL_FRect{0, 0, static_cast<float>(ow), static_cast<float>(oh)}, oh, Hw::kHeight);
        }
        const int scaling = features[FeatureIndex(ToolkitFeature::Scaling)];
        float pw = 0, ph = 0;
        shapeNow(pw, ph);
        int ow = 0, oh = 0; // (the window in real pixels: a whole multiple is of those)
        SDL_GetWindowSizeInPixels(window, &ow, &oh);
        const float fit = std::min(ow / pw, oh / ph);
        const float whole = std::max(1.0f, std::floor(fit));
        const float scale = scaling == 1 ? fit : scaling >= 2 ? std::min(static_cast<float>(scaling - 1), whole) : whole;
        const float w = std::round(pw * scale), h = std::round(ph * scale);
        // (upright with the touch controls, at the top: they go under it)
        return SDL_FRect{std::floor((ow - w) / 2), touch.WantsPictureAtTop(ow, oh) ? 0.0f : std::floor((oh - h) / 2), w, h};
    };
    // Following the finger (port/touch.h): player 1's ship where the game's hit boxes put it, turned upright as the
    // cabinet stood it (the stick's up its up); the nearest to where it was last, player 2's being there too
    const size_t touchMovementAt = FeatureIndex("touch_movement");
    {
        // (a board pixel's place, or a step's, turned by `degrees` as Turn turns the picture: its middle kept if `step`)
        auto turned = [](int degrees, float x, float y, bool step, float &tx, float &ty) {
            const float w = step ? 0 : Hw::kWidth, h = step ? 0 : Hw::kHeight;
            switch (((degrees % 360) + 360) % 360) {
            case 90: tx = h - y; ty = x; break;
            case 180: tx = w - x; ty = h - y; break;
            case 270: tx = y; ty = w - x; break;
            default: tx = x; ty = y; break;
            }
        };
        port::TouchControls::Ship ship;
        ship.where = [&board, rotate, turned](float &x, float &y) {
            if (!ThisGame().hitBoxes) {
                return false;
            }
            static std::vector<HitBox> boxes;
            static float lastX = -1e9f, lastY = -1e9f;
            boxes.clear();
            ThisGame().hitBoxes(*board, boxes);
            bool found = false;
            float best = 0;
            for (const HitBox &b : boxes) {
                if (b.kind != HitBox::Hurt) {
                    continue;
                }
                float bx = 0, by = 0;
                turned(rotate, (b.x0 + b.x1) / 2, (b.y0 + b.y1) / 2, false, bx, by);
                const float d = std::hypot(bx - lastX, by - lastY);
                if (!found || d < best) {
                    x = bx;
                    y = by;
                    best = d;
                }
                found = true;
                if (lastX < -1e8f) {
                    break; // (none before: player 1's, the first)
                }
            }
            lastX = found ? x : -1e9f;
            lastY = found ? y : -1e9f;
            return found;
        };
        // (a step across the window: in the picture's pixels as shown, back to the board's, then turned as the cabinet)
        ship.fromWindow = [&, turned](float dx, float dy, float &x, float &y) {
            const SDL_FRect at = place();
            const int shown = turnNow();
            const bool sideways = shown % 180 != 0;
            const float pw = sideways ? Hw::kHeight : Hw::kWidth, ph = sideways ? Hw::kWidth : Hw::kHeight;
            const float ux = at.w > 0 ? dx * pw / at.w : 0, uy = at.h > 0 ? dy * ph / at.h : 0;
            turned(rotate - shown, ux, uy, true, x, y);
        };
        touch.SetShip(std::move(ship));
    }
    // The touch controls laid out for the window and the picture's place in it, and their picture handed to whichever
    // draws the window, when it changed
    auto setWindowLayer = [&](const uint32_t *pixels, int tw, int th, bool sharp) {
        if (shading) {
            shading->SetWindowLayer(pixels, tw, th, sharp);
        } else if (useGpu) {
            hw.gpu.SetWindowLayer(pixels, tw, th, sharp);
        } else if (renderer) {
            if (touchTexture) {
                SDL_DestroyTexture(touchTexture);
                touchTexture = nullptr;
            }
            if (pixels && (touchTexture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, tw, th))) {
                SDL_SetTextureBlendMode(touchTexture, SDL_BLENDMODE_BLEND);
                SDL_SetTextureScaleMode(touchTexture, sharp ? SDL_SCALEMODE_NEAREST : SDL_SCALEMODE_LINEAR);
                SDL_UpdateTexture(touchTexture, nullptr, pixels, tw * 4);
            }
        }
    };
    auto touchLayer = [&]() {
        touch.Allow(touchAt >= features.size() || features[touchAt] != 1);
        touch.Follow(touchMovementAt < features.size() && features[touchMovementAt] == 1);
        int ow = 0, oh = 0;
        SDL_GetWindowSizeInPixels(window, &ow, &oh);
        touch.Layout(ow, oh, place());
        int tw = 0, th = 0;
        const bool touchChanged = touch.TakePicture(touchPicture, tw, th);
        if (touchChanged) {
            touchW = tw;
            touchH = th;
        }
        // (not beside the game in 3D, which has the whole window)
        layerStale = layerStale || showing3d != layerIn3d;
        layerIn3d = showing3d;
        // (the touch controls showing: theirs; the side art's otherwise, or none)
        if (!touchPicture.empty()) {
            if (touchChanged || layerIsSideArt) {
                setWindowLayer(touchPicture.data(), touchW, touchH, false);
                layerIsSideArt = false;
                layerStale = true;
            }
            return;
        }
        if (touchChanged || layerStale) {
            layerIsSideArt = !showing3d && (!gadgets.pixels.empty() || !sideArt.pixels.empty());
            if (showing3d) {
                setWindowLayer(nullptr, 0, 0, true);
            } else if (!sideArt.pixels.empty()) {
                // (the side art, and the gadgets over it where both are on: one layer, port/side_art.h's With)
                setWindowLayer(sideArt.With(gadgets.pixels, gadgets.width, gadgets.height, true), sideArt.width, sideArt.height, true);
            } else {
                setWindowLayer(gadgets.pixels.empty() ? nullptr : gadgets.pixels.data(), gadgets.width, gadgets.height, true);
            }
            layerStale = false;
        }
    };
    // The Screen or Aspect feature changed in the menu: a window (not full screen, not maximised) made the new shape,
    // as tall as it was (or as large as the display allows)
    int shapeTurn = turnNow(), shapeAspect = aspectAt < features.size() ? features[aspectAt] : 0, shapeCrop = cropNow();
    auto followShape = [&]() {
        const int turn = turnNow(), aspect = aspectAt < features.size() ? features[aspectAt] : 0, crop = cropNow();
        if (turn == shapeTurn && aspect == shapeAspect && crop == shapeCrop) {
            return;
        }
        shapeTurn = turn;
        shapeAspect = aspect;
        shapeCrop = crop;
        if (isFullScreen(window) || (SDL_GetWindowFlags(window) & SDL_WINDOW_MAXIMIZED)) {
            return; // (full screen: the picture placed in it anew, as large as Scaling allows)
        }
        int w = 0, h = 0, x = 0, y = 0;
        SDL_GetWindowSize(window, &w, &h);
        SDL_GetWindowPosition(window, &x, &y);
        int nw = w, nh = h;
        windowSizeFor(h, nw, nh);
        if (nw != w || nh != h) {
            SDL_SetWindowSize(window, nw, nh);
            SDL_SetWindowPosition(window, x + (w - nw) / 2, y);
        }
    };
    // (--window-shot with a shader: the window as it was shown, read back)
    auto shadedShot = [&]() {
        std::vector<uint32_t> pixels;
        int w = 0, h = 0;
        if (shading->ReadBack(pixels, w, h)) {
            for (uint32_t &p : pixels) {
                p |= 0xFF000000u;
            }
            WritePng(windowShotNow.c_str(), pixels.data(), static_cast<uint32_t>(w), static_cast<uint32_t>(h));
        }
        shading->keepLast = false;
        windowShotNow.clear();
    };
    // A picture made here (the software model's frame, the menu) shown; with a shader, not through it (the menu)
    // (`in`: where in the window, if not the picture's own place)
    auto show = [&](const std::vector<uint32_t> &pixels, int w, int h, const SDL_FRect *in = nullptr) {
        touchLayer();
        const SDL_FRect to = in ? *in : place();
        if (shading) {
            shading->Wait();
            shading->keepLast = !windowShotNow.empty();
            shading->Show(pixels.data(), w, h, to, false, 0, false);
            if (!windowShotNow.empty()) {
                shadedShot();
            }
            return;
        }
        if (useGpu) {
            hw.PresentPicture(pixels.data(), w, h, to);
            return;
        }
        if (!texture || w != textureW || h != textureH) {
            if (texture) {
                SDL_DestroyTexture(texture);
            }
            texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, w, h);
            SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);
            textureW = w;
            textureH = h;
        }
        SDL_UpdateTexture(texture, nullptr, pixels.data(), w * 4);
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
        SDL_RenderClear(renderer);
        if (rendererBackdrop && !in) {
            if (backdropTextures.empty() || textureW != lastBackdropW || textureH != lastBackdropH || backdropStrength != lastBackdropStrength) {
                for (SDL_Texture *t : backdropTextures) {
                    SDL_DestroyTexture(t);
                }
                backdropTextures.clear();
                lastBackdropW = textureW;
                lastBackdropH = textureH;
                lastBackdropStrength = backdropStrength;
                // (each halving twice as blurred: port/backdrop.h's BackdropSmallest)
                const int least = port::BackdropSmallest(backdropStrength);
                for (int bw = textureW / 2, bh = textureH / 2; bw >= least && bh >= least * 3 / 4; bw /= 2, bh /= 2) {
                    SDL_Texture *t = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_TARGET, bw, bh);
                    if (!t) {
                        break;
                    }
                    SDL_SetTextureScaleMode(t, SDL_SCALEMODE_LINEAR);
                    backdropTextures.push_back(t);
                }
            }
            if (!backdropTextures.empty()) {
                SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_LINEAR);
                SDL_Texture *from = texture;
                for (SDL_Texture *t : backdropTextures) {
                    SDL_SetRenderTarget(renderer, t);
                    SDL_RenderTexture(renderer, from, nullptr, nullptr);
                    from = t;
                }
                SDL_SetRenderTarget(renderer, nullptr);
                SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);
                int ow = 0, oh = 0;
                SDL_GetCurrentRenderOutputSize(renderer, &ow, &oh);
                float map[4];
                port::BackdropCover(to.w, to.h, static_cast<float>(ow), static_cast<float>(oh), map);
                const SDL_FRect crop{map[2] * static_cast<float>(from->w), map[3] * static_cast<float>(from->h), map[0] * static_cast<float>(from->w),
                                     map[1] * static_cast<float>(from->h)};
                const Uint8 level = static_cast<Uint8>(port::kBackdropBright * 255.0f + 0.5f);
                SDL_SetTextureColorMod(from, level, level, level);
                SDL_RenderTexture(renderer, from, &crop, nullptr);
                SDL_SetTextureColorMod(from, 255, 255, 255);
            }
        }
        SDL_RenderTexture(renderer, texture, nullptr, &to);
        if (touchTexture) {
            SDL_RenderTexture(renderer, touchTexture, nullptr, nullptr);
        }
        if (!windowShotNow.empty()) {
            if (SDL_Surface *got = SDL_RenderReadPixels(renderer, nullptr)) {
                if (SDL_Surface *rgba = SDL_ConvertSurface(got, SDL_PIXELFORMAT_ABGR8888)) {
                    std::vector<uint32_t> out(static_cast<size_t>(rgba->w) * rgba->h);
                    for (int y = 0; y < rgba->h; y++) {
                        std::memcpy(&out[static_cast<size_t>(y) * rgba->w], static_cast<const uint8_t *>(rgba->pixels) + static_cast<size_t>(y) * rgba->pitch,
                                    static_cast<size_t>(rgba->w) * 4);
                    }
                    WritePng(windowShotNow.c_str(), out.data(), static_cast<uint32_t>(rgba->w), static_cast<uint32_t>(rgba->h));
                    SDL_DestroySurface(rgba);
                }
                SDL_DestroySurface(got);
            }
            windowShotNow.clear();
        }
        if (sideArtOut.empty()) { // (side art's run is never seen: a hidden window's present waits for a drawable the
                                  // system gives it a few times a second, three quarters of the run on macOS)
            SDL_RenderPresent(renderer);
        }
    };
    auto readScreen = [&](uint32_t *out) { hw.ReadScreen(out); };

    // Sound: the chip's one channel at its own rate (the phrases' rate: SDL resamples for the device)
    SDL_AudioStream *audio = nullptr;
    uint32_t audioRate = 0;
    const bool audioLog = getenv("NEOGECOMP_AUDIO_LOG") != nullptr;
    // (the Sound page's Sound filter, port/sound_filter.h: on what is played only, as it is handed to SDL)
    port::SoundFilter soundFilter;
    const size_t monoAt = FeatureIndex("mono_sound"); // (port/mono_sound.h)
    std::vector<float> musicHeard;
    const size_t soundFilterAt = FeatureIndex("sound_filter");
    // The custom soundtrack (port/soundtrack.h): a stream of its own, at its files' rate, opened when it first plays
    port::SoundtrackPlayer soundtrack;
    const size_t soundtrackAt = FeatureIndex("custom_soundtrack"), soundtrackVolumeAt = FeatureIndex("custom_soundtrack_volume");
    bool soundtrackOn = false;
    int soundtrackValue = -1;
    SDL_AudioStream *music = nullptr;
    SDL_AudioSpec musicSpec{SDL_AUDIO_F32, 2, 0};
    bool musicSilent = false;
    std::vector<float> musicMade;
    auto soundtrackDir = [&]() -> std::string {
        if (!soundtrackFolder.empty()) {
            return soundtrackFolder;
        }
        if (settingsPath.empty()) {
            return "";
        }
        return port::PathText(port::TextPath(settingsPath).parent_path() / "soundtrack");
    };
    auto soundtrackFollow = [&](bool force = false) {
        const bool configured = ThisGame().soundtrack.driver != Soundtrack::Driver::None && board->soundtrack.Configured();
        soundtrack.percent = soundtrackVolumeAt < features.size() ? 100 - 10 * std::clamp(features[soundtrackVolumeAt], 0, 10) : 100;
        const int value = configured && soundtrackAt < features.size() ? features[soundtrackAt] : 0;
        const bool on = value > 0;
        if (!force && value == soundtrackValue) {
            return;
        }
        soundtrackValue = value;
        soundtrackOn = on;
        if (!on) {
            board->soundtrack.Replace({});
            board->soundtrack.state.song = -1;
            if (music) {
                SDL_ClearAudioStream(music);
            }
            return;
        }
        const std::string folder = soundtrackDir();
        if (folder.empty()) {
            return;
        }
        std::error_code error;
        const std::filesystem::path dir = port::TextPath(folder);
        if (soundtrackFolder.empty()) {
            std::filesystem::create_directories(dir, error);
        }
        if (std::filesystem::is_directory(dir, error)) {
            const std::string list = "The songs of " + (config.count("name") ? config["name"] : gameId) +
                                     " a custom soundtrack can play: name the file as the first column (or\n"
                                     "the number, the second), with .ogg, .flac, .mp3 or .wav; or name it in soundtrack.ini.\n"
                                     "(With no file named for a song, the folder's files play as a playlist instead.)\n\n" +
                                     port::SongList(board->soundtrack);
            std::vector<uint8_t> have;
            if (!ReadWholeFile(port::PathText(dir / "songs.txt"), have) || std::string(have.begin(), have.end()) != list) {
                if (FILE *f = fopen(port::PathText(dir / "songs.txt").c_str(), "wb")) {
                    fwrite(list.data(), 1, list.size(), f);
                    fclose(f);
                }
            }
        }
        const int found = soundtrack.Open(folder, board->soundtrack, value == 2);
        if (getenv("NEOGECOMP_SOUNDTRACK_LOG")) {
            fprintf(stderr, "soundtrack: %d %s from %s\n", found, soundtrack.IsPlaylist() ? "files as a playlist" : "songs", folder.c_str());
        }
    };
    auto clearAudio = [&]() {
        if (audio) {
            SDL_ClearAudioStream(audio);
        }
        if (music) {
            SDL_ClearAudioStream(music);
        }
    };
    auto openAudio = [&]() {
        if (mute || (stopAfter && !realTime)) {
            return;
        }
        audioRate = hw.SampleRate();
        const SDL_AudioSpec spec{SDL_AUDIO_S16, Hw::kSoundChannels, static_cast<int>(audioRate)};
        if (audio) {
            SDL_SetAudioStreamFormat(audio, &spec, nullptr);
        } else if ((audio = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr))) {
            SDL_ResumeAudioStreamDevice(audio);
            if (audioLog) {
                SDL_AudioSpec device{};
                int frames = 0;
                SDL_GetAudioDeviceFormat(SDL_GetAudioStreamDevice(audio), &device, &frames);
                fprintf(stderr, "audio: device %d Hz, %d frames a buffer (%.1f ms), %s; the game's sound %u Hz\n", device.freq, frames,
                        device.freq ? frames * 1000.0 / device.freq : 0.0, SDL_GetCurrentAudioDriver(), audioRate);
                SDL_SetAudioStreamGain(audio, 0.0f); // (measured, not heard)
            }
        }
    };
    // What waits to be played when a frame's sound is handed over (in the device's seconds), and the trim to the
    // stream's rate that keeps it at kAudioWaiting: docs/LAG.md's Sound
    struct AudioLog {
        double least = 1, most = 0, sum = 0;
        int frames = 0, dropped = 0, empty = 0;
    } audioSeen;
    int audioSteady = 0; // (frames in a row whose sound was handed over: an empty queue after many is a gap heard)
    openAudio();

    // ---- The training tools: the practice point and rewind (the board's own way of keeping a moment) ----
    hw.MakeTools();
    auto &point = hw.point;
    auto &timeline = hw.timeline;
    constexpr uint32_t kMomentFrames = 6; // (a moment of the timeline every tenth of a second)
    uint32_t toolsBefore = 0, rewindHeld = 0, rewoundMoments = 0;
    // (rewind let go of: the Training page's Countdown after rewind, its seconds, with the countdown over the picture
    // before the game goes on; 0 when none is running. Host-side only: no state, no replay has it)
    uint64_t rewindResumeAt = 0;
    bool pointByPlayer = false; // (the practice point set with its key: a training session keeps it, not its own)
    // The controls of each frame since the practice point was last set or gone back to, and of the attempt before
    // (replayed from the point: the controls are the player's again where it ends)
    struct FrameControls {
        uint32_t held[3];
    };
    std::vector<FrameControls> attempt, replay;
    size_t replayAt = 0;
    bool replaying = false;
    // A replay file (the Capture tab's Replay slots page): the board as it was when recording began, the features that
    // change the game as they were, and the controls the game was given each frame after, so that it plays again
    // exactly. Each frame's controls are kept by the board's frame (from `start`), so rewind and the practice point
    // take the replay back with the game: recording keeps only what led to where the game is, and playing goes on
    // from wherever the game was taken back to
    constexpr uint32_t kReplayParts = 300, kReplayBlock = 60; // (ReplayRun's check: parts of RAM, frames a block)
    struct ReplayRun {
        bool recording = false, playing = false;
        bool lost = false;           // (the board given another state or made anew: the run ends)
        uint64_t start = 0;          // (the board's frame when recording began)
        std::vector<uint8_t> state;  // (the board then)
        std::vector<int> features;   // (the features then)
        std::vector<FrameControls> frames;
        uint64_t endHash = 0;        // (the board's state hash after the last frame: 0, not known)
        std::vector<int> own;        // (played, or taken over: the player's own values of the features the replay set)
        std::vector<uint8_t> home;   // (playing: the player's board, put back when the replay ends; none once taken over)
        std::vector<uint8_t> table;  // (the score table kept when recording began: the one the game is given, as then)
        std::vector<uint8_t> ownTable; // (playing: the player's, kept again when it ends)
        std::string path;
        // (the check as it goes: each frame a part of the board's RAM hashed, kReplayParts frames going over all of it;
        // each kReplayBlock frames' hashes made one, kept in the file and compared as it plays)
        std::vector<uint64_t> parts;  // (by frame from the start, as `frames`)
        std::vector<uint64_t> blocks; // (playing: the recording's)
        bool differs = false;         // (playing: a block not as recorded, said once)
        uint64_t skipTo = 0;          // (playing: run on unseen to this board frame, a jump forward)
        bool match = false;           // (a kept match, port/match_replay.h: played by its viewer, not by this file's keys)
        uint32_t hostBefore = ~0u;    // (playing: the host's controls the frame before: a press is a jump or taking over)
        uint32_t hintFrames = 0;      // (playing: how long the keys' hint has been shown)
    } replayRun;
    int replayWanted = 0;            // (1: recording begun or ended, 2: played, 3: recorded from power-on; at the next frame the game runs)
    std::string replayWantedPath;
    uint32_t unseenFrames = 0;
    uint8_t late[60] = {};
    uint32_t lateFrames = 0, lateAt = 0;
    FrameControls unseenControls{};
    port::Hud hud;
    // Match replays (port/match_replay.h): every match kept as a file, and played back by the viewer; the menu's rows for
    // them (matchList, as the menu last listed them) and what the menu asked for, done at the loop's next turn
    port::MatchReplay matches;
    std::vector<port::MatchReplay::Entry> matchList;
    std::string matchWantedPath;
    bool matchStopWanted = false;
    int matchResume = 0; // (the watched match chosen again in the menu: 1 Play, on from where it is; 2 Restart)
    // (the Saved matches' rows: each match is a page, whose rows the menu's commands from matchCommand on are, each for a
    // kept match in matchList and what it does)
    enum class MatchDo { Play, Restart, Stop, Back, None };
    struct MatchRow {
        size_t match;
        MatchDo what;
    };
    std::vector<MatchRow> matchRowList;
    int matchCommand = -1;
    const size_t hitBoxesAt = FeatureIndex("hit_boxes");
    // (the hit boxes are drawn in a training session, and while a match replay is watched: not in play)
    auto boxesAllowed = [&]() { return !ThisGame().inTraining || ThisGame().inTraining(*board) || Watching(); };
    // (the Overlay opacity, as the menu has it now: the hud's)
    auto overlayOpacity = [&]() -> const port::OverlayOpacity & {
        const size_t at = FeatureIndex("overlay_opacity");
        return port::OverlayOpacityOf(at < features.size() ? features[at] : 0);
    };

    // (Overlay text, as the menu has it now: the online match's names, readings and chat; the first choice the usual)
    auto overlaySize = [&]() {
        using recomp::overlay::Size;
        static constexpr Size kSizes[] = {Size::Medium, Size::Large, Size::ExtraLarge, Size::Small};
        const size_t at = FeatureIndex("overlay_text");
        return kSizes[at < features.size() ? std::clamp(features[at], 0, 3) : 0];
    };

    std::string note;
    int noteFrames = 0;
    auto say = [&](const std::string &words) {
        note = words;
        noteFrames = 90;
    };
    int rendererNoted = rendererAtStart; // (the Renderer setting as last seen: a change in the menu is said once)
    int systemModeNoted = systemModeAt < features.size() ? features[systemModeAt] : 0;
    Board::Region regionNoted = regionChosen();
    if (aesMissingAtStart) {
        say("NO AES BIOS FOUND - MVS MODE");
    }
    const bool toolTimes = getenv("NEOGECOMP_TOOL_TIMES") != nullptr;
    auto timed = [&](const char *what, auto &&fn) {
        const auto t0 = std::chrono::steady_clock::now();
        fn();
        if (toolTimes) {
            fprintf(stderr, "tools: frame %llu: %s: %.2f ms (%zu moments, %.1f MB)\n", static_cast<unsigned long long>(frameCount), what,
                    std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(), timeline.Moments(),
                    timeline.Bytes() / 1048576.0);
        }
    };

    // ---- Run-ahead's frames kept (run-ahead 1 or 2, offline): the frames ahead are run as the game's own would be
    // (the sound chips running, the controls as held when they are run, their sound kept aside), each kept before it
    // is run (hw.NetKeep, in places 0 and 1 by turns), and the board left at the last. At the next frame, if the
    // controls are as the first of them was given and nothing else has a claim on the board, that frame is the game's
    // next and is taken as it is, with its sound; then only one frame more is run for the picture ahead: one frame run
    // for each shown, where run-ahead's frames were all run again each time. Otherwise the board is put back to the
    // game's own frame and run on as ever. The frames, the picture and the sound are the same either way
    // (NEOGECOMP_NO_AHEAD_KEEP=1: never kept). Online play has its own rollback, and run-ahead is off there
    struct AheadKept {
        struct Frame {
            int place;          // (the board as it was before this frame: hw.NetKeep's place)
            uint32_t held[3];   // (the controls it was given, as held)
            bool late;          // (it had no new picture: the speed readout's)
            uint64_t frame = 0, hash = 0; // (the board's frame and state hash after it: --state-log's)
            std::vector<int16_t> sound;
        };
        std::deque<Frame> frames; // (the frames run ahead of the game's own, oldest first; the board after the last)
        bool taken = false;       // (the first was taken as the game's next frame: the frame part runs none)
        Frame took;               // (... that one)
        uint64_t kept = 0, again = 0;
    } aheadKept;
    // (the frames ahead let go, the board being made anew or given another state: nothing put back)
    auto aheadForget = [&]() {
        for (const AheadKept::Frame &f : aheadKept.frames) {
            hw.NetDrop(f.place);
        }
        aheadKept.frames.clear();
        aheadKept.taken = false;
    };
    // ---- Save states ----
    auto statePath = [&](int slot) { return (savesFolder.empty() ? std::string(".") : savesFolder) + "/state" + std::to_string(slot) + ".bin"; };
    // (a game whose set changed for another version, a hack's: game.cfg's `set_version`, so the old one's states are not its)
    const std::string setVersion = GameConfigValue("set_version");
    const std::string stateHeader = Hw::kStateHeader + gameId + (setVersion.empty() ? "" : " " + setVersion);
    matches.identity = {gameId, RECOMP_VERSION, stateHeader};
    matches.folder = savesFolder.empty() ? std::string() : savesFolder + "/replays/";
    auto replayPath = [&](int slot) { return (savesFolder.empty() ? std::string(".") : savesFolder) + "/replay" + std::to_string(slot) + ".bin"; };
    // (Record replay or its end (1), or Play replay (2), with the Replay slot's file: the menu's rows, F8 and Shift+F8)
    auto replayAsk = [&](int wanted) {
        replayWanted = wanted;
        const size_t slotAt = FeatureIndex("replay_slot"); // (the Replay slots page's own: 0 is the first)
        replayWantedPath = replayPath(1 + (slotAt < features.size() ? features[slotAt] : 0));
    };
    // A replay file: this header, when it was written, its frames and its body's size, then the body (the kept
    // features, the board's state, the frames, the end's hash, the check's blocks: kReplayBlock) compressed; the first part alone says what is in a slot
    const std::string replayHeader = port::kReplayMagic + stateHeader; // (a board state's layout of another build: not this one's)
    struct ReplayInfo {
        bool ours = false; // (this game's and build's)
        int64_t when = 0;  // (time_t)
        uint64_t frames = 0, bodySize = 0;
    };
    auto replayInfoOf = [&](Archive &ar) {
        ReplayInfo info;
        uint64_t length = 0;
        ar.Pod(length);
        std::string header(length < 256 ? length : 0, ' ');
        ar.Bytes(header.data(), header.size());
        ar.Pod(info.when);
        ar.Pod(info.frames);
        ar.Pod(info.bodySize);
        info.ours = ar.Ok() && header == replayHeader;
        return info;
    };
    // (the Replay slot's choices: what each slot holds, read again each time the menu opens)
    auto replaySlotLabel = [&](int slot) {
        std::vector<uint8_t> head(1024);
        FILE *f = OpenFile(replayPath(slot), "rb");
        if (!f) {
            return std::to_string(slot) + "  (empty)";
        }
        head.resize(fread(head.data(), 1, head.size(), f));
        fclose(f);
        Archive ar(head, false);
        ReplayInfo info = replayInfoOf(ar);
        if (!info.ours) {
            // (0.9.0-beta.1's, format 2, still played: its length read past its state, its time the file's own)
            port::ReplayFileHead old;
            if (!port::ReadReplayFileHead(replayPath(slot), old) || old.version != 2 || old.stateHeader != stateHeader) {
                return std::to_string(slot) + "  (another version)";
            }
            info.frames = old.frames;
            std::error_code error;
            const auto written = std::filesystem::last_write_time(std::filesystem::path(std::u8string(
                                     reinterpret_cast<const char8_t *>(replayPath(slot).data()), replayPath(slot).size())),
                                                                  error);
            info.when = error ? 0
                              : static_cast<int64_t>(std::time(nullptr)) -
                                    std::chrono::duration_cast<std::chrono::seconds>(std::filesystem::file_time_type::clock::now() - written).count();
        }
        const int seconds = static_cast<int>(info.frames * std::chrono::duration<double>(Hw::kFrameTime).count());
        char words[64];
        const std::time_t when = static_cast<std::time_t>(info.when);
        char stamp[24] = "";
        if (const std::tm *local = std::localtime(&when)) {
            std::strftime(stamp, sizeof stamp, "%Y-%m-%d %H:%M", local);
        }
        snprintf(words, sizeof words, "%d  %d:%02d  %s", slot, seconds / 60, seconds % 60, stamp);
        return std::string(words);
    };
    auto saveState = [&](int slot) {
        std::vector<uint8_t> data;
        Archive ar(data, true);
        uint64_t length = stateHeader.size();
        ar.Pod(length);
        std::string header = stateHeader;
        ar.Bytes(header.data(), header.size());
        hw.BeforeSave();
        board->Serialize(ar);
        std::vector<uint8_t> packed;
        if (!PackState(data, packed)) {
            return false;
        }
        const std::string path = statePath(slot), temp = path + ".new";
        FILE *f = OpenFile(temp, "wb");
        if (!f) {
            return false;
        }
        const bool wrote = fwrite(packed.data(), 1, packed.size(), f) == packed.size();
        fclose(f);
        if (!wrote || !ReplaceFileWith(temp, path)) {
            return false;
        }
        // (beside it, what the menu says of the slot: the stage, and the picture as the player sees it)
        std::string where;
        if (const Game &game = ThisGame(); game.stage) {
            if (const int stage = game.stage(*board); stage >= 0) {
                where = "Stage " + std::to_string(stage + 1);
            }
        }
        std::vector<uint32_t> screen(static_cast<size_t>(Hw::kWidth) * Hw::kHeight), turned;
        readScreen(screen.data());
        int w = 0, h = 0;
        canvasSize(w, h);
        TurnTo(screen.data(), turnNow(), w, h, turned, cropNow());
        recomp::slots::Write(path, where, turned.data(), w, h, w, recomp::slots::Pixels::Abgr);
        return true;
    };
    auto loadState = [&](int slot) {
        rewindResumeAt = 0; // (the game jumps: nothing to be ready for)
        aheadForget(); // (frames run ahead are not the state's)
        std::vector<uint8_t> data;
        if (!ReadWholeFile(statePath(slot), data) || !UnpackState(data)) {
            return false;
        }
        Archive ar(data, false);
        uint64_t length = 0;
        ar.Pod(length);
        std::string header(length < 256 ? length : 0, ' ');
        ar.Bytes(header.data(), header.size());
        if (!ar.Ok() || header != stateHeader) {
            return false;
        }
        // (kept as it is first, so a state that does not read leaves the game as it was)
        saveScores();
        std::vector<uint8_t> before;
        Archive keep(before, true);
        hw.BeforeSave();
        board->Serialize(keep);
        const std::vector<uint8_t> card = board->card;
        board->Serialize(ar);
        if (!ar.Ok()) {
            Archive back(before, false);
            board->Serialize(back);
            return false;
        }
        board->card = card; // (the player's memory card is the one in the slot, not the one of when the state was kept)
        if (scores.Any()) {
            scores.PutOver(hw.ScoreRam(scoreBase), scoreBase);
        }
        hw.AfterLoad();
        hw.ToolsLost();
        replayRun.lost = true;
        return true;
    };

    // ---- The in-game menu (recomp-common/menu.h) ----
    recomp::Menu menu;
    int speed = recomp::layout::kFull; // (recomp::layout::kSpeeds' place: 1/8 to 8x)
    bool muted = mute;
    // (the Online page's Host a match, as cps2recomp's: the row that hosts, and while hosting the one that stops; the
    // menu made again with the other when that changes)
    recomp::MenuConfig menuConfig;
    // Hotkeys (recomp-common/hotkey.h; settings.ini's [menu] hotkeys): a key or button the player gave an option in the menu
    // (H or Y on its row), which steps it while playing; each menu feature's id for them (the Shader's Your own row too)
    // (off for now, as in cps2recomp: the code stays, and what a player gave an option before is not acted on)
    constexpr bool kHotkeys = false;
    recomp::Hotkeys hotkeys;
    std::vector<std::string> hotkeyIds;
    bool menuConfigured = false; // (menu has had menuConfig: a hotkey can step an option before the menu was ever opened)
    if (!settingsPath.empty()) {
        recomp::Ini ini(settingsPath);
        ini.load();
        hotkeys.Load(ini.get("menu", "hotkeys"));
    }
    const recomp::MenuCommand hostRow{"Online", "Host a match",
                                      "Others can join you online while you play on as you like (the menu, the training tools, "
                                      "save states): the match's code is at the bottom of the picture to give them, and with your "
                                      "name from the launcher's Online page it's in the lobby too. When someone joins, the game "
                                      "starts over for the match, with your board settings and Game page. This row again stops hosting."};
    const recomp::MenuCommand stopRow{"Online", "Stop hosting",
                                      "Others can no longer join: the match's code stops working. Your game goes on as it is."};
    // (and the Training mode page's Begin at the stage, the second command, where the game has it)
    const recomp::MenuCommand beginRow{kTrainingPage, "Begin at the stage",
                                       "A new game now, at the stage chosen below (Start at stage; Off: the first), from wherever the "
                                       "game is: the board starts again and is run on unseen, through a coin and Start, to that stage's "
                                       "beginning."};
    // (the Replay slots page's: ReplayRun)
    const recomp::MenuCommand replayRecordRow{kReplaysPage, "Record replay",
                                              "Records your play from now into the Replay slot below, until this row again (or "
                                              "a state loaded, a reset, quitting). Rewind takes it back with the game. F8 too."};
    const recomp::MenuCommand replayPlayRow{kReplaysPage, "Play replay",
                                            "Plays the replay in the Replay slot below, with the Game page and cheats it was "
                                            "recorded with. Left, right: 10 s back, on. Start: yours from there (F8: recorded on)."};
    const recomp::MenuCommand replayPowerOnRow{kReplaysPage, "Record from power-on",
                                               "Starts the game again and records it from its first frame into the Replay slot "
                                               "below: a small file, for a whole run. Record replay ends it."};
    const recomp::MenuCommand replayKeepRow{kReplaysPage, "Keep replay",
                                            "Copies the Replay slot's replay into the replays folder, named for the game and "
                                            "when it was recorded, so the slot can be used again."};
    const recomp::MenuCommand replayFolderRow{kReplaysPage, "Show replays folder",
                                              "Opens the folder kept replays are in. Copy one to replayN.bin in the saves folder to "
                                              "play it from slot N."};
    // (the Scene export page's: port/scene.h)
    const recomp::MenuCommand sceneRow{kScenePage, "Save scene",
                                       "Saves the picture as it is now, and each of the board's layers by itself (its sprites and its fix "
                                       "layer) with nothing where the layer has nothing, in a "
                                       "folder of its own in exports/scenes beside your saves, with a scene.json of the layers' order, "
                                       "back to front. The launcher's Open diorama shows it in 3D. Also Shift+F12."};
    const recomp::MenuCommand clipRow{kScenePage, "Record clip",
                                      "Saves the same for each frame from now, for as long as Clip length says, each layer's frames in a "
                                      "folder of their own (this row again, or Ctrl+F12, stops sooner). The game goes on as it does."};
    const recomp::MenuCommand folderRow{kScenePage, "Show scenes folder",
                                        "Opens exports/scenes beside your saves, where Save scene and Record clip write, in your file "
                                        "manager."};
    const recomp::MenuCommand viewRow{kScenePage, "View in 3D",
                                      "The picture as it is now as flat cut-outs at their own depths, to turn, pull apart and "
                                      "photograph, here in the game's window. The game waits. Not online."};
    const recomp::MenuCommand playRow{kScenePage, "Play in 3D",
                                      "The game played as flat cut-outs at their own depths, seen a little from one side, the health "
                                      "bars kept flat where the game tells them apart. To choose the angle, View in 3D, then Start or "
                                      "P. Only the picture is changed. Not online."};
    const recomp::MenuCommand flatRow{kScenePage, "Stop playing in 3D", "The game's own flat picture again."};
    // (the Capture tab's, after the scene's, where the game has side art and the system can run this program again: port/side_art.h)
    const recomp::MenuCommand exportRow{kScenePage, "Export pictures",
                                        "Writes the game's pictures (its title, illustrations and the like, as Side art has them) as PNG "
                                        "files, exactly as the board shows them, to exports/pictures beside your saves. Made from your "
                                        "ROM set the first time, unseen, in a minute or so."};
    const recomp::MenuCommand picturesFolderRow{kScenePage, "Show pictures folder",
                                                "Opens exports/pictures beside your saves, where Export pictures writes, in your file "
                                                "manager."};
    // (the Side art page's: its folder, where the player's own left.png, right.png and split.png go; port/side_art.h)
    const recomp::MenuCommand sideArtFolderRow{kSideArtPage, "Show side art folder",
                                               "Opens side-art beside your saves in your file manager. Put your own left.png, "
                                               "right.png or split.png there to show it in place of the cover or the game's "
                                               "pictures: it shows as soon as it is there."};
    // (the Video page's, the Capture tab's first: Record video, Save replay, Show videos folder)
    const recomp::MenuCommand videoRow{recomp::layout::kVideo, "Record video",
                                       "Records the game as you play it, with its sound, as an MP4 video in videos beside your "
                                       "saves, until this row again or Alt+F12. The picture is as shown, the training mode's "
                                       "readouts and all; the video's time is the game's: stopped or in this menu nothing is "
                                       "recorded, and slowed or sped up it plays at the game's own speed."};
    const recomp::MenuCommand videoReplayRow{recomp::layout::kVideo, "Save replay",
                                             "Saves what was just played, as long as Replay length says, as a video in videos (the "
                                             "game's picture and sound): kept all the while, so it needs no recording started. Made "
                                             "beside the game in a few seconds, which goes on meanwhile. Also Alt+Shift+F12. Not online."};
    const recomp::MenuCommand videoFolderRow{recomp::layout::kVideo, "Show videos folder",
                                             "Opens videos beside your saves, where Record video and Save replay write, in your file "
                                             "manager."};
    // (the Arcade monitor page's: recomp-common's crt_picture.h, where Switchres made the mode; not on a phone)
    const recomp::MenuCommand crtRow{"Arcade monitor", "CRT picture",
                                     "The picture's size and place on the CRT, set on the CRT itself: a test grid in place of the "
                                     "game, the d-pad or the arrows moving it, the shoulders or Q and E making it narrower or wider "
                                     "(the mode's own timings, never scaled). Kept for every game on this computer. Only with the "
                                     "CRT output on, on Windows."};
    // (Set up buttons: recomp-common's button_panel.h, drawn over the menu, which stays open; the panel is laid out as an AES
    // control panel's: the stick, then A B C D in one row)
    const recomp::MenuCommand buttonSetupRow{"Game", "Set up buttons",
                                             "A picture of the control panel: press the button on your own stick or pad you want for "
                                             "each one as it lights up, so the buttons are set by where they are, whatever they are "
                                             "called or labelled. Then try them; Start keeps them. Kept as the launcher's Controllers "
                                             "page keeps them."};
#ifdef __ANDROID__
    const bool hasPictures = false; // (no running this program again on a phone)
#else
    const bool hasPictures = !sideArtPlan.moments.empty();
#endif
    bool hostWanted = false, hostRowStop = false;
    int firstGameCommand = 0, replayCommand = -1, view3dCommand = -1, sceneCommand = -1, picturesCommand = -1, crtCommand = -1;
    int videoCommand = -1;
    int buttonSetupCommand = -1;
    bool buttonSetupAsked = false; // (the Game page's Set up buttons, opened at the loop's next turn)
    bool crtPictureAsked = false; // (the Arcade monitor page's CRT picture, opened at the loop's next turn)
    auto setHostRow = [&](bool hosting) {
        hostRowStop = hosting;
        menuConfig.commands = {hosting ? stopRow : hostRow};
        if (ThisGame().beginNow) {
            menuConfig.commands.push_back(beginRow);
        }
        // (then the game's own: an alternative mode begun from its page)
        firstGameCommand = static_cast<int>(menuConfig.commands.size());
        menuConfig.commands.insert(menuConfig.commands.end(), ThisGame().commands.begin(), ThisGame().commands.end());
        replayCommand = static_cast<int>(menuConfig.commands.size());
        menuConfig.commands.push_back(replayRecordRow);
        menuConfig.commands.push_back(replayPlayRow);
        menuConfig.commands.push_back(replayPowerOnRow);
        menuConfig.commands.push_back(replayKeepRow);
#ifndef __ANDROID__
        menuConfig.commands.push_back(replayFolderRow); // (a phone has no file manager to show it in)
#endif
        // (the matches kept, each a page of its own under Saved matches, named for it: Play, Restart, Stop (the one being
        // watched) and Back; as cps2recomp has them)
        matchCommand = -1;
        matchRowList.clear();
        menuConfig.pages.erase(std::remove_if(menuConfig.pages.begin(), menuConfig.pages.end(),
                                              [](const recomp::MenuPage &page) { return page.parent == port::kSavedMatches; }),
                               menuConfig.pages.end());
        if (ThisGame().playing) {
            matchCommand = static_cast<int>(menuConfig.commands.size());
            std::set<std::string> names;
            for (size_t n = 0; n < matchList.size(); n++) {
                const port::MatchReplay::Entry &entry = matchList[n];
                const bool now = matches.playing && entry.path == matches.path;
                std::string name = (now ? "> " : "") + entry.title;
                for (int more = 2; names.count(name); more++) {
                    name = (now ? "> " : "") + entry.title + " (" + std::to_string(more) + ")";
                }
                names.insert(name);
                menuConfig.pages.push_back({name, port::kSavedMatches, now ? "Playing now. " + entry.detail : entry.detail, false});
                const auto add = [&](const char *title, const std::string &detail, MatchDo what) {
                    menuConfig.commands.push_back({name, title, detail});
                    matchRowList.push_back({n, what});
                };
                if (!entry.playable) {
                    add("Can't be played", entry.detail, MatchDo::Back);
                    continue;
                }
                add("Play", now ? "Go on watching from where it is." : "Watch this match from its first frame.", MatchDo::Play);
                add("Restart", "Watch it again from its first frame.", MatchDo::Restart);
                if (now) {
                    add("Stop", "Stop watching: back to your own game, as it was before the replay.", MatchDo::Stop);
                }
                add("Back", "Back to the saved matches.", MatchDo::Back);
            }
            if (matchList.empty()) {
                menuConfig.commands.push_back({port::kSavedMatches, matches.folder.empty() ? "No folder to keep matches in" : "No matches kept yet",
                                               featureOn("match_replays") ? "Play a match (not in training): when it's over it is kept here."
                                                                          : "Turn on Keep my matches, then play a match: when it's over it is kept here."});
                matchRowList.push_back({0, MatchDo::None});
            }
        }
        videoCommand = static_cast<int>(menuConfig.commands.size());
        menuConfig.commands.push_back(videoRow);
        menuConfig.commands.push_back(videoReplayRow);
#ifndef __ANDROID__
        menuConfig.commands.push_back(videoFolderRow); // (a phone has no file manager to show it in)
#endif
        view3dCommand = static_cast<int>(menuConfig.commands.size());
        menuConfig.commands.push_back(viewRow);
        menuConfig.commands.push_back(view3d.Playing() ? flatRow : playRow);
        sceneCommand = static_cast<int>(menuConfig.commands.size());
        menuConfig.commands.push_back(sceneRow);
        menuConfig.commands.push_back(clipRow);
#ifndef __ANDROID__
        menuConfig.commands.push_back(folderRow); // (a phone has no file manager to show it in)
#endif
        if (hasPictures) {
            picturesCommand = static_cast<int>(menuConfig.commands.size());
            menuConfig.commands.push_back(exportRow);
            menuConfig.commands.push_back(picturesFolderRow);
        }
#ifndef __ANDROID__
        crtCommand = static_cast<int>(menuConfig.commands.size());
        menuConfig.commands.push_back(crtRow);
        menuConfig.commands.push_back(sideArtFolderRow); // (a phone has no file manager to show it in, nor side art)
#endif
        buttonSetupCommand = static_cast<int>(menuConfig.commands.size());
        menuConfig.commands.push_back(buttonSetupRow);
        menu.Configure(menuConfig);
    };
    // The Display page's Your own preset, under the Shader (recomp-common/own_shaders.h): the presets in the shaders
    // folder every game shares and this game's own, found again each time the menu opens (ownMenuRow), so one put
    // there while the game runs is in the list; chosen by name ([shader] own), which chooses Your own too. The menu's
    // features are the game's with this one after the Shader: menuFeature turns the menu's place into the game's
    // The menu keeps what a player changes while playing (the user's playtest, 2026-11-29), most often changed first
    // (menuRank); what is set once is the launcher's (--list-features marks those, port/main.cpp's kInLauncher; the
    // board's own settings are the card on a game's page, the autofire the Controllers page's, the match's readouts
    // the Online page's). rowFeature turns a menu row into the game's feature (kOwnRow: the Shader's Your own)
    constexpr size_t kOwnRow = SIZE_MAX;
    const std::vector<size_t> rowFeature = [&] {
        std::vector<size_t> kept;
        for (size_t i = 0; i < AllFeatures().size(); i++) {
            if (InGameMenu(AllFeatures()[i])) {
                kept.push_back(i);
            }
        }
        std::stable_sort(kept.begin(), kept.end(),
                         [](size_t a, size_t b) { return MenuRank(AllFeatures()[a].name) < MenuRank(AllFeatures()[b].name); });
        const auto at = std::find(kept.begin(), kept.end(), shaderAt);
        if (at != kept.end()) {
            kept.insert(at + 1, kOwnRow);
        }
        return kept;
    }();
    const size_t ownAt = static_cast<size_t>(std::find(rowFeature.begin(), rowFeature.end(), kOwnRow) - rowFeature.begin());
    recomp::shaders::Choices ownChoices;
    auto menuFeature = [&rowFeature](size_t at) { return at < rowFeature.size() && rowFeature[at] != kOwnRow ? rowFeature[at] : AllFeatures().size(); };
    auto ownMenuRow = [&]() {
        const OwnShaderFolders folders = OwnShaderFoldersOf(settingsPath);
        ownChoices = recomp::shaders::MakeChoices(recomp::shaders::Find(folders.game, folders.shared), ownShader);
        menuConfig.features[ownAt].choices = ownChoices.labels;
        menuConfig.features[ownAt].description = recomp::shaders::MenuDescription(folders.shared, folders.game);
    };
    // The Shader settings page's rows, after the game's features (at shaderRowAt and on): the preset drawing now's
    // parameters, made again when it changes (before the menu is configured: never while it is calling the host)
    const size_t shaderRowAt = rowFeature.size();
    std::vector<recomp::shaders::Row> shaderRows;
    auto shaderSettingsRows = [&]() {
        menuConfig.features.resize(std::min(menuConfig.features.size(), shaderRowAt));
        shaderRows = recomp::shaders::RowsOf(shading ? shading->Parameters() : std::vector<recomp::shaders::Parameter>());
        shaderRows.resize(std::min(shaderRows.size(), shaderValues.size()));
        if (menuConfig.features.size() == shaderRowAt) {
            for (const recomp::shaders::Row &row : shaderRows) {
                menuConfig.features.push_back({recomp::shaders::kParametersPage, row.title, row.description, row.steps.labels});
            }
        }
        shaderRowsStale = false;
    };
    // (the Replay slot's row: what each slot holds now)
    auto replaySlotRow = [&]() {
        for (size_t at = 0; at < menuConfig.features.size(); at++) {
            if (menuFeature(at) == FeatureIndex("replay_slot")) {
                for (size_t c = 0; c < menuConfig.features[at].choices.size(); c++) {
                    menuConfig.features[at].choices[c] = replaySlotLabel(static_cast<int>(c) + 1);
                }
            }
        }
    };
    {
        recomp::MenuConfig &mc = menuConfig;
        for (const size_t i : rowFeature) {
            if (i == kOwnRow) {
                mc.features.push_back(recomp::MenuFeature{AllFeatures()[shaderAt].category, recomp::shaders::kTitle, "", {}});
            } else {
                const recomp::FeatureInfo &f = AllFeatures()[i];
                mc.features.push_back({f.category, f.title, f.description, f.choices, false, (f.flags & recomp::kFeatureSlider) != 0});
            }
        }
        ownMenuRow();
        auto setFeature = [&](size_t i, int v) {
            features[i] = v;
            // (a feature of a kind of which one is on at a time: its category's others go off, as SetFeature has them in the file)
            if (v && (AllFeatures()[i].flags & recomp::kFeatureExclusive)) {
                for (size_t j = 0; j < AllFeatures().size() && j < features.size(); j++) {
                    if (j != i && (AllFeatures()[j].flags & recomp::kFeatureExclusive) && AllFeatures()[j].category == AllFeatures()[i].category) {
                        features[j] = 0;
                    }
                }
            }
            if (!settingsPath.empty()) {
                recomp::Ini ini(settingsPath);
                ini.load();
                recomp::SetFeature(ini, AllFeatures(), i, v);
                ini.save();
            }
        };
        mc.value = [&](size_t at) {
            if (at == ownAt) {
                return ownChoices.IndexOf(ownShader);
            }
            if (at >= shaderRowAt) {
                const size_t k = at - shaderRowAt;
                return k < shaderRows.size() && k < shaderValues.size() ? shaderRows[k].steps.IndexOf(shaderValues[k]) : 0;
            }
            const size_t i = menuFeature(at);
            return features[i];
        };
        mc.setValue = [&, setFeature](size_t at, int v) {
            if (at >= shaderRowAt) {
                // (a Shader settings row: the chain's value at once, and kept for this preset)
                const size_t k = at - shaderRowAt;
                if (!shading || shaderRowsStale || k >= shaderRows.size() || k >= shaderValues.size() || k >= shading->Parameters().size()) {
                    return;
                }
                const recomp::shaders::Parameter &parameter = shading->Parameters()[k];
                shaderValues[k] = shaderRows[k].steps.ValueAt(v);
                shading->SetParameter(parameter.name, shaderValues[k]);
                if (!settingsPath.empty()) {
                    recomp::Ini ini(settingsPath);
                    ini.load();
                    recomp::shaders::Keep(ini, shaderKey(), parameter, shaderValues[k]);
                    ini.save();
                }
                return;
            }
            if (at == ownAt) {
                ownShader = ownChoices.NameAt(v);
                if (!settingsPath.empty()) {
                    recomp::Ini ini(settingsPath);
                    ini.load();
                    recomp::shaders::Choose(ini, ownShader);
                    ini.save();
                }
                if (features[shaderAt] != kYourOwnShader) {
                    setFeature(shaderAt, kYourOwnShader);
                }
            } else {
                setFeature(menuFeature(at), v);
                if (const size_t with = guest::ResetWith(menuFeature(at)); with < features.size()) {
                    setFeature(with, 0);
                }
            }
            // (the Shader, or Your own's preset: drawn with at once, and a preset that won't load said here, in the menu)
            if (at == ownAt || menuFeature(at) == shaderAt) {
                followShader();
                if (!shaderProblem.empty()) {
                    menu.Note(shaderProblem);
                }
            }
        };
        // (of a feature of many choices, those the launcher lets the menu offer: the Shader's; and of one set on the
        // launcher (kFeatureLauncherOnly: an arcade monitor's), none but the one chosen and off, which the menu always
        // offers: the row can only be put back to off)
        {
            recomp::Ini ini(settingsPath);
            if (!settingsPath.empty()) {
                ini.load();
            }
            std::vector<std::vector<bool>> offered;
            for (const recomp::FeatureInfo &f : AllFeatures()) {
                offered.push_back(settingsPath.empty() ? std::vector<bool>() : recomp::MenuChoices(ini, f));
                if (f.flags & kFeatureLauncherOnly) {
                    offered.back().assign(std::max<size_t>(f.choices.size(), 2), false);
                }
            }
            mc.offered = [offered, ownAt, menuFeature, &features](size_t at, int choice) {
                const size_t feature = menuFeature(at);
                if (at != ownAt && !guest::Offered(features, feature, choice)) {
                    return false;
                }
                return at == ownAt || feature >= offered.size() || choice < 0 || choice >= static_cast<int>(offered[feature].size()) ||
                       offered[feature][static_cast<size_t>(choice)];
            };
        }
        // (no Speed row here, as in cps2recomp: Start training is the page's first row; the speeds are on the Game page)
        mc.pages.push_back({kTrainingPage, "",
                            "The training tools: the dummy, recording and playback, the input display, hit boxes, frame data, a "
                            "practice point and rewind (P stops the game, O goes on a frame at a time).",
                            true});
        mc.pages.push_back({kDummyPage, kTrainingPage,
                            "What the training session's dummy does: stands, crouches, jumps, records (player 1's controls work it) or replays a recording (one choice); how it guards; "
                            "whether it answers with its recording; Coin's recording keys.",
                            false});
        mc.pages.push_back({hitboxes::kPage, kTrainingPage, "Hit boxes drawn over the picture: each kind on or off, and its colour.", false});
        for (const recomp::MenuPage &page : ThisGame().pages) {
            mc.pages.push_back(page);
        }
        // (the Gadgets page under Display: framed panels in the margins beside the picture, port/gadgets.h)
        // (the Shader settings page under Display: the preset drawing now's own settings, recomp-common/shader_params.h;
        // with no shader it has no rows, and is not there)
        mc.pages.push_back({recomp::shaders::kParametersPage, recomp::layout::kDisplay, recomp::shaders::kParametersPageDescription, false});
        mc.pages.push_back({kGadgetsPage, recomp::layout::kDisplay,
                            "Framed panels in the space a wide window leaves at the picture's sides: the game's speed "
                            "(slowdown) graph, this machine's FPS and frame time graphs, and the controls held."});
#ifndef __ANDROID__
        // (the Side art page under Display: what fills the space beside the picture, port/side_art.h)
        mc.pages.push_back({kSideArtPage, recomp::layout::kDisplay,
                            "What fills the space beside the picture in a wide window: the game's cover, or a blur of the game.", false});
#endif
        // (no Board page: the board's settings are the launcher's, a card on the game's page)
#ifndef __ANDROID__
        mc.pages.push_back({"Arcade monitor", "Display", "A CRT at the game's own resolution: set on the launcher."});
#endif
        // (the Replays tab: Keep my matches, the Replay viewer page and the saved matches, each a page of its own, as
        // cps2recomp has them; port/match_replay.h)
        if (ThisGame().playing) {
            mc.pages.push_back({port::kReplays, "", "Your matches, kept as you play them, to watch again, study and play on from.", false});
            mc.pages.push_back({port::kReplayViewer, port::kReplays,
                                "What is drawn over a replay as it plays, and its controls bar: each training readout by itself, "
                                "whether or not it is on in training."});
            mc.pages.push_back({port::kSavedMatches, port::kReplays, "", false});
        }
        // (the Input latency page under Game: Run-ahead and Early frame, matching cps2recomp)
        mc.pages.push_back({kInputLatencyPage, "Game", "Less input lag than the board, each its own way. The game plays the same with any of them.", false});
        // (the Replay slots page, the Capture tab's with Scene export: your own play recorded by hand)
        mc.pages.push_back({kReplaysPage, "Game", "Your play recorded and played again exactly, a replay in each of its slots (not the save states').", false});
        // (the Video page under Game, the Capture tab's first: port/video_record.h)
        mc.pages.push_back({recomp::layout::kVideo, "Game", "What you play and hear, recorded as an MP4 video that plays anywhere.", false});
        // (the Scene export page under Game: port/scene.h)
        mc.pages.push_back({kScenePage, "Game",
                            "The picture taken apart: each of the board's layers by itself, as pictures with nothing where a layer "
                            "has nothing, for one frame or a few seconds, to open in the scene diorama.",
                            false});
        // (autofire is changed while playing, as cps2recomp's Rapid fire: the Controls page, the launcher's Controllers page too)
        mc.pages.push_back({"Controls", "", "The controls: autofire for each of the game's buttons, and Rapid shot's frames."});
        // (the standard speeds: these boards run faster than real time too, as fast forward does)
        recomp::layout::Speeds(mc, true);
        mc.speedDescription = recomp::layout::kSpeedDescription;
        mc.muted = [&]() { return muted; };
        mc.setMuted = [&](bool m) {
            muted = m;
            if (m) {
                clearAudio(); // (silent at once, not after what is queued)
            }
        };
        mc.confirmName = recomp::sdl::kConfirmName;
        mc.closeName = recomp::sdl::kCloseName;
        mc.slots = 99; // (save states: a tester asked for more than 9)
        mc.slotInfo = [&](int slot) { return recomp::slots::Read(statePath(slot)); }; // (the stage, when, a picture)
        // The standard layout (recomp-common/menu_layout.h): Online, Display, Game first; Alternative modes; the states;
        // the board's own rows; Reset all options, Reset game, Quit game, Resume. Speed and Mute on the Game page
        recomp::layout::Rows rows;
        rows.actions = {recomp::MenuRow(recomp::MenuRow::Action, 1, recomp::layout::kInsertCoin, "A coin into slot 1."),
                        recomp::MenuRow(recomp::MenuRow::Action, 2, recomp::layout::kTestMenu,
                                        "The board's test switch: the game's test menu: its settings, tests and bookkeeping.")};
        rows.resetDescription = "Starts the board again from power on.";
        // (as tabs: layout::Tabbed, which lays out the pages as Standard does as well)
        const bool hasOtherModes = std::any_of(ThisGame().commands.begin(), ThisGame().commands.end(),
                                               [](const recomp::MenuCommand &c) { return c.category == kModesPage; }) ||
                                   std::any_of(ThisGame().pages.begin(), ThisGame().pages.end(),
                                               [](const recomp::MenuPage &p) { return p.parent == kModesPage; });
        recomp::layout::Tabbed(mc, rows);
        if (!hasOtherModes) {
            // (no Modes tab when Training is the only other way to play, so it is a tab of its own and the Alternative
            // modes page, which the standard layout puts it under, is not there)
            mc.tabs.erase(std::remove_if(mc.tabs.begin(), mc.tabs.end(), [](const recomp::MenuTab &tab) { return tab.name == recomp::layout::kTabModes; }),
                          mc.tabs.end());
            mc.pages.erase(std::remove_if(mc.pages.begin(), mc.pages.end(), [](const recomp::MenuPage &page) { return page.name == recomp::layout::kModes; }),
                           mc.pages.end());
            for (recomp::MenuPage &page : mc.pages) {
                if (page.parent == recomp::layout::kModes) {
                    page.parent.clear();
                }
            }
        }
        for (auto &group : mc.groups) {
            group.erase(std::remove_if(group.begin(), group.end(), [](const recomp::MenuRow &row) { return row.kind == recomp::MenuRow::Page && row.title == recomp::layout::kModes; }),
                        group.end());
        }
        for (recomp::MenuTab &tab : mc.tabs) {
            if (tab.name == recomp::layout::kTabCapture) {
                tab.pages.push_back(kReplaysPage); // (after Scene export: recomp-common's Capture tab has no page of replays by hand)
            }
            // (the Replays page is a tab of its own, not a row of the Game tab)
            tab.rows.erase(std::remove_if(tab.rows.begin(), tab.rows.end(),
                                          [](const recomp::MenuRow &row) { return row.kind == recomp::MenuRow::Page && row.title == port::kReplays; }),
                           tab.rows.end());
        }
        if (ThisGame().playing) {
            // (after Training, as cps2recomp's: Keep my matches and the Replay viewer, then the matches kept)
            const auto training = std::find_if(mc.tabs.begin(), mc.tabs.end(),
                                               [](const recomp::MenuTab &tab) { return tab.name == recomp::layout::kTabTraining; });
            mc.tabs.insert(training == mc.tabs.end() ? mc.tabs.end() : training + 1,
                           recomp::MenuTab{port::kReplays, {port::kReplays, port::kSavedMatches}});
        }
        // (an option's default, which X puts back and against which a row shows as changed: as the Enhanced preset has
        // it, as Reset all options puts it; the Shader's Your own row has none but its first)
        {
            recomp::Ini preset("");
            recomp::SetPreset(preset, AllFeatures(), "enhanced");
            std::vector<int> defaults = recomp::FeatureValues(preset, AllFeatures());
            mc.defaultValue = [&, defaults = std::move(defaults), ownAt, menuFeature](size_t at) {
                if (at >= shaderRowAt) {
                    // (a Shader settings row: the preset's own value)
                    return at - shaderRowAt < shaderRows.size() ? shaderRows[at - shaderRowAt].steps.initial : 0;
                }
                return at == ownAt || menuFeature(at) >= defaults.size() ? 0 : defaults[menuFeature(at)];
            };
        }
        mc.tabsName = recomp::sdl::kTabsName;
        mc.backName = recomp::sdl::kBackName;
        for (size_t at = 0; at < mc.features.size(); at++) {
            hotkeyIds.push_back(at == ownAt ? "shader_own" : AllFeatures()[menuFeature(at)].name);
        }
        if (kHotkeys) {
            mc.hotkey = [&hotkeys, &hotkeyIds](size_t at) { return at < hotkeyIds.size() ? hotkeys.Of(hotkeyIds[at]).Name() : std::string(); };
            mc.hotkeyName = recomp::sdl::kHotkeyName;
        }
        setHostRow(false);
        if (speedAtStart >= 0) {
            menu.SetSpeed(speedAtStart);
            speed = menu.Speed() < 0 ? recomp::layout::kFull : menu.Speed();
        }
    }

    const port::BoundTable &table = port::MakeBoundTable(2, config.count("buttons") ? config["buttons"] : "");
    recomp::Bindings bindings = recomp::LoadBindings(settingsPath, table.table); // (Set up buttons changes it)
    Controls controls;
    controls.table = &table;
    controls.bindings = &bindings;
    controls.features = &features;
    // The gamepads: every one connected, each in a seat (a let-go one's seat stays empty for the next), and each
    // player's from them: those the launcher's Controllers page gave a player, then the rest in their seats' order
    // (recomp-common bindings.h: [controllers]); given out again when one comes or goes, not every frame
    const recomp::PadChoices padChoices = settingsPath.empty() ? recomp::PadChoices{} : recomp::LoadPadChoices(settingsPath);
    SDL_Gamepad *seats[8] = {};
    auto seated = [&]() {
        int count = 0;
        for (int i = 0; i < 8; i++) {
            count = seats[i] ? i + 1 : count;
        }
        recomp::AssignPads(padChoices, seats, count, 2, controls.pads);
    };
    // A gamepad into the first empty seat, once: one given its mapping after it came can be told of twice
    auto seatPad = [&](SDL_JoystickID id) {
        SDL_Gamepad **empty = nullptr;
        for (auto &p : seats) {
            if (p && SDL_GetGamepadID(p) == id) {
                return;
            }
            empty = !empty && !p ? &p : empty;
        }
        if (empty && (*empty = SDL_OpenGamepad(id))) {
            // (which pads the game has, in game.log: Steam Input's, or SDL's own driver's)
            const char *name = SDL_GetGamepadName(*empty);
            printf("gamepad: %s\n", name ? name : "(no name)");
        }
        seated();
    };
    // The controllers as the launcher has them: a layout set there (Controllers, Set up buttons), and a generic one for
    // what SDL knows only as a joystick (recomp-common's gamepads.h)
    if (!settingsPath.empty()) {
        recomp::AddGamepadMappings(recomp::GamepadMappingFolders(settingsPath));
        recomp::MapUnknownJoysticks();
    }
    // A key a control has been given (the launcher's Controllers page): it does only that, not a hotkey's work
    auto keyBound = [&](SDL_Scancode key) {
        for (int p = 0; p < 2; p++) {
            for (int a = 0; a < table.table.count; a++) {
                if (bindings.key[p][a] == key) {
                    return true;
                }
            }
        }
        return false;
    };
    // Why a key or button can't be a hotkey: it plays the game, or is one of this program's own ("": it can)
    auto hotkeyTaken = [&](recomp::Hotkey hk) -> std::string {
        static const SDL_Scancode own[] = {SDL_SCANCODE_P, SDL_SCANCODE_O, SDL_SCANCODE_T, SDL_SCANCODE_F2, SDL_SCANCODE_F3, SDL_SCANCODE_F5,
                                           SDL_SCANCODE_F6, SDL_SCANCODE_F7, SDL_SCANCODE_F8, SDL_SCANCODE_F9, SDL_SCANCODE_F11, SDL_SCANCODE_F12,
                                           SDL_SCANCODE_MINUS, SDL_SCANCODE_EQUALS};
        if (hk.key != SDL_SCANCODE_UNKNOWN && (keyBound(hk.key) || std::find(std::begin(own), std::end(own), hk.key) != std::end(own))) {
            return "That key plays the game.";
        }
        if (hk.button != SDL_GAMEPAD_BUTTON_INVALID) {
            for (int p = 0; p < 2; p++) {
                for (int a = 0; a < table.table.count; a++) {
                    if (bindings.pad[p][a].button == hk.button) {
                        return "That button plays the game.";
                    }
                }
            }
        }
        return "";
    };
    const bool tabFree = !keyBound(SDL_SCANCODE_TAB); // (Tab opens the menu too, unless fast forward or another has it)
    controls.nineService = !keyBound(SDL_SCANCODE_9);
    controls.touch = &touch;
    auto attach = [&]() {
        controls.board = board.get();
        board->onInputRead = [](void *context) { static_cast<Controls *>(context)->Read(); };
        board->onInputReadContext = &controls;
        board->soundtrack.FindMusic(board->m1, ThisGame().soundtrack);
        soundtrackFollow(true);
    };
    attach();

    // ---- The input lag readout (the feature input_lag), in three parts. The game's: how many frames after a press
    // the picture first shows it, found in play by running the next frames twice from one moment (the stick as held,
    // and pushed the other way), unseen as run-ahead's frames are, every few seconds: the first frame whose picture is
    // not the same; the value most tries give. Run-ahead's frames off that. The port's: from a key or button going down
    // (the event's own time) to the frame that has it handed to the screen. What the screen adds is not known here.
    // A look is spread over the frames shown (issue #17: all of it in one frame made that frame late on a slower
    // machine, a stutter every few seconds): the moment is set aside twice (hw.LookKeep), and then each frame shown
    // runs one frame of one of the two runs, by turns, before the game's own (hw.LookIn, LookFrame, LookOut), so no
    // frame has more than one frame's work more. The runs' pictures are the same as when they were run in one go, so
    // the readout's numbers are too. Once the last tries all agree it looks less often; again soon when play resumes
    // (a new game, a continue).
    constexpr int kLagFrames = 10, kLagTries = 5;
    constexpr uint64_t kLagEvery = 240, kLagSteadyEvery = 3600, kLagAway = 120;
    struct Lag {
        int found[kLagTries] = {}, tries = 0, game = 0; // (game: 0 until found)
        uint64_t nextAt = 0;
        bool wasOn = false, wasOneFrameLess = false;
        uint64_t pressedAt = 0; // (ns; 0: no press waiting to be shown)
        double portMs = 0;
        int presses = 0;
        // (the look under way: its frames run so far, both runs together, by turns; 0: none)
        int look = 0;
        uint64_t lookAt = 0, plain[kLagFrames] = {};
        uint32_t held[3] = {};
        uint64_t away = 0; // (frames out of play since play was last seen)
    } lag;
    const size_t inputLagAt = FeatureIndex(ToolkitFeature::InputLag);
    auto lagOn = [&]() { return inputLagAt < features.size() && features[inputLagAt] != 0; };
    auto lagSteady = [&]() {
        if (lag.tries < kLagTries) {
            return false;
        }
        for (int i = 1; i < kLagTries; i++) {
            if (lag.found[i] != lag.found[0]) {
                return false;
            }
        }
        return true;
    };
    auto lagFound = [&](int found) {
        lag.found[lag.tries++ % kLagTries] = found;
        // (the value most tries gave; of two as common, the smaller)
        int best = 0, bestCount = 0;
        for (int i = 0; i < std::min(lag.tries, kLagTries); i++) {
            int count = 0;
            for (int j = 0; j < std::min(lag.tries, kLagTries); j++) {
                count += lag.found[j] == lag.found[i];
            }
            if (count > bestCount || (count == bestCount && lag.found[i] < best)) {
                best = lag.found[i];
                bestCount = count;
            }
        }
        lag.game = best;
        if (getenv("NEOGECOMP_REPORT_LAG")) {
            fprintf(stderr, "input lag: frame %llu: the game shows a press %d frames on (try %d; most often %d)\n",
                    static_cast<unsigned long long>(lag.lookAt), found, lag.tries, lag.game);
        }
    };
    // (a look begun: the moment set aside, and the controls held then, which both runs start from)
    auto lagBegin = [&]() {
        lag.held[0] = board->inputs[0];
        lag.held[1] = board->inputs[1];
        lag.held[2] = board->system;
        lag.lookAt = frameCount;
        hw.LookKeep();
        lag.look = 1; // (the next frame shown runs its first frame)
    };
    std::vector<uint32_t> lagScreen(static_cast<size_t>(Hw::kWidth) * Hw::kHeight);
    // (a look's frame's picture, read a frame after it was run (the GPU not waited for): to the run with the stick
    // as held, or compared with it)
    auto lagPicture = [&](int step) {
        const int way = step % 2, n = step / 2;
        if (!hw.LookScreen(step % 2, lagScreen.data())) {
            lag.look = 0;
            return;
        }
        uint64_t h = 0xCBF29CE484222325ull;
        for (uint32_t p : lagScreen) {
            h = (h ^ p) * 0x100000001B3ull;
        }
        if (!way) {
            lag.plain[n] = h;
        } else if (h != lag.plain[n]) {
            lag.look = 0;
            lagFound(n + 1);
        } else if (n + 1 == kLagFrames) {
            lag.look = 0; // (the stick changed nothing in the picture: no try)
        }
    };
    // (one frame of the look: the run with the stick as held, or the one with it pushed, by turns; after the
    // picture of the one before is looked at)
    auto lagStep = [&]() {
        const int step = lag.look - 1;
        if (step > 0 && !hw.LookReady((step - 1) % 2)) {
            return; // (the GPU not yet done with the frame before: the next frame shown, then, not this one held up)
        }
        if (step > 0) {
            lagPicture(step - 1);
            if (!lag.look) {
                return;
            }
        }
        const int way = step % 2;
        const uint32_t still[3] = {lag.held[0], lag.held[1], 0}, pushed[3] = {lag.held[0] ^ kInRight, lag.held[1], 0};
        const uint32_t *these = way ? pushed : still;
        const uint32_t heldBefore[3] = {board->inputs[0], board->inputs[1], board->system};
        const uint32_t *forcedBefore = controls.forced;
        controls.forced = these;
        hw.LookIn(way);
        board->inputs[0] = these[0];
        board->inputs[1] = these[1];
        board->system = these[2];
        controls.readThisFrame = false;
        beforeFrame();
        SetLooking(true);
        hw.LookFrame(step % 2);
        SetLooking(false);
        hw.LookOut(way);
        controls.forced = forcedBefore;
        controls.readThisFrame = false;
        board->inputs[0] = heldBefore[0];
        board->inputs[1] = heldBefore[1];
        board->system = heldBefore[2];
        lag.look++;
    };
    auto lagLine = [&](int ahead, bool autoAhead) {
        char text[96];
        const double frameMs = std::chrono::duration<double, std::milli>(Hw::kFrameTime).count();
        if (!lag.game) {
            snprintf(text, sizeof text, "INPUT LAG  GAME ? (IN PLAY)  PORT %.0f MS", lag.portMs);
            return std::string(text);
        }
        // (the frame the press is first read in is the port's time; the game's frames after it, less run-ahead's)
        const int after = std::max(0, lag.game - 1 - ahead);
        const double port = lag.presses ? lag.portMs : frameMs;
        if (autoAhead) {
            // (Auto: the level in use now)
            snprintf(text, sizeof text, "INPUT LAG  GAME %dF  RUN-AHEAD AUTO -%d  PORT %.0f MS  = %.0f MS", lag.game, ahead, port, after * frameMs + port);
        } else if (ahead) {
            snprintf(text, sizeof text, "INPUT LAG  GAME %dF  RUN-AHEAD -%d  PORT %.0f MS  = %.0f MS", lag.game, ahead, port, after * frameMs + port);
        } else {
            snprintf(text, sizeof text, "INPUT LAG  GAME %dF  PORT %.0f MS  = %.0f MS", lag.game, port, after * frameMs + port);
        }
        return std::string(text);
    };


    std::vector<uint32_t> picture(Hw::kWidth * Hw::kHeight), turned, frozen, shown, standing;
    int turnedW = 0, turnedH = 0, frozenW = 0, frozenH = 0;
    // The menu's buttons as they are held now (recomp-common/menu_sdl.h: the arrows, the d-pad and the left stick,
    // Enter, Space and A to choose, Backspace and B to go back; the A key confirms too, as it did). Held arrows go on
    // through the rows and the choices (recomp-common's MenuRepeat). Asked only while the menu is open: closed, the
    // frame has nothing of the menu's but Start and Select's check (as before)
    recomp::MenuRepeat menuRepeat;
    auto menuHeld = [&]() {
        SDL_PumpEvents();
        const bool *keys = SDL_GetKeyboardState(nullptr);
        // (and the touch controls' stick and first two buttons: port/touch.h)
        touch.Feed();
        touch.Read(true);
        return recomp::sdl::MenuHeld(keys, controls.pads, 2) | (keys[SDL_SCANCODE_A] ? recomp::kMenuConfirm : 0u) | touch.Menu();
    };
    // (Start and Select of one gamepad held together: they open the menu, and close it)
    recomp::sdl::MenuChord chord;
    // (compact on the CRT itself, by itself: recomp-common/arcade_sdl.h)
    auto compactMenu = [&]() { return arcade.OnArcade(window); };
    // The menu's own picture: the picture under it (frozen) turned back by the menu's turn, so the menu lays itself out
    // for the screen as the player has it (a monitor turned on its side: taller than wide); drawn there, then turned
    // onto the picture as shown (shown, frozenW x frozenH). Not turned: drawn on frozen as it is
    std::vector<uint32_t> menuOwn, menuUnder;
    int menuTurn = 0, menuW = 0, menuH = 0;
    auto standMenu = [&]() {
        menuTurn = menuTurnNow();
        recomp::turn::TurnedSize(menuTurn, frozenW, frozenH, menuW, menuH);
        if (menuTurn) {
            menuUnder.resize(frozen.size());
            recomp::turn::TurnPixels(frozen.data(), frozenW, frozenH, 360 - menuTurn, menuUnder.data());
        }
    };
    auto drawMenu = [&]() {
        if (menuTurnNow() != menuTurn) {
            standMenu(); // (the Menu orientation changed in the menu: turned at once)
        }
        if (!menuTurn) {
            shown = frozen;
            menu.Draw(shown.data(), frozenW, frozenH);
            return;
        }
        menuOwn = menuUnder;
        menu.Draw(menuOwn.data(), menuW, menuH);
        shown.resize(frozen.size());
        recomp::turn::TurnPixels(menuOwn.data(), menuW, menuH, menuTurn, shown.data());
    };
    // Set up buttons (recomp-common's button_panel.h; the menu's command): the panel over the picture, the menu open beneath;
    // drawn each frame (what is held lights up, the button asked for blinks)
    recomp::sdl::ButtonSetup buttonSetup;
    recomp::QuitPress quitPress; // (Quit to launcher's press: recomp-common's bindings.h)
    recomp::StatePresses statePresses; // (Save state, Load state, the slot before and after: the player's keys or buttons)
    // (one of those, or F5, F9, F6 and F7: as the menu's rows, and a word on what the slot holds)
    auto stateKey = [&](unsigned press) {
        if (!menuConfigured) {
            ownMenuRow();
            shaderSettingsRows();
            menu.Configure(menuConfig); // (the menu's slot words need its slotInfo, before it is first opened)
            menuConfigured = true;
        }
        auto upper = [](std::string words) { // (the notes' writing has capitals alone)
            for (char &c : words) {
                c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
            }
            return words;
        };
        const int slot = menu.Slot();
        if (press & recomp::kStateSave) {
            const bool saved = saveState(slot);
            menu.ForgetSlots();
            say(saved ? "STATE SAVED  SLOT " + std::to_string(slot) : "STATE NOT SAVED");
        } else if (press & recomp::kStateLoad) {
            say(loadState(slot) ? "STATE LOADED  SLOT " + std::to_string(slot) : "NO STATE IN SLOT " + std::to_string(slot));
        } else if (press & (recomp::kStateSlotPrev | recomp::kStateSlotNext)) {
            menu.SetSlot(slot + (press & recomp::kStateSlotNext ? 1 : -1));
            say(upper(menu.SlotLine(menu.Slot())));
        }
    };
    auto drawSetup = [&]() {
        if (menuTurnNow() != menuTurn) {
            standMenu();
        }
        if (!menuTurn) {
            shown = frozen;
            buttonSetup.Draw(shown.data(), frozenW, frozenH, SDL_GetTicks(), compactMenu());
            return;
        }
        menuOwn = menuUnder;
        buttonSetup.Draw(menuOwn.data(), menuW, menuH, SDL_GetTicks(), compactMenu());
        shown.resize(frozen.size());
        recomp::turn::TurnPixels(menuOwn.data(), menuW, menuH, menuTurn, shown.data());
    };
    auto openMenu = [&]() {
        readScreen(picture.data());
        canvasSize(frozenW, frozenH); // (the picture's shape as shown, three times the board's size: room for the text)
        if (arcade.OnArcade(window)) {
            // (on an arcade monitor, on the board's own pixels and lines, which a super resolution stretches across as it
            // does the game's: the compact menu's letters as the monitor shows the game's, not shrunk to a third)
            frozenW = Hw::kWidth;
            frozenH = Hw::kHeight;
        }
        menu.SetCompact(compactMenu());
        if (wideNow()) {
            TurnTo(board->video.widePicture.data(), turnNow(), frozenW, frozenH, frozen, 0, NeoVideo::kWideWidth);
        } else {
            TurnTo(picture.data(), turnNow(), frozenW, frozenH, frozen, cropNow());
        }
        standMenu();
        ownMenuRow(); // (the presets there now)
        shaderSettingsRows(); // (the preset drawing now's settings)
        replaySlotRow();
        matchList = matches.List(); // (the matches kept now)
        setHostRow(hostRowStop);
        menu.Configure(menuConfig);
        menuConfigured = true;
        menu.Open();
        menuRepeat.Step(menuHeld()); // (what opened it is not also a press in it)
        if (ThisGame().menuOpened) {
            ThisGame().menuOpened(*board); // (the Select of Start and Select together, if it came a frame first)
        }
    };
    // Where the menu's picture (menuW x menuH, turned by menuTurn onto the picture as shown, frozenW x frozenH) is in
    // the window: place(), in the window's pixels, as show() puts it there on every path (SDL's renderer, the GPU's, a
    // shader's); the mouse and the fingers mapped back through the turn
    auto menuPlace = [&]() {
        const SDL_FRect to = place();
        return recomp::sdl::MenuPlace{to.x, to.y, to.w, to.h, menuW, menuH, menuTurn};
    };
    // F12: the board's picture as it is shown (turned and shaped, three times the board's size; no shader, no tools'
    // writing) into the saves folder's screenshots/, named by the game and the time
    auto screenshot = [&]() {
        namespace fs = std::filesystem;
        const std::string folder = (savesFolder.empty() ? std::string(".") : savesFolder) + "/screenshots/";
        std::error_code error;
        fs::create_directories(fs::path(folder), error);
        char stamp[32] = "";
        const std::time_t now = std::time(nullptr);
        if (const std::tm *local = std::localtime(&now)) {
            std::strftime(stamp, sizeof stamp, "%Y-%m-%d %H.%M.%S", local);
        }
        std::string name = gameId + " " + stamp;
        for (int n = 2; fs::exists(fs::path(folder + name + ".png"), error); n++) {
            name = gameId + " " + stamp + " " + std::to_string(n);
        }
        std::vector<uint32_t> board(static_cast<size_t>(Hw::kWidth) * Hw::kHeight), out;
        readScreen(board.data());
        int w = 0, h = 0;
        canvasSize(w, h);
        TurnTo(board.data(), turnNow(), w, h, out, cropNow());
        const std::string path = folder + name + ".png";
        if (WritePng(path.c_str(), out.data(), static_cast<uint32_t>(w), static_cast<uint32_t>(h))) {
            fprintf(stderr, "screenshot: %s\n", path.c_str());
            say("SCREENSHOT SAVED  screenshots/" + name + ".png");
        } else {
            fprintf(stderr, "screenshot: could not write %s\n", path.c_str());
            say("SCREENSHOT NOT SAVED");
        }
    };
    // (a photo of the 3D view, beside the screenshots; what to say of it)
    view3d.photo = [&](const std::vector<uint32_t> &pixels, int w, int h) {
        namespace fs = std::filesystem;
        const std::string folder = (savesFolder.empty() ? std::string(".") : savesFolder) + "/screenshots/";
        std::error_code error;
        fs::create_directories(port::TextPath(folder), error);
        char stamp[32] = "";
        const std::time_t now = std::time(nullptr);
        if (const std::tm *local = std::localtime(&now)) {
            std::strftime(stamp, sizeof stamp, "%Y-%m-%d %H.%M.%S", local);
        }
        const std::string base = gameId + " " + stamp + " 3D";
        std::string name = base;
        for (int n = 2; fs::exists(port::TextPath(folder + name + ".png"), error); n++) {
            name = base + " " + std::to_string(n);
        }
        const bool saved = WritePng((folder + name + ".png").c_str(), pixels.data(), static_cast<uint32_t>(w), static_cast<uint32_t>(h));
        return saved ? "screenshots/" + name + ".png" : std::string(recomp::Tr("SCREENSHOT NOT SAVED"));
    };
    // The game's last picture, left in its folder beside settings.ini when it is quit from the menu: the launcher's tile for
    // it (picture.png, recomp-common/launcher). Not from a test's run, nor a start that went straight back out
    auto keepPicture = [&]() {
        if (settingsPath.empty() || checkVideo || frameCount < 600) {
            return;
        }
        std::vector<uint32_t> board(static_cast<size_t>(Hw::kWidth) * Hw::kHeight), out;
        readScreen(board.data());
        int w = 0, h = 0;
        canvasSize(w, h);
        TurnTo(board.data(), turnNow(), w, h, out, cropNow());
        const std::filesystem::path path = std::filesystem::path(settingsPath).parent_path() / "picture.png";
        if (!WritePng(path.string().c_str(), out.data(), static_cast<uint32_t>(w), static_cast<uint32_t>(h))) {
            fprintf(stderr, "picture: could not write %s\n", path.string().c_str());
        }
    };
    // The scene export (port/scene.h): the picture taken apart, each of the board's layers by itself, turned as the
    // player sees it; the shape of a pixel as shown (the Aspect feature's); the hit boxes shown, listed and drawn as a
    // layer of their own at the board's pixels; and the tools' writing (not the notes, which say what was saved), a
    // layer of its own at the writing's size. Shift+F12 or Save scene a frame's, in the saves folder's exports/scenes/;
    // Ctrl+F12 or Record clip, the same for every frame of a few seconds (the Scene export page's Clip length)
    port::SceneExport sceneExport;
    const size_t clipLengthAt = FeatureIndex("scene_clip_length");
    auto sceneName = [&]() {
        char stamp[32] = "";
        const std::time_t now = std::time(nullptr);
        if (const std::tm *local = std::localtime(&now)) {
            std::strftime(stamp, sizeof stamp, "%Y-%m-%d %H.%M.%S", local);
        }
        return gameId + " " + stamp;
    };
    auto scenesFolder = [&]() { return (savesFolder.empty() ? std::string(".") : savesFolder) + "/exports/scenes/"; };
    // ---- The Video page (as cps2recomp's, port/video_record.h): Record video (Alt+F12) writes what is played and heard as
    // an MP4 in videos/ beside the saves, the picture as shown with the tools' writing over it, until it is chosen again;
    // the video's time is the game's (stopped or in the menu nothing is recorded). Save replay (Alt+Shift+F12) saves the
    // last seconds of play (Replay length) as a video: they are kept all the while as the board a second apart and every
    // frame's controls, and played again into the video a few frames in each tick, beside the game, which goes on as it
    // does (on a copy of the board traded in and out, as the input lag readout's looks are). --export-video makes a kept
    // match into a video, the game's picture alone (the launcher's Tools tab, Export).
    port::VideoRecorder recorder;
    uint64_t videoFrame = 0; // (the board's frame the last picture of the recording was of)
    const double videoFps = 1.0 / std::chrono::duration<double>(Hw::kFrameTime).count();
    auto videosFolder = [&]() { return (savesFolder.empty() ? std::string(".") : savesFolder) + "/videos/"; };
    // (a path from UTF-8 text, and a file's name from its path, without the folders)
    auto fsPath = [](const std::string &text) { return std::filesystem::path(std::u8string(text.begin(), text.end())); };
    auto leafName = [](const std::string &path) {
        const size_t slash = path.find_last_of("/\\");
        return slash == std::string::npos ? path : path.substr(slash + 1);
    };
    // (the video's size, from Video size: so many times the board's lines, or 1080, in the picture's shape as shown)
    auto videoSize = [&](int &width, int &height) {
        static const int kTimes[] = {3, 2, 4, 0};
        const size_t at = FeatureIndex("video_size");
        const int choice = at < features.size() ? std::clamp(features[at], 0, 3) : 0;
        float sw = 0, sh = 0;
        shapeNow(sw, sh);
        const int down = turnNow() % 180 ? Hw::kWidth : Hw::kHeight;
        port::VideoRecorder::SizeFor(sw / sh, kTimes[choice] ? down * kTimes[choice] : 1080, width, height);
    };
    // (the game's own picture, stood up as shown: a replay's, an export's)
    std::vector<uint32_t> videoUpright;
    auto videoBoardPicture = [&](port::VideoRecorder &to, int frames) {
        int w = 0, h = 0;
        hw.ResolvePicture();
        if (wideNow()) {
            w = turnNow() % 180 ? Hw::kHeight : NeoVideo::kWideWidth;
            h = turnNow() % 180 ? NeoVideo::kWideWidth : Hw::kHeight;
            TurnTo(board->video.widePicture.data(), turnNow(), w, h, videoUpright, 0, NeoVideo::kWideWidth);
        } else {
            Turn(board->PictureData().data(), turnNow(), 1, videoUpright, w, h, cropNow());
        }
        float sw = 0, sh = 0;
        shapeNow(sw, sh);
        to.Picture(videoUpright.data(), w, h, sw / sh, frames);
    };
    auto videoName = [&](const std::string &suffix) {
        std::error_code error;
        std::filesystem::create_directories(fsPath(videosFolder()), error);
        std::string name = sceneName() + suffix;
        for (int n = 2; std::filesystem::exists(fsPath(videosFolder() + name + ".mp4"), error); n++) {
            name = sceneName() + suffix + " " + std::to_string(n);
        }
        return name;
    };
    auto videoStart = [&](const std::string &path) {
        int width = 0, height = 0;
        videoSize(width, height);
        std::string why;
        if (!recorder.Start(path, width, height, videoFps, why)) {
            fprintf(stderr, "video: %s\n", why.c_str());
            return false;
        }
        fprintf(stderr, "video: recording %s (%d x %d)\n", path.c_str(), width, height);
        recorder.SetWaiting(stopAfter && !realTime); // (not in real time: no picture left out)
        videoFrame = board->frame;
        return true;
    };
    auto videoStop = [&]() {
        if (!recorder.Recording()) {
            return true;
        }
        const std::string path = recorder.Path();
        const double seconds = recorder.Seconds();
        const uint64_t dropped = recorder.Dropped();
        const bool saved = recorder.Stop();
        fprintf(stderr, "video: %s %s (%.1f s, %llu pictures left out)\n", saved ? "saved" : "NOT saved", path.c_str(), seconds,
                static_cast<unsigned long long>(dropped));
        say(saved ? "VIDEO SAVED  videos/" + leafName(path) : std::string("VIDEO NOT SAVED"));
        return saved;
    };
    auto recordVideo = [&]() {
        if (recorder.Recording()) {
            videoStop();
            return;
        }
        if (videoStart(videosFolder() + videoName("") + ".mp4")) {
            say("RECORDING VIDEO  ALT+F12 STOPS");
        } else {
            say("VIDEO NOT SAVED");
        }
    };
    // (each frame shown: its sound, and its picture for as many of the board's frames as have run since the last)
    auto videoFrameShown = [&](const std::vector<uint32_t> &shownPixels, int shownW, int shownH) {
        if (!recorder.Recording()) {
            return;
        }
        if (!hw.Sound().empty()) {
            recorder.Sound(hw.Sound().data(), hw.Sound().size() / Hw::kSoundChannels, static_cast<int>(hw.SampleRate()));
        }
        if (!musicMade.empty() && soundtrack.Rate() > 0) {
            recorder.Music(musicMade.data(), musicMade.size() / 2, soundtrack.Rate());
        }
        if (board->frame < videoFrame) {
            videoFrame = board->frame > 0 ? board->frame - 1 : 0; // (taken back, by rewind or a state: on from there)
        }
        const int frames = static_cast<int>(std::min<uint64_t>(board->frame - videoFrame, 60));
        if (frames <= 0) {
            return;
        }
        videoFrame = board->frame;
        if (!exportVideoFile.empty()) {
            videoBoardPicture(recorder, frames); // (the game's alone: none of the viewer's bar or readouts)
            return;
        }
        float sw = 0, sh = 0;
        shapeNow(sw, sh);
        recorder.Picture(shownPixels.data(), shownW, shownH, sw / sh, frames);
    };
    struct Instant {
        struct Kept {
            uint64_t frame = 0; // (the board before this frame ran)
            Hw::Look board;
        };
        std::deque<Kept> kept;          // (the oldest first)
        std::deque<std::array<uint32_t, 3>> inputs; // (every frame's controls since the oldest kept: players 1, 2, the switches)
        uint64_t inputsFrom = 0;        // (the frame inputs.front() is of)
        // (being made: what was kept when it was asked for, the replay's own board between ticks, its next frame and
        // the frame it ends before)
        bool making = false;
        std::deque<Kept> from;
        std::vector<std::array<uint32_t, 3>> made;
        uint64_t madeFrom = 0, at = 0, end = 0;
        Hw::Look now;
        port::VideoRecorder recorder;
    } instant;
    auto instantSeconds = [&]() {
        static const int kSeconds[] = {30, 60, 10, 0};
        const size_t at = FeatureIndex("video_replay");
        return kSeconds[at < features.size() ? std::clamp(features[at], 0, 3) : 0];
    };
    auto instantClear = [&]() {
        instant.kept.clear();
        instant.inputs.clear();
    };
    // (each frame run in play: its controls, and the board now and then; a frame not the one after the last kept's (taken
    // back, a state loaded, frames run unseen) begins the keeping again)
    auto instantKeep = [&](bool online) {
        const int seconds = instantSeconds();
        if (seconds == 0 || online) {
            instantClear();
            return;
        }
        const uint64_t n = board->frame; // (the frame just run was n - 1)
        if (!instant.kept.empty() && n != instant.inputsFrom + instant.inputs.size() + 1) {
            instantClear();
        }
        if (!instant.kept.empty()) {
            instant.inputs.push_back({board->inputs[0], board->inputs[1], board->system});
        }
        constexpr uint64_t kEvery = 60; // (the board a second apart)
        if (instant.kept.empty() || n % kEvery == 0) {
            Instant::Kept k;
            k.frame = n;
            board->SetAside(k.board.board);
            if (instant.kept.empty()) {
                instant.inputs.clear();
                instant.inputsFrom = n;
            }
            instant.kept.push_back(std::move(k));
        }
        const uint64_t span = static_cast<uint64_t>(seconds) * 60;
        while (instant.kept.size() > 1 && n - instant.kept[1].frame >= span) {
            instant.kept.pop_front();
        }
        while (!instant.inputs.empty() && instant.inputsFrom < instant.kept.front().frame) {
            instant.inputs.pop_front();
            instant.inputsFrom++;
        }
    };
    auto saveInstant = [&]() {
        if (instant.making) {
            say("A REPLAY IS STILL BEING SAVED");
            return;
        }
        if (instant.kept.empty() || instant.inputs.size() < 2) {
            say(instantSeconds() ? "NOTHING TO REPLAY YET" : "REPLAY LENGTH IS OFF");
            return;
        }
        int width = 0, height = 0;
        videoSize(width, height);
        const std::string path = videosFolder() + videoName(" replay") + ".mp4";
        std::string why;
        if (!instant.recorder.Start(path, width, height, videoFps, why)) {
            fprintf(stderr, "replay video: %s\n", why.c_str());
            say("REPLAY NOT SAVED");
            return;
        }
        instant.from = instant.kept;
        instant.made.assign(instant.inputs.begin(), instant.inputs.end());
        instant.madeFrom = instant.inputsFrom;
        instant.at = instant.from.front().frame;
        instant.end = instant.madeFrom + instant.made.size();
        instant.now = std::move(instant.from.front().board);
        instant.from.pop_front();
        instant.making = true;
        fprintf(stderr, "replay video: %s, frames %llu to %llu\n", path.c_str(), static_cast<unsigned long long>(instant.at),
                static_cast<unsigned long long>(instant.end));
        say("SAVING REPLAY...");
    };
    // (each tick: a few of the replay's frames, while the encoder keeps up and for no more than a few milliseconds, on the
    // replay's board traded in for the game's, which is then traded back as it was: its state, its picture, its sound)
    auto instantMake = [&]() {
        if (!instant.making || instant.recorder.Busy()) {
            return;
        }
        const auto began = std::chrono::steady_clock::now();
        const uint32_t heldBefore[3] = {board->inputs[0], board->inputs[1], board->system};
        const uint32_t *forcedBefore = controls.forced;
        const bool soundHeld = board->sound.held;
        const size_t sound = hw.Sound().size();
        hw.Trade(instant.now, false);
        for (int n = 0; n < 8 && instant.at < instant.end && !instant.recorder.Busy(); n++) {
            if (!instant.from.empty() && instant.from.front().frame == instant.at) {
                // (the board as it was then: whatever ran differently goes no further)
                Hw::Look then = std::move(instant.from.front().board);
                instant.from.pop_front();
                hw.Trade(then, false);
            }
            const std::array<uint32_t, 3> &input = instant.made[instant.at - instant.madeFrom];
            controls.forced = input.data();
            controls.readThisFrame = false;
            board->inputs[0] = input[0];
            board->inputs[1] = input[1];
            board->system = input[2];
            beforeFrame();
            const size_t before = hw.Sound().size();
            board->RunFrame();
            instant.at++;
            if (hw.Sound().size() > before) {
                instant.recorder.Sound(hw.Sound().data() + before, (hw.Sound().size() - before) / Hw::kSoundChannels,
                                       static_cast<int>(hw.SampleRate()));
            }
            hw.Sound().resize(before);
            videoBoardPicture(instant.recorder, 1);
            if (std::chrono::steady_clock::now() - began > std::chrono::milliseconds(4)) {
                break;
            }
        }
        hw.Trade(instant.now, soundHeld);
        hw.Sound().resize(sound);
        controls.forced = forcedBefore;
        controls.readThisFrame = false;
        board->inputs[0] = heldBefore[0];
        board->inputs[1] = heldBefore[1];
        board->system = heldBefore[2];
        if (instant.at < instant.end) {
            return;
        }
        const std::string path = instant.recorder.Path();
        const double seconds = instant.recorder.Seconds();
        const bool saved = instant.recorder.Stop();
        instant.making = false;
        instant.from.clear();
        instant.made.clear();
        instant.now = {};
        fprintf(stderr, "replay video: %s %s (%.1f s)\n", saved ? "saved" : "NOT saved", path.c_str(), seconds);
        say(saved ? "REPLAY SAVED  videos/" + leafName(path) : std::string("REPLAY NOT SAVED"));
    };
    // The frame shown taken apart (a clip's, its lines kept as it was drawn: NeoVideo::keepShown)
    // (`view`: for the 3D view: the sides the window leaves out left out, and `words` false: without the port's writing,
    // which Play in 3D shows by itself)
    auto takeShown = [&](port::Scene &scene, bool view = false, bool written = true) {
        const bool wide = wideNow();
        if (!hw.TakeScene(scene, wide)) {
            return false;
        }
        for (uint32_t &pixel : scene.picture) {
            pixel |= 0xFF000000u;
        }
        // (the hit boxes the picture shows, in the board's pixels: each kind in its colour from the Hit boxes page)
        scene.boxes.clear();
        if (hitBoxesAt < features.size() && features[hitBoxesAt] && ThisGame().hitBoxes && boxesAllowed()) {
            static const char *const kKinds[HitBox::kKinds] = {"hurt", "attack", "guard", "push", "throw", "throwable", "shot-hurt", "shot-attack",
                                                                  "ship", "bullet", "body", "shot", "ground", "touch", "pickup", "zone"};
            const int left = wide ? board->video.viewLeft : 0;
            for (const HitBox &b : ShownHitBoxes(*board)) {
                uint32_t fill = 0, edge = 0;
                const size_t at = b.kind < HitBox::kKinds ? FeatureIndex(hitboxes::Kind(b.kind).name) : features.size();
                if (b.kind >= HitBox::kKinds || !hitboxes::Style(b.kind, at < features.size() ? features[at] : 0, fill, edge)) {
                    continue;
                }
                hitboxes::StyleOf(b, fill, edge);
                port::SceneBox box;
                box.player = b.owner < 2 ? b.owner : -1;
                box.kind = kKinds[b.kind];
                box.x = static_cast<int>(std::floor(b.x0)) - left;
                box.y = static_cast<int>(std::floor(b.y0));
                box.width = std::max(1, static_cast<int>(std::ceil(b.x1)) - left - box.x);
                box.height = std::max(1, static_cast<int>(std::ceil(b.y1)) - box.y);
                if (box.x >= scene.width || box.y >= scene.height || box.x + box.width <= 0 || box.y + box.height <= 0) {
                    continue;
                }
                box.colour = ((edge >> 24) ? edge : fill) & 0xFFFFFFu;
                box.fill = static_cast<uint8_t>(fill >> 24);
                scene.boxes.push_back(box);
            }
        }
        if (view && !wide) {
            port::CropScene(scene, cropNow());
        }
        port::TurnScene(scene, turnNow());
        float sw = 0, sh = 0;
        shapeNow(sw, sh);
        scene.pixelAspect = (sw / static_cast<float>(scene.width)) / (sh / static_cast<float>(scene.height));
        // (what the port draws over the picture: the boxes, and the writing)
        scene.overlays.clear();
        if (!scene.boxes.empty()) {
            port::SceneLayer boxes;
            boxes.name = "overlay-boxes";
            boxes.board = "overlay";
            boxes.Clear(static_cast<size_t>(scene.width) * scene.height);
            for (const port::SceneBox &b : scene.boxes) {
                for (int y = std::max(b.y, 0); y < std::min(b.y + b.height, scene.height); y++) {
                    for (int x = std::max(b.x, 0); x < std::min(b.x + b.width, scene.width); x++) {
                        const bool rim = x == b.x || y == b.y || x == b.x + b.width - 1 || y == b.y + b.height - 1;
                        const uint32_t alpha = rim ? 0xFFu : b.fill;
                        if (alpha) {
                            boxes.pixels[static_cast<size_t>(y) * scene.width + x] = b.colour | (alpha << 24);
                            boxes.empty = false;
                        }
                    }
                }
            }
            scene.overlays.push_back(std::move(boxes));
        }
        if (written && hud.Any()) {
            port::SceneLayer words;
            words.name = "overlay-hud";
            words.board = "overlay";
            words.width = hud.width;
            words.height = hud.height;
            hud.WordsPicture(words.pixels);
            words.empty = std::none_of(words.pixels.begin(), words.pixels.end(), [](uint32_t p) { return (p >> 24) != 0; });
            if (!words.empty) {
                scene.overlays.push_back(std::move(words));
            }
        }
        return true;
    };
    // A scene when one is asked for. Nothing is kept for it as the game is played: the board is set aside, its next frame
    // run unseen and unheard with the controls as they are and that one taken apart, and the board put back as it was. In
    // a fight some frames more are run first, the same way, to learn whose each palette is
    auto takeScene = [&](port::Scene &scene, bool view = false) {
        const uint32_t held[3] = {board->inputs[0], board->inputs[1], board->system};
        const uint32_t *forcedBefore = controls.forced;
        const bool soundHeld = board->sound.held, readBefore = controls.readThisFrame, lateBefore = board->frameLate;
        const size_t sound = hw.Sound().size();
        hw.split = {};
        const auto unseen = [&](int frames, const auto &each) {
            Hw::Look now;
            board->SetAside(now.board);
            hw.Trade(now, true);
            board->video.keepShown = true;
            controls.forced = held;
            for (int n = 0; n < frames; n++) {
                controls.readThisFrame = false;
                beforeFrame();
                board->RunFrame();
                hw.Sound().resize(sound);
                if (board->aheadPending) {
                    board->RedrawAhead();
                }
                if (!each()) {
                    break;
                }
            }
            board->video.keepShown = false;
            hw.Trade(now, soundHeld);
            board->video.shown = {};
            controls.forced = forcedBefore;
            controls.readThisFrame = readBefore;
            board->inputs[0] = held[0];
            board->inputs[1] = held[1];
            board->system = held[2];
            board->frameLate = lateBefore;
        };
        const auto look = [&]() {
            const std::vector<HitBox> &boxes = ShownHitBoxes(*board);
            hw.split.Watch(board->video, boxes);
            return !boxes.empty();
        };
        const bool fight = ThisGame().round && ThisGame().hitBoxes;
        if (fight) {
            unseen(24, look);
        }
        bool taken = false;
        unseen(1, [&]() {
            if (fight) {
                look();
            }
            taken = takeShown(scene, view);
            return false;
        });
        splitLearnt = taken;
        return taken;
    };
    auto openView3d = [&]() {
        port::Scene now;
        if (!takeScene(now, true)) {
            menu.Note("There is no picture to take apart yet.");
            return;
        }
        view3d.Open(std::move(now));
    };
    // (whose each palette is learnt first, unseen, as for a scene saved; then on as it is played)
    auto playIn3d = [&](bool on) {
        if (!on) {
            view3d.Stop();
            return;
        }
        const bool asIs = view3d.IsOpen() || view3d.Playing(); // (from the view: its scene and its camera)
        view3d.Play();
        port::Scene now;
        if (!asIs && takeScene(now, true)) {
            view3d.SetScene(std::move(now));
        }
    };
    // What the 3D view shows, in the whole window: in the GPU presenter's own frame, else (a shader preset's OpenGL window,
    // SDL's renderer) drawn on a device of its own and shown as a picture. False: it could not be drawn (View3D::Error)
    std::vector<uint32_t> view3dPixels;
    auto show3d = [&]() {
        int w = 0, h = 0;
        SDL_GetWindowSizeInPixels(window, &w, &h);
        if (w <= 0 || h <= 0) {
            return true;
        }
        const SDL_FRect at = place(), whole{0, 0, static_cast<float>(w), static_cast<float>(h)};
        showing3d = true;
        struct Done {
            bool &showing;
            ~Done() { showing = false; }
        } done{showing3d};
        SDL_GPUDevice *const device = useGpu && !shading ? hw.gpu.Device() : nullptr;
        view3d.TakePhoto(device, w, h, at);
        if (device && !windowShotNow.empty()) { // (--window-shot: as the window has it, a hidden one too)
            if (view3d.Picture(device, w, h, at, true, view3dPixels)) {
                WritePng(windowShotNow.c_str(), view3dPixels.data(), static_cast<uint32_t>(w), static_cast<uint32_t>(h));
            }
            windowShotNow.clear();
        }
        if (!device) {
            if (!view3d.Picture(nullptr, w, h, at, true, view3dPixels)) {
                return false;
            }
            show(view3dPixels, w, h, &whole);
            return true;
        }
        touchLayer();
        bool good = true;
        hw.gpu.PresentDrawn([&](SDL_GPUCommandBuffer *commands) {
            SDL_GPUTexture *drawn = view3d.Draw(commands, device, w, h, at);
            good = drawn != nullptr;
            return drawn;
        });
        return good;
    };
    auto saveScene = [&]() {
        port::Scene scene;
        if (!takeScene(scene)) {
            say("NO SCENE TO SAVE YET");
            return;
        }
        say(sceneExport.Save(scene, scenesFolder(), sceneName()));
    };
    // (the Scene export page's Show scenes folder: made if there is none yet, and opened in the file manager, as a
    // file:// link SDL hands the system)
    auto showFolder = [&](const std::string &folder) {
        std::error_code error;
        std::filesystem::create_directories(std::filesystem::path(std::u8string(folder.begin(), folder.end())), error);
        std::string url = "file://";
#ifdef _WIN32
        url += '/';
#endif
        for (const unsigned char c : folder) {
            if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '/' || c == '-' || c == '_' ||
                c == '.' || c == '~' || c == ':') {
                url += static_cast<char>(c);
            } else if (c == '\\') {
                url += '/';
            } else {
                static const char kHex[] = "0123456789ABCDEF";
                url += '%';
                url += kHex[c >> 4];
                url += kHex[c & 15];
            }
        }
        if (!SDL_OpenURL(url.c_str())) {
            fprintf(stderr, "could not open %s: %s\n", folder.c_str(), SDL_GetError());
            say("THE FOLDER COULD NOT BE OPENED");
        }
    };
    auto showScenesFolder = [&]() { showFolder(scenesFolder()); };
    // (the Replay slots page's Keep replay: the Replay slot's file copied to the replays folder, named for the game and when
    // it was recorded)
    auto replaysFolder = [&]() { return (savesFolder.empty() ? std::string(".") : savesFolder) + "/exports/replays/"; };
    auto keepReplay = [&]() {
        const size_t slotAt = FeatureIndex("replay_slot");
        const std::string from = replayPath(1 + (slotAt < features.size() ? features[slotAt] : 0));
        std::vector<uint8_t> head(1024);
        FILE *f = fopen(from.c_str(), "rb");
        if (!f) {
            say("NO REPLAY IN THAT SLOT");
            return;
        }
        head.resize(fread(head.data(), 1, head.size(), f));
        fclose(f);
        Archive ar(head, false);
        const ReplayInfo info = replayInfoOf(ar);
        char stamp[32] = "";
        const std::time_t when = static_cast<std::time_t>(info.when);
        if (const std::tm *local = std::localtime(&when)) {
            std::strftime(stamp, sizeof stamp, "%Y-%m-%d %H.%M.%S", local);
        }
        const std::string folder = replaysFolder(), name = gameId + " " + stamp + ".bin";
        std::error_code error;
        const auto u8 = [](const std::string &s) { return std::filesystem::path(std::u8string(s.begin(), s.end())); };
        std::filesystem::create_directories(u8(folder), error);
        std::filesystem::copy_file(u8(from), u8(folder + name), std::filesystem::copy_options::overwrite_existing, error);
        fprintf(stderr, "replay: %s kept as %s%s%s\n", from.c_str(), folder.c_str(), name.c_str(), error ? " (NOT copied)" : "");
        say(error ? "REPLAY NOT KEPT" : "REPLAY KEPT  " + name);
    };
    // (Side art's pictures are made only by the launcher's Tools > Make side art, never by the game as it plays:
    // port/side_art.h. sideArtMaking and exportWanted stay for a run started elsewhere)
    bool exportWanted = false;
    auto picturesFolder = [&]() { return (savesFolder.empty() ? std::string(".") : savesFolder) + "/exports/pictures/"; };
    auto exportPictures = [&]() {
        const int n = port::ExportSideArt(sideArtFolder, sideArtPlan, picturesFolder(), config.count("name") ? config["name"] : gameId);
        say(n > 0 ? std::to_string(n) + (n == 1 ? " PICTURE" : " PICTURES") + " EXPORTED TO EXPORTS/PICTURES"
                  : "THE PICTURES COULD NOT BE EXPORTED");
    };
    // (the Capture tab's Export pictures: at once when made, else once they are)
    auto wantExport = [&]() {
        if (!sideArtMaking && port::SideArtMade(sideArtFolder, sideArtPlan)) {
            exportPictures();
        } else {
            say("MAKE THE PICTURES ON THE LAUNCHER FIRST: TOOLS > MAKE SIDE ART"); // (never made as the game plays)
        }
    };
    // Side art as the features have it now: each frame, and while the menu is open, so that a change there is seen at
    // once
    auto followSideArt = [&]() {
        // (side art: port/side_art.h; its pictures made by this program run again,
        // for it or for Export pictures, taken when that ends)
        const size_t sideArtFeature = FeatureIndex("side_art");
        // (1 On and 2 Split: the game's pictures; 3 Blurred game: its own picture, live, under the window's picture
        // in each way of showing it, port/backdrop.h)
        const int sideArtChoice = sideArtFeature < features.size() ? features[sideArtFeature] : 0;
        const bool sideArtOn = sideArtChoice == 1 || sideArtChoice == 2;
        // (and how blurred: Side art blur, port/backdrop.h's BackdropDivisor)
        const size_t blurAt = FeatureIndex("side_art_blur");
        backdropStrength = blurAt < features.size() ? features[blurAt] : 0;
        hw.gpu.SetBackdrop(sideArtChoice == 3, backdropStrength);
        if (shading) {
            shading->SetBackdrop(sideArtChoice == 3, backdropStrength);
        }
        rendererBackdrop = sideArtChoice == 3;
        if (sideArtWatch && ++sideArtWatchPolls % 30 == 0) {
            if (std::string stamp = port::OwnSideArtStamp(sideArtFolder); stamp != sideArtOwnStamp) {
                sideArtOwnStamp = std::move(stamp);
                sideArt.Load(sideArtFolder);
            }
        }
        if (sideArtMaking) {
            int code = 0;
            // (the pictures made so far, shown while the rest are made: side-art.txt written again after each run)
            if (sideArtOn && ++sideArtPolls % 30 == 0) {
                std::error_code e;
                const auto when = std::filesystem::last_write_time(port::SideArtPath(sideArtFolder) / "side-art.txt", e);
                if (!e && when != sideArtListed) {
                    sideArtListed = when;
                    sideArt.Load(sideArtFolder);
                }
            }
            if (SDL_WaitProcess(sideArtMaking, false, &code)) {
                SDL_DestroyProcess(sideArtMaking);
                sideArtMaking = nullptr;
                if (sideArtOn) {
                    say(code == 0 && sideArt.Load(sideArtFolder) ? "SIDE ART MADE" : "SIDE ART COULD NOT BE MADE");
                }
                if (exportWanted) {
                    exportWanted = false;
                    if (code == 0) {
                        exportPictures();
                    } else {
                        say("THE PICTURES COULD NOT BE MADE");
                    }
                }
            }
        }
        if (const size_t at = sideArtFeature; sideArtOn) {
            auto value = [&](const char *name) { return FeatureIndex(name) < features.size() ? features[FeatureIndex(name)] : 0; };
            // (Follow the stage: the first choice where the game has it, then the game's order, then each picture, and last
            // Cover and Two covers; without it the game's order first: runtime/features.cpp. A game with no pictures has only its cover)
            const size_t pickAt = FeatureIndex("side_art_picture");
            const bool hasPick = pickAt < AllFeatures().size() && !AllFeatures()[pickAt].choices.empty();
            const bool hasFollow = hasPick && AllFeatures()[pickAt].choices[0] == "Follow the stage";
            const int pick = value("side_art_picture");
            const int choices = hasPick ? static_cast<int>(AllFeatures()[pickAt].choices.size()) : 0;
            const int cover = std::clamp(pick - choices + 3, 0, 2); // (1 Cover, 2 Two covers, the last two)
            const bool follow = hasFollow && pick == 0;
            if (!sideArt.Any() && !sideArtMaking && !sideArtTried) {
                sideArtTried = true;
                // (never made here, as the game plays: only by the launcher's Tools > Make side art. Pictures made
                // before, for an older list, are shown until then)
                if (!cover && !sideArtPlan.moments.empty() && !port::SideArtMade(sideArtFolder, sideArtPlan)) {
                    say("SIDE ART: MAKE IT ON THE LAUNCHER, TOOLS > MAKE SIDE ART");
                }
                sideArt.Load(sideArtFolder);
            }
            if (!cover) {
                sideArtNoCover = false;
            } else if (!sideArt.HasCover() && !sideArtNoCover) {
                sideArtNoCover = true; // (said once each time it is chosen)
                say("NO COVER FOR THIS GAME: SEE THE LAUNCHER, TOOLS > COVERS");
            }
            sideArt.Choose(features[at] == 2, value("side_art_size") == 1, follow || cover ? -1 : pick - (hasFollow ? 2 : 1), follow,
                           !follow || !ThisGame().stage ? -1
                           : ThisGame().stagePicture  ? ThisGame().stagePicture(*board)
                                                      : ThisGame().stage(*board),
                           static_cast<double>(SDL_GetTicks()) / 1000.0, cover);
            int ow = 0, oh = 0;
            SDL_GetWindowSizeInPixels(window, &ow, &oh);
            // (below the gadgets' panels where they are on too, so that neither is over the other)
            const bool panels = !gadgets.pixels.empty();
            if (sideArt.Frame(place(), ow, oh, panels ? gadgets.bottom[0] : 0, panels ? gadgets.bottom[1] : 0)) {
                layerStale = true;
            }
        } else if (sideArt.Off()) {
            layerStale = true;
            sideArtTried = false; // (on again later: looked for again, the player's own pictures too)
            sideArt.Clear();
        }
    };
    auto sceneClip = [&]() {
        if (sceneExport.Recording()) {
            sceneExport.StopClip();
            say("SAVING SCENE CLIP...");
            return;
        }
        static const int kSeconds[] = {3, 5, 10};
        const int seconds = kSeconds[clipLengthAt < features.size() ? std::clamp(features[clipLengthAt], 0, 2) : 0];
        const double fps = 1e9 / static_cast<double>(std::chrono::duration_cast<std::chrono::nanoseconds>(Hw::kFrameTime).count());
        say(sceneExport.StartClip(scenesFolder(), sceneName() + " clip", static_cast<int>(std::lround(seconds * fps)), fps));
    };
    // (Esc, F1, the gamepad's menu buttons, Start and Select: the menu opened, or closed at once from any page)
    auto toggleMenu = [&]() {
        if (menu.IsOpen()) {
            menu.Close();
        } else {
            openMenu();
        }
    };
    // Reset all options: every feature as the launcher's Enhanced preset has it (settings.ini's own values taken out;
    // the menu puts the speed back to full itself). The Screen, Aspect and Shader follow at the next frame
    // (followShape, followShader)
    auto resetOptions = [&]() {
        if (!settingsPath.empty()) {
            recomp::Ini ini(settingsPath);
            ini.load();
            recomp::SetPreset(ini, AllFeatures(), "enhanced");
            ini.save();
            features = recomp::FeatureValues(ini, AllFeatures());
        } else {
            for (size_t i = 0; i < features.size(); i++) {
                features[i] = (AllFeatures()[i].flags & recomp::kFeatureEnhanced) ? 1 : 0;
            }
        }
    };
    bool resetWanted = false, beginWanted = false, paused = false, matchRetryHeld = false;
    int gameCommandWanted = -1;
    bool commandOnMvs = false; // (the board made for the command begun is an MVS whatever the System mode: Game::commandOnMvs)
    // Stopped (P; never a menu row): `steps` frames still to go on by one at a time (O; Tab or a
    // gamepad's right trigger, fast forward's controls, held: frame after frame after a moment); the picture shown
    // again with the frame's number once stopped (pauseShown)
    int steps = 0, stepHeld = 0;
    bool pauseShown = true;
    // (the menu closed: the game held the Game page's Countdown after the menu, its seconds, with a countdown over it,
    // so the player is ready)
    const size_t resumeCountdownAt = FeatureIndex("resume_countdown");
    uint64_t resumeAt = 0;
    bool menuWasOpen = false;
    auto stop = [&](bool on) {
        paused = on;
        steps = 0;
        pauseShown = !on;
    };
    auto handleChosen = [&](const recomp::Menu::Chosen &chosen) {
        switch (chosen.kind) {
        case recomp::Menu::Chosen::Save:
            if (saveState(menu.Slot())) {
                menu.Close();
            } else {
                menu.Note("The state could not be saved.");
            }
            break;
        case recomp::Menu::Chosen::Load:
            if (loadState(menu.Slot())) {
                menu.Close();
            } else {
                menu.Note("No state in that slot (or one from another version).");
            }
            break;
        case recomp::Menu::Chosen::Quit:
            keepPicture(); // (before the menu goes: the game's picture, not the menu's)
            running = false;
            break;
        case recomp::Menu::Chosen::Command:
            // (the first command: Host a match, or Stop hosting; the second: Begin at the stage; then the game's own,
            // each of which begins a new game its own way: Game::command. Frame advance is never a row: P and O)
            if (buttonSetupCommand >= 0 && chosen.id == buttonSetupCommand) {
                buttonSetupAsked = true; // (over the menu, which stays open: back to it after)
                return;
            } else if (chosen.id == videoCommand) {
                recordVideo();
            } else if (chosen.id == videoCommand + 1) {
                saveInstant();
            } else if (chosen.id == videoCommand + 2 && videoCommand + 2 < view3dCommand) {
                showFolder(videosFolder());
            } else if ((chosen.id == view3dCommand || chosen.id == view3dCommand + 1) && onlineNow) {
                menu.Note("Not during an online match."); // (the game goes on there: it cannot wait)
                return;
            } else if (chosen.id == view3dCommand) {
                openView3d(); // (over the menu, which stays open: back to it after)
                return;
            } else if (chosen.id == view3dCommand + 1) {
                playIn3d(!view3d.Playing());
            } else if (chosen.id == sceneCommand) {
                saveScene();
            } else if (chosen.id == sceneCommand + 1) {
                sceneClip();
            } else if (picturesCommand >= 0 && chosen.id == picturesCommand) {
                wantExport();
            } else if (picturesCommand >= 0 && chosen.id == picturesCommand + 1) {
                showFolder(picturesFolder());
            } else if (crtCommand >= 0 && chosen.id == crtCommand + 1) {
                showFolder(sideArtFolder);
                sideArtWatch = true;
                sideArtOwnStamp = port::OwnSideArtStamp(sideArtFolder);
            } else if (crtCommand >= 0 && chosen.id == crtCommand) {
                if (recomp::sdl::SwitchresActive()) {
                    crtPictureAsked = true;
                } else {
                    menu.Note("Only with the CRT output on, in full screen on the CRT, on Windows.");
                    return;
                }
            } else if (chosen.id == sceneCommand + 2) {
                showScenesFolder();
            } else if (chosen.id == replayCommand || chosen.id == replayCommand + 1) {
                replayAsk(chosen.id == replayCommand ? 1 : 2);
            } else if (chosen.id == replayCommand + 2) {
                replayAsk(3); // (power-on: the board made anew, then recorded from there)
            } else if (chosen.id == replayCommand + 3) {
                keepReplay();
            } else if (chosen.id == replayCommand + 4) {
                showFolder(replaysFolder());
            } else if (matchCommand >= 0 && chosen.id >= matchCommand && chosen.id < matchCommand + static_cast<int>(matchRowList.size())) {
                const MatchRow row = matchRowList[static_cast<size_t>(chosen.id - matchCommand)];
                if (row.what == MatchDo::None) {
                    return; // (the row that says none are kept)
                }
                if (row.what == MatchDo::Back) {
                    menu.Buttons(recomp::kMenuBack);
                    return;
                }
                const port::MatchReplay::Entry &entry = matchList[row.match];
                const bool now = matches.playing && entry.path == matches.path;
                if (row.what == MatchDo::Stop) {
                    matchStopWanted = true;
                } else if (now) {
                    // (the one being watched: go on from where it is, or from its first frame)
                    matchResume = row.what == MatchDo::Restart ? 2 : 1;
                } else {
                    if (!entry.playable) {
                        menu.Note(entry.detail);
                        return;
                    }
                    matchWantedPath = entry.path;
                }
            } else if (chosen.id >= firstGameCommand) {
                gameCommandWanted = chosen.id - firstGameCommand;
            } else {
                (chosen.id == 1 ? beginWanted : hostWanted) = true;
            }
            menu.Close();
            break;
        case recomp::Menu::Chosen::Action:
            if (chosen.id == 1) {
                controls.coinFrames = 4;
            } else if (chosen.id == 2) {
                controls.testFrames = controls.kTestPressFrames;
                say("TEST SWITCH HELD  THE TEST MENU OPENS IN A FEW SECONDS");
            }
            menu.Close();
            break;
        case recomp::Menu::Chosen::Reset:
            resetWanted = true;
            if (ThisGame().command) {
                ThisGame().command(-1); // (a plain reset: no mode)
            }
            menu.Close();
            break;
        case recomp::Menu::Chosen::ResetOptions:
            resetOptions();
            menu.Note("Every option is back as it first was.");
            break;
        default: break;
        }
        speed = menu.Speed() < 0 ? recomp::layout::kFull : menu.Speed();
    };

    // ---- Straight to the title (the Game page's Start feature, on unless the player says the whole boot): from the
    // board's power-on to game.cfg's title_frame the game runs unseen and unheard, as fast as the machine goes, with no
    // controls but a check's scripted ones; the picture comes with the title. The frames are the board's own, run as
    // they always are: the game is where a shown boot leaves it, frame for frame, so the checks' runs (whose presses
    // come later) are the same either way. In an online match both sides have the board at power-on (the host's,
    // sent whole: small) and the host's choice of this (a Game page feature); each runs the boot itself (bootUnseen) with
    // no controls before the match's first frame, so the two are alike at the title
    // (title_frame is the BIOS's own country's: another's warning comes before it)
    const uint64_t titleFrameOwn = config.count("title_frame") ? strtoull(config["title_frame"].c_str(), nullptr, 0) : 0;
    auto titleFrame = [&, titleFrameOwn]() { return titleFrameOwn + board->WarningFrames(); };
    const size_t bootAt = FeatureIndex("boot");
    auto skipBoot = [&]() { return titleFrameOwn > 0 && bootAt < features.size() && features[bootAt] == 0; };
    bool booting = skipBoot();
    if (!startState.empty()) {
        std::vector<uint8_t> data;
        if (!ReadWholeFile(startState, data) || !UnpackState(data)) {
            fprintf(stderr, "cannot read %s\n", startState.c_str());
            return 1;
        }
        Archive ar(data, false);
        board->Serialize(ar);
        if (!ar.Ok()) {
            fprintf(stderr, "%s is not a state of this game and build\n", startState.c_str());
            return 1;
        }
        hw.AfterLoad();
        hw.ToolsLost();
        booting = false;
    }
    auto resetBoard = [&](bool forceMvs = false) {
        aheadForget(); // (frames run ahead are not the new board's)
        std::string why;
        auto fresh = std::make_unique<Board>();
        if (LoadSet(romFolder, config, *fresh, why)) {
            if (!forceMvs && systemModeAt < features.size() && features[systemModeAt] == 1 && fresh->HasAesBios()) {
                fresh->aes = true;
            }
            fresh->region = regionChosen();
            if (fresh->aes || fresh->region != Board::Region::Bios) {
                fresh->Reset();
            }
            saveScores();
            scores.BoardMade();
            // (another country's board: its own battery RAM, this one's written out first. Not in another's online
            // match, whose board is the host's)
            const std::string eepromBefore = eepromPathNow();
            saveKept();
            hw.CarryOver(*fresh);
            Hw::StartCpu(*fresh);
            board = std::move(fresh);
            if (!netGuest && eepromPathNow() != eepromBefore) {
                std::fill(board->backup.begin(), board->backup.end(), uint8_t{0});
                board->backupChanged = false;
                loadEeprom();
                boardSettingsLoaded();
            }
            {
                SettingsStore store = hw.Store(); // (the Board page's settings, as they are chosen now)
                boardSettings.Apply(store, features);
            }
            attach();
            hw.Attach();
            hw.ToolsLost();
            booting = skipBoot();
            lag.look = 0; // (a look under way: let go)
            replayRun.lost = true;
        }
    };

    // ---- Replay files (ReplayRun): in the saves folder, a slot each as the save states have (the menu's Slot) ----
    // (a feature a replay keeps: one that changes the game, not one the player has their own, as online play has them)
    // (the tools that leave the game as it is, though not each player's own online, are not)
    auto replayKeeps = [&](size_t i) {
        for (ToolkitFeature tool : {ToolkitFeature::RunAhead, ToolkitFeature::InputLag, ToolkitFeature::PracticePoint, ToolkitFeature::Rewind,
                                    ToolkitFeature::FastForward}) {
            if (i == FeatureIndex(tool)) {
                return false;
            }
        }
        if (i >= AllFeatures().size()) {
            return false;
        }
        const std::string &category = AllFeatures()[i].category;
        return category != kReplaysPage && category != port::kReplays && category != port::kReplayViewer && !port::Netplay::OwnFeature(AllFeatures()[i]);
    };
    auto replayBegin = [&](const std::string &path) {
        replayRun = {};
        hw.BeforeSave();
        Archive ar(replayRun.state, true);
        board->Serialize(ar);
        replayRun.start = board->frame;
        replayRun.features = features;
        replayRun.table = scores.Kept();
        replayRun.path = path;
        replayRun.recording = true;
    };
    auto replayWrite = [&]() {
        std::vector<uint8_t> body;
        Archive bodyAr(body, true);
        std::string kept; // (name=value lines: read back by name, so a feature added since leaves the rest in place)
        for (size_t i = 0; i < replayRun.features.size(); i++) {
            if (replayKeeps(i)) {
                kept += AllFeatures()[i].name + "=" + std::to_string(replayRun.features[i]) + "\n";
            }
        }
        std::vector<char> text(kept.begin(), kept.end());
        bodyAr.Vec(text);
        bodyAr.Vec(replayRun.state);
        bodyAr.Vec(replayRun.frames);
        bodyAr.Pod(replayRun.endHash);
        std::vector<uint64_t> blocks; // (each kReplayBlock frames' part hashes made one)
        for (size_t b = 0; (b + 1) * kReplayBlock <= replayRun.parts.size(); b++) {
            uint64_t h = 0xCBF29CE484222325ull;
            bool known = true;
            for (size_t i = b * kReplayBlock; i < (b + 1) * kReplayBlock; i++) {
                known = known && replayRun.parts[i];
                h = (h ^ replayRun.parts[i]) * 0x100000001B3ull;
            }
            blocks.push_back(known ? h : 0); // (0: a frame not hashed, not compared)
        }
        bodyAr.Vec(blocks);
        bodyAr.Vec(replayRun.table);
        uLongf packedSize = compressBound(static_cast<uLong>(body.size()));
        std::vector<uint8_t> packed(packedSize);
        if (compress2(packed.data(), &packedSize, body.data(), static_cast<uLong>(body.size()), Z_BEST_SPEED) != Z_OK) {
            return false;
        }
        packed.resize(packedSize);
        std::vector<uint8_t> data;
        Archive ar(data, true);
        std::string header = replayHeader;
        uint64_t length = header.size();
        ar.Pod(length);
        ar.Bytes(header.data(), header.size());
        int64_t when = static_cast<int64_t>(std::time(nullptr));
        uint64_t frames = replayRun.frames.size(), bodySize = body.size();
        ar.Pod(when);
        ar.Pod(frames);
        ar.Pod(bodySize);
        ar.Vec(packed);
        const std::string temp = replayRun.path + ".new";
        {
            std::error_code error; // (the saves folder, or a check's, made if there is none yet)
            const std::filesystem::path folder = std::filesystem::path(std::u8string(temp.begin(), temp.end())).parent_path();
            if (!folder.empty()) {
                std::filesystem::create_directories(folder, error);
            }
        }
        FILE *f = OpenFile(temp, "wb");
        if (!f) {
            return false;
        }
        const bool wrote = fwrite(data.data(), 1, data.size(), f) == data.size();
        fclose(f);
        return wrote && ReplaceFileWith(temp, replayRun.path);
    };
    // (a replay's board put on the game: the player's own EEPROM, flash and scores written as they are and the board kept
    // to be put back, the replay's state and the features it kept in place; false: its state does not read, and the game
    // is as it was. `text`: the features it kept, as name=value lines. Where the replay came from, a file of Record replay's
    // or a kept match's, does not matter from here)
    auto replayEnter = [&](ReplayRun run, const std::vector<char> &text, const std::string &path) {
        // (the player's own EEPROM, flash and scores written as they are, before the replay's are on the board; started to
        // watch one, --replay, nothing has been played yet, and the board's score RAM is not the game's table yet)
        if (!replayAtLaunch) {
            saveKept();
            saveFlash(true);
            saveScores();
        }
        replayAtLaunch = false;
        std::vector<uint8_t> before; // (kept as it is first, so a state that does not read leaves the game as it was)
        Archive keep(before, true);
        hw.BeforeSave();
        board->Serialize(keep);
        const uint64_t homeFrame = board->frame, homeHash = board->StateHash();
        Archive state(run.state, false);
        board->Serialize(state);
        if (!state.Ok()) {
            Archive back(before, false);
            board->Serialize(back);
            return false;
        }
        aheadForget();
        hw.AfterLoad();
        hw.ToolsLost();
        booting = false;
        replaying = false;
        run.start = board->frame;
        run.own = features;
        // Replays recorded before widescreen have the board's original walls.
        if (wideAt < features.size()) {
            features[wideAt] = 0;
        }
        const std::string kept(text.begin(), text.end());
        for (size_t at = 0; at < kept.size();) {
            const size_t end = std::min(kept.find('\n', at), kept.size()), eq = kept.find('=', at);
            if (eq < end) {
                const size_t i = FeatureIndex(kept.substr(at, eq - at));
                if (i < features.size() && replayKeeps(i)) {
                    features[i] = atoi(kept.substr(eq + 1, end - eq - 1).c_str());
                }
            }
            at = end + 1;
        }
        const size_t inputDisplay = FeatureIndex(ToolkitFeature::InputDisplay);
        if (inputDisplay < features.size()) {
            features[inputDisplay] = 1; // (what was pressed, shown while it plays; the player's own again after)
        }
        run.path = path;
        run.playing = true;
        run.home = std::move(before);
        run.ownTable = scores.Kept();
        scores.Keep(run.table); // (the game given the table it was given as this was recorded, not the player's now)
        fprintf(stderr, "replay: the player's board kept at frame %llu (%016llx)\n", static_cast<unsigned long long>(homeFrame),
                static_cast<unsigned long long>(homeHash));
        replayRun = std::move(run);
        replayShown = true;
        return true;
    };
    // (the board as the replay began, its features set, played from its first frame; false: no replay there, or one of
    // another build or game, and the game as it was. The player's board is kept, and what it holds written out first)
    auto replayPlay = [&](const std::string &path) {
        std::vector<uint8_t> data;
        if (!ReadWholeFile(path, data)) {
            return false;
        }
        Archive ar(data, false);
        const ReplayInfo info = replayInfoOf(ar);
        ReplayRun run;
        std::vector<char> text;
        if (info.ours) {
            std::vector<uint8_t> packed;
            ar.Vec(packed);
            // (a body of a size no replay has, from a file damaged, say: not made room for)
            if (!ar.Ok() || info.bodySize > (uint64_t(1) << 31)) {
                return false;
            }
            std::vector<uint8_t> body(static_cast<size_t>(info.bodySize));
            uLongf bodySize = static_cast<uLongf>(body.size());
            if (uncompress(body.data(), &bodySize, packed.data(), static_cast<uLong>(packed.size())) != Z_OK || bodySize != body.size()) {
                return false;
            }
            Archive bodyAr(body, false);
            bodyAr.Vec(text);
            bodyAr.Vec(run.state);
            bodyAr.Vec(run.frames);
            bodyAr.Pod(run.endHash);
            bodyAr.Vec(run.blocks);
            bodyAr.Vec(run.table);
            if (!bodyAr.Ok() || !scores.Fits(run.table)) {
                return false;
            }
        } else {
            // (0.9.0-beta.1's, format 2: the same body uncompressed after its header, without the check's blocks, so
            // checked only at its end, as it was then)
            Archive old(data, false);
            uint64_t length = 0;
            old.Pod(length);
            std::string header(length < 256 ? length : 0, ' ');
            old.Bytes(header.data(), header.size());
            old.Vec(text);
            old.Vec(run.state);
            old.Vec(run.frames);
            old.Pod(run.endHash);
            old.Vec(run.table);
            if (!old.Ok() || header != port::kReplayMagicV2 + stateHeader || !scores.Fits(run.table)) {
                return false;
            }
        }
        return replayEnter(std::move(run), text, path);
    };
    // (recording ended and the file written, or playing ended and the player's board and features given back; `atEnd`:
    // the board is where the replay's last frame left it, so its hash is the replay's end. `home`: false where the board
    // is no longer the replay's (a state loaded), so it stays as it is. A reset or an online match ends the replay first)
    auto replayStop = [&](bool atEnd, bool home = true) {
        matches.Stop(); // (a kept match being watched: its viewer is done; the board and features are given back below)
        if (replayRun.recording) {
            replayRun.recording = false;
            replayRun.endHash = atEnd ? board->StateHash() : 0;
            const bool wrote = replayWrite();
            fprintf(stderr, "replay: %llu frames %s %s\n", static_cast<unsigned long long>(replayRun.frames.size()),
                    wrote ? "written to" : "NOT written to", replayRun.path.c_str());
            say(wrote ? "REPLAY SAVED" : "REPLAY NOT SAVED");
        }
        replayRun.playing = false;
        const size_t inputDisplay = FeatureIndex(ToolkitFeature::InputDisplay);
        for (size_t i = 0; i < features.size() && i < replayRun.own.size(); i++) {
            features[i] = replayKeeps(i) || i == inputDisplay ? replayRun.own[i] : features[i];
        }
        if (replayShown) {
            // (played, or taken over and recorded on: the player's board back, or where the game goes on, the player's
            // score table in it; neither in an online match)
            replayShown = false;
            scores.Keep(std::move(replayRun.ownTable));
            if (home && !replayRun.lost && !replayRun.home.empty()) {
                aheadForget();
                Archive back(replayRun.home, false);
                board->Serialize(back);
                if (scores.Any()) {
                    scores.PutOver(hw.ScoreRam(scoreBase), scoreBase);
                }
                hw.AfterLoad();
                hw.ToolsLost();
                fprintf(stderr, "replay: the player's board back at frame %llu (%016llx)\n", static_cast<unsigned long long>(board->frame),
                        static_cast<unsigned long long>(board->StateHash()));
            } else if ((home || replayRun.lost) && scores.Any()) {
                scores.PutOver(hw.ScoreRam(scoreBase), scoreBase); // (a state loaded in it, a reset, or a run taken over ended)
            }
            replayRun.home.clear();
        }
        replayRun.own.clear();
        replayRun.lost = false;
    };

    // (an online match: the boot run here and now on both sides, from the power-on both have, before the match's first
    // frame; the other side kept told this one is still here)
    // The loading screen, while the game is run unseen to where something begins: drawn a few times a second whatever the
    // speed the frames go at (called after any of them)
    auto loadingShown = std::chrono::steady_clock::time_point{};
    int loadingStep = 0;
    auto loading = [&]() {
        const auto now = std::chrono::steady_clock::now();
        const auto since = now - loadingShown;
        if (since < std::chrono::milliseconds(66)) {
            return;
        }
        loadingStep = since > std::chrono::seconds(1) ? 3 : loadingStep + 1; // (a new one: from its beginning)
        loadingShown = now;
        int w = 0, h = 0;
        canvasSize(w, h);
        const bool crt = compactMenu();
        const int step = loadingStep;
        hud.Begin(w, h, menuTurnNow(), crt);
        hud.Layer("loading " + std::to_string(step), [crt, step](uint32_t *px, int pw, int ph, float) { port::DrawLoading(px, pw, ph, crt, step); }, true);
        hud.Changed();
        shown.assign(static_cast<size_t>(w) * h, 0xFF000000u);
        hud.Over(shown.data());
        show(shown, w, h);
    };
    auto bootUnseen = [&](port::Netplay *keepAlive) {
        if (!skipBoot()) {
            return;
        }
        const uint32_t none[3] = {0, 0, 0};
        const uint32_t *forcedBefore = controls.forced;
        controls.forced = none;
        while (board->frame < titleFrame()) {
            controls.readThisFrame = false;
            beforeFrame();
            hw.NetFrame();
            hw.Sound().clear();
            if (!controls.readThisFrame) {
                controls.Read();
            }
            if (ThisGame().afterFrame) {
                ThisGame().afterFrame(*board, hooked());
            }
            if (keepAlive && board->frame % 30 == 0) {
                keepAlive->KeepAlive();
            }
            loading();
        }
        controls.forced = forcedBefore;
        booting = false;
    };

    // ---- Online play (port/netplay.h, port/online.h): Netplay runs the match's frames through netGame ----
    std::unique_ptr<port::Netplay> net;
    // (hosting from the in-game menu: the match waited for while the game is the player's own, offline; when someone
    // comes it becomes `net`, and after the match the player's game goes on alone, their features as they were)
    std::unique_ptr<port::Netplay> waitingHost;
    port::Netplay::Settings hostSettings;
    bool hostedFromMenu = false;
    std::vector<int> ownFeatures;
    std::string hostNote;
    uint64_t hostNoteUntil = 0;
    bool netOn = false, localIn = false, netLate = false;
    std::string netEnded;
    port::OnlineScreen netScreen;
    // The host's training options changed in a match (the match's menu): each an event, taken on both sides before the
    // same frame. By feature: its value before the first, and each change by frame, so a frame run again (a rollback)
    // has what it had (netGame.eventsBefore). netOptionPicks: the host's own changes, shown in its menu at once
    std::map<size_t, std::pair<int, std::map<uint64_t, int>>> netOptionLog;
    std::map<size_t, int> netOptionPicks;
    netScreen.trainingOffered = ThisGame().trainingTogether != nullptr; // (the fighting games': runtime/fight.cpp)
    uint64_t tick = 0;
    auto next = std::chrono::steady_clock::now(); // (when the next frame is due)
    bool netCoinHeld = false;
    int netResetsSeen = 0; // (Netplay::Resets, as far as the chat has said)
    int netCoinFrames = 0;
    // ---- Match replays (port/match_replay.h): the fighting games' matches kept as they are played, watched in a viewer ----
    // What the board is given for a frame, from the players' bits online as the frame is run (autofire, each player's own,
    // put in on both sides alike by the board's frame: the controls sent are as held, so the other side's guesses of them
    // stay right; Netplay::TheirFeatures), and as a match replay keeps them
    auto netForced = [&](const uint16_t *players, uint64_t boardFrame, uint32_t forced[3]) {
        const int me = net ? net->Local() : 0;
        static const std::vector<int> none;
        const std::vector<int> &theirs = net ? net->TheirFeatures() : none;
        const uint32_t held[2] = {port::UnpackAim(players[0]), port::UnpackAim(players[1])};
        forced[0] = Autofire(held[0] & kBoardBits, boardFrame, me == 0 ? features : theirs);
        forced[1] = Autofire(held[1] & kBoardBits, boardFrame, me == 1 ? features : theirs);
        const uint32_t coin1 = board->aes ? NeoGeo::kSelect1 : NeoGeo::kCoin1;
        const uint32_t coin2 = board->aes ? NeoGeo::kSelect2 : NeoGeo::kCoin2;
        forced[2] = ((players[0] & port::kStartBit) ? kSysStart1 : 0u) | ((players[1] & port::kStartBit) ? kSysStart2 : 0u) |
                    ((players[0] & port::kCoinBit) ? coin1 : 0u) | ((players[1] & port::kCoinBit) ? coin2 : 0u);
    };
    auto matchHash = [&]() {
        board->hashSound = false;
        const uint64_t h = board->StateHash();
        board->hashSound = true;
        return static_cast<uint32_t>(h ^ (h >> 32));
    };
    auto matchFighting = [&]() { return ThisGame().playing && ThisGame().playing(*board); };
    auto matchLives = [&](int out[2]) {
        out[0] = out[1] = 0;
        if (ThisGame().lives) {
            ThisGame().lives(*board, out);
        }
    };
    // (the features that change the game, as they are now: what a match replay keeps, and plays with)
    auto matchFeatures = [&]() {
        std::vector<std::pair<std::string, int>> kept;
        for (size_t i = 0; i < features.size(); i++) {
            if (replayKeeps(i)) {
                kept.push_back({AllFeatures()[i].name, features[i]});
            }
        }
        return kept;
    };
    bool matchLate = false;
    matches.host.keep = [&](std::vector<uint8_t> &out) {
        out.clear();
        Archive ar(out, true);
        hw.BeforeSave();
        board->Serialize(ar);
    };
    matches.host.putBack = [&](const std::vector<uint8_t> &in) {
        std::vector<uint8_t> data(in);
        Archive ar(data, false);
        board->Serialize(ar);
        hw.AfterLoad();
        hw.ToolsLost();
        aheadForget();
        hw.Sound().clear();
        clearAudio();
    };
    // The viewer's readouts: each kind is the Replay viewer page's switches of the readouts the game has (replay_hit_boxes ...),
    // set and kept in settings.ini as the page's own rows are
    auto readoutNames = [](int readout) -> std::vector<const char *> {
        switch (readout) {
        case port::MatchReplay::kBoxes: return {"hit_boxes"};
        case port::MatchReplay::kInputs: return {"input_display", "training_history"};
        default: return {"training_frame_data", "training_frame_meter", "training_combo"};
        }
    };
    matches.host.shown = [&, readoutNames](int readout) {
        for (const char *name : readoutNames(readout)) {
            const size_t at = FeatureIndex(std::string("replay_") + name);
            if (at < features.size() && features[at]) {
                return true;
            }
        }
        return false;
    };
    matches.host.show = [&, readoutNames](int readout, bool on) {
        bool any = false;
        for (const char *name : readoutNames(readout)) {
            const size_t at = FeatureIndex(std::string("replay_") + name);
            if (at >= features.size()) {
                continue;
            }
            any = true;
            const size_t choices = AllFeatures()[at].choices.size();
            features[at] = on ? (choices > 2 ? static_cast<int>(choices) - 1 : 1) : 0;
            if (!settingsPath.empty()) {
                recomp::Ini ini(settingsPath);
                ini.load();
                recomp::SetFeature(ini, AllFeatures(), at, features[at]);
                ini.save();
            }
        }
        return any;
    };
    matches.host.high = [&]() {
        for (const char *name : {"replay_training_frame_meter", "replay_training_frame_data"}) {
            const size_t at = FeatureIndex(name);
            if (at < features.size() && features[at]) {
                return true;
            }
        }
        return false;
    };
    matches.host.hash = matchHash;
    matches.host.fighting = matchFighting;
    // A frame of the match run with these controls: as online play runs one (netGame.step), unseen or seen
    matches.host.run = [&](const port::MatchReplay::Held &held, int how) {
        controls.forced = held.data();
        controls.readThisFrame = false;
        beforeFrame();
        const size_t sound = hw.Sound().size();
        if (how == 0) {
            hw.NetFrame();
            hw.Sound().resize(sound);
        } else {
            hw.BeforeFrame();
            board->RunFrame();
            matchLate = hw.AfterFrame(false);
            if (how == 2) {
                hw.Sound().resize(sound);
            }
        }
        if (!controls.readThisFrame) {
            controls.Read();
        }
        if (ThisGame().afterFrame) {
            ThisGame().afterFrame(*board, hooked());
        }
        controls.forced = nullptr;
    };
    // A side taken over: the pad's own controls, as the board is given them (its autofire as it plays)
    matches.host.own = [&](int pad, int side, port::MatchReplay::Held &held) {
        if (ThisGame().givenToPerson) {
            ThisGame().givenToPerson(*board, side); // (a side the computer plays reads this pad's controls now)
        }
        const uint32_t bits = ((controls.HeldNow(pad) & ~controls.heldOver[pad]) | controls.scripted[pad]);
        held[static_cast<size_t>(side)] = Autofire(bits & kBoardBits, board->frame, features) & ~static_cast<uint32_t>(kInRapidShot);
        const uint32_t start = side == 0 ? NeoGeo::kStart1 : NeoGeo::kStart2;
        const uint32_t coin = side == 0 ? (board->aes ? NeoGeo::kSelect1 : NeoGeo::kCoin1) : (board->aes ? NeoGeo::kSelect2 : NeoGeo::kCoin2);
        held[2] &= ~(start | coin);
        held[2] |= ((bits & port::kStartBit) ? start : 0u) | ((bits & port::kCoinBit) ? coin : 0u);
    };
    // (a match ended, or never begun: kept as a file if it was a match somebody played)
    auto matchFinish = [&](bool keep = true) {
        if (matches.End(keep)) {
            say("MATCH REPLAY SAVED");
        }
    };
    // The offline match, before each frame the game runs as its own: ended where the match is over (below) or the game has
    // gone another way (a state loaded, rewind, a reset, a feature that changes play changed), begun with the first round
    // of a match
    bool matchWasFighting = false;
    // (each player's mode as the Neo Geo BIOS keeps it, which every game sets: 10FDB6 player 1's, 10FDB7 player 2's; 0 not
    // in the game, 1 playing, 2 the continue offered, 3 game over. As it was as the match began)
    auto matchModes = [&]() { return static_cast<unsigned>(board->ram[0xFDB6]) << 8 | board->ram[0xFDB7]; };
    unsigned matchModesFrom = 0;
    int matchRound = 0; // (the highest round number the match has had, Game::round: 0 unknown)
    int matchStage = 0; // (Game::match as the match began)
    constexpr uint32_t kMatchApart = 30; // (frames out of rounds that part two of KOF's team battles: 600 or more)
    auto matchNextMatch = [&]() {
        const Game &game = ThisGame();
        if (matches.made.rounds.empty()) {
            return false;
        }
        // (another stage of a one-player game; a round numbered below one the match has had; KOF's team battles, each one
        // round: one begun a while after the last, not where the game's round flickered off and on for a frame or two)
        if (game.match && game.match(*board) != matchStage) {
            return true;
        }
        if (!game.round) {
            return false;
        }
        if (game.roundIsMatch) {
            return matches.made.frames - matches.lastFought >= kMatchApart;
        }
        const int round = game.round(*board);
        return round > 0 && round < matchRound;
    };
    auto matchBefore = [&]() {
        const bool on = featureOn("match_replays") && ThisGame().playing && !(ThisGame().inTraining && ThisGame().inTraining(*board)) && !replaying &&
                        !replayRun.recording && !replayRun.playing && !netOn && !net;
        if (matches.recording && (!on || matches.made.online || board->frame != matches.madeFrom + matches.made.frames)) {
            matchFinish();
        }
        if (!on) {
            matchWasFighting = false;
            return;
        }
        const bool fighting = matchFighting(), roundBegins = fighting && !matchWasFighting;
        // The match over: a player's BIOS mode changed (the loser's continue or game over, a second player come in), or a
        // round begun as the next match's first (1P on to the next opponent, a rematch: Game::round), whether or not the
        // game stayed out of rounds for long between them
        if (matches.recording && (matchModes() != matchModesFrom || (roundBegins && matchNextMatch()))) {
            matchFinish();
        }
        if (!matches.recording && roundBegins) {
            std::vector<uint8_t> state;
            matches.host.keep(state);
            matches.Begin(state, false, "", matchFeatures(), board->frame);
            matchModesFrom = matchModes();
            matchRound = 0;
            matchStage = ThisGame().match ? ThisGame().match(*board) : 0;
        }
        if (matches.recording && fighting && ThisGame().round) {
            matchRound = std::max(matchRound, ThisGame().round(*board));
        }
        matchWasFighting = fighting;
        if (matches.recording) {
            for (size_t i = 0; i < features.size(); i++) {
                if (replayKeeps(i)) {
                    for (const auto &[name, value] : matches.made.features) {
                        if (name == AllFeatures()[i].name && value != features[i]) {
                            matchFinish(); // (a feature that changes the game changed: the match up to here)
                            return;
                        }
                    }
                }
            }
        }
    };
    // ... and after it: the controls the game was given, whether a round was fought before it, and the hash now and then
    bool matchFightingBefore = false;
    auto matchBeforeRun = [&]() { matchFightingBefore = matchFighting(); };
    auto matchAfter = [&]() {
        if (!matches.recording || matches.made.online) {
            return;
        }
        int life[2];
        matchLives(life);
        matches.Frame({board->inputs[0] & ~static_cast<uint32_t>(kInRapidShot), board->inputs[1] & ~static_cast<uint32_t>(kInRapidShot), board->system},
                      matchFightingBefore, life);
        if (matches.made.frames % port::MatchReplay::kHashEvery == 0) {
            matches.Hashed(matchHash());
        }
        if (matches.RanOut()) {
            matchFinish();
        }
    };
    // Online: one match, the session from the board as both sides begin it (its character select too) to its end; each
    // frame both sides have the real controls for is kept as the board is given it. What each frame was (a round fought,
    // each side's life) is noted as it is run, by the board's frame, and read back as the frame is confirmed
    struct NetSeen {
        uint64_t frame = ~0ull;
        bool fighting = false;
        int life[2] = {0, 0};
    };
    std::vector<NetSeen> netSeen(1024);
    uint64_t matchNetFrom = 0, matchNetBoard = 0; // (the net's frame and the board's frame it began at)
    uint64_t matchNetPaused = 0; // (the net's frames since then that the board stood still in: Netplay::kPauseBit)
    bool matchNetFighting = false;
    const port::Netplay *matchNet = nullptr;
    // A frame of the match run (netGame.step): noted by the board's frame after it
    auto matchNetNote = [&]() {
        NetSeen &seen = netSeen[board->frame % netSeen.size()];
        seen.frame = board->frame;
        seen.fighting = matchFighting();
        matchLives(seen.life);
    };
    auto matchRecordBegin = [&](uint64_t at) {
        // (the previous session's file, if it was one still being kept, is written first)
        if (matches.recording) {
            matchFinish();
        }
        if (!featureOn("match_replays") || !ThisGame().playing || !net || net->Watching()) {
            return;
        }
        std::string label = "Online";
        const int other = net->Local() == 0 ? 1 : 0;
        if (!net->Name(other).empty()) {
            label = "Online vs " + net->Name(other);
        }
        std::vector<uint8_t> state;
        matches.host.keep(state);
        matches.Begin(state, true, label, matchFeatures(), board->frame);
        matchNetFrom = at;
        matchNetPaused = 0;
        matchNetBoard = board->frame;
        matchNetFighting = matchFighting();
        matchNet = net.get();
    };
    auto matchRecordFrame = [&](uint64_t at, const uint16_t *players, uint32_t hash) {
        if (at >= matchNetFrom && ((players[0] | players[1]) & port::Netplay::kPauseBit)) {
            matchNetPaused++; // (a frame the board stood still in, a player's menu open: none of the board's)
            return;
        }
        if (!matches.recording || !matches.made.online || at < matchNetFrom || at - matchNetFrom - matchNetPaused != matches.made.frames) {
            return;
        }
        const uint64_t before = matchNetBoard + (at - matchNetFrom - matchNetPaused);
        uint32_t forced[3];
        netForced(players, before, forced);
        const NetSeen &after = netSeen[(before + 1) % netSeen.size()];
        const bool known = after.frame == before + 1;
        const NetSeen &was = netSeen[before % netSeen.size()];
        const bool fightingBefore = at == matchNetFrom ? matchNetFighting : (was.frame == before && was.fighting);
        matches.Frame({forced[0] & ~static_cast<uint32_t>(kInRapidShot), forced[1] & ~static_cast<uint32_t>(kInRapidShot), forced[2]}, fightingBefore,
                      known ? after.life : nullptr);
        if (hash) {
            matches.Hashed(hash);
        }
        if (matches.made.frames >= port::MatchReplay::kLongest) {
            matchFinish(); // (the session's file ends here; what follows is not kept)
        }
    };
    // A kept match played: the board as it began, its features set (replayEnter, as for a Record replay's file), the viewer
    // begun. A file of Record replay's is another thing and played by replayPlay
    auto matchPlay = [&](const std::string &path, std::string &why) {
        if (net || waitingHost) {
            why = "Not while a match is hosted or played online.";
            return false;
        }
        port::MatchReplay::Data data;
        if (!matches.Read(path, data, false, why)) {
            return false;
        }
        if (!matches.Playable(data)) {
            why = "Kept by version " + data.version + ": only the version that kept a match can play it again.";
            return false;
        }
        matchFinish();
        replayStop(false); // (another replay, or a Record replay, first)
        ReplayRun run;
        run.state = data.state;
        run.table = scores.Kept();
        run.match = true;
        std::string kept;
        for (const auto &[name, value] : data.features) {
            kept += name + "=" + std::to_string(value) + "\n";
        }
        if (!replayEnter(std::move(run), std::vector<char>(kept.begin(), kept.end()), path)) {
            why = "The match's state does not read in this game.";
            return false;
        }
        matches.Start(path, std::move(data), {});
        paused = false;
        return true;
    };
    // Where the mouse is, as a place on the bar (the hud's picture): the viewer's mouse (the bar's buttons, the timeline,
    // the picture, the wheel)
    auto matchMouse = [&](const SDL_Event &e) {
        float px = 0, py = 0;
        int wheel = 0;
        port::MatchReplay::Mouse what;
        switch (e.type) {
        case SDL_EVENT_MOUSE_MOTION:
            if (e.motion.which == SDL_TOUCH_MOUSEID) {
                return false;
            }
            what = port::MatchReplay::Mouse::Move;
            px = e.motion.x, py = e.motion.y;
            break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_UP:
            if (e.button.which == SDL_TOUCH_MOUSEID || e.button.button != SDL_BUTTON_LEFT) {
                return false;
            }
            what = e.type == SDL_EVENT_MOUSE_BUTTON_DOWN ? port::MatchReplay::Mouse::Down : port::MatchReplay::Mouse::Up;
            px = e.button.x, py = e.button.y;
            break;
        case SDL_EVENT_MOUSE_WHEEL:
            if (e.wheel.which == SDL_TOUCH_MOUSEID || e.wheel.y == 0) {
                return false;
            }
            what = port::MatchReplay::Mouse::Wheel;
            wheel = (e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1 : 1) * (e.wheel.y > 0 ? 1 : -1);
            px = e.wheel.mouse_x, py = e.wheel.mouse_y;
            break;
        default: return false;
        }
        const SDL_FRect to = place();
        int uw = 0, uh = 0;
        recomp::turn::TurnedSize(menuTurnNow(), hud.width, hud.height, uw, uh);
        const float density = SDL_GetWindowPixelDensity(window);
        float x = 0, y = 0;
        recomp::sdl::MenuPlace{to.x, to.y, to.w, to.h, uw, uh, menuTurnNow()}.ToMenu(px * (density > 0 ? density : 1.0f), py * (density > 0 ? density : 1.0f), x, y);
        if (matches.MouseAt(what, x, y, wheel)) {
            openMenu(); // (the bar's Menu button)
        }
        return true;
    };

    port::FnGame netGame;
    netGame.id = gameId;
    netGame.title = title;
    {
        // (what both sides must have the same of: the game's config, which names the set's files by their checksums, and the
        // board's state's layout)
        const char *cfg = BuiltInGameConfigText();
        uLong h = crc32(0, reinterpret_cast<const Bytef *>(cfg), static_cast<uInt>(strlen(cfg)));
        h = crc32(h, reinterpret_cast<const Bytef *>(stateHeader.data()), static_cast<uInt>(stateHeader.size()));
        netGame.build = static_cast<uint32_t>(h);
    }
    netGame.frameSeconds = std::chrono::duration<double>(Hw::kFrameTime).count();
    netGame.mostAhead = Hw::kNetMostAhead;
    netGame.features = &features;
    netGame.keep = [&](std::vector<uint8_t> &out) {
        out.clear();
        Archive ar(out, true);
        hw.BeforeSave();
        board->Serialize(ar);
    };
    netGame.putBack = [&](const std::vector<uint8_t> &in) {
        std::vector<uint8_t> data(in);
        Archive ar(data, false);
        board->Serialize(ar);
        if (!ar.Ok()) {
            return false;
        }
        hw.AfterLoad();
        hw.ToolsLost();
        return true;
    };
    // (someone has come to a match hosted from the menu: it begins from the board's reset, as one hosted from the
    // launcher does)
    netGame.coming = [&]() {
        if (waitingHost) {
            fprintf(stderr, "online: someone joined: the match starts from the board's reset\n");
            if (replayRun.playing) {
                replayStop(false); // (the match is made from the player's board and features, not the replay's)
            }
            ownFeatures = features;
            menu.Close();
            stop(false);
            speed = recomp::layout::kFull;
            menu.SetSpeed(recomp::layout::kFull);
            replaying = false;
            attempt.clear();
            saveScores();
            scoresOff = true;
            net = std::move(waitingHost); // (Netplay::Waiting goes on, as the match's)
            hostedFromMenu = true;
            setHostRow(false);
        }
        resetBoard(true);
    };
    // (Reset game, either player's, from the match's menu: both sides at the same frame, from the same board made anew and
    // run to the title as a match begins; Netplay::AskReset)
    // A training session (the host's, kResetTraining) is such a reset whose board is a session's, run on unseen to the
    // first choice of the match (Game::unseen, as the Training mode page's Start training does offline): on both sides
    // alike, as nothing but the board decides how it goes
    netGame.reset = [&](int kind) {
        matchFinish(); // (the match kept so far is the session's up to its reset: written before the board is made anew)
        const bool training = kind == port::Netplay::kResetTraining && ThisGame().trainingTogether && ThisGame().unseen;
        if (training) {
            ThisGame().trainingTogether();
        }
        resetBoard(true);
        bootUnseen(net.get());
        if (training) {
            const uint32_t *forcedBefore = controls.forced;
            uint32_t given[3] = {0, 0, 0};
            controls.forced = given;
            for (int bits; (bits = ThisGame().unseen(*board, hooked())) >= 0;) {
                given[0] = static_cast<uint32_t>(bits) & 0xFFFFu;
                given[2] = (bits & kUnseenStart ? kSysStart1 : 0u) | (bits & kUnseenStart2 ? kSysStart2 : 0u) | (bits & kUnseenCoin ? kSysCoin1 : 0u);
                controls.readThisFrame = false;
                beforeFrame();
                hw.NetFrame();
                hw.Sound().clear();
                if (!controls.readThisFrame) {
                    controls.Read();
                }
                if (ThisGame().afterFrame) {
                    ThisGame().afterFrame(*board, hooked());
                }
                if (net && board->frame % 30 == 0) {
                    net->KeepAlive();
                }
                loading();
            }
            controls.forced = forcedBefore;
            booting = false;
        }
        localIn = training; // (both players are in the game: the session's run pressed their Start)
    };
    netGame.keepAt = [&](int which) { hw.NetKeep(which); };
    netGame.back = [&](int which) { hw.NetBack(which); };
    netGame.drop = [&](int which) { hw.NetDrop(which); };
    netGame.keepEarly = [&]() { hw.EarlyKeep(); };
    netGame.backEarly = [&]() { hw.EarlyBack(); };
    netGame.hash = [&]() {
        board->hashSound = false;
        const uint64_t h = board->StateHash();
        board->hashSound = true;
        return static_cast<uint32_t>(h ^ (h >> 32));
    };
    // (online sets, port/first_to.h: a game is won when one player's side leaves play and the other's plays on, as the
    // Neo Geo BIOS keeps each player's mode, which every game sets: 10FDB6 player 1's, 10FDB7 player 2's; 0 not played
    // yet, 1 playing, 2 the continue offered, 3 game over. Versus play is both playing)
    netGame.setFrame = [&]() {
        const uint8_t one = board->ram[0xFDB6], two = board->ram[0xFDB7];
        port::FirstTo::Frame now;
        const bool out1 = one == 2 || one == 3, out2 = two == 2 || two == 3;
        now.versus = (one == 1 && (two == 1 || out2)) || (two == 1 && out1);
        now.result = !now.versus ? -1 : one == 1 && two == 1 ? 0 : one == 1 ? 1 : 2;
        return now;
    };
    struct {
        uint64_t ns = 0, count = 0;
    } boardTime; // (the board's frames run, the game's own, rollbacks and those ahead, and their time: Auto's measure)
    // A frame of the match: player 1's and 2's controls (their stick and buttons, Start and the coin), shown and heard
    // or run unseen and unheard (its sound dropped)
    netGame.step = [&](const uint16_t *players, bool shown) {
        if ((players[0] | players[1]) & port::Netplay::kPauseBit) {
            return; // (a player's match menu open: the board stands still for both, Netplay::kPauseBit)
        }
        // (autofire, each player's own, put in here on both sides alike by the board's frame: the controls sent are as
        // held, so the other side's guesses of them stay right; Netplay::TheirFeatures)
        uint32_t forced[3];
        netForced(players, board->frame, forced);
        controls.forced = forced;
        controls.readThisFrame = false;
        beforeFrame();
        const uint64_t netBoardFrom = SDL_GetTicksNS();
        if (shown) {
            hw.BeforeFrame();
            board->RunFrame();
            netLate = hw.AfterFrame(false);
        } else {
            const size_t sound = hw.Sound().size();
            hw.NetFrame();
            hw.Sound().resize(sound);
        }
        boardTime.ns += SDL_GetTicksNS() - netBoardFrom;
        boardTime.count++;
        if (!controls.readThisFrame) {
            controls.Read();
        }
        if (ThisGame().afterFrame) {
            ThisGame().afterFrame(*board, hooked());
        }
        controls.forced = nullptr;
        matchNetNote(); // (what the frame was, for the match replay kept when it is confirmed)
    };
    netGame.event = [&](int player, const std::string &text, uint64_t at) {
        for (size_t from = 0; from < text.size();) {
            const size_t comma = std::min(text.find(',', from), text.size());
            const std::string item = text.substr(from, comma - from);
            from = comma + 1;
            const size_t eq = item.find('='), colon = item.find(':');
            if (!net || player != net->HostPlayer() || item.compare(0, eq, "set") != 0 || eq == std::string::npos || colon == std::string::npos || colon < eq) {
                continue;
            }
            const std::string name = item.substr(eq + 1, colon - eq - 1);
            const size_t i = FeatureIndex(name.c_str());
            const bool allowed = name != "input_display" &&
                                 std::any_of(std::begin(kOnlineTrainingRows), std::end(kOnlineTrainingRows), [&](const char *n) { return name == n; });
            const int value = atoi(item.c_str() + colon + 1);
            if (!allowed || i >= features.size() || value < 0 ||
                value >= static_cast<int>(std::max<size_t>(AllFeatures()[i].choices.size(), 2))) {
                continue;
            }
            auto &log = netOptionLog.try_emplace(i, features[i], std::map<uint64_t, int>{}).first->second;
            if (log.second.emplace(at, value).second) {
                fprintf(stderr, "online: the host set %s=%d at frame %llu\n", name.c_str(), value, static_cast<unsigned long long>(at));
            }
            log.second[at] = value;
            features[i] = value;
        }
    };
    netGame.eventsBefore = [&](uint64_t at) {
        for (const auto &[i, log] : netOptionLog) {
            const auto it = log.second.lower_bound(at);
            features[i] = it == log.second.begin() ? log.first : std::prev(it)->second;
        }
    };
    netGame.recordBegin = matchRecordBegin;
    netGame.recordFrame = matchRecordFrame;
    // This side's player's controls for the match: player 1's (keys and player 1's gamepad), whichever side it plays
    auto netControls = [&]() -> uint16_t {
        SDL_PumpEvents();
        static const bool none[SDL_SCANCODE_COUNT] = {};
        // (the chat being typed, or the match's menu open: the keys are theirs; the menu has the gamepad too)
        const bool menuOpen = netScreen.MenuOpen();
        const bool *keys = netScreen.Typing() || menuOpen ? none : SDL_GetKeyboardState(nullptr);
        uint32_t bits = port::BoundBits(table, bindings, 0, keys, menuOpen ? nullptr : controls.pads[0]) | (menuOpen ? 0u : controls.Aim(0)) | controls.scripted[0];
        bits |= (controls.scriptedSystem & (kSysStart1 | kSysStart2)) ? port::kStartBit : 0;
        bits |= (controls.scriptedSystem & (kSysCoin1 | kSysCoin2)) ? port::kCoinBit : 0;
        const bool coin = (bits & port::kCoinBit) != 0;
        if (coin && !netCoinHeld) {
            netCoinFrames = 4; // (a coin is a pulse a few frames long)
        }
        netCoinHeld = coin;
        bits &= ~port::kCoinBit;
        if (netCoinFrames > 0) {
            netCoinFrames--;
            bits |= port::kCoinBit;
        }
        localIn = localIn || (bits & port::kStartBit);
        // (a rematch asked after a won set: said with the controls until the set starts again, Netplay::kRematchBit)
        const uint32_t rematch = netScreen.rematch && net && net->Set().Winner() >= 0 ? port::Netplay::kRematchBit : 0u;
        if (menuOpen) {
            return static_cast<uint16_t>(port::Netplay::kPauseBit | rematch); // (the game stands still for both meanwhile)
        }
        return static_cast<uint16_t>(port::PackAim(bits & (0x3FFu | port::kRapidBit | kInAim)) | rematch);
    };
    FILE *netHashes = online.hashes.empty() ? nullptr : fopen(online.hashes.c_str(), "w");
    FILE *netLog = online.log.empty() ? nullptr : fopen(online.log.c_str(), "w");
    auto netBegin = [&](const port::Netplay::Settings &settings) {
        saveScores();
        scoresOff = true;
        netOptionLog.clear();
        netOptionPicks.clear();
        net = std::make_unique<port::Netplay>(settings);
        net->hashFile = netHashes;
        net->controlsLog = netLog;
        std::string why;
        if (!net->Begin(netGame, why)) {
            netEnded = why;
            fprintf(stderr, "online: %s\n", why.c_str());
        }
        netOn = false;
    };
    // (the match's set, for an invitation to say: the Set format's choice, "Casual", "FT3"...)
    auto setLabel = [&]() -> std::string {
        const size_t at = FeatureIndex("online_first_to");
        if (at >= features.size()) {
            return "";
        }
        for (const recomp::FeatureInfo &feature : OnlineFeatures()) {
            if (feature.name == "online_first_to" && features[at] >= 0 && features[at] < static_cast<int>(feature.choices.size())) {
                return feature.choices[static_cast<size_t>(features[at])];
            }
        }
        return "";
    };
    if (online.wanted) {
        online.net.set = online.net.hosting ? setLabel() : "";
        netBegin(online.net);
    }
    // The player's own name for the lobby: --net-name's, else the launcher's Online page's (its launcher.ini, beside
    // settings.ini or a folder up, in a collection)
    auto launcherPref = [&](const char *key) -> std::string {
        if (settingsPath.empty()) {
            return "";
        }
        namespace fs = std::filesystem;
        fs::path at = fs::path(settingsPath).parent_path();
        for (int up = 0; up < 3 && !at.empty(); up++, at = at.parent_path()) {
            std::error_code error;
            if (fs::exists(at / "launcher.ini", error)) {
                recomp::Ini prefs((at / "launcher.ini").string());
                prefs.load();
                if (!prefs.get("online", key).empty()) {
                    return prefs.get("online", key);
                }
            }
        }
        return "";
    };
    auto launcherName = [&]() -> std::string {
        return !online.net.name.empty() ? online.net.name : launcherPref("name");
    };
    auto stopHosting = [&]() {
        waitingHost.reset(); // (the socket closed: the code stops working)
        setHostRow(false);
        fprintf(stderr, "online: stopped hosting\n");
    };
    auto startHosting = [&](const port::Netplay::Settings &settings) {
        waitingHost = std::make_unique<port::Netplay>(settings);
        waitingHost->hashFile = netHashes;
        waitingHost->controlsLog = netLog;
        std::string why;
        if (!waitingHost->Begin(netGame, why)) {
            waitingHost.reset();
            fprintf(stderr, "online: %s\n", why.c_str());
            hostNote = "COULDN'T HOST: " + why;
            hostNoteUntil = tick + 300;
            setHostRow(false);
            return;
        }
        hostSettings = settings;
        setHostRow(true);
    };
    // The menu's row: hosting begun (the game plays on), or stopped
    auto hostFromMenu = [&]() {
        if (waitingHost) {
            stopHosting();
            return;
        }
        if (net) {
            return; // (online already)
        }
        port::Netplay::Settings settings = online.net;
        settings.hosting = true;
        settings.solo = true;
        settings.address.clear();
        settings.name = launcherName();
        settings.listed = !settings.name.empty();
        settings.spectators = online.net.spectators || launcherPref("spectators") != "0"; // (viewers allowed unless switched off)
        settings.renewCode.clear();
        settings.renewSecret.clear();
        settings.invite.clear();
        settings.inviteName.clear();
        startHosting(settings);
        if (waitingHost) {
            fprintf(stderr, "online: hosting from the menu; playing alone until someone joins\n");
        }
    };
    // After a match hosted from the menu (or the wait for its player given up): the player's game alone again, as the
    // match left it, with their own features; still hosted with the same code if the other player left or dropped
    auto backToSolo = [&](bool stillHosting) {
        port::Netplay::Settings settings = hostSettings;
        if (net) {
            if (!net->code.empty()) {
                settings.renewCode = net->code.substr(0, 3) + net->code.substr(4);
                settings.renewSecret = net->Secret();
            }
            if (netOn && net->ended.empty()) {
                net->Leave();
                net->Report(true);
            }
        }
        net.reset(); // (the socket closed: the port is free for hosting again)
        netOn = false;
        netEnded.clear();
        netScreen.menu.Close();
        netGuest = false;
        if (scoresOff) {
            scoresOff = false;
            if (scores.Any()) {
                scores.PutOver(hw.ScoreRam(scoreBase), scoreBase); // (the player's own table again, not the match's)
            }
        }
        if (!ownFeatures.empty()) {
            features = ownFeatures;
            ownFeatures.clear();
        }
        hostedFromMenu = false;
        next = std::chrono::steady_clock::now();
        fprintf(stderr, "online: playing alone again%s\n", stillHosting ? ", still hosting" : "");
        if (stillHosting) {
            startHosting(settings);
        } else {
            setHostRow(false);
        }
    };
    // While no match is on (waiting, or after one has ended): the wait, the code, or why it ended, on black
    auto netWaitScreen = [&]() {
        int w = 0, h = 0;
        canvasSize(w, h);
        hud.Begin(w, h, menuTurnNow(), compactMenu());
        hud.Opacity(overlayOpacity());
        netScreen.Wait(hud, net.get(), netEnded, tick);
        hud.Changed();
        shown.assign(static_cast<size_t>(w) * h, 0xFF000000u);
        hud.Over(shown.data());
        show(shown, w, h);
    };

    // The board's picture made ready to show (read back, and turned with the tools' writing over it, where it is shown
    // by the CPU's way: wantPixels), and shown: by the frame's run, and again while stopped (pauseShown)
    bool shadeReading = false; // (the picture is on its way to the shader's thread: hw.StartShadeRead)
    std::vector<uint32_t> shadePicture(Hw::kWidth * Hw::kHeight); // (that thread's, between shading->Wait()s; `standing` too)
    struct ShadeDone {
        std::unique_ptr<port::Shading> &shading;
        ~ShadeDone() {
            if (shading) {
                shading->Wait(); // (the pictures it draws from go before it does)
            }
        }
    } shadeDone{shading};
    auto turnPicture = [&](bool wantPixels) {
        hw.ResolvePicture(); // (One frame less: the picture made only for a frame shown)
        // (a shader with a thread of its own: the picture only asked for here, once the one before is shown, and waited
        // for there)
        if (wideNow()) {
            if (shading) {
                shading->Wait();
            }
            shadeReading = false;
            if (wantPixels) {
                board->Picture(picture.data());
            }
            if (shading && !wantPixels) {
                return;
            }
            const bool sideways = turnNow() % 180 != 0;
            turnedW = sideways ? Hw::kHeight : NeoVideo::kWideWidth;
            turnedH = sideways ? NeoVideo::kWideWidth : Hw::kHeight;
            if (hud.Any() && (!shading || wantPixels)) {
                turnedW = hud.width;
                turnedH = hud.height;
            }
            if (!turnNow() && !hud.Any()) {
                turned = board->video.widePicture;
            } else {
                TurnTo(board->video.widePicture.data(), turnNow(), turnedW, turnedH, turned, 0, NeoVideo::kWideWidth);
            }
            if (hud.Any() && (!shading || wantPixels)) {
                hud.Over(turned.data());
            }
            return;
        }
        shadeReading = shading && shading->Threaded() && useGpu && !wantPixels;
        if (shading) {
            shading->Wait();
        }
        if (shadeReading) {
            hw.StartShadeRead();
        } else if (wantPixels || shading) {
            readScreen(picture.data());
        }
        if (wantPixels) {
            if (hud.Any()) {
                // (with words over it, the picture is made their size, in the shape shown)
                turnedW = hud.width;
                turnedH = hud.height;
                TurnTo(picture.data(), turnNow(), turnedW, turnedH, turned, cropNow());
                hud.Over(turned.data());
            } else {
                Turn(picture.data(), turnNow(), 1, turned, turnedW, turnedH, cropNow());
            }
        }
    };
    unsigned words3d = 0;
    std::vector<uint32_t> words3dPixels;
    auto presentPicture = [&]() {
        if (view3d.Playing() && view3d.HasScene() && !net) {
            // (Play in 3D: the frame's scene, taken as it was run, and the port's writing flat over it)
            if (!hud.Any()) {
                view3d.SetWords(nullptr, 0, 0);
                words3d = 0;
            } else if (words3d != hud.Drawings()) {
                words3d = hud.Drawings();
                hud.WordsPicture(words3dPixels, true);
                view3d.SetWords(words3dPixels.data(), hud.width, hud.height);
            }
            view3d.Step(false);
            if (show3d()) {
                return;
            }
            fprintf(stderr, "Play in 3D: %s\n", view3d.Error().c_str());
            playIn3d(false);
            say(recomp::Tr("This graphics driver can't draw it."));
        }
        if (wideNow()) {
            if (shading) {
                touchLayer();
                shading->Wait();
                shading->keepLast = !windowShotNow.empty();
                shading->Show(board->video.widePicture.data(), NeoVideo::kWideWidth, Hw::kHeight, place(), true, turnNow() / 90, true);
                if (!windowShotNow.empty()) {
                    shadedShot();
                }
            } else {
                show(turned, turnedW, turnedH);
            }
            return;
        }
        const int crop = cropNow();
        if (shading) {
            // Through the shader: the board's picture as it sends it, the shader's drawing then stood up (the lines
            // along the game's own, as on the cabinet's turned monitor); or (Scanline direction: Horizontal, or Auto on
            // a screen wider than tall) stood up first, so the lines run across the screen. The tools' writing over it, not through the shader
            const int turn = turnNow();
            touchLayer();
            shading->Wait();
            shading->keepLast = !windowShotNow.empty();
            // (Auto: across on a screen wider than tall, the cabinet's way on one shaped like the cabinet's)
            int ow = 0, oh = 0;
            SDL_GetWindowSizeInPixels(window, &ow, &oh);
            const int lines = features[linesAt];
            const bool across = lines == 2 || (lines == 0 && ow > oh);
            const bool stand = across && turn;
            if (!shadeReading) {
                shadePicture = picture;
            }
            shading->ShowLater(
                [&, stand, turn, crop, reading = shadeReading](int &w, int &h) -> const uint32_t * {
                    if (reading && !hw.EndShadeRead(shadePicture.data())) {
                        return nullptr;
                    }
                    if (stand || crop) {
                        Turn(shadePicture.data(), stand ? turn : 0, 1, standing, w, h, crop);
                        return standing.data();
                    }
                    w = Hw::kWidth;
                    h = Hw::kHeight;
                    return shadePicture.data();
                },
                place(), stand ? 0 : turn / 90);
            shadeReading = false;
            if (!windowShotNow.empty()) {
                shadedShot();
            }
        } else if (useGpu) {
            touchLayer();
            hw.PresentScreen(turnNow(), place(), crop);
        } else {
            show(turned, turnedW, turnedH);
        }
    };
    // The countdown over the picture, the menu's and rewind's alike: `left` whole seconds still to wait, then the
    // held beat of a menu frame (the game's time stops, and goes on afresh after)
    auto drawCountdown = [&](uint64_t left) {
        touch.Read(false); // (a tap in the countdown is over with it, as it would be in play)
        lag.pressedAt = 0; // (a press in it waits for the game, not for the port)
        int w = 0, h = 0;
        canvasSize(w, h);
        hud.Begin(w, h, menuTurnNow(), compactMenu());
        hud.Opacity(overlayOpacity());
        hud.Text(0.5f, 0.45f, 0, "RESUMING IN " + std::to_string(left), 0xFFB469FFu); // (pink: red in the low byte)
        hud.Changed();
        hw.SetOverlay(hud);
        if (shading) {
            shading->SetOverlay(hud.pixels.data(), hud.width, hud.height);
        }
        turnPicture(!useGpu && !shading);
        presentPicture();
        SDL_Delay(16);
        next = std::chrono::steady_clock::now();
        arcade.Menu(); // (held: as the menu's time)
    };
    FILE *pictures = pictureLog.empty() ? nullptr : fopen(pictureLog.c_str(), "w");
    FILE *inputs = inputLog.empty() ? nullptr : fopen(inputLog.c_str(), "w");
    FILE *states = stateLog.empty() ? nullptr : fopen(stateLog.c_str(), "w");
    const auto frameTime = Hw::kFrameTime;
    // (the host's own time a frame, port/host_time.h: game.log a minute at a time, and the speed readout's second number)
    port::HostTime hostTime(std::chrono::duration<double, std::milli>(frameTime).count());
    double hostShown = 0;
    next = std::chrono::steady_clock::now();
    // The FPS counter (Display): frames handed to the screen, counted over the last half second (as Soulcalibur II's)
    const size_t fpsAt = FeatureIndex("fps_counter");
    const size_t vsyncAt = FeatureIndex("display_vsync");
    uint64_t fpsFrom = SDL_GetTicksNS();
    unsigned fpsFrames = 0;
    double fpsRate = 0;
    uint64_t lastShownAt = 0;
    // The open menu answers a finger itself, the touch controls on or off (with them off and no gamepad, it is the only
    // way back to them): a finger put down on it chooses the row under it, lifted where it went down does what a click
    // does there, and slid up or down moves through the rows a row at a time. A finger on one of the touch controls'
    // buttons is still theirs (Menu closes it, the first two choose and go back). What it chose is done in the loop,
    // not where the finger was read (which can be in the game's read of its controls)
    std::vector<recomp::Menu::Chosen> menuTaps;
    struct MenuFinger {
        SDL_FingerID id = 0;
        bool down = false, slid = false;
        float x0 = 0, y0 = 0, stepY = 0;
    } menuFinger;
    touch.before = [&](const SDL_Event &e, float windowX, float windowY) {
        const recomp::sdl::MenuPlace at = menuPlace();
        // (where the finger is in the menu's own picture, through its turn: a slide is up or down the menu as it stands)
        float x = 0, y = 0;
        at.ToMenu(windowX, windowY, x, y);
        auto tell = [&](recomp::MenuMouse what) {
            if (at.w > 0 && at.h > 0) {
                menuTaps.push_back(menu.Mouse(what, x, y));
            }
        };
        if (e.type == SDL_EVENT_FINGER_DOWN) {
            if (net || !menu.IsOpen() || touch.OnButton(windowX, windowY)) {
                return false;
            }
            menuFinger = {e.tfinger.fingerID, true, false, x, y, y};
            tell(recomp::MenuMouse::Move);
            return true;
        }
        if (!menuFinger.down || e.tfinger.fingerID != menuFinger.id) {
            return false;
        }
        if (e.type == SDL_EVENT_FINGER_MOTION) {
            // (a row's worth of sliding, about a twentieth of the menu's height, is a row)
            const float row = std::max(1.0f, at.height / 20.0f);
            menuFinger.slid = menuFinger.slid || std::hypot(x - menuFinger.x0, y - menuFinger.y0) > row * 0.5f;
            for (; menu.IsOpen() && menuFinger.slid && y - menuFinger.stepY <= -row; menuFinger.stepY -= row) {
                tell(recomp::MenuMouse::WheelDown);
            }
            for (; menu.IsOpen() && menuFinger.slid && y - menuFinger.stepY >= row; menuFinger.stepY += row) {
                tell(recomp::MenuMouse::WheelUp);
            }
            return true;
        }
        menuFinger.down = false;
        if (e.type == SDL_EVENT_FINGER_UP && !menuFinger.slid && menu.IsOpen()) {
            tell(recomp::MenuMouse::Click);
        }
        return true;
    };
    const bool aheadKeep = !getenv("NEOGECOMP_NO_AHEAD_KEEP");
    // ---- Run-ahead's Auto (port/auto_ahead.h): the frames ahead as this machine keeps up, from 0 to 2, chosen at
    // each frame's end for the frames from the next on. NEOGECOMP_AHEAD_LOG=1: each change said, with why;
    // NEOGECOMP_AHEAD_FORCE_CYCLE=N (a check's): the level 0, 2, 1, 0, 1, 2 by turns, changed every N frames, whatever
    // the time
    neogecomp::AutoAhead autoAhead(std::chrono::duration<double, std::milli>(Hw::kFrameTime).count());
    bool autoWas = false;
    const int aheadCycle = getenv("NEOGECOMP_AHEAD_FORCE_CYCLE") ? atoi(getenv("NEOGECOMP_AHEAD_FORCE_CYCLE")) : 0;
    const bool aheadLog = getenv("NEOGECOMP_AHEAD_LOG") != nullptr;
    uint64_t boardNsTop = 0, boardNsSeen = 0, boardCountSeen = 0;
    const size_t earlyFrameAt = FeatureIndex(ToolkitFeature::EarlyFrame);
    auto noAhead = [&]() { return ThisGame().noAhead && ThisGame().noAhead(*board); };
    auto earlyFrameOn = [&]() { return !noAhead() && earlyFrameAt < features.size() && features[earlyFrameAt] != 0; };
    // The frames run-ahead can hide (lag.game - 1; -1 while not found yet)
    // (NEOGECOMP_AHEAD_NO_CAP=1, a check's: as while not found, so when it was looked for changes no picture)
    const bool aheadNoCap = getenv("NEOGECOMP_AHEAD_NO_CAP") != nullptr;
    auto hideable = [&]() { return lag.game > 0 && !aheadNoCap ? lag.game - 1 : -1; };
    // (the frames ahead as set: the setting's, or Auto's level, capped at what can be hidden)
    auto aheadSet = [&]() {
        const int set = features[FeatureIndex(ToolkitFeature::RunAhead)];
        return noAhead() ? 0 : neogecomp::AheadFrames(set, autoAhead.Level(), hideable());
    };
    // Early frame (port/early_frame.h): a press starts the next frame at once; until the board would have read the
    // controls, the frame can be run again with chords (buttons + directions) that arrive just after
    struct Early {
        bool started = false, pending = false;
        uint64_t before = 0, read = 0;
        uint32_t readPads[3] = {};
        uint16_t netRead = 0;
        size_t attemptSize = 0, replaySize = 0, instantSize = 0;
        uint64_t frames = 0, agains = 0;
    } early;
    auto earlySettle = [&]() {
        early.pending = false;
        if (net) {
            net->SendHeld();
        }
    };
    auto anyAutofire = [&]() {
        const auto &all = AllFeatures();
        for (size_t i = 0; i < features.size() && i < all.size(); i++) {
            if (features[i] != 0 && all[i].name.rfind("autofire_", 0) == 0) {
                return true;
            }
        }
        return false;
    };
    auto earlyMay = [&]() {
        return !checkVideo && !paused && !menu.IsOpen() && speed == recomp::layout::kFull && !booting &&
               !(ThisGame().unseen && ThisGame().unseen(*board, features) >= 0) &&
               !replaying && !replayRun.playing && !matches.playing && !rollbackTest && !(net && net->Watching()) &&
               !(controls.touch && controls.touch->Shown()) && !anyAutofire();
    };
    // (the scripted controls, --press and --system, as they are at frame `f`: checks)
    auto scriptAt = [&](uint64_t f) {
        controls.scripted[0] = controls.scripted[1] = controls.scriptedSystem = 0;
        for (const Held &h : held) {
            if (f >= h.from && f < h.from + h.count) {
                (h.player < 0 ? controls.scriptedSystem : controls.scripted[h.player]) |= h.bits;
            }
        }
    };
    // (whether the board may run on kept: run-ahead 1 or 2 and nothing else wanting the game's own frames, or the board)
    auto aheadKeepable = [&]() {
        const bool toolsOn = features[FeatureIndex(ToolkitFeature::PracticePoint)] || features[FeatureIndex(ToolkitFeature::Rewind)] ||
                             features[FeatureIndex(ToolkitFeature::FastForward)];
        return aheadKeep && (aheadSet() == 1 || aheadSet() == 2) && !checkVideo && !paused && !menu.IsOpen() &&
               speed == recomp::layout::kFull && !toolsOn && !lag.look && !rollbackTest && !replaying && !net && !waitingHost &&
               !replayWanted && !replayRun.recording && !replayRun.playing &&
               !matches.recording && !(featureOn("match_replays") && matchFighting() && !matchWasFighting) && // (a match begins from the board as the game has it)
               !booting && !(ThisGame().unseen && ThisGame().unseen(*board, features) >= 0);
    };
    // (one frame ahead run as the game's own would be, kept before it is run: aheadKept)
    double aheadFrameNs = 0; // (a frame ahead's time, as run lately: whether there is time for them before the frame)
    auto aheadRun = [&](const uint32_t held[3]) {
        const auto from = std::chrono::steady_clock::now();
        AheadKept::Frame f;
        f.place = aheadKept.frames.empty() ? 0 : 1 - aheadKept.frames.back().place;
        std::copy(held, held + 3, f.held);
        hw.NetKeep(f.place);
        uint32_t given[3] = {held[0], held[1], held[2]};
        controls.forced = given;
        controls.forcedAutofire = true;
        controls.readThisFrame = false;
        beforeFrame();
        const size_t soundBefore = hw.Sound().size();
        hw.BeforeFrame();
        board->RunFrame();
        f.late = hw.AfterFrame(false);
        if (states) {
            f.frame = board->frame;
            f.hash = board->StateHash();
        }
        if (!controls.readThisFrame) {
            controls.Read();
        }
        if (ThisGame().afterFrame) {
            ThisGame().afterFrame(*board, hooked());
        }
        controls.forced = nullptr;
        controls.forcedAutofire = false;
        f.sound.assign(hw.Sound().begin() + static_cast<std::ptrdiff_t>(soundBefore), hw.Sound().end());
        hw.Sound().resize(soundBefore);
        aheadKept.frames.push_back(std::move(f));
        const double ns = static_cast<double>(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - from).count());
        aheadFrameNs = aheadFrameNs == 0 ? ns : std::max(ns, aheadFrameNs * 0.9 + ns * 0.1); // (a busy frame counts at once)
        boardTime.ns += static_cast<uint64_t>(ns);
        boardTime.count++;
    };
    // ---- Run-ahead's frames run again early (NEOGECOMP_NO_AHEAD_EARLY=1: never): in the wait for the next frame, the
    // controls are looked at every half millisecond; when they are no longer those the frames ahead were run with, and
    // there is time before the frame to run them all again, the board is put back and they are run again with the
    // controls as they are now, as the next frame would have to. At that frame, if the controls are still those, its
    // frame is taken as kept and only the one frame more is run: a change of the stick costs one frame's work at the
    // frame, not run-ahead's frames and one more. The same frames, picture and sound: they are what the next frame
    // would run with those controls, and are run again there as ever if the controls have changed once more
    const bool aheadEarlyOn = !getenv("NEOGECOMP_NO_AHEAD_EARLY");
    // (NEOGECOMP_AHEAD_EARLY_LATE=1, a check's: the controls looked at only in the wait's last millisecond, and the frames
    // run again there whatever the time: nearly every early run goes past the frame's time)
    const bool aheadEarlyLateTest = getenv("NEOGECOMP_AHEAD_EARLY_LATE") != nullptr;
    uint64_t aheadEarly = 0, aheadEarlyLate = 0;
    uint64_t aheadPastNs = 0; // (an early run's time past the frame's: the frame's own time, as the port's)
    auto waitAhead = [&](std::chrono::steady_clock::time_point until) {
        const int ahead = aheadSet();
        const auto slice = std::chrono::microseconds(500);
        for (;;) {
            const auto now = std::chrono::steady_clock::now();
            if (now >= until) {
                return;
            }
            if (aheadEarlyOn && !aheadKept.frames.empty() && static_cast<int>(aheadKept.frames.size()) == ahead &&
                (!aheadEarlyLateTest || now + std::chrono::milliseconds(1) >= until)) {
                scriptAt(frameCount);
                uint32_t held[3] = {};
                if (controls.Sample(held) && aheadKeepable() && !std::equal(held, held + 3, aheadKept.frames.front().held)) {
                    // (time for them all, or for all but one: one frame's work past the frame's time still saves the
                    // rest of what the frame would run, and the frame waits for it: counted in its time)
                    const auto need = std::chrono::nanoseconds(static_cast<int64_t>(aheadFrameNs * (ahead * 1.25 - 1)));
                    if (aheadFrameNs > 0 && (now + need < until || aheadEarlyLateTest)) {
                        hw.NetBack(aheadKept.frames.front().place);
                        for (const AheadKept::Frame &f : aheadKept.frames) {
                            hw.NetDrop(f.place);
                        }
                        aheadKept.frames.clear();
                        for (int i = 0; i < ahead; i++) {
                            aheadRun(held);
                        }
                        aheadEarly++;
                        const auto done = std::chrono::steady_clock::now();
                        if (done > until) {
                            aheadEarlyLate++;
                            aheadPastNs = static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(done - until).count());
                        }
                        continue;
                    }
                }
            }
            const auto to = std::min(until, std::chrono::steady_clock::now() + slice);
            if (awake::Mode() >= 2 || (awake::Mode() == 1 && to > until - std::chrono::milliseconds(3))) {
                awake::SpinWhile([&]() { return std::chrono::steady_clock::now() >= to; });
            } else {
                std::this_thread::sleep_until(to);
            }
        }
    };
    // The CRT picture (the menu's command: recomp-common's crt_picture.h): a test grid in place of the game, which doesn't
    // run meanwhile; the player's presses its own
    recomp::sdl::CrtPictureAdjust crtPicture;
    std::vector<uint32_t> crtGrid;
    auto crtPress = [&](recomp::sdl::CrtAction action) {
        using Result = recomp::sdl::CrtPictureAdjust::Result;
        const Result result = crtPicture.Press(action, SDL_GetTicksNS());
        if (result == Result::Kept) {
            recomp::sdl::SaveCrtGeometry(crtPicture.Now());
            if (crtPicture.Applied() != crtPicture.Now()) {
                arcade.SetGeometry(crtPicture.Now());
            }
        } else if (result == Result::Cancelled && crtPicture.Applied() != crtPicture.Was()) {
            arcade.SetGeometry(crtPicture.Was());
        }
        if (result != Result::Open) {
            next = std::chrono::steady_clock::now();
            arcade.Menu(); // (its time not the game's)
        }
    };
    // The Set up buttons' steps: the stick's four ways, A B C D in a row, Start, and the coin (an AES's Select), each by its
    // place in the table; the game's own names for the buttons (game.cfg's `buttons`) where it has them
    auto buttonSetupSteps = [&]() {
        const auto at = [&](const char *name) {
            for (int i = 0; i < table.table.count; i++) {
                if (!strcmp(table.table.actions[i].name, name)) {
                    return i;
                }
            }
            return -1;
        };
        std::vector<std::string> names, labels;
        std::vector<int> buttons;
        for (int b = 0; b < port::kButtons; b++) {
            const int action = at(port::kBoundActions[port::kFirstButton + b].name);
            std::string name = action >= 0 ? table.table.actions[action].title : "";
            std::string label = name.substr(0, 4);
            for (char &c : label) {
                c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
            }
            names.push_back(name); // (A B C D: the board's own names for them, never a gamepad's face names)
            labels.push_back(label);
            buttons.push_back(action);
        }
        const int directions[4] = {at("up"), at("down"), at("left"), at("right")};
        return recomp::sdl::SixButtonSteps(names, labels, directions, buttons, at("start"), at("coin"));
    };
    // (whose a gamepad is: the players' own; a check's made-up one is the first player's)
    constexpr SDL_JoystickID kTestPad = 4242;
    auto setupPlayerOf = [&](SDL_JoystickID id) {
        for (int p = 0; p < 2; p++) {
            if (controls.pads[p] && SDL_GetGamepadID(controls.pads[p]) == id) {
                return p;
            }
        }
        return !setupTests.empty() && id == kTestPad ? 0 : -1;
    };
    auto startButtonSetup = [&]() {
        buttonSetup.Start(
            buttonSetupSteps(), net ? 1 : 2, setupPlayerOf, // (online this machine's player has player 1's controls: netControls)
            [&](int player, bool gamepad, int action) {
                return gamepad ? recomp::sdl::PanelInput{bindings.pad[player][action].button, bindings.pad[player][action].axis, SDL_SCANCODE_UNKNOWN}
                               : recomp::sdl::PanelInput{-1, -1, bindings.key[player][action]};
            },
            recomp::sdl::PanelLayout{port::kButtons, 1}); // (A B C D in one row, as on an AES's control panel)
    };
    // (where the online match's own menu, openNetMenu, is shown: over the game,
    // which goes on; drawn upright on the hud's picture, so the mouse is mapped back through the menu's turn)
    auto netMenuPlace = [&]() {
        int cw = 0, ch = 0, uw = 0, uh = 0;
        canvasSize(cw, ch);
        const int turn = menuTurnNow();
        recomp::turn::TurnedSize(turn, cw, ch, uw, uh);
        const SDL_FRect to = place();
        return recomp::sdl::MenuPlace{to.x, to.y, to.w, to.h, uw, uh, turn};
    };
    netScreen.setupPanel = [&](uint32_t *pixels, int w, int h) { // (online, drawn in place of the match's menu)
        if (!buttonSetup.IsOpen()) {
            return false;
        }
        buttonSetup.Draw(pixels, w, h, SDL_GetTicks(), compactMenu());
        return true;
    };
    // (an event while it is open: true where it took it. What it sets goes into the bindings at once and into settings.ini,
    // as the launcher's Controllers page keeps it)
    auto buttonSetupEvent = [&](const SDL_Event &ev) {
        switch (ev.type) {
        case SDL_EVENT_KEY_DOWN: case SDL_EVENT_KEY_UP: case SDL_EVENT_TEXT_INPUT:
        case SDL_EVENT_GAMEPAD_BUTTON_DOWN: case SDL_EVENT_GAMEPAD_BUTTON_UP: case SDL_EVENT_GAMEPAD_AXIS_MOTION:
        case SDL_EVENT_MOUSE_MOTION: case SDL_EVENT_MOUSE_BUTTON_DOWN: case SDL_EVENT_MOUSE_BUTTON_UP: case SDL_EVENT_MOUSE_WHEEL:
            break;
        default:
            return false; // (a window's, a gamepad coming or going, quitting: as always)
        }
        const recomp::sdl::MenuPlace where = net ? netMenuPlace() : menuPlace();
        const recomp::sdl::ButtonSetup::Result result = buttonSetup.Event(ev, window, &where);
        if (result == recomp::sdl::ButtonSetup::Result::Done) {
            const bool gamepad = buttonSetup.Gamepad();
            const auto changed = recomp::sdl::ApplyButtonSetup(bindings, table.table, buttonSetup.Player(), gamepad, buttonSetup.Given());
            if (!changed.empty() && !settingsPath.empty()) {
                recomp::Ini file(settingsPath);
                file.load();
                for (const auto &[player, action] : changed) {
                    file.set(recomp::BindingSection(gamepad, player), table.table.actions[action].name,
                             gamepad ? recomp::PadText(bindings.pad[player][action]) : recomp::KeyText(bindings.key[player][action]));
                }
                file.save();
            }
            (net ? netScreen.menu : menu).Note(changed.empty() ? "Your buttons are as they were." : "Your buttons are set.");
        }
        return true;
    };
    // (an event of the CRT picture's: true where it took it)
    auto crtEvent = [&](const SDL_Event &ev) {
        using recomp::sdl::CrtAction;
        if (ev.type == SDL_EVENT_KEY_DOWN) {
            switch (ev.key.scancode) {
            case SDL_SCANCODE_LEFT: crtPress(CrtAction::Left); break;
            case SDL_SCANCODE_RIGHT: crtPress(CrtAction::Right); break;
            case SDL_SCANCODE_UP: crtPress(CrtAction::Up); break;
            case SDL_SCANCODE_DOWN: crtPress(CrtAction::Down); break;
            case SDL_SCANCODE_Q: crtPress(CrtAction::Narrower); break;
            case SDL_SCANCODE_E: crtPress(CrtAction::Wider); break;
            case SDL_SCANCODE_DELETE: case SDL_SCANCODE_BACKSPACE: crtPress(CrtAction::Reset); break;
            case SDL_SCANCODE_RETURN: case SDL_SCANCODE_KP_ENTER: if (!ev.key.repeat) crtPress(CrtAction::Keep); break;
            case SDL_SCANCODE_ESCAPE: if (!ev.key.repeat) crtPress(CrtAction::Cancel); break;
            default: break;
            }
            return true;
        }
        if (ev.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
            switch (ev.gbutton.button) {
            case SDL_GAMEPAD_BUTTON_DPAD_LEFT: crtPress(CrtAction::Left); break;
            case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: crtPress(CrtAction::Right); break;
            case SDL_GAMEPAD_BUTTON_DPAD_UP: crtPress(CrtAction::Up); break;
            case SDL_GAMEPAD_BUTTON_DPAD_DOWN: crtPress(CrtAction::Down); break;
            case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: crtPress(CrtAction::Narrower); break;
            case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: crtPress(CrtAction::Wider); break;
            case SDL_GAMEPAD_BUTTON_WEST: crtPress(CrtAction::Reset); break;
            case SDL_GAMEPAD_BUTTON_SOUTH: crtPress(CrtAction::Keep); break;
            case SDL_GAMEPAD_BUTTON_EAST: case SDL_GAMEPAD_BUTTON_BACK: crtPress(CrtAction::Cancel); break;
            default: break;
            }
            return true;
        }
        return ev.type == SDL_EVENT_KEY_UP || ev.type == SDL_EVENT_GAMEPAD_BUTTON_UP || ev.type == SDL_EVENT_GAMEPAD_AXIS_MOTION ||
               ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN || ev.type == SDL_EVENT_MOUSE_BUTTON_UP || ev.type == SDL_EVENT_TEXT_INPUT;
    };
    // (--export-video: begun once the replay plays, done once it is over and the video written)
    bool exportBegun = false, exportDone = false;
    if (!recordVideoFile.empty() && !videoStart(recordVideoFile)) {
        return 1; // (--record-video: the whole run, from its first frame)
    }
    // The online match's own menu (port/online.h's OnlineScreen::OpenMenu, cps2recomp's Menu::OpenOnline)
    auto openNetMenu = [&]() {
        if (!net) {
            return;
        }
        netOptionPicks.clear();
        std::vector<port::OnlineScreen::OwnRow> own;
        // (the Training tab: the training session's options, the host's for both, sent as events ("set=NAME:VALUE",
        // netGame.event) so both games take a change at the same frame; the other player sees the host's. The input
        // display stays each player's own)
        const bool host = !net->Watching() && net->Hosting();
        for (const char *name : kOnlineTrainingRows) {
            const size_t i = FeatureIndex(name);
            if (i >= features.size()) {
                continue;
            }
            const recomp::FeatureInfo &f = AllFeatures()[i];
            const bool own_ = !strcmp(name, "input_display");
            port::OnlineScreen::OwnRow row{{port::OnlineScreen::kTrainingPage, f.title,
                                            std::string(f.description) +
                                                (own_ ? " Yours alone: the other player's isn't changed."
                                                      : host ? " Online you choose this for both players."
                                                             : " Online the host chooses this for both players."),
                                            f.choices},
                                           [&features, &netOptionPicks, i] {
                                               const auto it = netOptionPicks.find(i);
                                               return it != netOptionPicks.end() ? it->second : features[i];
                                           },
                                           nullptr};
            if (own_) {
                row.set = [&features, i](int v) { features[i] = v; };
            } else if (host) {
                row.set = [&, i](int v) {
                    netOptionPicks[i] = v; // (shown at once; the game has it from the event's frame)
                    net->Command("set=" + AllFeatures()[i].name + ":" + std::to_string(v));
                };
            }
            own.push_back(std::move(row));
        }
        for (const char *name : {"online_stats", "online_ping", "online_delay", "overlay_text"}) {
            const size_t i = FeatureIndex(name);
            if (i >= features.size()) {
                continue;
            }
            const recomp::FeatureInfo &f = AllFeatures()[i];
            own.push_back({{port::OnlineScreen::kStatsPage, f.title, std::string(f.description) + " Yours alone: the other player's isn't changed.", f.choices},
                           [&features, i] { return features[i]; },
                           [&features, &settingsPath, i](int v) {
                               features[i] = v;
                               if (!settingsPath.empty()) {
                                   recomp::Ini ini(settingsPath);
                                   ini.load();
                                   recomp::SetFeature(ini, AllFeatures(), i, v);
                                   ini.save();
                               }
                           }});
        }
        netScreen.OpenMenu(*net, hostedFromMenu, compactMenu(), std::move(own), menuConfig.muted, menuConfig.setMuted, menuConfig);
    };
    // The mouse pointer hidden while it is still (recomp-common's idle_cursor.h), and kept while something takes the mouse
    recomp::sdl::IdleMouse idleMouse;
    if (play3d) {
        playIn3d(true);
    }
    while (running) {
        onlineNow = net != nullptr;
        if (view3d.Playing() && net) {
            playIn3d(false); // (not in an online match, nor while one hosted from the menu is waited for)
            fprintf(stderr, "Play in 3D: ended, online\n");
        }
        const bool viewWasOpen = view3d.IsOpen(); // (what closes it is not also a press in the menu under it)
        idleMouse.Frame(menu.IsOpen() || buttonSetup.IsOpen() || crtPicture.IsOpen() || (net && (netScreen.MenuOpen() || netScreen.Typing())));
        if (matches.recording && matches.made.online && (!netOn || net.get() != matchNet)) {
            matchFinish(); // (the online session is over: its match kept)
        }
        const uint64_t workFrom = SDL_GetTicksNS() - aheadPastNs; // (with an early run's time past the frame's)
        aheadPastNs = 0;
        // (Processor between frames, port/keep_awake.h: Full (0), Light (1), Off (2); Light is Full with run-ahead's 2
        // frames or more, and with Auto, whatever its level: its measure is the machine at its speed, port/auto_ahead.h)
        {
            static const size_t keepAwakeAt = FeatureIndex(std::string("keep_awake"));
            const int chosen = keepAwakeAt < features.size() ? features[keepAwakeAt] : 0;
            const int runAhead = features[FeatureIndex(ToolkitFeature::RunAhead)];
            awake::Use(chosen == 2 ? 0 : chosen == 0 || (net == nullptr && (neogecomp::RunAheadFrames(runAhead) >= 2 || runAhead == neogecomp::kRunAheadAuto)) ? 2 : 1);
        }
        boardNsTop = boardTime.ns; // (the board's frames run in this frame's time: Auto's)
        // (run-ahead's kept frame: taken as the game's next, or the board put back, before anything else of the loop
        // can touch the board)
        if (!aheadKept.frames.empty()) {
            scriptAt(frameCount);
            uint32_t now[3] = {};
            const bool quiet = controls.Sample(now);
            AheadKept::Frame &first = aheadKept.frames.front();
            if (quiet && aheadKeepable() && std::equal(now, now + 3, first.held)) {
                hw.NetDrop(first.place); // (the game's own frame is now the one after it)
                aheadKept.took = std::move(first);
                aheadKept.frames.pop_front();
                aheadKept.taken = true;
                aheadKept.kept++;
            } else {
                hw.NetBack(first.place); // (the game's own frame, as it was before the first frame ahead)
                for (const AheadKept::Frame &f : aheadKept.frames) {
                    hw.NetDrop(f.place);
                }
                aheadKept.frames.clear();
                aheadKept.again++;
            }
        }
        // (another preset chosen in the open menu: its Shader settings rows, now that the menu has done with the choice)
        if (shaderRowsStale && menu.IsOpen()) {
            shaderSettingsRows();
            menu.Configure(menuConfig);
        }
        // (--view3d-keys: as if typed, through the window's own events)
        if (static uint64_t viewKeyAt = SDL_GetTicks() + 1500; !viewKeys.empty() && SDL_GetTicks() >= viewKeyAt) {
            const char key = viewKeys.front();
            viewKeys.erase(0, 1);
            viewKeyAt = SDL_GetTicks() + 500;
            fprintf(stderr, "view3d-keys: %c, frame %llu, menu %d, view %d, playing %d\n", key, static_cast<unsigned long long>(frameCount),
                    menu.IsOpen(), view3d.IsOpen(), view3d.Playing());
            if (key == 'v' || key == 'l') {
                openMenu();
                recomp::Menu::Chosen row;
                row.id = view3dCommand + (key == 'l'); // (l: Play in 3D's own row)
                row.kind = recomp::Menu::Chosen::Command;
                handleChosen(row);
            } else if (key != '.') {
                SDL_Event press{};
                press.type = SDL_EVENT_KEY_DOWN;
                press.key.windowID = SDL_GetWindowID(window);
                press.key.scancode = key == '1' ? SDL_SCANCODE_ESCAPE : key == '2' ? SDL_SCANCODE_F12 : key == '3' ? SDL_SCANCODE_TAB
                                   : key == '5' ? SDL_SCANCODE_F5 : key == '9' ? SDL_SCANCODE_F9
                                   : static_cast<SDL_Scancode>(SDL_SCANCODE_A + (key - 'a'));
                press.key.key = SDL_GetKeyFromScancode(press.key.scancode, SDL_KMOD_NONE, false);
                press.key.down = true;
                SDL_PushEvent(&press);
                press.type = SDL_EVENT_KEY_UP;
                press.key.down = false;
                SDL_PushEvent(&press);
            }
        }
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            idleMouse.Event(e);
            if (net && e.type != SDL_EVENT_QUIT && e.type != SDL_EVENT_GAMEPAD_ADDED && e.type != SDL_EVENT_GAMEPAD_REMOVED &&
                e.type != SDL_EVENT_JOYSTICK_ADDED) {
                // (online: the chat and the match's menu in a match; Esc gives up the wait, or closes after it)
                if (netOn && buttonSetup.IsOpen() && buttonSetupEvent(e)) {
                    // (Set up buttons, over the match's menu: every key and gamepad event its own until it closes)
                } else if (netOn) {
                    // (the chat, and the match's menu: opened here, chosen in with the menu's buttons below, and the mouse)
                    recomp::Menu::Chosen clicked;
                    if (netScreen.MenuOpen() && recomp::sdl::MouseEvent(e, window, netMenuPlace(), netScreen.menu, clicked)) {
                        netScreen.Chose(clicked, *net);
                    } else {
                        netScreen.Event(e, window, *net, tick);
                    }
                } else if ((e.type == SDL_EVENT_KEY_DOWN && e.key.scancode == SDL_SCANCODE_ESCAPE) ||
                           (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && e.gbutton.button == SDL_GAMEPAD_BUTTON_EAST)) {
                    if (hostedFromMenu) {
                        backToSolo(false);
                    } else {
                        running = false;
                    }
                }
                continue;
            }
            if (buttonSetup.IsOpen() && buttonSetupEvent(e)) {
                continue; // (Set up buttons: every key and gamepad event its own until it closes)
            }
            if (view3d.IsOpen() && view3d.Event(e, window)) {
                if (view3d.TakePlay()) {
                    playIn3d(true);
                    menu.Close(); // (what is held is not the game's until let go: MenuClosed)
                }
                continue;
            }
            if (touch.Event(e)) {
                continue; // (a finger: the touch controls')
            }
            if (crtPicture.IsOpen() && crtEvent(e)) {
                continue;
            }
            // Hotkeys: while the menu asks for one (H or Y on an option's row) the key or button pressed is the answer, any
            // but those that play the game or this program's own; in the game (not online: the match decides its options)
            // a hotkey steps its option, as a change in the menu does (the Shader, the Screen follow at this frame's end)
            if (menu.IsOpen() && menu.Listening() >= 0) {
                bool changed = false;
                const bool answered = recomp::sdl::HotkeyListen(e, menu, hotkeys, hotkeyIds, hotkeyTaken, changed);
                if (changed && !settingsPath.empty()) {
                    recomp::Ini ini(settingsPath);
                    ini.load();
                    ini.set("menu", "hotkeys", hotkeys.Save());
                    ini.save();
                }
                if (answered) {
                    continue;
                }
            } else if (kHotkeys && !menu.IsOpen() && !net && hotkeys.Any() && !hotkeys.Find(recomp::sdl::HotkeyOf(e)).empty()) {
                if (!menuConfigured) {
                    ownMenuRow();
                    shaderSettingsRows();
                    menu.Configure(menuConfig); // (the menu's options, for Step, before it is first opened)
                    menuConfigured = true;
                }
                std::string said = recomp::sdl::HotkeyPress(e, menu, hotkeys, hotkeyIds);
                if (!said.empty()) {
                    for (char &c : said) {
                        c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
                    }
                    fprintf(stderr, "hotkey: %s\n", said.c_str());
                    say(said);
                    continue;
                }
            }
            recomp::Menu::Chosen clicked;
            if (e.type == SDL_EVENT_QUIT) {
                running = false;
            } else if (menu.IsOpen() && recomp::sdl::MouseEvent(e, window, menuPlace(), menu, clicked)) {
                handleChosen(clicked); // (the mouse over the menu: the menu's picture shown into place())
            } else if (matches.playing && !menu.IsOpen() && matchMouse(e)) {
                // (the mouse on a match replay's bar)
            } else if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat && recomp::sdl::MenuKey(e.key.scancode, tabFree)) {
                toggleMenu();
            } else if (e.type == SDL_EVENT_KEY_DOWN && menu.IsOpen()) {
                // (the menu's buttons are asked as held, below)
            } else if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat &&
                       (e.key.scancode == SDL_SCANCODE_F11 || (e.key.scancode == SDL_SCANCODE_RETURN && (e.key.mod & SDL_KMOD_ALT)))) {
                if (shading) {
                    shading->Wait();
                }
                goFullScreen(window, !isFullScreen(window));
            } else if (e.type == SDL_EVENT_KEY_DOWN && keyBound(e.key.scancode)) {
                // (a key the player has given to the game does only that)
            } else if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat && e.key.scancode == SDL_SCANCODE_P) {
                stop(!paused);
            } else if (e.type == SDL_EVENT_KEY_DOWN && e.key.scancode == SDL_SCANCODE_O) {
                if (paused) {
                    steps++; // (held: frame after frame)
                } else {
                    stop(true);
                }
            } else if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat && e.key.scancode == SDL_SCANCODE_F5) {
                stateKey(recomp::kStateSave);
            } else if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat && e.key.scancode == SDL_SCANCODE_F9) {
                stateKey(recomp::kStateLoad);
            } else if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat && e.key.scancode == SDL_SCANCODE_F8) {
                replayAsk(e.key.mod & SDL_KMOD_SHIFT ? 2 : 1); // (F8: Record replay or its end; Shift+F8: Play replay)
            } else if (e.type == SDL_EVENT_KEY_DOWN && (e.key.scancode == SDL_SCANCODE_F6 || e.key.scancode == SDL_SCANCODE_F7)) {
                stateKey(e.key.scancode == SDL_SCANCODE_F7 ? recomp::kStateSlotNext : recomp::kStateSlotPrev);
            } else if (e.type == SDL_EVENT_KEY_DOWN && (e.key.scancode == SDL_SCANCODE_MINUS || e.key.scancode == SDL_SCANCODE_EQUALS)) {
                // (slower, faster: the menu's Speed row's speeds)
                const int now = menu.Speed() < 0 ? recomp::layout::kFull : menu.Speed();
                menu.SetSpeed(std::clamp(now + (e.key.scancode == SDL_SCANCODE_EQUALS ? 1 : -1), 0, recomp::layout::kSpeedCount - 1));
                speed = menu.Speed() < 0 ? recomp::layout::kFull : menu.Speed();
                say(std::string("SPEED ") + recomp::layout::SpeedOf(speed).name);
            } else if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat && e.key.scancode == SDL_SCANCODE_F12) {
                if ((e.key.mod & SDL_KMOD_ALT) && (e.key.mod & SDL_KMOD_SHIFT)) {
                    saveInstant(); // (Alt+Shift+F12: the Video page's Save replay)
                } else if (e.key.mod & SDL_KMOD_ALT) {
                    recordVideo(); // (Alt+F12: Record video, or its end)
                } else if (e.key.mod & SDL_KMOD_SHIFT) {
                    saveScene(); // (Shift+F12: the scene export's Save scene)
                } else if (e.key.mod & SDL_KMOD_CTRL) {
                    sceneClip(); // (Ctrl+F12: Record clip, or its end)
                } else {
                    screenshot();
                }
            } else if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
                if (recomp::sdl::MenuButton(static_cast<SDL_GamepadButton>(e.gbutton.button))) {
                    toggleMenu();
                }
            } else if (e.type == SDL_EVENT_GAMEPAD_ADDED) {
                seatPad(e.gdevice.which);
            } else if (e.type == SDL_EVENT_JOYSTICK_ADDED) {
                // (one SDL has no mapping for, given a generic one: a gamepad from now on, SDL may not say so itself)
                if (recomp::MapUnknownJoystick(e.jdevice.which) || SDL_IsGamepad(e.jdevice.which)) {
                    seatPad(e.jdevice.which);
                }
            } else if (e.type == SDL_EVENT_GAMEPAD_REMOVED) {
                for (auto &p : seats) {
                    if (p && SDL_GetGamepadID(p) == e.gdevice.which) {
                        SDL_CloseGamepad(p);
                        p = nullptr;
                    }
                }
                seated();
            }
            if (((e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat) || e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) && !menu.IsOpen() && !lag.pressedAt &&
                lagOn()) {
                lag.pressedAt = e.common.timestamp; // (the input lag readout: the port's part)
            }
        }
        // (the menu's taps, taken with the fingers: menuFinger)
        for (const recomp::Menu::Chosen &chosen : menuTaps) {
            handleChosen(chosen);
        }
        menuTaps.clear();
        // (what the game's buttons are before the menu's are asked: a press that closes it is not among the last frame's)
        const uint32_t heldBefore[2] = {menu.IsOpen() ? controls.HostBits(0) : 0u, menu.IsOpen() ? controls.HostBits(1) : 0u};
        // The menu's buttons (not in an online match's screens, which have the events above): Start and Select together
        // open it and close it; in it, what is newly pressed, and the arrows again and again while held
        if (!net) {
            // (the touch controls' Menu opens it, and closes it)
            if (buttonSetup.IsOpen() || view3d.IsOpen() || viewWasOpen) {
                menuRepeat.Step(menuHeld()); // (the panel has its own buttons: the menu's are not asked, nor its chord)
            } else if (touch.TakeMenuPress()) {
                toggleMenu();
            } else if (chord.Step(controls.pads, 2)) {
                toggleMenu();
            } else if (menu.IsOpen() && !chord.held) {
                if (const unsigned pressed = menuRepeat.Step(menuHeld())) {
                    handleChosen(menu.Buttons(pressed));
                }
            }
        } else if (netOn) {
            // (in a match, the match's own menu: Start and Select together open it as Esc does, and close it (a gamepad whose
            // Guide Steam has, with no other menu button, can still reach it); in it what is newly pressed, as the menu's)
            if (buttonSetup.IsOpen()) {
                menuRepeat.Step(menuHeld()); // (the panel has its own buttons: the menu's are not asked, nor its chord)
            } else if (!netScreen.Typing() && chord.Step(controls.pads, 2)) {
                if (netScreen.MenuOpen()) {
                    netScreen.menu.Close();
                } else {
                    netScreen.AskMenu(*net, tick);
                }
            }
            for (const MenuTest &test : netMenuTests) {
                if (test.frame != frameCount) {
                    continue;
                }
                openNetMenu();
                for (char k : test.keys) {
                    if (k == 'x') {
                        netScreen.menu.Close(); // (x: closed, as Esc does)
                        break;
                    }
                    const unsigned b = k == 'u' ? recomp::kMenuUp : k == 'd' ? recomp::kMenuDown : k == 'l' ? recomp::kMenuLeft
                                     : k == 'r' ? recomp::kMenuRight : k == 'n' ? recomp::kMenuTabNext : k == 'p' ? recomp::kMenuTabPrev
                                     : k == 'c' ? recomp::kMenuConfirm : recomp::kMenuBack;
                    netScreen.Chose(netScreen.menu.Buttons(b), *net);
                    if (!netScreen.MenuOpen()) {
                        break;
                    }
                }
            }
            if (netScreen.menuWanted) {
                netScreen.menuWanted = false;
                openNetMenu();
                menuRepeat.Step(menuHeld()); // (what opened it is not also a press in it)
            } else if (netScreen.MenuOpen() && !chord.held && !buttonSetup.IsOpen()) {
                if (const unsigned pressed = menuRepeat.Step(menuHeld())) {
                    netScreen.Chose(netScreen.menu.Buttons(pressed), *net);
                }
            }
            if (netScreen.setupAsked) {
                netScreen.setupAsked = false;
                buttonSetupAsked = true;
            }
            if (netScreen.resetAsked) {
                netScreen.resetAsked = false;
                net->AskReset();
            }
            if (netScreen.trainingAsked) {
                netScreen.trainingAsked = false;
                net->AskReset(port::Netplay::kResetTraining); // (Start, or Start again: a session from its beginning for both)
            }
            if (netScreen.versusAsked) {
                netScreen.versusAsked = false;
                net->AskReset(port::Netplay::kResetVersus);
            }
            if (netScreen.leaveAsked) {
                netScreen.leaveAsked = false;
                if (hostedFromMenu) {
                    backToSolo(false); // (a match hosted from the menu: the player's game goes on alone)
                } else {
                    running = false;
                }
            }
        }
        followShader();
        if (!shaderProblem.empty()) {
            // (a preset that couldn't be drawn: why, over the picture for ten seconds, and in the menu if it is open)
            say(shaderProblem);
            noteFrames = 600;
            if (menu.IsOpen()) {
                menu.Note(shaderProblem);
            }
            shaderProblem.clear();
        }
        followShape();
#ifndef __ANDROID__
        // (the Arcade monitor page's screen or resolution, or the Display page's Full screen as, changed: the menu can put
        // the first back to off; the window to that screen, full screen in that mode: ArcadeScreen::Follow's work, with the
        // borderless window too)
        {
            static recomp::sdl::ArcadeChoices shown = arcadeChoices();
            static bool shownBorderless = borderlessChosen();
            const recomp::sdl::ArcadeChoices now = arcadeChoices();
            if (now.screen != shown.screen || now.mode != shown.mode || now.switchres != shown.switchres || now.monitor != shown.monitor ||
                borderlessChosen() != shownBorderless) {
                const bool full = isFullScreen(window);
                goFullScreen(window, false);
                if (now.screen != shown.screen) {
                    recomp::sdl::CentreOnScreen(window, now.screen);
                }
                arcade.SetFullscreen(window, now, false); // (the mode kept for full screen; a mode Switchres made taken back)
                goFullScreen(window, full);
                SDL_SyncWindow(window);
                shown = now;
                shownBorderless = borderlessChosen();
            }
        }
#endif
        if (!running) {
            break;
        }
        if (rendererAt < features.size() && features[rendererAt] != rendererNoted) {
            rendererNoted = features[rendererAt];
            if (rendererNoted != rendererAtStart) {
                say("RENDERER: WHEN THE GAME STARTS AGAIN"); // (the menu's change, used at the next start)
            }
        }
        // (not while a replay plays or is recorded on from: the features are the replay's then, and its state has its board)
        const bool ownBoard = !net && replayRun.own.empty();
        if (ownBoard && systemModeAt < features.size() && features[systemModeAt] != systemModeNoted) {
            systemModeNoted = features[systemModeAt];
            if (systemModeNoted == 1) {
                if (board->HasAesBios()) {
                    resetBoard();
                    say("AES (HOME CONSOLE) MODE");
                } else {
                    say("NO AES BIOS IN NEOGEO.ZIP");
                }
            } else if (board->aes) {
                resetBoard();
                say("MVS (ARCADE) MODE");
            }
        }
        if (ownBoard && regionChosen() != regionNoted) {
            regionNoted = regionChosen();
            resetBoard();
            say(regionNoted == Board::Region::Japan    ? "REGION: JAPAN"
                : regionNoted == Board::Region::Usa    ? "REGION: USA"
                : regionNoted == Board::Region::Europe ? "REGION: EUROPE"
                                                       : "REGION: AS THE BIOS HAS IT");
        }
        if (beginNowAt && frameCount == beginNowAt) {
            beginNowAt = 0;
            beginWanted = true;
        }
        if (commandAt && frameCount == commandAt && ThisGame().command) {
            commandAt = 0;
            gameCommandWanted = commandAtWhich;
        }
        if (replayRun.playing && !netOn && (beginWanted || gameCommandWanted >= 0 || resetWanted)) {
            replayStop(false); // (the new board is made from the player's, with their EEPROM, flash and features, not the replay's)
        }
        if (beginWanted && !netOn) {
            if (ThisGame().command) {
                ThisGame().command(-1); // (the game itself at the stage: no mode)
            }
            ThisGame().beginNow(); // (the board made anew is run on unseen to the stage: Game::unseen)
            resetWanted = true;
        }
        beginWanted = false;
        // (a choice the game's tools changed themselves: the model viewer's animation, stepped through with the stick)
        for (auto [at, value] = std::pair<size_t, int>{0, 0}; TakeFeatureValue(at, value);) {
            if (at < features.size()) {
                features[at] = value;
            }
        }
        if (gameCommandWanted >= 0 && !netOn && ThisGame().commandNow && ThisGame().commandNow(*board, gameCommandWanted)) {
            if (const std::string folder = ThisGame().commandFolder ? ThisGame().commandFolder(gameCommandWanted) : ""; !folder.empty()) {
                showFolder(folder);
            }
            gameCommandWanted = -1;
        }
        if (gameCommandWanted >= 0 && !netOn) {
            ThisGame().command(gameCommandWanted); // (an alternative mode begun: the board made anew is run to it)
            commandOnMvs = ThisGame().commandOnMvs && ThisGame().commandOnMvs(gameCommandWanted);
            if (ThisGame().commandValues) {
                // (the features the mode switches on, kept as the player's)
                for (const auto &[name, value] : ThisGame().commandValues(gameCommandWanted)) {
                    if (const size_t at = FeatureIndex(name); at < features.size() && features[at] != value) {
                        features[at] = value;
                        if (!settingsPath.empty()) {
                            recomp::Ini ini(settingsPath);
                            ini.load();
                            recomp::SetFeature(ini, AllFeatures(), at, value);
                            ini.save();
                        }
                    }
                }
            }
            resetWanted = true;
        }
        gameCommandWanted = -1;
        if (replayWanted == 3 && netOn) {
            replayWanted = 0; // (Record from power-on: not online)
        }
        resetWanted = resetWanted || replayWanted == 3;
        if (resetWanted) {
            resetWanted = false;
            controls.testFrames = 0; // (a press still under way is not the new board's)
            resetBoard(commandOnMvs);
            commandOnMvs = false;
        }
        if (exportAt && frameCount == exportAt && hasPictures) {
            wantExport();
        }
        tick++;
        // Hosting from the menu: the row chosen (or --net-menu-host's frame), and the wait for a player kept going while
        // the game is played (when one comes, netGame.coming makes the wait the match's: `net`)
        if (hostWanted || (netMenuHostAt && frameCount == netMenuHostAt && !net && !waitingHost)) {
            hostWanted = false;
            hostFromMenu();
        }
        if (waitingHost) {
            std::string why;
            port::Netplay *host = waitingHost.get();
            if (host->Waiting(netGame, why) < 0 && waitingHost.get() == host) {
                fprintf(stderr, "online: stopped hosting: %s\n", why.c_str());
                hostNote = "STOPPED HOSTING: " + why;
                hostNoteUntil = tick + 300;
                stopHosting();
            }
        }
        if (net && !netOn && hostedFromMenu && !net->Found() && netEnded.empty()) {
            // (the one who came went quiet before the match began: the player's own game again, still hosted)
            fprintf(stderr, "online: the other player went quiet before the match began; still hosting\n");
            waitingHost = std::move(net);
            scoresOff = false; // (no match was played: the board is the player's, made anew)
            hostedFromMenu = false;
            if (!ownFeatures.empty()) {
                features = ownFeatures;
                ownFeatures.clear();
            }
            setHostRow(true);
        }
        if (net && !netOn) {
            // (the wait for the other player; the match begins when Waiting says so)
            std::string why;
            const int state = netEnded.empty() ? net->Waiting(netGame, why) : 0;
            if (state == 0 && net->Hosting() && !net->Crossed().empty() && !net->Found()) {
                // (the invited player had invited this one to the same game at about the same moment: their match joined,
                // this one let go, so that the two don't both wait for the other)
                port::Netplay::Settings joining = online.net;
                joining.hosting = false;
                joining.address = net->Crossed();
                joining.invite.clear();
                joining.from.clear();
                joining.inviteName.clear();
                joining.set.clear();
                joining.listed = false;
                joining.spectators = false;
                joining.renewCode.clear();
                joining.renewSecret.clear();
                online.net = joining;
                net.reset(); // (the socket closed, and the service's question about the code no longer asked)
                netBegin(online.net);
                continue;
            }
            if (state < 0 && hostedFromMenu) {
                fprintf(stderr, "online: %s\n", why.c_str());
                hostNote = "STOPPED HOSTING: " + why;
                hostNoteUntil = tick + 300;
                backToSolo(false);
                continue;
            } else if (state < 0) {
                netEnded = why;
                fprintf(stderr, "online: %s\n", why.c_str());
            } else if (state > 0) {
                netOn = true;
                netResetsSeen = 0;
                netScreen.NewMatch(tick);
                netGuest = !net->Hosting();
                if (net->Watching()) {
                    localIn = true; // (a viewer has the host's game as it is: no boot to run, and no one to start)
                } else {
                    bootUnseen(net.get()); // (straight to the title, as the host has it: both sides alike)
                    localIn = false;
                }
                frameCount = 0;
                // (this player wanted a side and hasn't it: the other wanted it too, and the host picked at random)
                if (const int wanted = net->SideWanted(); wanted && !net->Watching() && net->SidesTied() && net->Local() != wanted - 1) {
                    netScreen.Told(recomp::i18n::Tr(wanted == 1 ? "Both players wanted player 1, so the sides were picked at random: you're player 2."
                                                                : "Both players wanted player 2, so the sides were picked at random: you're player 1."),
                                   tick);
                }
                fprintf(stderr, "online: player 1 %s, player 2 %s\n", net->Name(0).empty() ? "(no name)" : net->Name(0).c_str(),
                        net->Name(1).empty() ? "(no name)" : net->Name(1).c_str());
            }
            if (!netOn) {
                if (stopAfter && !netEnded.empty()) {
                    running = false;
                }
                netWaitScreen();
                SDL_Delay(16);
                next = std::chrono::steady_clock::now();
                continue;
            }
            next = std::chrono::steady_clock::now();
        }
        if (netOn) {
            netScreen.Hear(*net, tick);
            if (!online.say.empty() && frameCount == online.sayAt) {
                netScreen.Said(*net, online.say, tick);
            }
            if (online.rematch && net->Set().Winner() >= 0) {
                netScreen.rematch = true; // (--net-rematch: the tests' rematch, asked at once)
            }
            for (const uint64_t at : online.training) {
                if (frameCount == at && net->Hosting()) {
                    net->AskReset(net->Training() ? port::Netplay::kResetVersus : port::Netplay::kResetTraining); // (--net-training)
                }
            }
            if (!net->Ready()) {
                if (!net->ended.empty()) {
                    // (the match is over: a host waits for the other player again with the same code, and a joiner whose
                    // connection dropped goes back to the host; the two then begin again from the board's reset)
                    fprintf(stderr, "online: %s\n", net->ended.c_str());
                    net->Report(true);
                    if (hostedFromMenu) {
                        // (a match hosted from the menu: the player's game goes on alone, still hosted if the other
                        // player left or dropped)
                        hostNote = net->ended;
                        hostNoteUntil = tick + 300;
                        backToSolo(net->left || net->lost);
                        continue;
                    }
                    const bool again = !stopAfter && !net->Watching() && (net->Hosting() ? net->left || net->lost : net->lost);
                    if (again) {
                        port::Netplay::Settings settings = online.net;
                        if (net->Hosting() && !net->code.empty()) {
                            settings.renewCode = net->code.substr(0, 3) + net->code.substr(4);
                            settings.renewSecret = net->Secret();
                        }
                        net.reset(); // (the socket closed: the port is free again)
                        if (settings.hosting) {
                            resetBoard(true);
                        }
                        netBegin(settings);
                    } else {
                        netEnded = net->ended;
                        netOn = false;
                    }
                    continue;
                }
                // (waiting a tick: the other side's controls are too far behind, or this side is ahead of it in time)
                next += frameTime;
                std::this_thread::sleep_until(next);
                continue;
            }
        }
        // The CRT picture asked for in the menu: the menu closed, the grid in place of the game (which doesn't run)
        if (crtPictureAsked) {
            crtPictureAsked = false;
            if (menu.IsOpen()) {
                menu.Close();
            }
            if (net) {
                say("NOT IN AN ONLINE MATCH"); // (the game goes on under the menu there: no grid in its place)
            } else {
                crtPicture.Start(arcade.Geometry());
            }
        }
        // Set up buttons asked for in the menu, or in an online match's own: over it, the menu open beneath (the game stands still)
        if (buttonSetupAsked) {
            buttonSetupAsked = false;
            if (net ? netScreen.MenuOpen() : menu.IsOpen()) {
                startButtonSetup();
            }
        }
        if (buttonSetup.IsOpen() && !(net ? netScreen.MenuOpen() : menu.IsOpen())) {
            buttonSetup = recomp::sdl::ButtonSetup(); // (the menu gone from under it: a match begun, say)
        }
        // Quit to launcher, a key or button of the Controllers page's (nothing until chosen): quits as the menu's Quit game does
        {
            int keyCount = 0;
            const bool *quitKeys = SDL_GetKeyboardState(&keyCount);
            if (quitPress.Step(!netScreen.Typing() && !buttonSetup.IsOpen() &&
                               recomp::QuitHeld(bindings, table.table, quitKeys, keyCount, controls.pads))) {
                keepPicture();
                running = false;
            }
            // (Save state, Load state, the slot before and after: alone, not online nor with the menu open)
            const unsigned statePress = statePresses.Step(bindings, table.table, quitKeys, keyCount, controls.pads);
            if (statePress && !net && !menu.IsOpen()) {
                stateKey(statePress);
            }
        }
        if (crtPicture.IsOpen()) {
            recomp::sdl::CrtGeometry due;
            if (crtPicture.Due(SDL_GetTicksNS(), due)) {
                arcade.SetGeometry(due);
            }
            crtGrid.assign(static_cast<size_t>(Hw::kWidth) * Hw::kHeight, 0);
            crtPicture.Draw(crtGrid.data(), Hw::kWidth, Hw::kHeight);
            show(crtGrid, Hw::kWidth, Hw::kHeight);
            SDL_Delay(8);
            next = std::chrono::steady_clock::now();
            arcade.Menu();
            continue;
        }
        if (view3d.IsOpen() && (!menu.IsOpen() || net)) {
            view3d.Close(); // (the menu closed under it: its key, say)
        }
        if (menu.IsOpen()) {
            controls.menuHeld[0] = heldBefore[0];
            controls.menuHeld[1] = heldBefore[1];
            menuWasOpen = true;
            rewindResumeAt = 0; // (the menu's own countdown, if it has one, is the only one after it)
            if (view3d.IsOpen()) { // (View in 3D, in the menu's place while it is open)
                view3d.Step();
                if (!show3d()) {
                    fprintf(stderr, "View in 3D: %s\n", view3d.Error().c_str());
                    view3d.Close();
                    menu.Note("This graphics driver can't draw it.");
                }
                SDL_Delay(4);
                next = std::chrono::steady_clock::now();
                arcade.Menu();
                pauseShown = !paused;
                continue;
            }
            if (buttonSetup.IsOpen()) {
                drawSetup();
            } else {
                drawMenu();
            }
            // (the gadgets beside the picture: port/gadgets.h)
            if (AnyGadget(features)) {
                int ow = 0, oh = 0;
                SDL_GetWindowSizeInPixels(window, &ow, &oh);
                if (gadgets.Frame(ThisGame(), *board, board->inputs[0], static_cast<int>((60 - lateFrames) * 100 / 60), place(), ow, oh, features,
                                  overlayOpacity(), false)) {
                    layerStale = true;
                }
            } else if (gadgets.Off()) {
                layerStale = true;
            }
            followSideArt(); // (Side art and its rows changed in the menu: seen at once, beside it)
            show(shown, frozenW, frozenH);
            SDL_Delay(16);
            next = std::chrono::steady_clock::now();
            arcade.Menu(); // (the menu's time is not the game's: the rates measured, and the frame delay, start again)
            pauseShown = !paused; // (stopped, the picture comes back from under the menu)
            continue;
        }
        if (menuWasOpen) {
            menuWasOpen = false;
            controls.MenuClosed();
            const int seconds = resumeCountdownAt < features.size() ? features[resumeCountdownAt] : 0;
            resumeAt = seconds > 0 ? SDL_GetTicksNS() + static_cast<uint64_t>(seconds) * 1000000000ull : 0;
        }
        controls.FollowHeldOver();
        if (netOn || paused || board->frame == 0) {
            resumeAt = 0; // (nothing to be ready for: a match, which waits for nobody, a game stopped, a board just made anew)
        }
        if (resumeAt) {
            const uint64_t now = SDL_GetTicksNS();
            if (now < resumeAt) {
                drawCountdown((resumeAt - now + 999999999ull) / 1000000000ull); // (the seconds still to wait)
                continue;
            }
            resumeAt = 0;
        }
        if (rewindResumeAt) {
            if (netOn || paused || board->frame == 0 || replayRun.playing || matches.playing) {
                rewindResumeAt = 0; // (nothing to be ready for: a match, a replay, a game stopped, a board just made anew)
            } else {
                // (any of the training tools' buttons pressed in it, rewind again above all, ends it: the press is the
                // game's to answer, and rewind let go of again starts a new one)
                SDL_PumpEvents();
                const bool *keys = SDL_GetKeyboardState(nullptr);
                const uint32_t pressed = controls.scripted[0] | controls.scripted[1] |
                                         (port::BoundBits(table, bindings, 0, keys, controls.pads[0]) & ~controls.heldOver[0]) |
                                         (port::BoundBits(table, bindings, 1, keys, controls.pads[1]) & ~controls.heldOver[1]);
                if (pressed & (port::kRewindBit | port::kPointBackBit | port::kPointSetBit | port::kFastBit | port::kReplayBit)) {
                    rewindResumeAt = 0;
                }
            }
        }
        if (rewindResumeAt) {
            const uint64_t now = SDL_GetTicksNS();
            if (now < rewindResumeAt) {
                drawCountdown((rewindResumeAt - now + 999999999ull) / 1000000000ull);
                continue;
            }
            rewindResumeAt = 0;
        }
        if (stepTestAt && frameCount == stepTestAt && !paused) {
            fprintf(stderr, "step test: stopped at frame %llu, %llu frames on one at a time\n", static_cast<unsigned long long>(frameCount),
                    static_cast<unsigned long long>(stepTestLeft));
            stop(true);
        }
        if (paused) {
            // (--step-test: a frame on at a time, then on as before)
            if (stepTestAt && !steps) {
                if (stepTestLeft) {
                    stepTestLeft--;
                    steps = 1;
                } else {
                    fprintf(stderr, "step test: on again at frame %llu\n", static_cast<unsigned long long>(frameCount));
                    stop(false);
                    stepTestAt = 0;
                }
            }
            // (fast forward's controls go on by a frame while stopped: held, frame after frame after a moment)
            SDL_PumpEvents();
            const bool *keys = SDL_GetKeyboardState(nullptr);
            const bool stepping = ((port::BoundBits(table, bindings, 0, keys, controls.pads[0]) |
                                    port::BoundBits(table, bindings, 1, keys, controls.pads[1])) & port::kFastBit) != 0;
            stepHeld = stepping ? stepHeld + 1 : 0;
            if (stepHeld == 1 || (stepHeld > 24 && stepHeld % 4 == 0)) {
                steps++;
            }
        }
        if (paused && !steps && (!stopAfter || stepTestAt)) {
            if (!pauseShown) {
                // (the frame shown again, with its number: the game's own frame, as run-ahead's are not shown stopped)
                pauseShown = true;
                int w = 0, h = 0;
                canvasSize(w, h);
                hud.Begin(w, h, menuTurnNow(), compactMenu());
                hud.Opacity(overlayOpacity());
                hud.Note(("STOPPED  FRAME " + std::to_string(frameCount)).c_str());
                hud.Changed();
                hw.SetOverlay(hud);
                if (shading) {
                    shading->SetOverlay(hud.pixels.data(), hud.width, hud.height);
                }
                turnPicture(!useGpu && !shading);
                presentPicture();
            }
            SDL_Delay(16);
            next = std::chrono::steady_clock::now();
            arcade.Menu(); // (stopped: as the menu's time)
            continue;
        }
        steps -= steps > 0;

        if (!drags.empty()) {
            int ow = 0, oh = 0;
            SDL_GetWindowSizeInPixels(window, &ow, &oh);
            for (const Drag &d : drags) {
                const uint64_t end = d.from + d.count + d.hold;
                if (frameCount >= d.from && frameCount <= end) {
                    const float t = std::min(1.0f, static_cast<float>(frameCount - d.from) / static_cast<float>(d.count));
                    const float x = (d.x0 + (d.x1 - d.x0) * t) * ow, y = (d.y0 + (d.y1 - d.y0) * t) * oh;
                    touch.Scripted(frameCount == d.from ? SDL_EVENT_FINGER_DOWN : frameCount == end ? SDL_EVENT_FINGER_UP : SDL_EVENT_FINGER_MOTION, x,
                                   y);
                }
            }
            if (const std::string steering = touch.Steering(); !steering.empty()) {
                printf("drag %llu: %s\n", static_cast<unsigned long long>(frameCount), steering.c_str());
            }
        }
        controls.scripted[0] = controls.scripted[1] = controls.scriptedSystem = 0;
        for (const Held &h : held) {
            if (frameCount >= h.from && frameCount < h.from + h.count) {
                (h.player < 0 ? controls.scriptedSystem : controls.scripted[h.player]) |= h.bits;
            }
        }
        // The training tools' buttons (either player's), each only with its feature on
        // (a training session's Start over is the practice point's Back key, its point kept by the session)
        const bool pointOn = features[FeatureIndex(ToolkitFeature::PracticePoint)] != 0 ||
                             (!netOn && ThisGame().pointKeys && ThisGame().pointKeys(*board, features));
        const bool rewindOn = features[FeatureIndex(ToolkitFeature::Rewind)] != 0;
        const bool fastOn = features[FeatureIndex(ToolkitFeature::FastForward)] != 0;
        uint32_t tools = controls.scripted[0] | controls.scripted[1];
        if (pointOn || rewindOn || fastOn) {
            SDL_PumpEvents();
            const bool *keys = SDL_GetKeyboardState(nullptr);
            tools |= (port::BoundBits(table, bindings, 0, keys, controls.pads[0]) & ~controls.heldOver[0]) |
                     (port::BoundBits(table, bindings, 1, keys, controls.pads[1]) & ~controls.heldOver[1]);
        }
        const uint32_t toolsAll = tools;
        tools &= (pointOn ? port::kPointBackBit | port::kPointSetBit : 0) | (rewindOn ? port::kRewindBit : 0) | (fastOn ? port::kFastBit : 0);
        tools |= pointOn ? toolsAll & port::kReplayBit : 0;
        // (a match replay being watched has its own use of the tools' keys: the practice point's Back key begins the side
        // taken over again, and the rest do nothing)
        bool matchRetry = false;
        if (matches.playing) {
            SDL_PumpEvents();
            const bool *keys = SDL_GetKeyboardState(nullptr);
            const bool down = ((port::BoundBits(table, bindings, 0, keys, controls.pads[0]) & ~controls.heldOver[0]) |
                               (port::BoundBits(table, bindings, 1, keys, controls.pads[1]) & ~controls.heldOver[1]) | controls.scripted[0] |
                               controls.scripted[1]) & port::kPointBackBit;
            matchRetry = down && !matchRetryHeld;
            matchRetryHeld = down != 0;
            tools = 0;
        } else {
            matchRetryHeld = false;
        }
        // A game being run unseen to where a mode begins (the game says so, and with what controls): the loading
        // screen in its place, no sound, as fast as the machine goes
        const int slowedBy = !netOn && ThisGame().slowedBy ? std::max(1, ThisGame().slowedBy(*board, features)) : 1;
        const int unseenBits = ThisGame().unseen ? ThisGame().unseen(*board, features) : -1;
        const bool unseen = unseenBits >= 0;
        if (unseen) {
            unseenControls = {{static_cast<uint32_t>(unseenBits) & 0xFFFFu, 0,
                                (unseenBits & kUnseenStart ? kSysStart1 : 0u) | (unseenBits & kUnseenStart2 ? kSysStart2 : 0u) |
                                    (unseenBits & kUnseenCoin ? kSysCoin1 : 0u)}};
            if (unseenFrames++ == 0) {
                clearAudio();
            }
        } else if (unseenFrames) {
            // (there: this is where practice begins)
            unseenFrames = 0;
            // (not where a training session keeps its own, at each round's start: Start training's select screen)
            if (pointOn && !(ThisGame().pointKeys && ThisGame().pointKeys(*board, features))) {
                hw.PointSet();
                attempt.clear();
                say("PRACTICE POINT SET HERE");
            }
            next = std::chrono::steady_clock::now();
        }
        // (straight to the title: until the board's frame there; turned off meanwhile, the picture comes back at once)
        if (booting && (netOn || !skipBoot() || board->frame >= titleFrame())) {
            booting = false;
            next = std::chrono::steady_clock::now();
        }
        const uint32_t bootControls[3] = {controls.scripted[0], controls.scripted[1], controls.scriptedSystem};
        if (paused) {
            tools &= ~port::kFastBit; // (stopped, fast forward's controls go on by a frame: not faster)
        }
        const bool fast = (tools & port::kFastBit) != 0;
        if (fast && !unseen) {
            note = "FAST FORWARD";
            noteFrames = 2;
        }
        const uint32_t toolsPressed = tools & ~toolsBefore;
        toolsBefore = tools;
        if (!rewindOn && !replayRun.playing && timeline.Begun()) {
            timeline.Clear();
        }
        if (!pointOn && point.IsSet()) {
            point.Clear();
            pointByPlayer = false;
        }
        if (toolsPressed & port::kPointSetBit) {
            pointByPlayer = true;
            timed("point set", [&] { hw.PointSet(); });
            attempt.clear();
            replaying = false;
            say("PRACTICE POINT SET");
        }
        if ((toolsPressed & port::kReplayBit) && point.IsSet()) {
            // (the attempt just made, or the one being replayed again)
            if (!replaying) {
                replay.swap(attempt);
            }
            hw.PointBack();
            attempt.clear();
            replayAt = 0;
            replaying = !replay.empty();
            clearAudio();
        }
        if (toolsPressed & port::kPointBackBit) {
            if (point.IsSet()) {
                timed("point back", [&] { hw.PointBack(); });
                clearAudio();
                if (!replaying && !attempt.empty()) {
                    replay.swap(attempt);
                }
                attempt.clear();
                replaying = false;
                say(pointByPlayer ? "BACK TO THE PRACTICE POINT" : "START OVER");
            } else {
                say("NO PRACTICE POINT SET YET");
            }
        }
        // Rewind: while held, a moment further back every other frame (three times the speed of play, backwards)
        const bool rewinding = (tools & port::kRewindBit) != 0;
        if (rewinding) {
            if (rewindHeld++ % 2 == 0) {
                bool went = false;
                timed("step back", [&] { went = hw.TimelineStepBack(); });
                rewoundMoments += went && rewindHeld > 1;
            }
            char words[48];
            snprintf(words, sizeof words, "REWIND  -%.1f s", rewoundMoments * kMomentFrames / 60.0);
            note = words;
            noteFrames = 2;
            clearAudio();
            hw.Sound().clear();
        } else {
            // (let go after it was held: the Countdown after rewind, its choice 0 to 3 for 0, 1, 3 and 5 seconds)
            const size_t countdownAt = FeatureIndex("rewind_countdown");
            const int choice = countdownAt < features.size() ? features[countdownAt] : 0;
            constexpr int kRewindCountdownSeconds[] = {0, 1, 3, 5};
            const int seconds = choice >= 0 && choice < 4 ? kRewindCountdownSeconds[choice] : 0;
            const bool begin = rewindHeld > 0 && seconds > 0 && !netOn && !paused && !replayRun.playing && !matches.playing;
            rewindHeld = rewoundMoments = 0;
            if (begin) {
                rewindResumeAt = SDL_GetTicksNS() + static_cast<uint64_t>(seconds) * 1000000000ull;
                continue; // (the game does not take its next frame: the countdown does, from the next pass)
            }
        }

        if (!rewinding) {
        // (a replay file: a check's, at its frame; online, none)
        if (replayRecordAt && frameCount >= replayRecordAt) {
            replayRecordAt = 0;
            replayWanted = 1;
            replayWantedPath = replayRecordFile;
        }
        if (replayPlayAt && frameCount >= replayPlayAt) {
            replayPlayAt = 0;
            replayWanted = 2;
            replayWantedPath = replayPlayFile;
        }
        if (netOn && (replayWanted || replayRun.recording || replayRun.playing)) {
            replayWanted = 0;
            replayStop(false, false);
        }
        if (replaying && replayAt >= replay.size()) {
            replaying = false;
            say("YOURS FROM HERE");
        }
        // (the input lag readout's look at the game, in play, now and then: also runs when Run-ahead is on so its cap knows the game's lag)
        const bool lagSearchOn = !noAhead() && (lagOn() || features[FeatureIndex(ToolkitFeature::RunAhead)] != 0);
        const size_t oneLessAt = FeatureIndex(ToolkitFeature::OneFrameLess);
        const bool oneFrameLessNow = oneLessAt < features.size() && features[oneLessAt] != 0;
        if (lagSearchOn != lag.wasOn || oneFrameLessNow != lag.wasOneFrameLess) {
            lag = {};
            lag.wasOn = lagSearchOn;
            lag.wasOneFrameLess = oneFrameLessNow;
            hw.LookDrop();
        }
        if (lag.wasOn && !unseen && !booting && !replaying && !replayRun.playing && !fast && !checkVideo) {
            const bool inPlay = !ThisGame().playing || ThisGame().playing(*board);
            if (inPlay && lag.away >= kLagAway) {
                lag.nextAt = std::min(lag.nextAt, frameCount); // (back in play after a while out of it: a look soon)
            }
            lag.away = inPlay ? 0 : lag.away + 1;
            if (lag.look) {
                lagStep();
            } else if (frameCount >= lag.nextAt && inPlay) {
                lag.nextAt = frameCount + (lag.tries < kLagTries || !lagSteady() ? kLagEvery : kLagSteadyEvery);
                lagBegin();
            }
        }
        bool lateFrame = false, matchView = false;
        const bool earlyRun = early.started && earlyMay();
        early.started = false;
        early.pending = false;
        const bool frameTaken = aheadKept.taken && !netOn;
        if (frameTaken) {
            // (the frame ahead, run last time, is this one: its sound now)
            aheadKept.taken = false;
            lateFrame = aheadKept.took.late;
            hw.Sound().insert(hw.Sound().end(), aheadKept.took.sound.begin(), aheadKept.took.sound.end());
        } else if (netOn) {
            early.netRead = netControls();
            net->Frame(netGame, early.netRead, earlyRun); // (online: rollback first if a guess was wrong, then the frame: netGame.step)
            if (earlyRun) {
                early.pending = true;
            }
            if (net->Resets() != netResetsSeen) {
                // (Reset game was done before this frame, on both sides alike: who asked, said where the chat is)
                netResetsSeen = net->Resets();
                const std::string by = net->Name(net->ResetBy());
                const char *what = net->ResetKind() == port::Netplay::kResetTraining ? " started training"
                                   : net->ResetKind() == port::Netplay::kResetVersus ? " went back to versus"
                                                                                     : " reset the game";
                netScreen.Told((by.empty() ? "Player " + std::to_string(net->ResetBy() + 1) : by) + what, tick);
                fprintf(stderr, "online: player %d%s\n", net->ResetBy() + 1, what);
            }
            lateFrame = netLate;
        } else {
        // (a replay file begun, ended or played as asked, with the board as the game's own frame left it; then where
        // one being played is)
        if (replayRun.lost) {
            replayStop(false, false);
        }
        if (replayWanted) {
            const int wanted = replayWanted;
            replayWanted = 0;
            const bool wasRecording = replayRun.recording;
            if (wanted == 1 && replayRun.playing && !replayRun.match) {
                // (recording while one plays: taken over, and recorded on from here, the replay's frames before kept, into
                // the Replay slot's file; its features as they are, the player's own again at its end)
                const uint64_t done = board->frame - replayRun.start;
                replayRun.frames.resize(std::min<uint64_t>(done, replayRun.frames.size()));
                replayRun.parts.resize(std::min<uint64_t>(done, replayRun.parts.size()));
                replayRun.features = features;
                replayRun.playing = false;
                replayRun.home.clear(); // (the game goes on from here; its scores and EEPROM not kept until the recording ends)
                replayRun.recording = true;
                replayRun.endHash = 0;
                replayRun.skipTo = 0;
                replayRun.path = replayWantedPath;
                fprintf(stderr, "replay: taken over at frame %llu, recorded on\n", static_cast<unsigned long long>(board->frame));
                say("YOURS FROM HERE  RECORDING");
            } else {
                replayStop(true);
                if (wanted == 2 && port::IsMatchFile(replayWantedPath)) {
                    std::string why;
                    const bool played = matchPlay(replayWantedPath, why);
                    for (char &c : why) {
                        c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
                    }
                    say(played ? "MATCH REPLAY" : why);
                } else if (wanted == 2) {
                    say(replayPlay(replayWantedPath) ? "REPLAY" : "NO REPLAY IN THAT SLOT (OR ONE FROM ANOTHER VERSION)");
                } else if (wanted == 3) {
                    replayBegin(replayWantedPath); // (the board just made anew: the replay begins at power-on)
                    say("RECORDING FROM POWER-ON");
                } else if (!wasRecording) {
                    replayBegin(replayWantedPath);
                    say("RECORDING A REPLAY");
                }
            }
        }
        // (the menu's rows for kept matches: one to watch, or the one being watched stopped)
        if (matchStopWanted) {
            matchStopWanted = false;
            if (matches.playing) {
                replayStop(true);
                say("BACK TO YOUR GAME");
            }
        }
        if (matchResume && matches.playing) {
            if (matches.anyTaken()) {
                matches.Watch();
            }
            if (matchResume == 2) {
                matches.Seek(0);
                matches.paused = false;
            } else {
                matches.paused = matches.over;
            }
        }
        matchResume = 0;
        if (!matchWantedPath.empty()) {
            const std::string chosen = matchWantedPath;
            matchWantedPath.clear();
            std::string why;
            const bool played = matchPlay(chosen, why);
            for (char &c : why) {
                c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
            }
            say(played ? "MATCH REPLAY" : why);
        }
        if (replayRun.playing && !replayRun.match) {
            // (while one plays the game's controls are not the game's: left and right jump 10 seconds, Start takes over)
            SDL_PumpEvents();
            const bool *keys = SDL_GetKeyboardState(nullptr);
            const uint32_t host = port::BoundBits(table, bindings, 0, keys, controls.pads[0]) | port::BoundBits(table, bindings, 1, keys, controls.pads[1]) |
                                  controls.scripted[0] | controls.scripted[1]; // (a check's --press too, as the tools' buttons)
            const uint32_t pressed = host & ~replayRun.hostBefore;
            replayRun.hostBefore = host;
            const uint64_t jump = static_cast<uint64_t>(10 / std::chrono::duration<double>(Hw::kFrameTime).count());
            const uint64_t end = replayRun.start + replayRun.frames.size();
            if (pressed & port::kStartBit) {
                // (the replay's features kept while the game goes on, the player's own again at a state loaded or a reset;
                // the input display as the player had it)
                replayRun.playing = false;
                replayRun.home.clear(); // (the game goes on from here, as from a state loaded: the player's score table in it)
                replayShown = false;
                scores.Keep(std::move(replayRun.ownTable));
                if (scores.Any()) {
                    scores.PutOver(hw.ScoreRam(scoreBase), scoreBase);
                }
                fprintf(stderr, "replay: taken over at frame %llu\n", static_cast<unsigned long long>(board->frame));
                const size_t inputDisplay = FeatureIndex(ToolkitFeature::InputDisplay);
                if (inputDisplay < features.size() && inputDisplay < replayRun.own.size()) {
                    features[inputDisplay] = replayRun.own[inputDisplay];
                }
                say("YOURS FROM HERE");
            } else if (pressed & 0x08) {
                replayRun.skipTo = std::min(std::max(replayRun.skipTo, board->frame) + jump, end); // (pressed again: 10 s more)
                fprintf(stderr, "replay: on from frame %llu to %llu\n", static_cast<unsigned long long>(board->frame),
                        static_cast<unsigned long long>(replayRun.skipTo));
                say("+10 S");
            } else if (pressed & 0x04) {
                // (back through rewind's moments, kept while one plays; past them, from the replay's start, run on unseen)
                const uint64_t to = board->frame > replayRun.start + jump ? board->frame - jump : replayRun.start;
                while (board->frame > to && hw.TimelineStepBack()) {
                }
                if (board->frame > to) {
                    std::vector<uint8_t> state = replayRun.state;
                    Archive ar(state, false);
                    board->Serialize(ar);
                    hw.AfterLoad();
                    hw.ToolsLost();
                    aheadForget();
                }
                fprintf(stderr, "replay: back to frame %llu (%s), on to %llu\n", static_cast<unsigned long long>(board->frame),
                        board->frame == replayRun.start ? "its start" : "rewind's moments", static_cast<unsigned long long>(to));
                replayRun.skipTo = board->frame < to ? to : 0;
                clearAudio();
                say("-10 S");
            }
        }
        if (replayRun.skipTo && (!replayRun.playing || board->frame >= replayRun.skipTo)) {
            replayRun.skipTo = 0;
        }
        const bool replayFrame = replayRun.playing && board->frame >= replayRun.start && board->frame - replayRun.start < replayRun.frames.size();
        if (replayRun.playing && !replayRun.match && !replayFrame) {
            // (its end, or the game taken back before its start: its last frame's hash says whether it went as recorded)
            const bool atEnd = board->frame == replayRun.start + replayRun.frames.size() && replayRun.endHash != 0;
            const bool exact = atEnd && board->StateHash() == replayRun.endHash;
            fprintf(stderr, "replay: ended at frame %llu%s\n", static_cast<unsigned long long>(board->frame),
                    !atEnd ? "" : exact ? ", exactly as recorded" : ", NOT as recorded");
            say(!atEnd ? "REPLAY ENDED" : exact ? "REPLAY ENDED" : "REPLAY ENDED  (NOT AS RECORDED)");
            replayStop(false);
        }
        if (replayFrame && noteFrames <= 2) {
            const double seconds = std::chrono::duration<double>(Hw::kFrameTime).count();
            const int at = static_cast<int>((board->frame - replayRun.start) * seconds), all = static_cast<int>(replayRun.frames.size() * seconds);
            char words[64];
            if (replayRun.hintFrames < 240) {
                replayRun.hintFrames++; // (its first seconds: the keys it has)
                snprintf(words, sizeof words, "REPLAY  LEFT, RIGHT: 10 S   START: TAKE OVER");
            } else {
                snprintf(words, sizeof words, "REPLAY  %d:%02d / %d:%02d", at / 60, at % 60, all / 60, all % 60);
            }
            note = words;
            noteFrames = 2;
        }
        if (replayRun.recording && noteFrames <= 2) {
            // (while it records, how long so far: after the note that it began, until it ends)
            const int at = static_cast<int>(replayRun.frames.size() * std::chrono::duration<double>(Hw::kFrameTime).count());
            note = "REC  " + std::to_string(at / 60) + ":" + (at % 60 < 10 ? "0" : "") + std::to_string(at % 60);
            noteFrames = 2;
        }
        // A kept match being watched: the viewer runs the frames it asks for (none while it is stopped), from the controls
        // the match kept; else a match being played is kept, frame by frame
        matchView = replayRun.playing && replayRun.match && matches.playing;
        if (matchView) {
            uint32_t pads[2];
            for (int p = 0; p < 2; p++) {
                pads[p] = ((controls.HeldNow(p) & ~controls.heldOver[p]) | controls.scripted[p]) & 0x3FFu;
            }
            matches.barChoice = FeatureIndex("replay_bar") < features.size() ? features[FeatureIndex("replay_bar")] : 0;
            if (matchRetry) {
                matches.Retry(pads);
            }
            matches.Tick(pads, false);
            lateFrame = matchLate;
        } else {
            matchBefore();
            matchBeforeRun();
        }
        if (!matchView) {
        controls.forced = unseen         ? unseenControls.held
                          : replaying    ? replay[replayAt++].held
                          : replayFrame  ? replayRun.frames[board->frame - replayRun.start].held
                          : booting      ? bootControls
                                         : nullptr;
        if (replaying) {
            note = "REPLAY";
            noteFrames = 2;
        }
        if (rollbackTest) {
            // (--rollback-test: the frame run first unseen with the controls changed, as a wrong guess of online play's,
            // and the game put back: what follows must be as if it had never been)
            const uint32_t *before = controls.forced;
            const uint32_t wrong[3] = {board->inputs[0] ^ 0x1D, board->inputs[1] ^ 0x3B, board->system ^ kSysStart2};
            hw.NetKeep(0);
            controls.forced = wrong;
            controls.readThisFrame = false;
            beforeFrame();
            const size_t sound = hw.Sound().size();
            hw.NetFrame();
            hw.Sound().resize(sound);
            hw.NetBack(0);
            hw.NetDrop(0);
            controls.forced = before;
        }
        if (earlyRun) {
            hw.EarlyKeep();
            early.attemptSize = attempt.size();
            early.replaySize = replayRun.frames.size();
            early.instantSize = instant.inputs.size();
            early.pending = true;
        }
        controls.readThisFrame = false;
        beforeFrame();
        const uint64_t boardFrom = SDL_GetTicksNS();
        hw.BeforeFrame();
        board->RunFrame();
        lateFrame = hw.AfterFrame(rewindOn || replayRun.playing);
        boardTime.ns += SDL_GetTicksNS() - boardFrom;
        boardTime.count++;
        } // (not a match replay's frames)
        }
        early.before = early.read;
        early.readPads[0] = board->inputs[0];
        early.readPads[1] = board->inputs[1];
        early.readPads[2] = board->system;
        early.read = port::PackEarlyControls(board->inputs[0], board->inputs[1]);
        // (the game's own speed: whether it had a new picture this frame, over the last second)
        lateFrames -= late[lateAt];
        late[lateAt] = lateFrame;
        lateFrames += late[lateAt];
        lateAt = (lateAt + 1) % 60;
        if (inputs) {
            fprintf(inputs, "%llu %02X %02X %03X\n", static_cast<unsigned long long>(board->frame), board->inputs[0], board->inputs[1], board->system);
        }
        if (states && !netOn) {
            // (the game's frame just run, or the one ahead taken as it: its frame and hash as they were after it)
            const uint64_t f = frameTaken ? aheadKept.took.frame : board->frame, h = frameTaken ? aheadKept.took.hash : board->StateHash();
            fprintf(states, "%llu %016llx\n", static_cast<unsigned long long>(f), static_cast<unsigned long long>(h));
        }
        if (point.IsSet() && attempt.size() < 60 * 60 * 30) {
            attempt.push_back({{board->inputs[0], board->inputs[1], board->system}});
        }
        instantKeep(netOn); // (the Video page's Save replay: the last seconds of play kept)
        if (saveReplayAt && board->frame >= saveReplayAt) {
            saveReplayAt = 0;
            saveInstant();
        }
        if (replayRun.recording && !netOn && !frameTaken) {
            // (taken back by rewind or the practice point: what came after is no longer what led here)
            const uint64_t at = board->frame - replayRun.start - 1;
            if (board->frame <= replayRun.start) {
                replayStop(false); // (taken back before its start: what it had)
            } else {
                replayRun.frames.resize(std::min<uint64_t>(at, replayRun.frames.size()));
                if (at == replayRun.frames.size()) {
                    replayRun.frames.push_back({{board->inputs[0], board->inputs[1], board->system}});
                } else {
                    replayStop(false); // (a frame missed: the replay is what it was before it)
                }
            }
            for (size_t i = 0; replayRun.recording && i < features.size(); i++) {
                if (replayKeeps(i) && features[i] != replayRun.features[i]) {
                    replayStop(true); // (a feature that changes the game changed: the replay up to here)
                }
            }
        }
        if (!matchView) {
            matchAfter(); // (a match being kept: the controls the game was given, and who is ahead)
        }
        if ((replayRun.recording || replayRun.playing) && !replayRun.match && !netOn && !frameTaken && board->frame > replayRun.start &&
            board->frame - replayRun.start <= replayRun.frames.size()) {
            // (the check: a part of RAM hashed for this frame, 0 for any not hashed; playing, each block compared)
            const uint64_t k = board->frame - replayRun.start - 1;
            replayRun.parts.resize(k, 0);
            replayRun.parts.push_back(board->StateHashPart(static_cast<uint32_t>(k % kReplayParts), kReplayParts));
            const uint64_t b = k / kReplayBlock;
            if (replayRun.playing && !replayRun.differs && (k + 1) % kReplayBlock == 0 && b < replayRun.blocks.size() && replayRun.blocks[b]) {
                uint64_t h = 0xCBF29CE484222325ull;
                bool known = true;
                for (uint64_t i = b * kReplayBlock; i <= k; i++) {
                    known = known && replayRun.parts[i];
                    h = (h ^ replayRun.parts[i]) * 0x100000001B3ull;
                }
                if (known && h != replayRun.blocks[b]) {
                    replayRun.differs = true;
                    const int at = static_cast<int>(b * kReplayBlock * std::chrono::duration<double>(Hw::kFrameTime).count());
                    fprintf(stderr, "replay: not as recorded from frame %llu\n", static_cast<unsigned long long>(replayRun.start + b * kReplayBlock));
                    say("NOT AS RECORDED FROM " + std::to_string(at / 60) + ":" + (at % 60 < 10 ? "0" : "") + std::to_string(at % 60));
                }
            }
        }
        hw.CheckFrame(frameCount);
        if (!netOn && !frameTaken && !controls.readThisFrame) {
            controls.Read(); // (a frame in which the game read nothing: the switches still follow the host)
        }
        if (!netOn && !frameTaken && ThisGame().afterFrame) {
            ThisGame().afterFrame(*board, hooked());
        }
        // (a training session's round under way: Start over's point kept there, unless the player has set their own)
        if (!netOn && !frameTaken && ThisGame().keepPoint && ThisGame().keepPoint(*board, features) && !pointByPlayer) {
            hw.PointSet();
            attempt.clear();
            replaying = false;
        }
        } // (not rewinding)
        frameCount++;
        port::TestCrashAt(frameCount); // (only with NEOGECOMP_TEST_CRASH_AT_FRAME set: port/crash_log.h)
        if (frameCount % 300 == 0) {
            saveKept();
            saveFlash(false);
            saveScores();
        }
#ifdef __ANDROID__
        // (a phone's speed, in game.log every ten seconds: the frames the port ran a second, and the longest frame)
        {
            static uint64_t speedFrom = SDL_GetTicksNS(), speedFrames = 0, longest = 0, before = SDL_GetTicksNS();
            const uint64_t now = SDL_GetTicksNS();
            longest = std::max(longest, now - before);
            before = now;
            if (++speedFrames >= 600) {
                printf("speed: %.1f frames a second, longest frame %.1f ms\n", speedFrames * 1e9 / static_cast<double>(now - speedFrom),
                       longest / 1e6);
                speedFrom = now;
                speedFrames = longest = 0;
            }
        }
#endif

        // Run-ahead: the game run on unseen for the picture a few frames from now (the controls as they are), then put
        // back as it was
        if ((unseen || replayRun.skipTo) && !sideArtAt.count(frameCount) && !shots.count(frameCount) && !windowShots.count(frameCount) &&
            !gpuWindowShots.count(frameCount) && !(pictures && (unseen ? unseenFrames : board->frame) % 20 == 1)) {
            // (a side art moment is made even in a frame not shown, and a check's picture of one)
            hw.Sound().clear();
            loading();
            continue; // (not shown; a replay's jump forward likewise)
        }
        if (booting && !pictures && !shots.count(frameCount) && !sideArtAt.count(frameCount) && !windowShots.count(frameCount) && !ramDumps.count(frameCount) &&
            std::none_of(menuTests.begin(), menuTests.end(), [&](const MenuTest &t) { return t.frame == frameCount; }) &&
            std::none_of(setupTests.begin(), setupTests.end(), [&](const SetupTest &t) { return t.frame == frameCount; })) {
            hw.Sound().clear();
            if (stopAfter && frameCount >= stopAfter && !waitingHost) {
                running = false;
            }
            loading(); // (the boot takes a few seconds even so)
            continue; // (straight to the title: the boot not shown; a check's picture of a frame of it still is)
        }
        // (nor stopped, a frame on at a time, slowed or faster, or watching online: there the frame shown is the game's own)
        const bool aheadMay = !(checkVideo || rewinding || unseen || booting || paused || replayRun.skipTo || matches.playing ||
                                speed != recomp::layout::kFull || (netOn && net->Watching()));
        const int ahead = aheadMay ? aheadSet() : 0;
        const bool wantPixels = (!useGpu && !shading) || pictures || shots.count(frameCount) || sideArtAt.count(frameCount) ||
                                (recorder.Recording() && exportVideoFile.empty()); // (Record video: the picture as shown)
        uint32_t aheadHeld[3] = {};
        const bool keepAhead = (ahead == 1 || ahead == 2) && !netOn && controls.Sample(aheadHeld) && aheadKeepable() &&
                               static_cast<int>(aheadKept.frames.size()) <= ahead;
        if (!keepAhead && !aheadKept.frames.empty()) {
            // (run-ahead 2's second frame still ahead, and now not to be kept: the board back to the game's own)
            hw.NetBack(aheadKept.frames.front().place);
            aheadForget();
        }
        bool aheadBegun = false;
        if (keepAhead) {
            // (the frames ahead run as the game's own, each kept before it is run, and the board left at the last:
            // aheadKept. Those still ahead from the last frame are kept as they are: their controls are these)
            while (static_cast<int>(aheadKept.frames.size()) < ahead) {
                aheadRun(aheadHeld);
            }
        } else if (ahead > 0) {
            uint16_t netShown[2] = {};
            if (!netOn || net->ShownFrame(netShown)) {
                hw.BeginAhead();
                aheadBegun = true;
                for (int i = 0; i < ahead; i++) {
                    uint32_t forcedNet[3];
                    const uint32_t *forcedWas = controls.forced;
                    if (netOn) {
                        netForced(netShown, board->frame, forcedNet);
                        controls.forced = forcedNet;
                        controls.readThisFrame = false;
                    }
                    beforeFrame();
                    const uint64_t from = SDL_GetTicksNS();
                    hw.AheadFrame();
                    boardTime.ns += SDL_GetTicksNS() - from;
                    boardTime.count++;
                    if (netOn) {
                        controls.forced = forcedWas;
                    }
                }
            }
        }
        // What is written over the picture (the tools' notes), from the frame shown (with run-ahead, the frame ahead)
        {
            int canvasW = 0, canvasH = 0;
            canvasSize(canvasW, canvasH);
            hud.Begin(canvasW, canvasH, menuTurnNow(), compactMenu());
            hud.Opacity(overlayOpacity());
            if (paused) {
                hud.Note(("STOPPED  FRAME " + std::to_string(frameCount)).c_str()); // (a frame on: which it is)
            } else if (noteFrames > 0) {
                noteFrames--;
                hud.Note(note.c_str());
            }
            if (hooked()[FeatureIndex(ToolkitFeature::InputDisplay)] != 0) {
                hud.Inputs(board->inputs[0]);
            }
            if (matches.playing) {
                // (a match replay's bar: where it is, and its controls; drawn again only when something it says changes)
                hud.Custom(matches.BarKey(), [&](uint32_t *px, int w, int h, float dot) { matches.Bar(px, w, h, dot, compactMenu()); });
            }
            if (const int readout = features[FeatureIndex(ToolkitFeature::SpeedReadout)]) {
                char words[40];
                if (readout == 2) {
                    // (the host's time as the last second's mean, changed once a second as the percentage is read)
                    if (frameCount % 60 == 0 || hostShown == 0) {
                        hostShown = hostTime.RecentMs();
                    }
                    snprintf(words, sizeof words, "%3u%%  HOST %.1f MS", (60 - lateFrames) * 100 / 60, hostShown);
                } else {
                    snprintf(words, sizeof words, "%3u%%", (60 - lateFrames) * 100 / 60);
                }
                hud.Corner(words);
            }
            if (lagOn() && !replaying && !replayRun.playing) {
                hud.Line(lagLine(ahead, features[FeatureIndex(ToolkitFeature::RunAhead)] == neogecomp::kRunAheadAuto).c_str());
            }
            if (fpsAt < features.size() && features[fpsAt]) {
                char words[16];
                snprintf(words, sizeof words, "%.0f FPS", fpsRate);
                hud.Text(0.985f, 0.015f, 1, words);
            }
            if (hitBoxesAt < features.size() && hooked()[hitBoxesAt] != 0 && boxesAllowed() && ThisGame().hitBoxes) {
                MarkHitBoxes(hud, *board, turnNow(), hooked(), wideNow() ? -NeoVideo::kMargin : cropNow());
            }
            // (the scoring readouts: the game's hidden counters, down the left side (1) or the right (2), under the
            // tools' notes and the FPS)
            if (const size_t at = FeatureIndex("readouts"); at < features.size() && features[at]) {
                const bool right = features[at] == 2;
                float y = 0.10f;
                for (const Readout &r : ThisGame().readouts) {
                    if (const std::string value = r.value(*board); !value.empty()) {
                        hud.Text(right ? 0.985f : 0.015f, y, right ? 1 : -1, std::string(r.name) + " " + value, 0xFFFFFFFFu);
                        y += compactMenu() ? 0.06f : 0.045f; // (the large letters' rows: compactMenu)
                    }
                }
            }
            // (an alternative mode's readout, at the top of the picture, clear of the tools' notes)
            if (ThisGame().readout) {
                if (const std::string words = ThisGame().readout(*board); !words.empty()) {
                    hud.Text(0.5f, 0.036f, 0, words, 0xFFFFFFFFu);
                }
            }
            // (the training mode's words: the input history, the combo counter, the dummy's state)
            if (ThisGame().overlay) {
                static std::vector<OverlayText> words;
                words.clear();
                ThisGame().overlay(*board, hooked(), words);
                for (const OverlayText &t : words) {
                    hud.Text(t.x, t.y, t.align, t.words, t.colour);
                }
            }
            // (the model viewer's panel)
            if (ThisGame().panel) {
                if (const model::Panel &panel = ThisGame().panel(); panel.Any()) {
                    const bool crt = compactMenu();
                    hud.Layer("model " + panel.Key(), [&panel, crt](uint32_t *px, int w, int h, float) { panel.Draw(px, w, h, crt); }, true);
                }
            }
            // (the training mode's marks: the frame meter's cells)
            if (ThisGame().marks) {
                static std::vector<OverlayMark> marks;
                marks.clear();
                ThisGame().marks(*board, hooked(), marks);
                for (const OverlayMark &m : marks) {
                    hud.Mark(static_cast<int>(m.x0 * static_cast<float>(hud.width)), static_cast<int>(m.y0 * static_cast<float>(hud.height)),
                             static_cast<int>(m.x1 * static_cast<float>(hud.width)), static_cast<int>(m.y1 * static_cast<float>(hud.height)), m.fill,
                             m.edge);
                }
            }
            // (hosting from the menu, the game the player's own meanwhile: the match's code to give; or why it stopped)
            if (waitingHost) {
                const std::string &code = waitingHost->code;
                hud.Text(0.5f, 0.955f, 0,
                         code.empty() ? "HOSTING  UDP PORT " + std::to_string(hostSettings.port)
                                      : "HOSTING  CODE " + code + (waitingHost->Listed() ? "  IN THE LOBBY" : ""),
                         0xFF78E660u);
            } else if (!netOn && tick < hostNoteUntil) {
                hud.Text(0.5f, 0.955f, 0, hostNote, 0xFF40FFFFu);
            }
            if (netOn) {
                auto on = [&](const char *name) { return FeatureIndex(name) < features.size() && features[FeatureIndex(name)] != 0; };
                netScreen.Match(hud, *net, localIn, on("online_ping"), on("online_delay"), features[FeatureIndex("online_stats")], on("online_hide_names"), on("online_hide_streak"), tick,
                                overlayOpacity(), overlaySize(), static_cast<bool>(ThisGame().inTraining));
            }
            // (the gadgets beside the picture: port/gadgets.h)
            if (AnyGadget(features)) {
                int ow = 0, oh = 0;
                SDL_GetWindowSizeInPixels(window, &ow, &oh);
                if (gadgets.Frame(ThisGame(), *board, board->inputs[0], static_cast<int>((60 - lateFrames) * 100 / 60), place(), ow, oh, features,
                                  overlayOpacity())) {
                    layerStale = true;
                }
            } else if (gadgets.Off()) {
                layerStale = true;
            }
            followSideArt();
            const bool changed = hud.Changed();
            if (changed) {
                hw.SetOverlay(hud);
            }
            if (shading && (changed || overlayStale)) {
                shading->SetOverlay(hud.Any() ? hud.pixels.data() : nullptr, hud.width, hud.height);
                overlayStale = false;
            }
        }

        // (a scene clip's frame, or Play in 3D's: the picture as shown, run-ahead's too, taken apart, and whose each palette
        // is learnt as the game goes on; and what the clip's writers say)
        if (sceneExport.Recording() || view3d.Playing()) {
            if (ThisGame().round && ThisGame().hitBoxes) {
                hw.split.Watch(board->video, ShownHitBoxes(*board));
            }
            if (sceneExport.Recording()) {
                port::Scene scene;
                if (takeShown(scene)) {
                    sceneExport.Frame(std::move(scene));
                } else {
                    sceneExport.Missed();
                }
            }
            if (port::Scene scene; view3d.Playing() && takeShown(scene, true, false)) {
                view3d.SetScene(std::move(scene));
            }
        }
        if (const bool keep = sceneExport.Recording() || view3d.Playing(); board->video.keepShown != keep) {
            // (what they need kept: only while a clip is recorded or the game is played in 3D)
            board->video.keepShown = keep;
            board->video.shown = {};
            if (!keep || !splitLearnt) {
                hw.split = {};
            }
            splitLearnt = false;
        }
        if (std::string said; sceneExport.TakeSaid(said)) {
            say(said);
        }
        if (const auto it = sceneShots.find(frameCount); it != sceneShots.end()) {
            if (it->second) {
                sceneClip();
            } else {
                saveScene();
            }
        }
        turnPicture(wantPixels);
        if (pictures) {
            uint64_t h = 0xCBF29CE484222325ull;
            for (uint32_t p : picture) {
                h = (h ^ p) * 0x100000001B3ull;
            }
            fprintf(pictures, "%llu %016llx\n", static_cast<unsigned long long>(frameCount), static_cast<unsigned long long>(h));
        }
        if (const auto it = windowShots.find(frameCount); it != windowShots.end()) {
            windowShotNow = it->second;
        }
        if (const auto it = gpuWindowShots.find(frameCount); it != gpuWindowShots.end() && useGpu && !shading) {
            hw.gpu.SetWindowShot(it->second);
        }
        if (useGpu && !shading && !windowShotNow.empty() && !(view3d.Playing() && view3d.HasScene())) {
            int shotW = 0, shotH = 0;
            canvasSize(shotW, shotH);
            if (wideNow()) {
                hw.gpu.SetWindowShot(windowShotNow);
            } else {
                hw.WindowShot(windowShotNow, turnNow(), shotW, shotH, cropNow());
            }
            windowShotNow.clear();
        }
        // Paced by the screen (full screen at an arcade monitor's mode, Keep the board's pace off, not online; at the
        // board's speed, not a check's run): the picture waits for the screen's refresh, and the frame delay then holds
        // the next frame, its controls read where the game reads them, as late before its refresh as the work allows
        const bool paced = arcade.Paced(window, arcadeChoices(), net != nullptr) && !fast && speed == recomp::layout::kFull && slowedBy == 1 &&
                           !(stopAfter && !realTime);
        // (or the Display page's VSync, chosen: every picture waits for the screen's refresh, so it never tears)
        setVsync(paced || (vsyncAt < features.size() && features[vsyncAt]));
        arcade.WorkDone();
        const bool frameCounted = !paused && !menu.IsOpen();
        uint64_t frameWorkNs = 0;
        if (frameCounted) {
            const uint64_t workTo = SDL_GetTicksNS();
            frameWorkNs = workTo - workFrom;
            hostTime.Add(frameWorkNs, workTo);
        }
        presentPicture();
        if (paced && shading) {
            shading->Wait(); // (the screen's refresh is what paces the game)
        }
        {
            const uint64_t shownAt = SDL_GetTicksNS();
            const bool atPace = frameCounted && !fast && speed == recomp::layout::kFull && slowedBy == 1 && !unseen &&
                                !(stopAfter && !realTime) && !rewinding && !replayRun.skipTo;
            const double targetMs = std::chrono::duration<double, std::milli>(frameTime).count();
            gadgets.HostFrame(atPace && lastShownAt ? static_cast<double>(shownAt - lastShownAt) / 1e6 : 0.0, targetMs, fpsRate,
                              atPace ? static_cast<double>(frameWorkNs) / 1e6 : 0.0);
            lastShownAt = atPace ? shownAt : 0;
        }
        fpsFrames++;
        if (const uint64_t now = SDL_GetTicksNS(); now - fpsFrom >= 500000000ull) {
            fpsRate = fpsFrames * 1e9 / static_cast<double>(now - fpsFrom);
            fpsFrom = now;
            fpsFrames = 0;
        }
        if (lag.pressedAt && !rewinding) {
            // (the frame that read the press is on its way to the screen)
            const double ms = static_cast<double>(SDL_GetTicksNS() - lag.pressedAt) / 1e6;
            lag.pressedAt = 0;
            if (ms >= 0 && ms < 250) {
                lag.portMs = lag.presses ? lag.portMs * 0.9 + ms * 0.1 : ms;
                lag.presses++;
            }
        }
        if (aheadBegun) {
            hw.EndAhead();
        }
        // (run-ahead's Auto: its level for the frames from the next on, from this frame's time, port/auto_ahead.h. Only
        // here, between frames: the frames still ahead are kept or put back at the next as at a change in the menu)
        if (features[FeatureIndex(ToolkitFeature::RunAhead)] == neogecomp::kRunAheadAuto && !(net && net->Watching())) {
            if (!autoWas) {
                autoAhead.Reset();
                autoWas = true;
            }
            autoAhead.Cap(neogecomp::AutoCap(hideable()));
            const double hostMs = static_cast<double>(frameWorkNs) / 1e6;
            bool changed = false;
            if (aheadCycle > 0) {
                static const int kCycle[] = {0, 2, 1, 0, 1, 2}; // (every change of level: 0-2, 2-1, 1-0, 0-1, 1-2, 2-0)
                changed = autoAhead.Force(kCycle[(frameCount / static_cast<uint64_t>(aheadCycle)) % 6], hostMs);
            } else if (frameCounted && aheadMay && !fast) {
                const double inFrame = static_cast<double>(boardTime.ns - boardNsTop) / 1e6;
                const double each = boardTime.count > boardCountSeen
                                        ? static_cast<double>(boardTime.ns - boardNsSeen) / 1e6 / static_cast<double>(boardTime.count - boardCountSeen)
                                        : -1;
                changed = autoAhead.Frame(hostMs, std::max(0.0, hostMs - inFrame), each);
            }
            if (changed && aheadLog) {
                fprintf(stderr, "run-ahead auto: frame %llu: %s\n", static_cast<unsigned long long>(frameCount), autoAhead.Why());
            }
        } else {
            autoWas = false;
        }
        boardNsSeen = boardTime.ns;
        boardCountSeen = boardTime.count;
        // (a moment of the timeline is kept once the frame is on show, so keeping it never holds the picture up)
        if ((rewindOn || replayRun.playing) && !matches.playing && !rewinding && (!timeline.Begun() || timeline.Frames() >= kMomentFrames)) {
            timed("keep", [&] { hw.TimelineKeep(); });
        }

        if (audio && hw.SampleRate() != audioRate) {
            openAudio();
        }
        // Sound (docs/LAG.md's Sound): the frame's, handed to SDL the moment the frame is run. The game makes it at the
        // board's pace and the device takes it at its own, and the two clocks never quite agree: so the stream is played
        // a touch faster when sound piles up and a touch slower when it runs short (half a percent at most: not heard),
        // which keeps kAudioWaiting of it waiting as each frame's comes, no gaps and no growing delay. With more than
        // kAudioMost waiting (the game catching up after the host held it up) the frame's sound is left out. Slowed or
        // faster (the Speed row) it is played slower or faster by as much, as cps2recomp does; stopped, a frame on plays
        // its own frame's.
        soundtrackFollow();
        guest::MixSound(*board, hw.Sound());
        musicMade.clear();
        recomp::layout::Speed rate = recomp::layout::SpeedOf(speed);
        rate.ticks *= slowedBy; // (the model viewer's Speed: Game::slowedBy)
        const double kAudioWaiting = std::max(0.028, 0.012 + 2.0 * audioFrames / 48000), kAudioMost = std::max(0.11, kAudioWaiting + 0.08);
        const double pace = paused ? 1.0 : static_cast<double>(rate.frames) / rate.ticks;
        if (audio && !muted && !fast && !unseen && !booting) {
            // (a device taking bigger blocks, Android's, needs more waiting: a block must find what it takes)
            // (cps2recomp's: 10 ms came within a fraction of a millisecond of running dry each second, a crackle,
            // as frames on a 120 Hz screen come 8 ms early or late)
            const double waiting = SDL_GetAudioStreamQueued(audio) / (2.0 * Hw::kSoundChannels * audioRate) / pace;
            audioSeen.empty += audioSteady > 60 && waiting <= 0;
            if (waiting > kAudioMost) {
                audioSeen.dropped++;
            } else {
                const double trim = std::clamp((waiting - kAudioWaiting) * 0.5, -0.005, 0.005);
                SDL_SetAudioStreamFrequencyRatio(audio, static_cast<float>((1.0 + trim) * pace));
                soundFilter.Apply(hw.Sound().data(), hw.Sound().size(), features[soundFilterAt], audioRate, Hw::kSoundChannels);
                if (features[monoAt] && Hw::kSoundChannels == 2) {
                    port::MixToMono(hw.Sound().data(), hw.Sound().size() / 2);
                }
                SDL_PutAudioStreamData(audio, hw.Sound().data(), static_cast<int>(hw.Sound().size() * 2));
            }
            audioSeen.least = std::min(audioSeen.least, waiting);
            audioSeen.most = std::max(audioSeen.most, waiting);
            audioSeen.sum += waiting;
            audioSeen.frames++;
            audioSteady = paused ? 0 : audioSteady + 1;
        } else {
            audioSteady = 0;
        }
        if (soundtrackOn && soundtrack.Any()) {
            const bool heard = !fast && !unseen && !booting && !paused && !menu.IsOpen();
            Soundtrack::State playing = board->soundtrack.state;
            if (board->soundtrack.Quiet(playing.song)) {
                playing.song = -1; // (another game's stage, with its own music)
            }
            soundtrack.Make(playing, heard, musicMade);
            if (!musicMade.empty() && !mute && (!stopAfter || realTime)) {
                const int mrate = soundtrack.Rate();
                if (!music) {
                    musicSpec.freq = mrate;
                    music = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &musicSpec, nullptr, nullptr);
                    if (music) {
                        SDL_ResumeAudioStreamDevice(music);
                    } else {
                        fprintf(stderr, "Audio (soundtrack): %s\n", SDL_GetError());
                    }
                } else if (mrate != musicSpec.freq) {
                    musicSpec.freq = mrate;
                    SDL_SetAudioStreamFormat(music, &musicSpec, nullptr);
                }
            }
            if (music && !musicMade.empty()) {
                if (musicSilent != (muted || audioLog)) {
                    musicSilent = muted || audioLog;
                    SDL_SetAudioStreamGain(music, musicSilent ? 0.0f : 1.0f);
                }
                double waiting = SDL_GetAudioStreamQueued(music) / (8.0 * musicSpec.freq) / pace;
                if (waiting > kAudioMost) {
                    SDL_ClearAudioStream(music);
                    waiting = 0;
                }
                const double ratio = (1.0 + std::clamp((waiting - kAudioWaiting) * 0.5, -0.02, 0.02)) * pace;
                SDL_SetAudioStreamFrequencyRatio(music, static_cast<float>(ratio));
                const bool mono = features[monoAt] != 0;
                if (mono) {
                    musicHeard.assign(musicMade.begin(), musicMade.end());
                    port::MixToMono(musicHeard.data(), musicHeard.size() / 2);
                }
                const std::vector<float> &out = mono ? musicHeard : musicMade;
                SDL_PutAudioStreamData(music, out.data(), static_cast<int>(out.size() * sizeof(float)));
            }
        }
        if (!soundLog.empty()) {
            static FILE *soundFile = fopen(soundLog.c_str(), "wb");
            if (soundFile && !hw.Sound().empty()) {
                fwrite(hw.Sound().data(), 2, hw.Sound().size(), soundFile);
                fflush(soundFile);
            }
        }
        if (audioLog && audioSeen.frames >= 60) {
            fprintf(stderr, "audio: frame %llu, waiting %.1f ms (least %.1f, most %.1f), %d left out, %d ran dry\n",
                    static_cast<unsigned long long>(frameCount), audioSeen.sum * 1000 / audioSeen.frames, audioSeen.least * 1000,
                    audioSeen.most * 1000, audioSeen.dropped, audioSeen.empty);
            audioSeen = {};
        }
        // (Record video, or --export-video's: the frame's sound and picture; then the export's progress, and its end)
        if (exportVideoFile.empty()) {
            videoFrameShown(turned, turnedW, turnedH);
        } else if (!exportBegun) {
            if (matches.playing || replayRun.playing) {
                std::error_code error;
                const std::filesystem::path where = fsPath(exportVideoFile);
                if (where.has_parent_path()) {
                    std::filesystem::create_directories(where.parent_path(), error);
                }
                exportBegun = videoStart(exportVideoFile + ".part");
                running = exportBegun;
                videoFrameShown(turned, turnedW, turnedH);
            } else if (frameCount > 600) {
                fprintf(stderr, "export: the replay did not play\n");
                running = false;
            }
        } else if (running) {
            // (a kept match: over once its last frame has run, recorded; a replay of the Replay slots': ended before this
            // frame, which is the player's own game again)
            const bool ended = !matches.playing && !replayRun.playing;
            if (!ended) {
                videoFrameShown(turned, turnedW, turnedH);
                const uint64_t at = matches.playing ? matches.at : board->frame - replayRun.start;
                const uint64_t all = matches.playing ? matches.play.frames : replayRun.frames.size();
                if (at % 60 == 0) {
                    fprintf(stderr, "export: %llu/%llu\n", static_cast<unsigned long long>(at), static_cast<unsigned long long>(all));
                }
            }
            if (ended || (matches.playing && matches.over)) {
                exportDone = videoStop();
                running = false;
            }
        }
        hw.Sound().clear();
        instantMake(); // (Save replay: a few of its frames, if one is being made)

        if (const auto it = ramDumps.find(frameCount); it != ramDumps.end()) {
            if (FILE *f = fopen(it->second.c_str(), "wb")) {
                fwrite(board->ram.data(), 1, board->ram.size(), f);
                fclose(f);
            }
        }
        if (const auto it = shots.find(frameCount); it != shots.end()) {
            WritePng(it->second.c_str(), turned.data(), static_cast<uint32_t>(turnedW), static_cast<uint32_t>(turnedH));
        }
        for (auto [it, end] = sideArtAt.equal_range(frameCount); it != end; ++it) {
            if (port::SaveSideArt(sideArtOut, *it->second, turned, turnedW, turnedH)) {
                sideArtSaved++;
            } else {
                fprintf(stderr, "side art: %s not written\n", it->second->file.c_str());
            }
        }
        // (--setup-test: the menu's Set up buttons played with the events given, as a player would, and its panel shot)
        for (const SetupTest &test : setupTests) {
            if (test.frame != frameCount) {
                continue;
            }
            openMenu();
            startButtonSetup();
            int shots = 0;
            for (size_t from = 0; from < test.events.size();) {
                const size_t comma = test.events.find(',', from);
                const std::string ev = test.events.substr(from, comma == std::string::npos ? std::string::npos : comma - from);
                from = comma == std::string::npos ? test.events.size() : comma + 1;
                const auto key = [&](const std::string &name, bool down) {
                    SDL_Event k{};
                    k.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
                    k.key.scancode = SDL_GetScancodeFromName(name.c_str());
                    if (k.key.scancode == SDL_SCANCODE_UNKNOWN) {
                        fprintf(stderr, "setup-test: no key %s\n", name.c_str());
                    }
                    buttonSetupEvent(k);
                };
                const auto keysWith = [&](const std::string &name, bool *keys) {
                    keys[SDL_GetScancodeFromName(name.c_str())] = true;
                };
                if (ev.compare(0, 1, "k") == 0 && ev.size() > 1) {
                    key(ev.substr(1), true);
                    key(ev.substr(1), false);
                } else if (ev.compare(0, 1, "d") == 0 && ev.size() > 1) {
                    key(ev.substr(1), true);
                } else if (ev.compare(0, 1, "b") == 0 && ev.size() > 1) {
                    const SDL_GamepadButton button = SDL_GetGamepadButtonFromString(ev.c_str() + 1);
                    SDL_Event g{};
                    g.gbutton.which = kTestPad;
                    g.gbutton.button = static_cast<Uint8>(button);
                    g.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
                    buttonSetupEvent(g);
                    g.type = SDL_EVENT_GAMEPAD_BUTTON_UP;
                    buttonSetupEvent(g);
                } else if (ev.compare(0, 4, "shot") == 0) {
                    drawSetup();
                    const std::string file = test.prefix + "-" + ev.substr(4) + ".png";
                    WritePng(file.c_str(), shown.data(), static_cast<uint32_t>(frozenW), static_cast<uint32_t>(frozenH));
                    shots++;
                } else if (ev.compare(0, 5, "proof") == 0 || ev.compare(0, 4, "feed") == 0) {
                    // (what the game makes of that key held: its own reading of the controls, with the bindings as they are now)
                    static bool keys[SDL_SCANCODE_COUNT];
                    memset(keys, 0, sizeof(keys));
                    keysWith(ev.substr(ev[0] == 'p' ? 5 : 4), keys);
                    const uint32_t bits = port::BoundBits(table, bindings, 0, keys, nullptr);
                    fprintf(stderr, "setup-test: %s held: the game is given controls 0x%02X of player 1\n", ev.substr(ev[0] == 'p' ? 5 : 4).c_str(), bits);
                    if (ev[0] == 'f') {
                        held.push_back({frameCount + 1, 3, bits & 0x3FFu, 0});
                    }
                }
            }
            if (buttonSetup.IsOpen()) {
                drawSetup();
            }
            buttonSetup = recomp::sdl::ButtonSetup();
            menu.Close();
        }
        for (const MenuTest &test : menuTests) {
            if (test.frame != frameCount) {
                continue;
            }
            openMenu();
            int windowShotsTaken = 0;
            for (char k : test.keys) {
                // (w: the window as it is shown with the menu open, beside it what Side art shows then, written beside
                // the menu's shot as <shot>-window-N.png: --software)
                if (k == 'w') {
                    windowShotNow = test.shot + "-window-" + std::to_string(++windowShotsTaken) + ".png";
                    drawMenu();
                    // (the gadgets beside the picture: port/gadgets.h)
                    if (AnyGadget(features)) {
                        int ow = 0, oh = 0;
                        SDL_GetWindowSizeInPixels(window, &ow, &oh);
                        if (gadgets.Frame(ThisGame(), *board, board->inputs[0], static_cast<int>((60 - lateFrames) * 100 / 60), place(), ow, oh,
                                          features, overlayOpacity(), false)) {
                            layerStale = true;
                        }
                    } else if (gadgets.Off()) {
                        layerStale = true;
                    }
                    followSideArt();
                    show(shown, frozenW, frozenH);
                    windowShotNow.clear();
                    continue;
                }
                if (k >= '0' && k <= '9') {
                    // (a finger's tap, half way across and at that tenth of the way down the window: the menu's taps)
                    int ow = 0, oh = 0;
                    SDL_GetWindowSizeInPixels(window, &ow, &oh);
                    drawMenu();
                    touch.Layout(ow, oh, place());
                    const float y = (static_cast<float>(k - '0') + 0.5f) / 10 * static_cast<float>(oh);
                    touch.Scripted(SDL_EVENT_FINGER_DOWN, ow / 2.0f, y);
                    touch.Scripted(SDL_EVENT_FINGER_UP, ow / 2.0f, y);
                    for (const recomp::Menu::Chosen &chosen : menuTaps) {
                        handleChosen(chosen);
                    }
                    menuTaps.clear();
                    if (!menu.IsOpen()) {
                        break;
                    }
                    continue;
                }
                // (h: a hotkey for the option chosen, k: F4 given as the key it asked for, g: the menu closed and F4 pressed in
                // the game, which says what it did on stderr)
                if (k == 'k' || k == 'g') {
                    SDL_Event f3{};
                    f3.type = SDL_EVENT_KEY_DOWN;
                    f3.key.scancode = SDL_SCANCODE_F4;
                    if (k == 'k') {
                        bool changed = false;
                        recomp::sdl::HotkeyListen(f3, menu, hotkeys, hotkeyIds, hotkeyTaken, changed);
                        if (changed && !settingsPath.empty()) {
                            recomp::Ini ini(settingsPath);
                            ini.load();
                            ini.set("menu", "hotkeys", hotkeys.Save());
                            ini.save();
                        }
                    } else {
                        menu.Close();
                        fprintf(stderr, "hotkey: %s\n", recomp::sdl::HotkeyPress(f3, menu, hotkeys, hotkeyIds).c_str());
                        break;
                    }
                    drawMenu();
                    continue;
                }
                const unsigned b = k == 'h' ? recomp::kMenuHotkey : k == 'u' ? recomp::kMenuUp : k == 'd' ? recomp::kMenuDown : k == 'l' ? recomp::kMenuLeft
                                 : k == 'r' ? recomp::kMenuRight
                                 : k == 'n' ? recomp::kMenuTabNext : k == 'p' ? recomp::kMenuTabPrev : k == 'c' ? recomp::kMenuConfirm : recomp::kMenuBack;
                drawMenu();
                handleChosen(menu.Buttons(b));
                if (!menu.IsOpen()) {
                    break;
                }
            }
            if (menu.IsOpen()) {
                drawMenu();
            }
            WritePng(test.shot.c_str(), shown.data(), static_cast<uint32_t>(frozenW), static_cast<uint32_t>(frozenH));
            menu.Close();
        }
        if (stopAfter && frameCount >= stopAfter && !unseen && (!waitingHost || frameCount >= stopAfter + 3600)) {
            running = false; // (a check's run ends once a game run unseen is where it was going; hosting from the menu,
                             // once the match has had its frames, or a minute on if nobody came)
        }
        if ((stopAfter && !realTime && !netOn && !waitingHost) || unseen) {
            continue; // (checks run as fast as the machine goes, but --real-time's; an online match's at the board's speed)
        }
        if (paced) {
            arcade.Shown(); // (the frame delay's wait)
            next = std::chrono::steady_clock::now();
            continue;
        }
        if (fast || speed != recomp::layout::kFull || slowedBy != 1) {
            arcade.Menu(); // (not the board's pace: nothing measured)
        } else {
            arcade.BoardPace(arcade.OnArcade(window)); // (in an arcade mode, the rate as measured goes in the log)
        }
        next += fast ? frameTime / 6 : frameTime * rate.ticks / rate.frames;
        const auto now = std::chrono::steady_clock::now();
        if (next > now) {
            if (earlyFrameOn() && (early.pending || earlyMay()) && !fast && speed == recomp::layout::kFull && !(net && net->Watching())) {
                // Early frame (port/early_frame.h): start the next frame as soon as the controls change (at most a
                // frame early, keeping the board's clock), and run an early frame again if chords arrive before due
                const auto earliest = next - frameTime;
                const auto slice = std::chrono::microseconds(500);
                for (auto at = now; at < next; at = std::chrono::steady_clock::now()) {
                    const bool due = at >= earliest;
                    if (due || early.pending) {
                        scriptAt(frameCount); // (a check's presses, as the next frame has them)
                        uint32_t sampled[3] = {};
                        const bool sampledOk = controls.Sample(sampled);
                        const uint64_t heldPacked = sampledOk ? port::PackEarlyControls(sampled[0], sampled[1]) : early.read;
                        const port::EarlyStep step = port::EarlyLook(early.before, early.read, heldPacked, early.pending, due, sampledOk && earlyMay());
                        if (step == port::EarlyStep::Again) {
                            const uint64_t amended = port::EarlyAmendedAll(early.before, early.read, heldPacked);
                            if (amended != early.read) {
                                uint32_t players[3] = {static_cast<uint32_t>(amended & 0xFFu) | (early.readPads[0] & kInAim),
                                                       static_cast<uint32_t>((amended >> 16) & 0xFFu) | (early.readPads[1] & kInAim), early.readPads[2]};
                                early.read = amended;
                                early.readPads[0] = players[0];
                                early.readPads[1] = players[1];
                                early.agains++;
                                const size_t soundBefore = hw.Sound().size();
                                if (netOn) {
                                    // (an aim is sent with the first button's bit: port/twin_stick.h)
                                    const uint32_t aimSent = port::UnpackAim(early.netRead) != early.netRead ? port::kAimSent : 0u;
                                    const uint16_t netCtrl = static_cast<uint16_t>((early.netRead & ~0xFFu) | (players[net->Local()] & 0xFFu) | aimSent);
                                    early.netRead = netCtrl;
                                    net->Amend(netGame, netCtrl);
                                    hw.Sound().resize(soundBefore);
                                } else {
                                    aheadForget(); // (run-ahead's kept frames: of the frame as it was)
                                    hw.EarlyBack();
                                    const uint32_t *forcedWas = controls.forced;
                                    controls.forced = players;
                                    controls.readThisFrame = false;
                                    beforeFrame();
                                    hw.BeforeFrame();
                                    board->RunFrame();
                                    hw.AfterFrame(false);
                                    if (!controls.readThisFrame) {
                                        controls.Read();
                                    }
                                    if (ThisGame().afterFrame) {
                                        ThisGame().afterFrame(*board, hooked());
                                    }
                                    controls.forced = forcedWas;
                                    hw.Sound().resize(soundBefore);
                                    if (attempt.size() > early.attemptSize) {
                                        attempt.back() = {{players[0], players[1], players[2]}};
                                    }
                                    if (replayRun.recording && replayRun.frames.size() > early.replaySize) {
                                        replayRun.frames.back() = {{players[0], players[1], players[2]}};
                                    }
                                    if (instant.inputs.size() > early.instantSize) {
                                        instant.inputs.back() = {{players[0], players[1], players[2]}};
                                    }
                                }
                                // Re-run ahead frames (if enabled) and present the amended picture in place of the first
                                bool amendAheadBegun = false;
                                if (ahead > 0) {
                                    uint16_t netShown[2] = {};
                                    if (!netOn || net->ShownFrame(netShown)) {
                                        hw.BeginAhead();
                                        amendAheadBegun = true;
                                        for (int i = 0; i < ahead; i++) {
                                            uint32_t forcedNet[3];
                                            const uint32_t *forcedWas = controls.forced;
                                            if (netOn) {
                                                netForced(netShown, board->frame, forcedNet);
                                                controls.forced = forcedNet;
                                                controls.readThisFrame = false;
                                            }
                                            beforeFrame();
                                            hw.AheadFrame();
                                            if (netOn) {
                                                controls.forced = forcedWas;
                                            }
                                        }
                                    }
                                }
                                turnPicture(wantPixels);
                                presentPicture();
                                if (amendAheadBegun) {
                                    hw.EndAhead();
                                }
                                boardNsSeen = boardTime.ns;
                                boardCountSeen = boardTime.count;
                            }
                            if (due) {
                                earlySettle();
                            }
                            continue;
                        }
                        if (due && early.pending) {
                            earlySettle();
                        }
                        if (step == port::EarlyStep::Start) {
                            early.frames++;
                            early.started = true;
                            break;
                        }
                    }
                    const auto to = std::min(next, std::chrono::steady_clock::now() + slice);
                    if (awake::Mode() >= 2 || (awake::Mode() == 1 && to > next - std::chrono::milliseconds(3))) {
                        awake::SpinWhile([&]() { return std::chrono::steady_clock::now() >= to; });
                    } else {
                        std::this_thread::sleep_until(to);
                    }
                }
            } else if (!aheadKept.frames.empty() && aheadEarlyOn) {
                waitAhead(next); // (the same, and the frames ahead run again early if the controls change)
            } else {
                awake::PaceUntil(next); // (slept, or the last of it spun: Processor between frames, port/keep_awake.h)
            }
        } else if (now - next > frameTime * 4) {
            next = now; // (fell behind: start again from now)
        }
    }
    if (early.frames) {
        fprintf(stderr, "early frame: %llu frames started early by a press (%llu amended)\n",
                static_cast<unsigned long long>(early.frames), static_cast<unsigned long long>(early.agains));
    }
    if (!view3dTest.empty()) {
        // (from the front, which is to be the game's own picture; turned, by parts and by the board's layers; with the
        // list; and as played. How long each took is on stderr)
        const SDL_FRect at = place();
        int w = 0, h = 0;
        SDL_GetWindowSizeInPixels(window, &w, &h);
        const auto ms = [](uint64_t from) { return static_cast<double>(SDL_GetTicksNS() - from) / 1e6; };
        view3d.Stop();
        port::Scene scene;
        uint64_t from = SDL_GetTicksNS();
        bool good = takeScene(scene, true);
        fprintf(stderr, "view3d: scene taken in %.2f ms, %zu layers, %zu parts\n", ms(from), scene.layers.size(), scene.parts.size());
        // (the port's own writing is not the game's picture)
        std::erase_if(scene.overlays, [](const port::SceneLayer &layer) { return layer.name == "overlay-hud" || layer.name == "overlay-boxes"; });
        const port::Scene kept = scene;
        // (from the front: each of the game's pixels, at its middle, against the picture)
        const auto wrong = [&](const std::vector<uint32_t> &front) {
            size_t count = 0;
            for (int y = 0; y < kept.height; y++) {
                for (int x = 0; x < kept.width; x++) {
                    const int wx = static_cast<int>(at.x + (static_cast<float>(x) + 0.5f) * at.w / static_cast<float>(kept.width));
                    const int wy = static_cast<int>(at.y + (static_cast<float>(y) + 0.5f) * at.h / static_cast<float>(kept.height));
                    const uint32_t a = kept.picture[static_cast<size_t>(y) * kept.width + x], b = front[static_cast<size_t>(wy) * w + wx];
                    bool off = false;
                    for (int shift = 0; shift < 24; shift += 8) {
                        off = off || std::abs(static_cast<int>((a >> shift) & 0xFF) - static_cast<int>((b >> shift) & 0xFF)) > 2;
                    }
                    count += off;
                }
            }
            return count;
        };
        if (good) {
            view3d.Open(std::move(scene));
        }
        const struct {
            const char *name;
            float yaw, pitch, spread;
            bool parts, list;
        } kShots[] = {{"front", 0, 0, 1, true, false},
                      {"front-layers", 0, 0, 1, false, false},
                      {"parts", 0.6f, -0.25f, 1.5f, true, false},
                      {"layers", -0.6f, -0.25f, 1.5f, false, false},
                      {"list", 0.42f, -0.16f, 1, true, true}};
        std::vector<uint32_t> drawn;
        for (const auto &shot : kShots) {
            view3d.Place(shot.yaw, shot.pitch, shot.spread, shot.parts);
            from = SDL_GetTicksNS();
            good = good && view3d.Picture(nullptr, w, h, at, shot.list, drawn);
            fprintf(stderr, "view3d: %s drawn in %.2f ms\n", shot.name, ms(from));
            if (good && shot.yaw == 0) {
                fprintf(stderr, "view3d: %s: %zu of the picture's %zu pixels are not the game's\n", shot.name, wrong(drawn), kept.picture.size());
            }
            good = good && WritePng((view3dTest + "-" + shot.name + ".png").c_str(), drawn.data(), static_cast<uint32_t>(w), static_cast<uint32_t>(h));
        }
        view3d.Place(0.28f, -0.12f, 1, true);
        view3d.Play();
        double best = 1e9;
        for (int n = 0; n < 10 && good; n++) {
            port::Scene again = kept;
            from = SDL_GetTicksNS();
            view3d.SetScene(std::move(again));
            good = view3d.Picture(nullptr, w, h, at, true, drawn);
            best = std::min(best, ms(from));
        }
        fprintf(stderr, "view3d: as played, a frame drawn in %.2f ms (read back too)\n", best);
        good = good && WritePng((view3dTest + "-play.png").c_str(), drawn.data(), static_cast<uint32_t>(w), static_cast<uint32_t>(h));
        view3d.Stop();
        if (!good) {
            fprintf(stderr, "--view3d-test: %s\n", view3d.Error().empty() ? "no scene" : view3d.Error().c_str());
        }
    }
    arcade.Close(); // (the desktop's mode as it was)
    sceneExport.StopClip(true); // (a scene clip still recording: its frames so far kept, its writers done before the end)
    while (instant.making) {
        instantMake(); // (a replay video being made: finished)
    }
    if (exportVideoFile.empty()) {
        videoStop(); // (Record video still recording: the video finished)
    } else {
        // (--export-video's written as FILE.part, named FILE once the replay has played to its end, so that there is never
        // half a video by its name)
        if (recorder.Recording()) {
            recorder.Stop();
        }
        std::error_code error;
        const std::filesystem::path part = fsPath(exportVideoFile + ".part"), whole = fsPath(exportVideoFile);
        if (exportDone) {
            std::filesystem::rename(part, whole, error);
            exportDone = !error;
            fprintf(stderr, "export: %s %s\n", exportDone ? "written to" : "NOT written to", exportVideoFile.c_str());
        } else {
            std::filesystem::remove(part, error);
            fprintf(stderr, "export: the video was not made\n");
        }
    }
    if (net && netOn) {
        net->Leave();
        net->Report(true);
    }
    if (netHashes) {
        fclose(netHashes);
    }
    if (netLog) {
        fclose(netLog);
    }
    if (sideArtMaking) {
        SDL_KillProcess(sideArtMaking, true);
        SDL_DestroyProcess(sideArtMaking);
    }
    if (!sideArtOut.empty()) {
        // (all the moments' pictures, or the run failed: side-art.txt only for a whole set, so it is tried again)
        if (sideArtSaved != sideArtAt.size()) {
            fprintf(stderr, "side art: %zu of %zu pictures made\n", sideArtSaved, sideArtAt.size());
            return 1;
        }
        // (a pixel's shape: the picture as the player sees it is a 4:3 monitor's, stood up or not)
        const double shown = turnedH > turnedW ? 3.0 / 4.0 : 4.0 / 3.0;
        const double aspect = turnedW > 0 ? shown * turnedH / turnedW : 1.0;
        if (sideArtRun >= 0) {
            // (one run of several: its pictures, and their shape for the side-art.txt the first run's caller writes)
            if (FILE *f = fopen((sideArtOut + "/.pixel-shape").c_str(), "w")) {
                fprintf(f, "%.6f\n", aspect);
                fclose(f);
            }
            printf("side art: run %d, %zu pictures\n", sideArtRun, sideArtSaved);
            return 0;
        }
        port::FinishSideArt(sideArtOut, sideArtPlan, aspect);
        printf("side art: %zu pictures in %s\n", sideArtSaved, sideArtOut.c_str());
        return 0;
    }
    matchFinish(); // (a match being kept when the game is quit: kept, if it was one)
    if (replayRun.playing) {
        replayStop(false); // (quitting in a replay: the player's board back first, so what is kept is the player's)
    }
    saveKept();
    saveFlash(true);
    saveScores();
    if (inputs) {
        fclose(inputs);
    }
    if (states) {
        fclose(states);
    }
    if (pictures) {
        fclose(pictures);
    }
    hostTime.Report(SDL_GetTicksNS());
#ifdef NEOGECOMP_SHADOW_TIMING
    // (the shadow check's runs of the game program, as the headless runner says it: port/headless.cpp)
    fprintf(stderr, "shadow: %llu events compared with the reference model, all the same; %llu poll-loop skips (%llu turns) the same as the turns run, "
            "%llu of them worked out all at once and the same turn by turn\n",
            static_cast<unsigned long long>(board->cpu.shadowEvents), static_cast<unsigned long long>(board->cpu.shadowSkips),
            static_cast<unsigned long long>(board->cpu.shadowSkipTurns), static_cast<unsigned long long>(board->cpu.shadowAtOnce));
#endif
    if (!aheadKept.frames.empty()) {
        hw.NetBack(aheadKept.frames.front().place); // (the game's own frame, for what is said and kept at the end)
        aheadForget();
    }
    replayStop(true); // (a replay being recorded is written as it is: quitting ends it)
    autoAhead.Report(stdout);
    if (aheadKept.kept + aheadKept.again) {
        printf("run-ahead: %llu frames kept, %llu run again\n", static_cast<unsigned long long>(aheadKept.kept),
               static_cast<unsigned long long>(aheadKept.again));
        if (aheadEarly) {
            printf("run-ahead: %llu times run again early, in the wait (%llu of them past the frame's time)\n",
                   static_cast<unsigned long long>(aheadEarly), static_cast<unsigned long long>(aheadEarlyLate));
        }
    }
    if (music) {
        SDL_DestroyAudioStream(music);
    }
    const int result = !exportVideoFile.empty() && !exportDone ? 1 : hw.Report();
    if (getenv("NEOGECOMP_REPORT_INPUT")) {
        fprintf(stderr, "input: %llu reads in %llu frames\n", static_cast<unsigned long long>(controls.reads), static_cast<unsigned long long>(frameCount));
    }
    return result;
}

// The features as the launcher has them (--list-features here, RecompListFeatures on Android: port/android.cpp), what it
// shows marked, all else being the in-game menu's alone: what has to be set before the game starts (recomp-common
// settings.h's kFeatureLauncher). The board's own settings are a card on the game's page, and the autofire is the
// Controllers page's: launcher/src/description.cpp
std::string port::LauncherFeatureList() {
    std::vector<recomp::FeatureInfo> list = AllFeatures();
    for (recomp::FeatureInfo &f : list) {
        if (std::any_of(std::begin(kInLauncher), std::end(kInLauncher), [&f](const char *name) { return f.name == name; }) ||
            std::any_of(std::begin(kInBoth), std::end(kInBoth), [&f](const char *name) { return f.name == name; })) {
            f.flags |= recomp::kFeatureLauncher;
        }
    }
    return FeatureListFor(list);
}
