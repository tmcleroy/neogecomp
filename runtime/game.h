// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// What a game adds to the toolkit (games/<id>/src): its features (in the launcher, the menu and settings.ini, by
// recomp-common's rules) and what it does with them each frame.
#pragma once

#include "../machine/board.h"
#include "../machine/soundtrack.h"
#include "../recomp-common/menu.h"
#include "../recomp-common/settings.h"
#include "own_shader.h"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace neogecomp {

namespace model {
    struct Panel; // (model_panel.h)
}

// What can hit what, in the board's own pixels (its 320 x 224), as the game itself tests it: drawn over the picture
// by the "Hit boxes" training feature (each kind on or off, in a colour: runtime/hit_boxes.h)
struct HitBox {
    enum Kind : uint8_t {
        Hurt,       // where a fighter can be hit
        Attack,     // a fighter's attack, out this frame
        Guard,      // where an attack is guarded (the game's proximity guard)
        Push,       // the body that pushes the other fighter away
        Throw,      // a throw reaching out
        Throwable,  // where a fighter can be thrown
        ShotHurt,   // where a projectile can be hit (by another projectile)
        ShotAttack, // a projectile's attack
        // Shoot-'em-up boxes (spelunkomp/runtime/hit_boxes.h)
        Ship,       // the player's ship core hit box
        Bullet,     // an enemy bullet's hit point / box
        Body,       // an enemy's body (collides with ship / takes player shots)
        Shot,       // a player shot's hit box
        Ground,     // a ground enemy's hurt box (can be shot, doesn't collide with ship)
        // Run-and-gun boxes (runtime/runngun.h)
        Touch,      // what a soldier, a vehicle and solid things meet with
        Pickup,     // where a soldier takes an item or gets into a vehicle
        Zone,       // where a soldier sets something off (an enemy's attack, their own knife)
        kKinds
    };
    float x0, y0, x1, y1; // (from its top left x0, y0 up to x1, y1: those not in it)
    Kind kind;
    uint8_t owner = 2; // (the fighter whose box it is: 0 or 1; 2 not known, a projectile's)
    // A box on the ground of a game seen from above at an angle (Viewpoint): the four-sided shape inside x0, y0 to x1, y1
    // whose top corner is this far across it (0 to 1), its bottom corner as far from the other side, its right corner as far
    // up from the bottom and its left one as far down from the top. 0: the whole rectangle
    float slant = 0;
};
// The menu's page of modes (every game's: the training tools' page is under it, and a game's other modes' pages), and
// the training tools' page (the features' category)
constexpr const char *kModesPage = "Alternative modes", *kTrainingPage = "Training mode";
// The training dummy's page, under Training mode
constexpr const char *kDummyPage = "Dummy";
// The Gadgets page, under Display: framed panels in the margins beside the picture (port/gadgets.h)
constexpr const char *kGadgetsPage = "Gadgets";
// Side art's page, under the Display page: what fills the space beside the picture (port/side_art.h, port/backdrop.h)
constexpr const char *kSideArtPage = "Side art";

struct GadgetFeature {
    std::string name, title, description;
};
const std::vector<GadgetFeature> &GadgetFeatures();
bool AnyGadget(const std::vector<int> &values);

// (Game::unseen's bits besides player 1's controls: player 1's Start and a coin, held that frame)
constexpr int kUnseenStart = 1 << 16, kUnseenCoin = 1 << 17, kUnseenStart2 = 1 << 18;

// A scoring counter the game hides, for the "Scoring readouts" training feature (shown down the picture's left side):
// its name and how to read its value now ("": nothing to show, as between games)
struct Readout {
    const char *name;
    std::string (*value)(const Board &board);
};

// Words a game's tools write over the picture this frame (the training mode's readouts: the input history, the combo
// counter, the dummy's state): at x, y (fractions of the picture: its left, middle or right at x as `align` is -1, 0
// or 1; its top at y), in a colour (red in the low byte)
struct OverlayText {
    float x, y;
    int align;
    std::string words;
    uint32_t colour = 0xFFFFFFFFu;
};
// A filled box a game's tools draw over the picture (the frame meter's cells): from x0, y0 to x1, y1 in fractions of
// the picture, filled and edged in colours (red in the low byte, alpha in the high)
struct OverlayMark {
    float x0, y0, x1, y1;
    uint32_t fill, edge;
};

