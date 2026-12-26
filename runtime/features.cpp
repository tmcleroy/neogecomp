// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// The toolkit's own features, after the game's and before the game program's (game.h)
#include "game.h"

#include <cctype>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>

#include "../recomp-common/menu_turn.h"
#include "board_settings.h"
#include "romset.h"

namespace neogecomp {

namespace {
    const std::vector<recomp::FeatureInfo> &ToolkitFeatures() {
        static const std::vector<recomp::FeatureInfo> features = {
            {"screen", "Display", "Screen",
             "These games were made for a monitor on its side. Stood up: the picture turned to stand upright on an ordinary "
             "screen. As the cabinet: the picture as the board sends it, for a screen you have turned on its side (its top to "
             "the left, or to the right).",
             0, {"Stood up", "As the cabinet (top to the left)", "As the cabinet (top to the right)"}},
            // (the menu, the tools' notes and the readouts turned with the picture for a monitor on its side:
            // recomp-common/menu_turn.h; port/main.cpp's menuTurnNow, port/hud.h)
            {"menu_orientation", "Display", recomp::turn::kTitle, recomp::turn::kDescription, 0, recomp::turn::Choices()},
            {"scaling", "Display", "Scaling",
             "How large the board's picture is shown. Whole pixels: the largest whole multiple of the board's 320 x 240 that "
             "fits the window, every pixel the same size and sharp, with a border. A fixed multiple: that size exactly (the "
             "largest that fits, if the window is smaller). Fill the window: as large as fits, with pixels of uneven sizes.",
             0, {"Whole pixels (largest that fits)", "Fill the window", "1x", "2x", "3x", "4x", "5x", "6x", "7x", "8x"}},
            // (shader: port/shading.h; its presets kShaderPresets in port/main.cpp, in shaders/ beside the program: the
            // same list and words as cps2recomp's Display page, with CRT Newpixie among the CRTs; tools/librashader.sh.
            // Your own's presets: recomp-common/own_shaders.h, and its own row under this one in the menu and the
            // launcher. Kept by name, kShaderIds (shader_id, and beside it shader = its number in the order of the
            // releases before the names, kShaderNumbered: CRT Newpixie was 13, after Your own), so the list's order
            // is free)
            {"shader", "Display", "Shader",
             "The picture drawn through one of RetroArch's shaders. CRT Geom: a curved arcade monitor. CRT "
             "Lottes and CRT Guest: flat monitors, sharp and bright. CRT Royale: the closest to a real "
             "monitor's glass and the slowest. CRT Light: lines and a faint mask, for a slow computer. "
             "CRT Newpixie: a light CRT look with chromatic aberration, ghosting, a little curvature and scanlines. "
             "CRT DOS (by Retro Crisis, for a 4K screen): a sharp computer monitor, "
             "clean, dirty (softer, the colours bleeding) or with scanlines. "
             "Scanlines: the lines alone, light, strong, as an OSSC draws them, or dark (a black line "
             "between each two, best with Whole pixels). xBRZ and ScaleFX: the pixels' edges made smooth "
             "lines and curves. Your own: a .slangp preset of yours, chosen under Your own preset, from the "
             "shaders folder every game shares (the launcher's Open shaders folder opens it) or the game's "
             "own. The launcher chooses which of these the menu goes through. The picture's "
             "shape and size stay as set; the shader draws its pixels in place of Scaling.",
             recomp::kFeatureMenuChoices,
             {"Off", "CRT Geom", "CRT Lottes", "CRT Royale", "CRT Guest", "CRT Light", "CRT Newpixie",
              "CRT DOS: clean", "CRT DOS: dirty", "CRT DOS: scanlines", "Scanlines: light",
              "Scanlines: strong", "Scanlines: OSSC", "Scanlines: dark", "xBRZ", "ScaleFX", "Your own"},
             {kShaderIds, kShaderIds + kShaderCount},
             {kShaderNumbered, kShaderNumbered + sizeof kShaderNumbered / sizeof kShaderNumbered[0]}},
            // (kept by name: before Auto, 0 was Vertical, the default, and 1 Horizontal. An old 0 is read as Auto, the
            // default now, and 1 as Horizontal; Vertical is written with no number, which an older build reads as its
            // default, Vertical)
            {"scanline_direction", "Display", "Scanline direction",
             "Which way a shader's lines run in a game made for a monitor on its side. Auto: as the screen is shaped. The "
             "picture stood up on a screen wider than tall, the lines run across it, as on an ordinary monitor; on a screen "
             "taller than wide (one turned on its side, a phone held upright) or As the cabinet, they run as on the cabinet. "
             "Vertical: always as on the cabinet, whose monitor was turned on its side, so its lines run up and down the "
             "picture (the shader draws the board's picture as it sends it, and that is then stood up). Horizontal: always "
             "the picture stood up first and then shaded, so the lines run across the screen. A game made for an upright "
             "monitor (every Neo Geo game) is the same any way.",
             0, {"Auto", "Vertical", "Horizontal"}, {"auto", "vertical", "horizontal"}, {"auto", "horizontal"}},
            // (kept by name: before Auto the numbers were Off and the frames, 0 to 4, and they still are; Auto is written
            // with no number, which an older build reads as its default, Off. port/auto_ahead.h)
            {"run_ahead", kInputLatencyPage, "Run-ahead",
             "Takes out lag the game itself has. These games show the result of a press some frames after it; with run-ahead "
             "the port runs the game that many frames further each frame, unseen, and shows that picture, so the screen answers "
             "sooner. The game plays exactly the same (the same frames, scores and slowdown); only the picture is ahead. "
             "Never more frames than the game's own lag less one (the input lag readout finds it in play), so the first frame "
             "of a press is never skipped. Costs processor time: each frame ahead is one more of the board's frames run in "
             "every frame. Auto: as many as this machine has time for, from none to 3 (capped at what can be hidden): fewer "
             "as soon as frames start coming late, more again once a few seconds show the next fits. Online too, each "
             "player's own: the other player's moves in the frames ahead are guessed, and put right as they come.",
             0, {"Off", "Auto", "1 frame", "2 frames", "3 frames", "4 frames"}, {"off", "auto", "1", "2", "3", "4"},
             {"off", "1", "2", "3", "4"}},
            // (early_frame: port/early_frame.h, port/main.cpp)
            {"early_frame", kInputLatencyPage, "Early frame (experimental)",
             "A press or a release starts the game's next frame at once, instead of waiting for the board's next one: up to a "
             "frame (8 ms on average) taken off the input lag, beside what run-ahead takes. The frames after it keep the "
             "board's pace, so the game's speed is the same; the picture before the press is shown for less than a frame. "
             "What is pressed together, buttons and directions, is read together, as on the board. Online too, each player's "
             "own, where the input delay is 0. With VSync off only (with it on, the frame still waits for the screen).",
             0, {}},
            // (one_frame_less: machine/neogeo.cpp's RedrawAhead, the board's next picture made unseen)
            {"one_frame_less", kInputLatencyPage, "One frame less (experimental)",
             "The board normally draws each frame's picture before vertical blank, so the sprites and tiles the game writes "
             "during vertical blank are not shown until the next frame. On, that next picture is made as soon as vertical "
             "blank begins, by running the board on unseen and putting it back: a full frame (16.9 ms) less input lag, and the "
             "game itself runs identically. It takes about twice the processor time a frame. Online too, each player's own.",
             0, {}},
            // (port/keep_awake.h. The first choice, 0, is the default, Full, as Slowdown's On; each machine's own
            // online, port/netplay.cpp. Kept by name: before Full was the default, 0 was Light, the default, 1 Off and
            // 2 Full. An old 0, which a file has whenever another setting was changed, is read as Full, the default
            // now; Light is written with no number, which an older build reads as its default, Light. Off's id is
            // "rest": an id "off" is read as the first choice, recomp-common/settings.cpp)
            {"keep_awake", "Game", "Processor between frames",
             "Between frames this machine waits for the next, and its processor, idle meanwhile, can turn its clock down: the "
             "next frame's work then starts slow, and run-ahead's frames run again above all. Full: all the wait spent busy, "
             "for the most speed; it uses more power, and on a battery more of it. Light: only the last 3 ms before each "
             "frame are spent busy, which keeps the clock up on most machines (a Steam Machine's frames about a fifth "
             "quicker) and gives back battery life: on a Steam Deck, about 1.6 to 2.7 W less, with more frames late. "
             "With run-ahead at 2 frames or more, or Auto, Light is Full. Off: the processor rests as it will. The game plays exactly "
             "the same with any.",
             0, {"Full", "Light", "Off"}, {"full", "light", "rest"}, {"", "rest", "full"}},
            // (port/main.cpp's resumeAt: the choice's number is the seconds)
            {"resume_countdown", "Game", "Countdown after the menu",
             "When the menu closes (a state loaded, or only closed), the game waits this long with a countdown over it before "
             "it goes on, so you are ready. Off: it goes on at once.",
             0, {"Off", "1 second", "2 seconds", "3 seconds", "4 seconds", "5 seconds"}},
            {"input_lag", "Display", "Input lag readout",
             "At the bottom of the picture: how many frames the game itself takes to show a press (found in play, by running "
             "the next frames from one moment with the stick pushed and without, unseen, every few seconds), what run-ahead "
             "takes off that, the port's own time from a key or button going down to handing the frame with it to the screen, "
             "and the sum. Your screen's own delay comes on top. The game plays exactly the same with it on.",
             0, {}},
            {"fps_counter", "Display", "FPS counter",
             "The frames shown each second, in the top right corner: 59 (the Neo Geo's screen runs at 59.19 Hz), as the "
             "board's own screen. Fewer means this machine is not keeping up (run-ahead's frames, a heavy "
             "shader, a slow processor). The game's own slowdown is not counted here (the board's screen goes on at its "
             "rate): Speed readout shows that.",
             0, {}},
            // (as cps2recomp's display_vsync: port/main.cpp's setVsync; off, a frame is shown the moment it is done)
            {"display_vsync", "Display", "VSync",
             "Shows each frame on the screen's refresh, so the picture never tears. Off: each frame shown as soon as it's ready.",
             0, {}},
            // (as cps2recomp's: port/hud.h's kOverlayOpacity, the boxes behind the words and the words' own)
            {"overlay_opacity", "Display", "Overlay opacity",
             "How solid everything the port draws over the game's picture is: the training tools' readouts and notes, the "
             "input display, the speed, FPS and input lag readouts, the hit boxes and online play's names and notes. Soft is the default, Faint shows "
             "more of the picture, High contrast the most solid. The game's own graphics and the menu are as they are.",
             0, {"Soft", "Faint", "High contrast"}},
            {"overlay_text", "Display", "Overlay text",
             "The size of what the port writes over an online match: names, the score, network stats, notices and chat. A line "
             "that doesn't fit is drawn smaller.",
             0, {"Medium", "Large", "Extra large", "Small"}},
#ifdef __ANDROID__
            // (port/touch.h)
            {"touch_controls", "Controls", "Touch controls",
             "A stick and the game's buttons on the screen, with Coin, Start and the menu. A thumb between two buttons side by side "
             "presses both (A+B, C+D). They are beside the picture with the phone "
             "held sideways, under it held upright. They go when a gamepad or a key is used, and come back at a touch; with "
             "nothing touched for a few seconds they are no longer drawn. Off: never shown.",
             0, {"On (until a gamepad is used)", "Off"}},
            {"touch_movement", "Controls", "Touch movement",
             "Stick: the stick on the screen, pushed where it is drawn. Follow the finger, for shooting games: no stick; put a finger down anywhere away from the buttons and your character moves as it "
             "moves, the same distance on the screen, from where the character is (not to under the finger, so it stays in "
             "sight).",
             0, {"Stick", "Follow the finger"}},
#endif
            {"practice_point", kTrainingPage, "Practice point",
             "Any moment of a match kept to come back to. Set the point (the \\ key, a gamepad's right shoulder) and the game "
             "as it is that instant is kept in memory; go back to it (Backspace, the left shoulder) and it is there again at "
             "once, as often as you like: a set-up, a corner, a round's last seconds. Replay (the ] key, a click of the right "
             "stick) shows your last attempt again from the point, and the controls are yours where it ends. In a training "
             "session Backspace is Start over even with this off. The buttons can be changed on the launcher's Controllers "
             "page.",
             0, {}},
            {"rewind", kTrainingPage, "Rewind",
             "Hold the rewind button (R, a gamepad's left trigger) and the game runs backwards through its last minute or "
             "so; let go and play on from there. For taking a pattern again from just before it went wrong.",
             0, {}},
            // (the choice's number is no count of seconds: 0, 1, 3 and 5 of them; port/main.cpp's kRewindCountdownSeconds)
            {"rewind_countdown", kTrainingPage, "Countdown after rewind",
             "When you let go of rewind, the game waits this long with a countdown over it before it goes on from there, so you "
             "are ready. Off: it goes on at once.",
             0, {"Off", "1 second", "3 seconds", "5 seconds"}},
            {"fast_forward", kTrainingPage, "Fast forward",
             "Hold the fast forward button (Tab, a gamepad's right trigger) and the game runs several times as fast, without "
             "its sound: for getting through to the part you want to practise.",
             0, {}},
            {"input_display", kTrainingPage, "Input display",
             "The stick and the buttons as the game reads them, drawn in the corner of the picture.", 0, {}},
            // (1 was On when this was on or off: a file's 1 is On still)
            {"speed_readout", "Display", "Speed readout",
             "How fast the game itself is going, in the corner: 100% at full speed, less where it slows down (the frames of "
             "the last second in which the 68000 finished before vertical blank). Slowdown is part of how these games play; "
             "this shows where it is. With the host's time: beside it, how long this machine took to make each "
             "frame over the last second, in milliseconds. A board's frame is about 16.9 ms: a machine near or over that "
             "is too slow for the game, whose slowdown is then the machine's and not the board's.",
             0, {"Off", "On", "On, with the host's time"}},
            {"slowdown", "Game", "Slowdown",
             "Arcade perfect: the board's 12 MHz 68000, slowing down exactly where the board does. None (2x, 24 MHz): "
             "runs the 68000 at twice the board's speed, which ends the slowdown in most games. None (4x, 48 MHz): four "
             "times the board's speed, for the heaviest scenes. None (8x, 96 MHz): eight times, for the few frames 4x still "
             "leaves late (Metal Slug). Not arcade accurate.",
             0, {"Arcade perfect", "None (2x, 24 MHz)", "None (4x, 48 MHz)", "None (8x, 96 MHz)"}},
            {"online_ping", "Online", "Ping",
             "In an online match, at the bottom of the picture: the time a packet takes to the other player's machine and back.",
             recomp::kFeatureEnhanced, {}},
            {"online_delay", "Online", "Input delay",
             "In an online match, at the bottom of the picture: how many frames your controls are held back (each player's "
             "own choice on the launcher's Online page, 2 unless said; the other player's after a slash when theirs differs), "
             "which keeps the guesses rollback has to make few.",
             0, {}},
            {"online_stats", "Online", "Network stats",
             "In an online match, at the bottom of the picture. Simple: the ping and JIT, how much it varies, in ms. Detailed "
             "adds the last second's rollbacks (the most frames one went back, and how many) and each player's input delay. "
             "Shown in place of Ping and Input delay.",
             0, {"Off", "Simple", "Detailed"}},
            {"online_hide_names", "Online", "Hide names",
             "In an online match, the two players' names are not shown at the bottom of the picture.", 0, {}},
            // (by name, after the ToolkitFeature list's: port/main.cpp)
            {"aspect", "Display", "Aspect",
             "The picture's shape. As the cabinet: the shape the game had on its 4:3 monitor. The Neo Geo draws 320 x 224 "
             "for that monitor, so its pixels are a little narrower than tall. Square pixels: every pixel of the board "
             "square, which shows the picture a little wider than the cabinet did. With Whole pixels, the picture's long "
             "side is a whole multiple of the board's pixels and the short side is made to the 4:3 shape.",
             0, {"As the cabinet (4:3)", "Square pixels"}},
            // (overscan: the Neo Geo's outer 8 pixels on each side are CRT horizontal overscan, where games like Metal
            // Slug 5 wrap scrolling background strips; cropping to 304 x 224 matches an arcade monitor, MAME and MiSTer)
            {"overscan", "Display", "Overscan",
             "The Neo Geo draws 320 x 224 pixels, with 8 pixels on each side meant for a CRT's edges (304 x 224 on show). "
             "Games such as Metal Slug 5 wrap scrolling tiles in those outer 8 pixels, where they flicker black. "
             "Cropped: hides the 8-pixel side margins, as an arcade monitor, MAME and MiSTer do. Full: shows all 320 x 224.",
             0, {"Cropped (304x224)", "Full (320x224)"}},
            // (renderer: read once as the game starts, port/main.cpp; --software is Software whatever this says)
            {"renderer", "Display", "Renderer",
             "How the board's picture is drawn. GPU: by the graphics chip. Software: by the processor, as the board's own "
             "drawing is worked out (the reference the GPU's picture is checked against, pixel for pixel). The picture and "
             "the game are the same either way. Software is for a computer with small integrated graphics (Intel UHD or Iris, "
             "a low-end phone's GPU), where the GPU's drawing can be slower than the processor's. Changed in the game's menu, "
             "it is used when the game starts again.",
             0, {"GPU", "Software"}},
            {"boot", "Game", "Start",
             "Straight to the title: when the game starts, and when it is reset, the board's checks, the warning and the logos "
             "are run unseen and unheard, as fast as the machine goes, and the picture comes with the title. Nothing of the "
             "game is changed, only not shown. The whole boot: shown as the board does it.",
             0, {"Straight to the title", "The whole boot"}},
            {"system_mode", "Game", "System mode",
             "MVS (arcade): the Neo Geo arcade board (sp-s2.sp1), the default and always used online. AES (home console): boots "
             "with an AES home BIOS (neo-epo.bin, neo-po.bin or aes.rom) from neogeo.zip for console-exclusive menus, versus, "
             "practice and difficulty options; the Coin button acts as Select. Falls back to MVS if no AES BIOS is found.",
             0, {"MVS (arcade)", "AES (home console)"}, {"mvs", "aes"}},
            // (NeoGeo::Region, in its order)
            {"region", "Game", "Region",
             "The country the board is set for. Many games change with it: the title, the language, the blood, some of the rules; "
             "others are the same everywhere. As the BIOS has it: Europe and Asia's. "
             "Works with either System mode, and needs no other BIOS file. The game starts again when it is changed in the menu. "
             "Online, the host's choice is used for both.",
             0, {"As the BIOS has it", "Japan", "USA", "Europe"}, {"bios", "japan", "usa", "europe"}},
            // (custom_soundtrack: port/soundtrack.h; on in Enhanced, off in Pure, as cps2recomp's)
            {"custom_soundtrack", "Sound", "Custom soundtrack",
             "Plays your own music files in place of the board's music; the sound effects and voices are "
             "the board's. Files named for the game's songs (songs.txt in the folder lists them) replace "
             "those songs; a folder of any other music plays as a playlist, one file after another. The "
             "folder is chosen on the launcher's game page. Shuffled: the playlist in a random order.",
             recomp::kFeatureEnhanced, {"Off", "On", "On, shuffled"}},
            {"custom_soundtrack_volume", "Sound", "Custom music volume",
             "How loud your own music plays beside the game's sound effects and voices, on top of any volume in "
             "soundtrack.ini.",
             recomp::kFeatureSlider, {"100%", "90%", "80%", "70%", "60%", "50%", "40%", "30%", "20%", "10%", "Off"}},
            // (port/mono_sound.h, in the frontend: only what is heard, so it is each player's own online)
            {"mono_sound", "Sound", "Mono sound",
             "Left and right played together, the same in both ears, so that with one earbud in you hear everything (many "
             "games send some sounds to one side only). Off: stereo, as the board plays it.",
             0, {}},
            // (sound_filter: port/sound_filter.h, in the frontend; only what is heard, so it is each player's own online)
            {"sound_filter", "Sound", "Sound filter",
             "Softens the board's sound: what the sound chips hand over can be harsh in the treble, a hiss and grit that "
             "headphones and good speakers bring out (the board's own amplifier took some of it away). Soft takes off the "
             "harshest of it; Softer, more, for a warmer sound. Off: the sound as the chips make it. The game plays exactly "
             "the same either way.",
             0, {"Off", "Soft", "Softer"}},
            // (the Scene export page's Record clip: port/scene.h, port/main.cpp's sceneClip; only what is saved here)
            {"scene_clip_length", "Scene export", "Clip length", "How long Record clip records for.", 0,
             {"3 seconds", "5 seconds", "10 seconds"}},
            // (the Video page's: port/main.cpp's Record video and Save replay, port/video_record.h; only what is saved here)
            {"video_size", "Video", "Video size",
             "How large Record video, Save replay and a replay's Export make the picture: so many times the board's lines, "
             "each of its pixels a sharp block, in the shape the Display page shows it in.",
             0, {"3 times (672 lines)", "2 times (448 lines)", "4 times (896 lines)", "1080 lines"}},
            {"video_replay", "Video", "Replay length",
             "How much of the last play Save replay (Alt+Shift+F12) saves as a video. A minute takes some tens of MB of memory. "
             "Not online.",
             0, {"30 seconds", "60 seconds", "10 seconds", "Off"}},
            // (the Replay slots page's: port/main.cpp's ReplayRun; which file Record replay and Play replay use, their own
            // slots, not the save states')
            {"replay_slot", "Replay slots", "Replay slot", "Which replay Record replay records into and Play replay plays.", 0,
             [] {
                 std::vector<std::string> slots; // (1 to 99, as the save states' Slot)
                 for (int i = 1; i <= 99; i++) {
                     slots.push_back(std::to_string(i));
                 }
                 return slots;
             }()},
        };
        return features;
    }
} // namespace

namespace {
    std::vector<recomp::FeatureInfo> &ProgramFeatures() {
        static std::vector<recomp::FeatureInfo> features;
        return features;
    }
} // namespace

const std::vector<GadgetFeature> &GadgetFeatures() {
    static const std::vector<GadgetFeature> list = [] {
        std::vector<GadgetFeature> out;
        const char *const kAbout = " A panel beside the picture, in the space a wide window leaves at its sides; none when "
                                   "the picture fills the window's width. Only read, never written: the game runs as it does "
                                   "without it.";
        if (!ThisGame().readouts.empty()) {
            out.push_back({"gadget_counters", "Counters",
                           "The game's scoring readouts, the counters it keeps and does not show, in one panel." + std::string(kAbout)});
        }
        out.push_back({"gadget_speed", "Speed graph",
                       "The game's own speed over the last half minute: where it slows down (the board's slowdown, 0 to "
                       "100%)." + std::string(kAbout)});
        out.push_back({"gadget_fps", "FPS graph",
                       "This machine's frame rate over the last half minute: the longest time between two frames shown in "
                       "each eight, against the board's frame, red where a frame came late, and the rate as a number. The "
                       "game's own slowdown is the Speed graph's, not this one's." + std::string(kAbout)});
        out.push_back({"gadget_frame_time", "Frame time graph",
                       "How long this machine works on each frame, in milliseconds, as bars against the time the board's "
                       "screen gives one (the line): green with time to spare, yellow, then red where frames begin to drop. "
                       "The FPS graph shows a frame once it is late; this shows how near it is. It is the processor's time: "
                       "where the graphics chip is what falls behind, the late frame is marked red over the line." + std::string(kAbout)});
        out.push_back({"gadget_controls", "Controls", "Player 1's stick and buttons held." + std::string(kAbout)});
        return out;
    }();
    return list;
}

bool AnyGadget(const std::vector<int> &values) {
    for (const GadgetFeature &g : GadgetFeatures()) {
        if (const size_t at = FeatureIndex(g.name); at < values.size() && values[at]) {
            return true;
        }
    }
    return false;
}

void AddProgramFeatures(std::vector<recomp::FeatureInfo> features) {
    ProgramFeatures().insert(ProgramFeatures().end(), features.begin(), features.end());
}

const std::vector<recomp::FeatureInfo> &AllFeatures() {
    static const std::vector<recomp::FeatureInfo> all = [] {
        std::vector<recomp::FeatureInfo> list = ThisGame().features;
        if (!ThisGame().readouts.empty()) {
            // (a choice of side, Off and Left the old off and on: a settings file from before means the same)
            list.push_back({"readouts", kTrainingPage, "Scoring readouts",
                            std::string("The counters the game keeps and does not show, read from its memory as it plays. Shown down "
                                        "the left or the right of the picture, clear of the game's own counters on the other: ") +
                                (ThisGame().readoutsWhat ? ThisGame().readoutsWhat : "") + ".",
                            0, {"Off", "Left", "Right"}});
        }
        // (match replays, port/match_replay.h: for a game that says when a round is fought; the Replays tab's switch, and the
        // Replay viewer page's controls bar and each readout's own switches, below, shown while a match is watched)
        if (ThisGame().playing) {
            list.push_back({"match_replays", "Replays", "Keep my matches",
                            "Every match you play, offline or online, is kept as a small file (the latest 60), and listed "
                            "below to watch again: stopped, a frame at a time, rewound, slowed, with the hit boxes and "
                            "readouts if you like, and to take over either side from any moment. Not in training.",
                            recomp::kFeatureEnhanced, {}});
            list.push_back({"replay_bar", "Replay viewer", "Controls bar",
                            "The bar at the bottom while a replay plays: where it is, the rounds, and the controls. Shown "
                            "while you use it (and while stopped) and out of the way after a few seconds, always, or never.",
                            0, {"Shown while used", "Always", "Hidden"}});
        }
        // (the Board page's, from game.cfg, after the game's own; the Controls page's autofire after the toolkit's:
        // runtime/board_settings.h)
        const std::vector<recomp::FeatureInfo> board = BoardSettingFeatures(), autofire = AutofireFeatures();
        list.insert(list.end(), board.begin(), board.end());
        // (no Neo Geo game was made for a monitor on its side: the settings for turning the picture are left out, and
        // autofire, a shooting game's)
        for (const recomp::FeatureInfo &f : ToolkitFeatures()) {
            if (f.name != "screen" && f.name != "menu_orientation" && f.name != "scanline_direction") {
                list.push_back(f);
            }
        }
        for (const GadgetFeature &g : GadgetFeatures()) {
            list.push_back({g.name, kGadgetsPage, g.title, g.description, 0, {}});
        }
#ifndef __ANDROID__
        // (port/side_art.h: what fills the space beside the picture. No game here has pictures of its own made for it yet,
        // game.cfg's side_art_N: its covers, recomp-common/game_covers.h, or a blur of the game. Kept by name)
        list.push_back({"side_art", kSideArtPage, "Side art",
                        "What fills the space beside the picture in a wide window: the game's cover, or a blur of the game "
                        "itself. On: one each side. Split: one cover across both sides, its left half on the left and its right "
                        "half on the right. Covers are the launcher's (Tools > Covers); your own left.png, right.png or split.png in "
                        "side-art/ in the game's folder is shown instead. Blurred game: each side shows the game's own picture as it "
                        "plays, enlarged to cover the side, blurred and dimmed (drawn by the graphics card, nothing read back: no "
                        "lag). With the gadgets on too, each picture fits below their panels.",
                        0, {"Off", "On", "Split", "Blurred game"}, {"off", "on", "split", "blur"}});
        // (how wide Blurred game's blur is: port/backdrop.h's BackdropDivisor; changed live, as Side art is)
        list.push_back({"side_art_blur", kSideArtPage, "Side art blur",
                        "With Side art on Blurred game: how blurred the sides are. Medium: the game still made out behind "
                        "the blur. Light: half as blurred, the game plainer. Heavy: twice as blurred, its shapes soft.",
                        0, {"Medium", "Light", "Heavy"}});
        list.push_back({"side_art_size", kSideArtPage, "Side art size",
                        "Fit: each picture whole, as large as fits, over a blurred copy of itself. Fill: made as large as "
                        "fills the side, cut where it is larger.",
                        0, {"Fit", "Fill"}});
        list.push_back({"side_art_picture", kSideArtPage, "Side art picture",
                        "Cover: the cover the launcher shows for the game, on both sides. Two covers: its next cover on the right, "
                        "where it has more than one.",
                        0, {"Cover", "Two covers"}, {"cover", "covers"}});
#endif
        list.insert(list.end(), ProgramFeatures().begin(), ProgramFeatures().end());
        // (the Replay viewer page's switch for each training readout the game has, as it is, in a category of its own: on or
        // off while a match is watched whatever the training page says; hit boxes and the input display on by default in the
        // enhanced preset, as cps2recomp has them)
        if (ThisGame().playing) {
            static const std::map<std::string, std::string> kTitles = {
                {"hit_boxes", "Hit boxes"}, {"input_display", "Input display"}, {"training_history", "Input history"},
                {"training_frame_data", "Frame data"}, {"training_frame_meter", "Frame meter"}, {"training_combo", "Combo readout"}};
            const size_t count = list.size();
            for (const char *shown : kReplayShown) {
                for (size_t i = 0; i < count; i++) {
                    if (list[i].name != shown) {
                        continue;
                    }
                    recomp::FeatureInfo viewer = list[i];
                    viewer.name = std::string("replay_") + shown;
                    viewer.category = "Replay viewer";
                    viewer.title = kTitles.at(shown);
                    // (a readout the training page has on by default, "On" first, is a plain switch here, off unless switched on:
                    // port/main.cpp's ReplayView turns it back into the readout's own choice)
                    if (viewer.choices.size() == 2 && viewer.choices[0] == "On") {
                        viewer.choices.clear();
                    }
                    viewer.flags = (viewer.flags & ~(recomp::kFeatureSession | recomp::kFeatureOwn | recomp::kFeatureExclusive)) |
                                   (!strcmp(shown, "hit_boxes") || !strcmp(shown, "input_display") ? +recomp::kFeatureEnhanced : 0u);
                    list.push_back(viewer);
                    break;
                }
            }
        }
        return list;
    }();
    return all;
}

const char *const kReplayShown[] = {"hit_boxes", "input_display", "training_history", "training_frame_data", "training_frame_meter",
                                    "training_combo"};

namespace {
    bool g_watching = false, g_looking = false;
}
void SetWatching(bool on) {
    g_watching = on;
}
bool Watching() {
    return g_watching;
}
void SetLooking(bool on) {
    g_looking = on;
}
bool Looking() {
    return g_looking;
}

size_t FeatureIndex(ToolkitFeature feature) {
    // (by name: the list has features only some builds have, touch_controls on Android, so a place in it is not the
    // enum's)
    static const char *const kNames[] = {"screen", "scaling", "shader", "scanline_direction", "run_ahead", "early_frame", "one_frame_less", "input_lag",
                                         "practice_point", "rewind", "fast_forward", "input_display", "speed_readout", "slowdown"};
    static_assert(sizeof kNames / sizeof kNames[0] == static_cast<size_t>(ToolkitFeature::Slowdown) + 1);
    static const std::vector<size_t> at = [] {
        std::vector<size_t> list;
        for (const char *name : kNames) {
            list.push_back(FeatureIndex(std::string(name)));
        }
        return list;
    }();
    return at[static_cast<size_t>(feature)];
}

size_t FeatureIndex(const std::string &name) {
    for (size_t i = 0; i < AllFeatures().size(); i++) {
        if (AllFeatures()[i].name == name) {
            return i;
        }
    }
    return AllFeatures().size();
}

namespace {
    std::string g_savesDir;
}

void SetSavesDir(const std::string &dir) {
    g_savesDir = dir;
}

namespace {
    std::vector<std::pair<size_t, int>> g_changes;
}
void SetFeatureValue(const std::string &name, int value) {
    if (const size_t at = FeatureIndex(name); at < AllFeatures().size()) {
        g_changes.push_back({at, value});
    }
}
bool TakeFeatureValue(size_t &at, int &value) {
    if (g_changes.empty()) {
        return false;
    }
    at = g_changes.front().first;
    value = g_changes.front().second;
    g_changes.erase(g_changes.begin());
    return true;
}
const std::string &SavesDir() {
    return g_savesDir;
}

} // namespace neogecomp