// A piece of the game's music, for a custom soundtrack (port/soundtrack.h): the player's file for it is named
// `<name>.ogg` (or `.flac`, `.mp3`, `.wav`), or `<number>.ogg`; `title` is what songs.txt shows; `once` is a piece
// the board plays once (a fanfare, a game over).
struct Song {
    uint16_t number;
    const char *name;
    const char *title;
    bool once = false;
};

// The game's Neo Geo CD version's soundtrack, for a custom soundtrack made from the player's disc
// (port/ngcd_soundtrack.h): the disc's audio tracks (each one's length in samples and CRC32, to know the disc by),
// which track each music command plays, and how each looping track loops. games/<id>/src/ngcd.h, written by
// tools/ngcd_tables.py.
struct CdSoundtrack {
    struct Track {
        uint8_t number;
        uint32_t samples; // (stereo samples, from its index 01 to the next track's pause)
        uint32_t crc;     // (of its 16-bit little-endian samples)
    };
    struct Song {
        uint16_t number; // the music command
        uint8_t track;
        bool once;       // played once (a fanfare); otherwise looped
    };
    // How a looping track goes from its loop's end back to its start: Cut, straight back (the loop's two ends are the
    // same music); otherwise over `blend` seconds, in which what comes after the end is faded into what comes after
    // the start: Blend as it is, Copy with the end's side taken `shift` samples later (a near copy of the start, lined
    // up) and the two kept at one loudness, Match with the end's side brought to the start's loudness (other music).
    enum class Join : uint8_t { Cut, Blend, Copy, Match };
    struct Loop {
        uint8_t track;
        uint32_t start, end; // in samples from the track's start
        Join join;
        int16_t shift;
    };
    // A song in two tracks (KOF '99's fights): at sample `at` of `track` it goes on at sample `from` of `with`, the same
    // music there; the loop's places count on into it.
    struct Next {
        uint8_t track, with;
        uint32_t at, from;
    };
    const char *disc = nullptr; // the disc's name, as Redump has it
    std::vector<Track> tracks;
    std::vector<Song> songs;
    std::vector<Loop> loops;
    std::vector<Next> next;
    int volume = 100;   // (percent) every song, against the board's sound effects
    float blend = 1.0f; // (seconds)
};

// The game's PlayStation 2 version's arranged soundtrack (SNK's NeoGeo Online Collection), for a custom soundtrack made
// from the player's disc (port/ps2_soundtrack.h). The disc's files are named for the music commands they are played
// for: `prefix`, the command's two digits and ".adx". games/<id>/src/ps2.h.
struct Ps2Soundtrack {
    struct File {
        uint16_t number;  // a music command whose file has another name
        const char *name; // (nullptr: none, the board's own music is played; "#40": the archive's file 40, the first being 0)
    };
    const char *disc = nullptr;     // the disc's name
    const char *archive = nullptr;  // the arranged music on it (none: no disc)
    const char *original = nullptr; // the original music, where it is an archive of its own
    std::string prefix;
    std::vector<File> files;
    int volume = 100; // (percent) every song, against the board's sound effects
};

struct Game {
    std::vector<recomp::FeatureInfo> features;
    // Before each frame, with each feature's value (in the order of `features`)
    void (*beforeFrame)(Board &board, const std::vector<int> &values) = nullptr;
    // The cartridge's own ports, where it has any: what answers on them, on every board, features or none
    void (*wire)(Board &board) = nullptr;
    // When the board is made (and made anew at a reset): the game's hooks put on its CPU
    void (*start)(Board &board) = nullptr;
    // Asked before each frame: -1, or (the game is being run to where a mode begins, unseen and as fast as the
    // machine goes) player 1's controls for the frame, with kUnseenStart / kUnseenCoin for the cabinet's
    int (*unseen)(Board &board, const std::vector<int> &values) = nullptr;
    // Begin a new game now (the in-game menu's "Begin at the stage"): asked just before the board is made anew, it
    // has `unseen` run the new board through its start-up, a coin and Start, to the beginning of the stage chosen
    void (*beginNow)() = nullptr;
    // The in-game menu opened (Start and Select together, Guide, the bar's button): a tap of Coin that came just before is
    // the menu's, not the game's
    void (*menuOpened)(Board &board) = nullptr;
    // After each frame, before its picture is shown
    void (*afterFrame)(Board &board, const std::vector<int> &values) = nullptr;
    // The hit boxes as the board is now (the feature "hit_boxes": the game's own test, read from its memory)
    void (*hitBoxes)(const Board &board, std::vector<HitBox> &out) = nullptr;
    // The same boxes as the game has them at full size, for a game that zooms its picture (the checks' measure of the
    // zoom: neogecomp-headless --box-log, tools/check_zoom_boxes.py); none: the game does not zoom
    void (*hitBoxesUnzoomed)(const Board &board, std::vector<HitBox> &out) = nullptr;
    // The game's own rows in the in-game menu that begin a new game its own way (an alternative mode, from its page):
    // `command` is told which was chosen just before the board is made anew, and has `unseen` run the new board to
    // where the mode begins; -1: the board is being made anew for something else (Reset, Begin at the stage: no mode)
    std::vector<recomp::MenuCommand> commands;
    void (*command)(int which) = nullptr;
    // True where the board made for that command is an MVS whatever the System mode says (a home console's game goes to
    // its own menus, not the arcade's start the command's run presses for: a training session)
    bool (*commandOnMvs)(int which) = nullptr;
    // Online (port/netplay.h's kResetTraining): the next board made is a training session for two players, each their
    // own side (no dummy, no choosing for both), run on unseen to the first choice of the match as `command`'s is
    void (*trainingTogether)() = nullptr;
    // A row of `commands` done to the board as it is, with no new board made (saving a picture): true if it was one of these
    bool (*commandNow)(Board &board, int which) = nullptr;
    // The folder a row of `commands` shows in the player's file manager (made if it was not there), or ""
    std::string (*commandFolder)(int which) = nullptr;
    // What a mode of the game shows over the picture in a panel of its own (the model viewer: runtime/model_panel.h)
    const model::Panel &(*panel)() = nullptr;
    // How many times slower than its own speed the game is to run now (the model viewer's Speed), 1 as ever
    int (*slowedBy)(const Board &board, const std::vector<int> &values) = nullptr;
    // True while no frame is to be run ahead of the game's own (run-ahead, Early frame): a mode that keeps things outside
    // the board from frame to frame
    bool (*noAhead)(const Board &board) = nullptr;
    // The features a command switches on as it begins (each by name, with its value): kept as the player's own
    std::vector<std::pair<std::string, int>> (*commandValues)(int which) = nullptr;
    // At the program's start, with each feature's value: a command of `commands` begun at once (the Start in setting's
    // Training), or -1
    int (*startCommand)(const std::vector<int> &values) = nullptr;
    // Words for the top of the picture this frame (an alternative mode's readout);
    // none: nothing shown
    std::string (*readout)(const Board &board) = nullptr;
    // The tools' words over the picture this frame (OverlayText), with each feature's value
    void (*overlay)(const Board &board, const std::vector<int> &values, std::vector<OverlayText> &out) = nullptr;
    void (*marks)(const Board &board, const std::vector<int> &values, std::vector<OverlayMark> &out) = nullptr;
    // After each frame: true where the tools want the practice point kept now (a training session's round beginning:
    // Start over goes back to it), unless the player has set one
    bool (*keepPoint)(const Board &board, const std::vector<int> &values) = nullptr;
    // Whether the practice point's keys work now though its feature is off (a training session's Start over)
    bool (*pointKeys)(const Board &board, const std::vector<int> &values) = nullptr;
    // Pages of the menu under others (the game's own, beside the standard ones): each a category of its features and
    // commands, its parent's page and what it says
    std::vector<recomp::MenuPage> pages;
    // Whether a training session is on (the board's own state: Start training begins one, a Reset ends it): the training
    // aids that change the game or show their readouts work only then (while a match replay is watched, those that only
    // show things also: Watching below), and the hit boxes are drawn only then. None: not a game with a training mode
    bool (*inTraining)(const Board &board) = nullptr;
    // Whether the game is played as the board has it, for a score to be kept (a Score attack): the player's own cheats
    // (port/user_cheats.h) are not made then. None: never
    bool (*noCheats)(const Board &board) = nullptr;
    // True while a game is being played (the ship is the player's), where the game's facts say so: the input lag
    // readout measures only then
    bool (*playing)(Board &board) = nullptr;
    // Each side's life now, as the game has it (a fighting game's: the winner of a match is the side with life left): the
    // match replay's list says it (port/match_replay.h)
    void (*lives)(const Board &board, int out[2]) = nullptr;
    // The round being fought, as the game counts it: 1 the first of a match, read while rounds are fought; 0 unknown. A
    // match replay ends where a round begins with a number below one its match has had: the next match, 1P against the
    // next opponent or a rematch (port/match_replay.h). None: the match ends as it does without it (a player's BIOS
    // mode changing, or a while with no round fought)
    int (*round)(const Board &board) = nullptr;
    // (KOF's team battles: Game::playing is true for the whole of one, so each a while after the last is a match of its own)
    bool roundIsMatch = false;
    // A number the game changes from one match to the next of a one-player game (its stage), where a round's number alone
    // does not part them: a round begun with another is a match of its own. None: not needed
    int (*match)(const Board &board) = nullptr;
    // A side the game's computer plays, given to a person (a match replay's side taken over: a one-player match's player 2
    // is the computer's, and reads no controls): written to the game's memory before each frame the side is taken, so the
    // game reads the side's controls as it does a second player's. None: every side reads its controls
    void (*givenToPerson)(Board &board, int side) = nullptr;
    // The scoring counters the game hides (gems, gauges, the hidden counter), read from its memory: with any, the
    // toolkit offers the feature "readouts" on the Training mode page
    std::vector<Readout> readouts;
    // (what the readouts feature's description says they are, after "Shown down the left of the picture: ")
    const char *readoutsWhat = nullptr;
    // The stage played (0 the first), while a player's game is played; -1 otherwise (the attract show's, the title)
    int (*stage)(const Board &board) = nullptr;
    // (the picture Side art's Follow the stage shows, "Stage N" N-1, where it is not `stage`'s: a game whose stages are
    // played in an order the player chooses has its pictures by place; none: `stage`)
    int (*stagePicture)(const Board &board) = nullptr;
    // For a custom soundtrack (machine/soundtrack.h, port/soundtrack.h): how the game's sound driver identifies
    // music commands, and optional friendly names for the songs (empty: songs are listed by hex command number).
    Soundtrack::Config soundtrack;
    std::vector<Song> songs;
    // A Neo Geo CD version's soundtrack, made from the player's disc (none: no disc)
    CdSoundtrack cd;
    // A PlayStation 2 version's, the same way
    Ps2Soundtrack ps2;
};
// The game's own (games/<id>/src)
const Game &ThisGame();

// (a port's own flag, recomp-common/settings.h's 16 to 1024: as cps2recomp's) Set on the launcher: the in-game menu
// shows it and can only put it back to its first choice (off). For a monitor's resolution, where a mode the monitor
// cannot take, chosen while playing, could harm it
constexpr unsigned kFeatureLauncherOnly = 1024;

// Every feature: the game's, then the toolkit's own (runtime/features.cpp), then the game program's
const std::vector<recomp::FeatureInfo> &AllFeatures();
// The game program's own features, after the toolkit's: the Arcade monitor page (port/main.cpp). Given once, before
// AllFeatures is first asked (the headless runners give none)
void AddProgramFeatures(std::vector<recomp::FeatureInfo> features);
// The Game page's subpage of the ways to less input lag than the board (run-ahead, early frame)
inline constexpr const char *kInputLatencyPage = "Input latency";

enum class ToolkitFeature { Screen, Scaling, Shader, ScanlineDirection, RunAhead, EarlyFrame, OneFrameLess, InputLag, PracticePoint, Rewind, FastForward, InputDisplay, SpeedReadout, Slowdown };
size_t FeatureIndex(ToolkitFeature feature);
// (the Shader feature's Your own: kYourOwnShader, runtime/own_shader.h)
size_t FeatureIndex(const std::string &name);

// A match replay is being watched (port/match_replay.h, port/main.cpp sets it): the training readouts that only show
// things (hit boxes, input history, frame data and its meter, the combo readout) are on there as the Replays tab's own
// switches have them, though no training session is on (runtime/fight.cpp reads it)
void SetWatching(bool on);
bool Watching();
// The frames the input lag's measure runs (port/main.cpp's lagStep: the stick pushed by nobody, the board put back after):
// what a game's tools keep outside the board is not theirs to write
void SetLooking(bool on);
bool Looking();
// The saves folder for this run (port/main.cpp sets it): for per-game records kept beside settings.ini (Score attack's
// best score). Empty in headless runs
void SetSavesDir(const std::string &dir);
const std::string &SavesDir();
// A feature's value changed by the game's tools (the model viewer's animation, stepped through with the stick): the port
// takes the changes before the next frame. For this run only: not written to settings.ini
void SetFeatureValue(const std::string &name, int value);
bool TakeFeatureValue(size_t &at, int &value);
// The training readouts that only show things, which the Replay viewer page has a switch of its own for, each the
// readout's feature with "replay_" before its name (runtime/features.cpp), taken for the readout while a match is watched
extern const char *const kReplayShown[6];

} // namespace neogecomp
