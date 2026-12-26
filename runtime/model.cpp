// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp; from cps2recomp's model/model.cpp.
#include "model.h"

#include "colour_editor.h"
#include "image_files.h"
#include "model_panel.h"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <iterator>
#include <mutex>
#include <thread>

namespace neogecomp::model {

namespace {
    constexpr int kWidth = NeoVideo::kWidth, kHeight = NeoVideo::kHeight;
    // The "Size" choice, in quarters: the character's own size first (the default), then larger, and round to the smaller
    constexpr int kSizes[] = {4, 6, 8, 12, 16, 24, 32, 48, 64, 100, 1, 2, 3};
    // The "Speed" choice: how many times longer an animation's frames are shown
    constexpr int kSlowBy[] = {1, 2, 4, 8};
    constexpr int kFramesASecond = 60;
    constexpr int kNamedFor = 120;                    // frames an animation's name is shown for after it changes
    constexpr int kLongestFrame = 3 * kFramesASecond; // a frame the game holds longer is shown for this
    constexpr int kHeldFirst = 20, kHeldEvery = 8;    // frames a direction is held before it repeats, and between repeats
    constexpr int kFasterAfter = 90, kFasterEvery = 3; //   and held longer still
    constexpr int kSettledFor = 24;                   // frames a character or stage chosen is left alone before it is gone to
    constexpr int kArrivedFor = 90;                   // frames of the round before the viewer shows (the round's call over)
    // The exports: frames of the game each frame of an animation is shown for before its picture is taken (the sprites on
    // show are the ones written a frame before), the most frames an animation is taken to, the most a sheet has across,
    // how long what was saved is said for, and the sizes
    constexpr int kSettleFrames = 4, kMostExportFrames = 256, kSheetAcross = 8, kSaidFor = 4 * kFramesASecond;
    constexpr int kExportSizes[] = {1, 2, 3, 4, 6, 8, 12, 16};
    // The plain backgrounds, after the stages (the green for a video editor's key)
    struct PlainColour {
        const char *name;
        uint32_t colour;
    };
    constexpr PlainColour kPlain[] = {{"White", 0xFFFFFFFFu}, {"Black", 0xFF000000u}, {"Grey", 0xFF808080u}, {"Green", 0xFF40B100u}};
    constexpr int kPlainCount = static_cast<int>(std::size(kPlain));
    constexpr int kPanelShift = 44; // how far right the larger sizes are drawn while the panel is at the left
    constexpr int kPanStep = 3;     // pixels of the picture a frame the view is moved

    Description g_d;
    int g_choices = 0;      // the "Animation" choice's count: standing and every list's
    int g_firstCommand = 0; // the page's commands in Game::commands: these, in turn
    enum { kStart, kLeave, kReset, kSavePicture, kSaveAnimation, kShowFolder, kCommands };

    enum Choice { kCharacter, kBackground, kSize, kAnimation, kPlayAll, kSpeed, kRepeat, kPanelOn, kExportSize, kExportSvg, kRows };
    constexpr const char *kNames[kRows] = {"model_character", "model_background", "model_size", "model_animation", "model_all",
                                           "model_speed", "model_repeat", "model_panel",
                                           "model_export_size", "model_export_svg"};
    size_t g_at[kRows] = {};

    struct Frame {
        uint32_t at;
        int time;
    };
    struct State {
        int character = 0;  // who the viewer was begun with (the choice)
        int stage = 0;      //   and on which stage (what is shown may be a plain colour)
        int background = 0; // (the choice shown now)
        bool begun = false; // (there, the character put in its place)
        int readyFor = 0;   // frames the round has been under way
        // The animation shown (0: none, the character stands): its choice, its frames, the frame shown, how long that one
        // has left, and how long the last is still held for before the animation starts again
        int choice = 0;
        std::vector<Frame> frames;
        int from = 0; // (the frame it goes on from after its last)
        int frame = 0, left = 0, held = 0;
        std::vector<int> all; // every animation the character has
        int named = 0;        // frames the animation's name is still shown for
        int anchorX = kWidth / 2, anchorY = kHeight - 24; // where the character stands in the picture about to be made
        int size = 4;
        bool seen = false; // the character was in the last picture made
        int exportWanted = 0; // (kSavePicture or kSaveAnimation: asked for, made after the next frame)
        std::string said;
        int saidFor = 0;
        int changedFor = 0; // frames since a character or stage was chosen that is not the one here
    } g;
    // What the player does with the viewer, kept as it begins again with another character
    enum Row { kRowCharacter, kRowBackground, kRowSize, kRowAnimation, kRowFrame, kRowAll, kRowSpeed, kRowRepeat, kRowPicture, kRowSaveAll, kPanelRows };
    struct Ui {
        bool playing = false; // the controls are the character's, not the panel's
        bool paused = false;
        int row = kRowAnimation;
        int panX = 0, panY = 0;
        uint64_t readAt = ~0ull;           // the board's frame the controls were last taken in
        uint32_t held = 0, before = 0;     // player 1's controls (with kUiStart), this frame and the last
        uint32_t way = 0;                  // the direction held, and for how many frames
        int wayFor = 0;
        // (the colour editor's) A colour being pointed at on the character: where in the picture, and what was chosen before; and
        // whether the view was moved while B was held (a press of it that moved nothing undoes)
        bool picking = false, moved = false;
        int pickX = 0, pickY = 0, pickBefore = 0;
        bool undo = false; // (B was held the frame before)
        int hintFor = 0;                   // frames the hints of the panel put away, or of playing, are still shown for
    } ui;
    constexpr uint32_t kUiStart = 1u << 16;
    constexpr int kHintFor = 4 * kFramesASecond;

    bool g_editing = false;  // the viewer is the colour editor's
    int g_editCommand = -1;  // the editor's own commands in Game::commands (none: -1): these, in turn
    enum { kEditStart, kEditFolder, kEditReload, kEditCommands };

    int Value(const std::vector<int> &values, Choice c) {
        return g_at[c] < values.size() ? values[g_at[c]] : 0;
    }
    template<size_t N> int Pick(const int (&from)[N], int value) {
        return from[std::clamp(value, 0, static_cast<int>(N) - 1)];
    }
    int Stages() {
        return static_cast<int>(g_d.stages.size());
    }
    bool Plain() {
        return g.background >= Stages();
    }
    int Character(const std::vector<int> &values) {
        return std::clamp(Value(values, kCharacter), 0, static_cast<int>(g_d.characters.size()) - 1);
    }
    int Background(const std::vector<int> &values) {
        return std::clamp(Value(values, kBackground), 0, Stages() + kPlainCount - 1);
    }

    // --- The animations ---
    uint32_t AnimationAt(const Board &b, int choice) {
        return choice >= 1 && choice < g_choices ? g_d.animationAt(b, g.character, (choice - 1) / g_d.perList, (choice - 1) % g_d.perList) : 0;
    }
    // The animation after `choice` (or before it) that the character has, going round from the last to the first
    int Step(int choice, int by) {
        if (g.all.empty()) {
            return 0;
        }
        const int count = static_cast<int>(g.all.size());
        const auto at = std::lower_bound(g.all.begin(), g.all.end(), choice);
        const int place = static_cast<int>(at - g.all.begin()) + (by > 0 && (at == g.all.end() || *at != choice) ? -1 : 0);
        return g.all[static_cast<size_t>(((place + by) % count + count) % count)];
    }
    int FrameTime(const Board &b, uint32_t frame) {
        return std::clamp(g_d.frameTime(b, g.character, frame), 1, kLongestFrame);
    }
    std::string AnimationName(int choice) {
        return std::string(1, static_cast<char>('A' + (choice - 1) / g_d.perList)) + std::to_string((choice - 1) % g_d.perList);
    }

    void SetChoice(std::vector<int> &values, Choice c, int value) {
        if (g_at[c] < values.size() && values[g_at[c]] != value) {
            values[g_at[c]] = value;
            SetFeatureValue(kNames[c], value);
        }
    }
    // The animation of a choice taken up from its first frame (0: the character stands)
    void Take(Board &b, int choice) {
        const uint32_t first = AnimationAt(b, choice);
        g.frames.clear();
        g.frame = g.held = g.from = 0;
        g.choice = first ? choice : 0;
        g.named = first ? kNamedFor : 0;
        for (uint32_t at = first; at && static_cast<int>(g.frames.size()) < kMostExportFrames;) {
            g.frames.push_back({at, FrameTime(b, at)});
            const uint32_t next = g_d.nextFrame(b, g.character, at);
            if (next <= at) {
                // (its end, or back to an earlier frame)
                for (size_t n = 0; next && n < g.frames.size(); n++) {
                    if (g.frames[n].at == next) {
                        g.from = static_cast<int>(n);
                    }
                }
                break;
            }
            at = next;
        }
        if (first) {
            g.left = g.frames[0].time;
        } else {
            g_d.showFrame(b, g.character, 0);
        }
    }
    int SlowBy(const std::vector<int> &values) {
        return Pick(kSlowBy, Value(values, kSpeed));
    }

    // The animation chosen, shown: gone through, and its frame put in the fighter's block
    void ShowAnimation(Board &b, std::vector<int> &values) {
        const bool all = Value(values, kPlayAll) > 0 && !ui.playing;
        int choice = ui.playing ? 0 : std::clamp(Value(values, kAnimation), 0, g_choices - 1);
        // (one the character has not got: the next it has; "Play all" with nothing chosen: the first)
        if (choice ? !std::binary_search(g.all.begin(), g.all.end(), choice) : all) {
            choice = Step(choice, 1);
            SetChoice(values, kAnimation, choice);
        }
        const int slowBy = SlowBy(values);
        if (choice != g.choice) {
            Take(b, choice);
            g.left *= slowBy;
        } else if (g.choice && !ui.paused) {
            const int last = static_cast<int>(g.frames.size()) - 1;
            const auto go = [&](int frame) {
                g.frame = frame;
                g.left = g.frames[static_cast<size_t>(frame)].time * slowBy;
            };
            g.left = std::min(g.left, g.frames[static_cast<size_t>(g.frame)].time * slowBy); // (made faster in its middle)
            if (g.held > 0) {
                if (--g.held == 0) {
                    go(0);
                }
            } else if (--g.left <= 0) {
                // (the frame's time is up. After the last: again, after the wait chosen; or with "Play all" the next one)
                const int wait = std::clamp(Value(values, kRepeat), 0, 10) * kFramesASecond;
                if (g.frame < last) {
                    go(g.frame + 1);
                } else if (all && !(wait && g.held == 0)) {
                    choice = Step(choice, 1);
                    SetChoice(values, kAnimation, choice);
                    Take(b, choice);
                    g.left *= slowBy;
                } else if (wait) {
                    g.held = wait;
                } else {
                    go(g.from);
                }
            }
        }
        if (g.choice) {
            g_d.showFrame(b, g.character, g.frames[static_cast<size_t>(g.frame)].at);
        }
    }

    // --- The panel ---
    // What the panel shows, for whoever draws it: made once a frame
    Panel g_panel;
    int Ordered(const std::vector<int> &values) { // (the size chosen, by its place from the smallest)
        const int size = Pick(kSizes, Value(values, kSize));
        return static_cast<int>(std::count_if(std::begin(kSizes), std::end(kSizes), [&](int s) { return s < size; }));
    }
    void SetOrdered(std::vector<int> &values, int place) {
        for (size_t n = 0; n < std::size(kSizes); n++) {
            if (std::count_if(std::begin(kSizes), std::end(kSizes), [&](int s) { return s < kSizes[n]; }) ==
                std::clamp(place, 0, static_cast<int>(std::size(kSizes)) - 1)) {
                SetChoice(values, kSize, static_cast<int>(n));
            }
        }
    }
    int Choices(Choice c) {
        const std::vector<std::string> &names = AllFeatures()[g_at[c]].choices;
        return names.empty() ? 2 : static_cast<int>(names.size());
    }
    // A row's choice changed by one, round from the last to the first
    void Turn(std::vector<int> &values, Choice c, int by) {
        const int count = Choices(c);
        SetChoice(values, c, ((Value(values, c) + by) % count + count) % count);
    }
    void StepAnimation(std::vector<int> &values, int by) {
        SetChoice(values, kAnimation, Step(std::clamp(Value(values, kAnimation), 0, g_choices - 1), by));
    }
    void Change(std::vector<int> &values, int row, int by) {
        switch (row) {
        case kRowCharacter: Turn(values, kCharacter, by); break;
        case kRowBackground: Turn(values, kBackground, by); break;
        case kRowSize: SetOrdered(values, Ordered(values) + by); break;
        case kRowAnimation: {
            // (standing is before the first and after the last)
            const int now = Value(values, kAnimation);
            const bool end = !g.all.empty() && now == (by > 0 ? g.all.back() : g.all.front());
            if (end) {
                SetChoice(values, kAnimation, 0);
            } else if (!now && !g.all.empty()) {
                SetChoice(values, kAnimation, by > 0 ? g.all.front() : g.all.back());
            } else {
                StepAnimation(values, by);
            }
            break;
        }
        case kRowFrame:
            if (g.choice) {
                const int count = static_cast<int>(g.frames.size());
                ui.paused = true;
                g.held = 0;
                g.frame = ((g.frame + by) % count + count) % count;
                g.left = g.frames[static_cast<size_t>(g.frame)].time * SlowBy(values);
            }
            break;
        case kRowAll: Turn(values, kPlayAll, by); break;
        case kRowSpeed: Turn(values, kSpeed, by); break;
        case kRowRepeat: Turn(values, kRepeat, by); break;
        default: break;
        }
    }

    // Where in the parts of the picture the board made a place of the one shown is from: false, from none
    bool SourceOf(int x, int y, int &sourceX, int &sourceY) {
        // Each pixel of the picture looks at the character's, so many quarters to a pixel, about where the character stands
        // (its feet for the smaller sizes; for the larger ones a place in its middle, put in the middle of the picture, so
        // that it is not all legs)
        const bool large = g.size > 8;
        const int fromX = g.anchorX, fromY = g.anchorY - (large ? g_d.largeLift : 0);
        const int toX = (large ? kWidth / 2 : g.anchorX) + ui.panX + (g_panel.shown && (g.size > 4 || g_editing) ? kPanelShift : 0);
        const int toY = (large ? kHeight / 2 : g.anchorY) + ui.panY;
        const auto back = [](int to, int about, int from) { // (rounded down, for places left of or above `about` too)
            const int quarters = (to - about) * 4 + 2;
            return from + (quarters >= 0 ? quarters / g.size : -((-quarters + g.size - 1) / g.size));
        };
        sourceX = back(x, toX, fromX);
        sourceY = back(y, toY, fromY);
        return sourceX >= 0 && sourceX < kWidth && sourceY >= 0 && sourceY < kHeight;
    }
    // One direction at a time: at a press, and again while held, faster after a while. Whether it is time for it
    bool Repeats(uint32_t stick) {
        const bool one = stick == kInUp || stick == kInDown || stick == kInLeft || stick == kInRight;
        ui.wayFor = one && stick == ui.way ? ui.wayFor + 1 : 0;
        const bool fresh = one && stick != ui.way;
        ui.way = stick;
        const int every = ui.wayFor >= kFasterAfter ? kFasterEvery : kHeldEvery;
        return fresh || (one && ui.wayFor >= kHeldFirst && (ui.wayFor - kHeldFirst) % every == 0);
    }

    // The colour editor's rows that are the viewer's, by colour_editor::FighterRow
    int ViewerRow(int row) {
        switch (row) {
        case colour_editor::kCharacter: return kRowCharacter;
        case colour_editor::kBackground: return kRowBackground;
        case colour_editor::kSize: return kRowSize;
        case colour_editor::kAnimation: return kRowAnimation;
        case colour_editor::kFrame: return kRowFrame;
        case colour_editor::kSpeed: return kRowSpeed;
        default: return -1;
        }
    }
    // A colour pointed at on the character: the mark moved, and what is under it chosen as it goes
    void SteerPick(const Board &b, uint32_t stick, uint32_t pressed) {
        if (pressed & (kInButton1 | kInButton2)) {
            ui.picking = false;
            if (pressed & kInButton2) {
                colour_editor::Choose(b, ui.pickBefore);
            }
            ui.moved = true; // (this press of B is spent)
            return;
        }
        ui.wayFor = stick ? ui.wayFor + 1 : 0;
        // (a pixel at a press, then slowly, then faster)
        const int by = ui.wayFor == 1 ? 1 : ui.wayFor < 12 ? 0 : ui.wayFor < 40 ? 1 : 3;
        ui.pickX = std::clamp(ui.pickX + (stick & kInRight ? by : stick & kInLeft ? -by : 0), 0, kWidth - 1);
        ui.pickY = std::clamp(ui.pickY + (stick & kInDown ? by : stick & kInUp ? -by : 0), 0, kHeight - 1);
        int x = 0, y = 0;
        const std::vector<uint16_t> &entries = b.video.parts.modelEntry;
        if (SourceOf(ui.pickX, ui.pickY, x, y) && entries.size() == static_cast<size_t>(kWidth) * kHeight) {
            if (const int entry = entries[static_cast<size_t>(y) * kWidth + x]) {
                // (any of the team's, where all of it is loaded: the same character each time)
                const colours::Description &c = colours::TheDescription();
                const int own = entry - c.firstPalette[0] * colours::kInRow;
                colour_editor::Point(b, c.places > 1 && own >= 0 && own < c.places * c.placeSize * colours::kInRow ? own % (c.placeSize * colours::kInRow) : own);
            }
        }
    }
    void SteerEditor(Board &b, std::vector<int> &values, uint32_t pressed) {
        const uint32_t stick = ui.held & (kInUp | kInDown | kInLeft | kInRight);
        colour_editor::Compare((ui.held & kInButton3) != 0);
        if (ui.picking) {
            SteerPick(b, stick, pressed);
            return;
        }
        if (pressed & kInButton2) {
            ui.moved = false;
        }
        if (ui.held & kInButton2) {
            ui.moved = ui.moved || stick;
            ui.panX = std::clamp(ui.panX + (stick & kInRight ? -kPanStep : stick & kInLeft ? kPanStep : 0), -30 * g.size, 30 * g.size);
            ui.panY = std::clamp(ui.panY + (stick & kInDown ? -kPanStep : stick & kInUp ? kPanStep : 0), -30 * g.size, 30 * g.size);
            ui.way = stick;
            ui.wayFor = 0;
            ui.undo = true;
            return;
        }
        if (ui.undo && !ui.moved) {
            colour_editor::Undo(b); // (let go of, having moved nothing)
        }
        ui.undo = false;
        if (pressed & kInButton4) {
            colour_editor::NextPage();
            ui.hintFor = kHintFor;
        }
        const colour_editor::Page page = colour_editor::ShownPage();
        if (pressed & kInButton1) {
            if (page == colour_editor::kColours || page == colour_editor::kSet) {
                if (!colour_editor::Act(b)) {
                    // (held still, and the mark put on the character's middle)
                    ui.picking = true;
                    ui.paused = ui.paused || g.choice;
                    ui.pickBefore = colour_editor::Chosen();
                    const bool large = g.size > 8;
                    ui.pickX = std::clamp((large ? kWidth / 2 : g.anchorX) + ui.panX + kPanelShift, 0, kWidth - 1);
                    ui.pickY = std::clamp((large ? kHeight / 2 : g.anchorY - 55 * g.size / 4) + ui.panY, 0, kHeight - 1);
                    ui.wayFor = 0;
                    return;
                }
            } else if (g.choice) {
                ui.paused = !ui.paused;
            }
        }
        const bool held = ui.wayFor > 0;
        if (!Repeats(stick)) {
            return;
        }
        const int across = stick == kInRight ? 1 : stick == kInLeft ? -1 : 0, down = stick == kInDown ? 1 : stick == kInUp ? -1 : 0;
        if (page == colour_editor::kHidden) {
            Change(values, across ? (ui.paused ? kRowFrame : kRowAnimation) : kRowSize, across ? across : -down);
        } else if (down) {
            for (size_t n = 0; n < g_panel.rows.size(); n++) {
                colour_editor::Down(down);
                const size_t row = static_cast<size_t>(colour_editor::Row());
                if (row >= g_panel.rows.size() || !g_panel.rows[row].dim) {
                    break;
                }
            }
        } else if (page != colour_editor::kFighter) {
            colour_editor::Across(b, across, held && ui.wayFor > 0);
        } else if (colour_editor::Row() == colour_editor::kButton) {
            colour_editor::StepButton(b, across);
        } else {
            Change(values, ViewerRow(colour_editor::Row()), across);
        }
    }

    // Player 1's controls, a frame of them: the panel's, or none of them while the character is being played
    void Steer(Board &b, std::vector<int> &values) {
        const uint32_t pressed = ui.held & ~ui.before;
        ui.before = ui.held;
        if (ui.held == ~0u) { // (the viewer's first frame, the controls not read yet: they would move the view)
            return;
        }
        if (ui.hintFor > 0) {
            ui.hintFor--;
        }
        if (pressed & kUiStart) {
            ui.playing = !ui.playing;
            ui.paused = false;
            ui.hintFor = kHintFor;
            ui.picking = false;
            colour_editor::Compare(false);
        }
        if (ui.playing) {
            return;
        }
        if (g_editing) {
            SteerEditor(b, values, pressed);
            return;
        }
        const uint32_t stick = ui.held & (kInUp | kInDown | kInLeft | kInRight);
        if (ui.held & kInButton2) {
            // (held: the stick moves the view)
            ui.panX = std::clamp(ui.panX + (stick & kInRight ? -kPanStep : stick & kInLeft ? kPanStep : 0), -30 * g.size, 30 * g.size);
            ui.panY = std::clamp(ui.panY + (stick & kInDown ? -kPanStep : stick & kInUp ? kPanStep : 0), -30 * g.size, 30 * g.size);
            ui.way = stick;
            ui.wayFor = 0;
            return;
        }
        const bool shown = Value(values, kPanelOn) == 0;
        if (pressed & kInButton4) {
            SetChoice(values, kPanelOn, shown ? 1 : 0);
            ui.hintFor = kHintFor;
        }
        if (pressed & kInButton3) {
            ui.panX = ui.panY = 0;
            g_d.begin(b); // (and the character back in the middle of the stage)
        }
        if (pressed & kInButton1) {
            if (shown && (ui.row == kRowPicture || ui.row == kRowSaveAll)) {
                g.exportWanted = ui.row == kRowPicture ? kSavePicture : kSaveAnimation;
            } else if (g.choice) {
                ui.paused = !ui.paused;
            }
        }
        if (!Repeats(stick)) {
            return;
        }
        const int across = stick == kInRight ? 1 : stick == kInLeft ? -1 : 0, down = stick == kInDown ? 1 : stick == kInUp ? -1 : 0;
        if (shown) {
            for (int n = 0; down && n < kPanelRows; n++) { // (past the rows with nothing to change just now)
                ui.row = (ui.row + down + kPanelRows) % kPanelRows;
                if (static_cast<size_t>(ui.row) >= g_panel.rows.size() || !g_panel.rows[static_cast<size_t>(ui.row)].dim) {
                    break;
                }
            }
            if (across) {
                Change(values, ui.row, across);
            }
        } else if (across) {
            Change(values, ui.paused ? kRowFrame : kRowAnimation, across);
        } else {
            Change(values, kRowSize, -down);
        }
    }

    void MakePanel(const Board &b, const std::vector<int> &values) {
        Panel p;
        const auto named = [&](Choice c) {
            const std::vector<std::string> &names = AllFeatures()[g_at[c]].choices;
            const int value = Value(values, c);
            return names.empty() ? std::string(value ? "On" : "Off") : names[static_cast<size_t>(std::clamp(value, 0, static_cast<int>(names.size()) - 1))];
        };
        p.shown = !ui.playing && (g_editing ? colour_editor::ShownPage() != colour_editor::kHidden : Value(values, kPanelOn) == 0);
        if (g.saidFor > 0) {
            p.note = g.said;
        }
        if (ui.playing) {
            if (ui.hintFor) {
                p.hints = {{"START", g_editing ? "Back to the editor" : "Back to the viewer"}};
            }
        } else if (!p.shown) {
            if (ui.hintFor) {
                p.hints = {{"D", g_editing ? "Fighter" : "Panel"}, {"<>", ui.paused ? "Frame" : "Animation"}, {"^v", "Size"}, {"A", ui.paused ? "Play" : "Pause"}};
            }
            if (g.named > 0 && g.choice && p.note.empty()) {
                p.note = AnimationName(g.choice);
            }
        } else {
            const bool save = ui.row == kRowPicture || ui.row == kRowSaveAll;
            p.hints = {{"A", save ? "Save" : ui.paused ? "Play" : "Pause"}, {"B+stick", "Move"}, {"C", "Centre"}, {"D", "Hide"}, {"START", "Control them"}};
            p.title = "Model viewer";
            const int place = static_cast<int>(std::lower_bound(g.all.begin(), g.all.end(), g.choice) - g.all.begin()) + 1;
            std::string frame = "-";
            if (g.choice) {
                frame = std::to_string(g.frame + 1) + "/" + std::to_string(g.frames.size()) + "  " +
                        std::to_string(g.frames[static_cast<size_t>(g.frame)].time) + "f" + (ui.paused ? "  Paused" : "");
                for (const Frame &f : g.frames) {
                    p.times.push_back(f.time);
                }
                p.frame = g.frame;
                p.paused = ui.paused;
            }
            p.chosen = ui.row;
            p.rows.resize(kPanelRows);
            p.rows[kRowCharacter] = {"Character", g_d.characters[static_cast<size_t>(Character(values))]};
            p.rows[kRowBackground] = {"Background", named(kBackground)};
            p.rows[kRowSize] = {"Size", named(kSize)};
            p.rows[kRowAnimation] = {"Animation", g.choice ? AnimationName(g.choice) + "  " + std::to_string(place) + "/" + std::to_string(g.all.size()) : "Standing", false, true};
            p.rows[kRowFrame] = {"Frame", frame, !g.choice};
            p.rows[kRowAll] = {"Play all", named(kPlayAll)};
            p.rows[kRowSpeed] = {"Speed", named(kSpeed)};
            p.rows[kRowRepeat] = {"Repeat after", named(kRepeat)};
            p.rows[kRowPicture] = {"Save picture", "", false, true};
            p.rows[kRowSaveAll] = {"Save animation", "", !g.choice};
            for (const auto &[row, choice] : {std::pair{kRowCharacter, kCharacter}, {kRowBackground, kBackground}, {kRowSize, kSize}, {kRowAnimation, kAnimation},
                                              {kRowAll, kPlayAll}, {kRowSpeed, kSpeed}, {kRowRepeat, kRepeat}}) {
                p.rows[static_cast<size_t>(row)].changed = Value(values, choice) != 0;
            }
            p.rows[kRowFrame].changed = g.choice && ui.paused;
            if (g_editing) {
                std::vector<Panel::Row> rows(colour_editor::kFighterRows);
                for (int row = 0; row < colour_editor::kFighterRows; row++) {
                    if (const int own = ViewerRow(row); own >= 0) {
                        rows[static_cast<size_t>(row)] = p.rows[static_cast<size_t>(own)];
                    }
                }
                p.title = colour_editor::kPage;
                colour_editor::Fill(b, p, std::move(rows));
                const colour_editor::Page page = colour_editor::ShownPage();
                if (page != colour_editor::kFighter) {
                    p.times.clear();
                }
                if (ui.picking) {
                    p.hints = {{"STICK", "Point at a colour"}, {"A", "Take it"}, {"B", "Back"}};
                } else {
                    const bool acts = page == colour_editor::kSet || (page == colour_editor::kColours && p.rows[static_cast<size_t>(p.chosen)].value.empty());
                    p.hints = {{"A", acts ? "Do it" : page == colour_editor::kColours ? "Point" : ui.paused ? "Play" : "Pause"}, {"B", "Undo"}, {"D", "Page"},
                               {"C", "Original"}, {"B+stick", "Move"}, {"START", "Play"}};
                }
            }
        }
        g_panel = std::move(p);
    }

    // --- The picture ---
    // The frame's picture made: the stage (or a plain colour), and the character over it at the size wanted
    void Compose(void *of, uint32_t *picture) {
        const NeoVideo::Parts &parts = static_cast<Board *>(of)->video.parts;
        const size_t size = static_cast<size_t>(kWidth) * kHeight;
        if (parts.stage.size() < size || parts.model.size() < size) {
            return;
        }
        g.seen = std::any_of(parts.model.begin(), parts.model.end(), [](uint32_t p) { return p != 0; });
        if (Plain()) {
            std::fill(picture, picture + size, kPlain[g.background - Stages()].colour);
        } else {
            std::copy_n(parts.stage.begin(), size, picture);
        }
        for (int y = 0; y < kHeight; y++) {
            for (int x = 0; x < kWidth; x++) {
                int sourceX = 0, sourceY = 0;
                if (!SourceOf(x, y, sourceX, sourceY)) {
                    continue;
                }
                const size_t at = static_cast<size_t>(sourceY) * kWidth + sourceX;
                if (parts.model[at]) {
                    // (over all of the stage, what it has in front of the fighters too: the whole character is seen)
                    picture[static_cast<size_t>(y) * kWidth + x] = parts.model[at];
                }
            }
        }
        if (g_editing && ui.picking) {
            // (the mark: a cross open in its middle, white with black about it)
            for (int pass = 0; pass < 2; pass++) {
                for (int n = -7; n <= 7; n++) {
                    if (std::abs(n) < 3) {
                        continue;
                    }
                    for (int side = pass ? 0 : -1; side <= (pass ? 0 : 1); side++) {
                        for (const auto &[x, y] : {std::pair{ui.pickX + n, ui.pickY + side}, {ui.pickX + side, ui.pickY + n}}) {
                            if (x >= 0 && x < kWidth && y >= 0 && y < kHeight) {
                                picture[static_cast<size_t>(y) * kWidth + x] = pass ? 0xFFFFFFFFu : 0xFF000000u;
                            }
                        }
                    }
                }
            }
        }
    }

    // --- The exports: the picture shown, or every frame of the animation shown, as files in the player's folder ---

    struct Taken {
        std::vector<uint32_t> pixels;
        int anchorX = 0, anchorY = 0;
        int time = 0; // sixtieths of a second it is shown for
    };

    // A UTF-8 name as a path (a folder with an accent, on Windows)
    std::filesystem::path PathOf(const std::string &text) {
        return std::filesystem::path(std::u8string(text.begin(), text.end()));
    }
    std::string ExportsFolder() {
        return (SavesDir().empty() ? std::string(".") : SavesDir()) + "/exports/";
    }
    std::string CharacterName() {
        std::string name = g_d.characters[static_cast<size_t>(g.character)];
        while (!name.empty() && (name.back() == '.' || name.back() == ' ')) {
            name.pop_back(); // (Windows will not have them at the end)
        }
        return name;
    }

    // What was saved, said over the picture: from the frame, or from the thread writing the files
    std::mutex g_sayLock;
    std::string g_toSay;
    bool g_saying = false;
    std::atomic<bool> g_writing{false}; // (an export's files are being written)
    void Say(const std::string &text) {
        std::lock_guard<std::mutex> lock(g_sayLock);
        g_toSay = text;
        g_saying = true;
        fprintf(stderr, "model viewer: %s\n", text.c_str());
    }
    void TakeSaid() {
        std::lock_guard<std::mutex> lock(g_sayLock);
        if (g_saying) {
            g.said = g_toSay;
            g.saidFor = g_writing ? 1 << 30 : kSaidFor; // ("saving" stays until it is done)
            g_saying = false;
        } else if (g.saidFor > 0) {
            g.saidFor--;
        }
    }

    // Frames taken as pictures of one size, the character standing in the same place in each: as small as holds all of
    // them, at the board's own size (made larger as they are written). (anchorX and anchorY: where it stands in them.)
    std::vector<image_files::Picture> Cut(const std::vector<Taken> &taken, int &anchorX, int &anchorY) {
        int left = 1 << 20, top = 1 << 20, right = -(1 << 20), bottom = -(1 << 20); // (from the anchor)
        for (const Taken &one : taken) {
            for (int y = 0; y < kHeight; y++) {
                for (int x = 0; x < kWidth; x++) {
                    if (one.pixels[static_cast<size_t>(y) * kWidth + x]) {
                        left = std::min(left, x - one.anchorX);
                        right = std::max(right, x - one.anchorX);
                        top = std::min(top, y - one.anchorY);
                        bottom = std::max(bottom, y - one.anchorY);
                    }
                }
            }
        }
        std::vector<image_files::Picture> pictures;
        if (right < left) {
            return pictures; // (nothing drawn in any of them)
        }
        anchorX = -left;
        anchorY = -top;
        for (const Taken &one : taken) {
            image_files::Picture picture;
            picture.width = right - left + 1;
            picture.height = bottom - top + 1;
            picture.pixels.assign(static_cast<size_t>(picture.width) * picture.height, 0);
            for (int y = 0; y < picture.height; y++) {
                for (int x = 0; x < picture.width; x++) {
                    const int fromX = x + left + one.anchorX, fromY = y + top + one.anchorY;
                    if (fromX >= 0 && fromX < kWidth && fromY >= 0 && fromY < kHeight) {
                        picture.pixels[static_cast<size_t>(y) * picture.width + x] = one.pixels[static_cast<size_t>(fromY) * kWidth + fromX];
                    }
                }
            }
            pictures.push_back(std::move(picture));
        }
        return pictures;
    }

    // The picture shown: the character as it is now, by itself
    void ExportPicture(const Board &b, const std::vector<int> &values) {
        if (!g.seen) {
            Say("NOTHING TO SAVE: THE CHARACTER IS NOT SHOWN");
            return;
        }
        int anchorX = 0, anchorY = 0;
        const std::vector<image_files::Picture> pictures = Cut({{b.video.parts.model, g.anchorX, g.anchorY, 0}}, anchorX, anchorY);
        const std::string folder = ExportsFolder(), name = CharacterName() + (g.choice ? " " + AnimationName(g.choice) : "");
        std::error_code error;
        std::filesystem::create_directories(PathOf(folder), error);
        std::string file = name;
        for (int n = 2; std::filesystem::exists(PathOf(folder + file + ".png"), error); n++) {
            file = name + " " + std::to_string(n);
        }
        const bool saved = !pictures.empty() && image_files::WritePng(folder + file + ".png", pictures[0], Pick(kExportSizes, Value(values, kExportSize)));
        const bool svg = saved && Value(values, kExportSvg) > 0;
        if (svg) {
            const int size = Pick(kExportSizes, Value(values, kExportSize));
            if (!image_files::WriteSvg(folder + file + ".svg", pictures[0], pictures[0].width * size, pictures[0].height * size)) {
                Say("NOT SAVED");
                return;
            }
        }
        Say(saved ? "SAVED  exports/" + file + (svg ? ".png .svg" : ".png") : "NOT SAVED");
    }

    // Every frame of the animation shown, each put in the fighter's block and the game run until the picture is its; the
    // board is then put back as it was. From its first frame to its end, or to where it goes back to an earlier one
    void ExportAnimation(Board &b, const std::vector<int> &values) {
        if (!g.choice) {
            Say("CHOOSE AN ANIMATION TO SAVE (STANDING IS THE GAME'S OWN)");
            return;
        }
        std::vector<Taken> taken;
        b.KeepNow(true, 0); // (online play's place, which is not on here)
        const size_t sound = b.SoundOut().size();
        const auto made = b.video.parts.made;
        b.video.parts.made = nullptr;
        for (const Frame &frame : g.frames) {
            Taken one;
            for (int n = 0; n < kSettleFrames; n++) {
                g_d.keep(b, false);
                g_d.showFrame(b, g.character, frame.at);
                g_d.anchor(b, one.anchorX, one.anchorY);
                b.inputs[0] = b.inputs[1] = b.system = 0;
                b.RunFrame();
            }
            one.pixels = b.video.parts.model;
            one.time = frame.time;
            taken.push_back(std::move(one));
        }
        b.video.parts.made = made;
        b.SoundOut().resize(std::min(sound, b.SoundOut().size()));
        b.PutBack(0);
        int anchorX = 0, anchorY = 0;
        std::vector<image_files::Picture> pictures = Cut(taken, anchorX, anchorY);
        if (pictures.empty()) {
            Say("NOTHING TO SAVE: THE CHARACTER IS NOT DRAWN IN IT");
            return;
        }
        // (a folder of its own: "name", or "name 2" and on if there is one already)
        const std::string animation = AnimationName(g.choice), name = CharacterName() + " " + animation;
        std::string shown = name;
        std::error_code error;
        for (int n = 2; std::filesystem::exists(PathOf(ExportsFolder() + shown), error); n++) {
            shown = name + " " + std::to_string(n);
        }
        const std::string folder = ExportsFolder() + shown + "/";
        std::filesystem::create_directories(PathOf(folder), error);
        if (error) {
            Say("NOT SAVED: NO FOLDER");
            return;
        }
        // (the animated files play at the viewer's speed; the frames' own times, in animation.json, stay the game's)
        const bool svg = Value(values, kExportSvg) > 0;
        const int slowBy = SlowBy(values), size = Pick(kExportSizes, Value(values, kExportSize));
        const int wide = pictures[0].width, tall = pictures[0].height, count = static_cast<int>(pictures.size());
        std::vector<int> times;
        std::string frames;
        for (int n = 0; n < count; n++) {
            times.push_back(taken[static_cast<size_t>(n)].time * slowBy);
            char line[96];
            snprintf(line, sizeof line, "%s    {\"file\": \"frame %02d.png\", \"time\": %d}", n ? ",\n" : "", n, taken[static_cast<size_t>(n)].time);
            frames += line;
        }
        // (the sheet: the frames in rows of up to eight, left to right)
        image_files::Picture sheet;
        const int across = std::min(count, kSheetAcross);
        sheet.width = wide * across;
        sheet.height = tall * ((count + kSheetAcross - 1) / kSheetAcross);
        sheet.pixels.assign(static_cast<size_t>(sheet.width) * sheet.height, 0);
        for (int n = 0; n < count; n++) {
            for (int y = 0; y < tall; y++) {
                std::copy_n(&pictures[static_cast<size_t>(n)].pixels[static_cast<size_t>(y) * wide], wide,
                            &sheet.pixels[static_cast<size_t>(n / kSheetAcross * tall + y) * sheet.width + n % kSheetAcross * wide]);
            }
        }
        char head[320];
        snprintf(head, sizeof head,
                 "  \"frames per second\": 60,\n  \"animated files slowed by\": %d,\n  \"scale\": %d,\n  \"width\": %d,\n  \"height\": %d,\n"
                 "  \"anchor\": {\"x\": %d, \"y\": %d},\n  \"sheet columns\": %d,\n  \"frames\": [\n",
                 slowBy, size, wide * size, tall * size, anchorX * size, anchorY * size, across);
        const std::string json = "{\n  \"character\": \"" + CharacterName() + "\",\n  \"animation\": \"" + animation + "\",\n" + head + frames + "\n  ]\n}\n";
        // (the files written on a thread of their own: at the larger sizes they take a while, and the viewer goes on)
        g_writing = true;
        Say("SAVING " + std::to_string(count) + " FRAMES...");
        std::thread([folder, name, shown, size, json, times, count, svg, pictures = std::move(pictures), sheet = std::move(sheet)] {
            bool ok = true;
            char file[32];
            for (int n = 0; n < count; n++) {
                snprintf(file, sizeof file, "frame %02d.png", n);
                ok = image_files::WritePng(folder + file, pictures[static_cast<size_t>(n)], size) && ok;
                if (svg) {
                    const image_files::Picture &picture = pictures[static_cast<size_t>(n)];
                    snprintf(file, sizeof file, "frame %02d.svg", n);
                    ok = image_files::WriteSvg(folder + file, picture, picture.width * size, picture.height * size) && ok;
                }
            }
            if (svg) {
                ok = image_files::WriteSvg(folder + "sheet.svg", sheet, sheet.width * size, sheet.height * size) && ok;
            }
            ok = image_files::WritePng(folder + "sheet.png", sheet, size) && ok;
            ok = image_files::WriteApng(folder + name + ".png", pictures, times, size) && ok;
            ok = image_files::WriteGif(folder + name + ".gif", pictures, times, size) && ok;
            ok = image_files::WriteAll(folder + "animation.json", std::vector<uint8_t>(json.begin(), json.end())) && ok;
            g_writing = false;
            Say(ok ? "SAVED " + std::to_string(count) + " FRAMES  exports/" + shown : "NOT ALL SAVED  exports/" + shown);
        }).detach();
    }

    // --- The check's words (tools/check_model_viewer.sh: NEOGECOMP_REPORT_MODEL=1) ---
    // Each animation as it is left, "model: A34 20 2": the frames it was shown for and how many of them had nothing drawn.
    // Once "Play all" is back at its first, "model: round", an animation with something drawn is saved and the run is
    // over; "model: lost": the round went away under the viewer (the game began again), and it is over at once
    enum class Reporting { Not, Shown, Round, Saving, Over } g_reporting = Reporting::Not;
    bool ToReport() {
        static const bool report = getenv("NEOGECOMP_REPORT_MODEL") != nullptr;
        return report;
    }
    void Report(Board &b) {
        static int first = 0, shown = 0, frames = 0, empty = 0;
        static std::array<int, 256> pixels{};
        if (!ToReport() || !b.video.parts.on) { // (off: still on the way to the round)
            return;
        }
        if (g_reporting == Reporting::Not) {
            g_reporting = Reporting::Shown;
        }
        // (the picture just made is of the frame before: the animation then shown has it still)
        frames++;
        empty += !g.seen;
        if (frames > 1) { // (the first is the last one's still)
            for (const uint16_t entry : b.video.parts.modelEntry) {
                pixels[entry >> 4 & 0xFF]++;
            }
        }
        if (g.choice != shown) {
            if (shown) {
                printf("model: %s %d %d", AnimationName(shown).c_str(), frames, empty);
                for (size_t n = 1; n < pixels.size(); n++) { // (and the palettes it had: tools/colour_parts.py)
                    if (pixels[n]) {
                        printf(" %zX:%d", n, pixels[n]);
                    }
                }
                printf("\n");
                if (g_reporting == Reporting::Shown && g.choice == first) {
                    printf("model: round\n");
                    g_reporting = Reporting::Round;
                }
            }
            first = first ? first : g.choice;
            shown = g.choice;
            frames = empty = 0;
            pixels.fill(0);
        }
        if (g_reporting == Reporting::Round && g.seen && frames > kSettleFrames) { // (its own by now, not the last one's)
            Command(b, g_firstCommand + kSaveAnimation);
            g_reporting = Reporting::Saving;
        } else if (g_reporting == Reporting::Saving && !g.exportWanted && g.saidFor > 0 && !g.said.starts_with("SAVING")) {
            g_reporting = Reporting::Over;
        }
    }
} // namespace

bool Reported() {
    return g_reporting == Reporting::Over;
}
bool IsStart(int which) {
    return !g_d.characters.empty() && (which == g_firstCommand + kStart || (g_editCommand >= 0 && which == g_editCommand + kEditStart));
}
void Starting(int which) {
    g_editing = g_editCommand >= 0 && which == g_editCommand + kEditStart;
}
int StartCommand() {
    return g_firstCommand + kStart;
}
bool Command(Board &b, int which) {
    if (g_editCommand >= 0 && which > g_editCommand + kEditStart && which < g_editCommand + kEditCommands) {
        if (which == g_editCommand + kEditReload) {
            const bool on = colour_editor::On();
            colour_editor::End(b); // (what was changed is written first)
            colours::Reload();
            if (on) {
                colour_editor::Begin(b, g.character);
            }
        }
        return true;
    }
    const int row = which - g_firstCommand;
    if (g_d.characters.empty() || row <= kLeave || row >= kCommands) {
        return false;
    }
    if (row == kReset) {
        for (const char *name : kNames) {
            SetFeatureValue(name, 0);
        }
    } else if (row != kShowFolder) {
        g.exportWanted = row;
    }
    return true;
}
std::string CommandFolder(int which) {
    if (g_editCommand >= 0 && which == g_editCommand + kEditFolder) {
        std::error_code error;
        std::filesystem::create_directories(PathOf(colours::Folder()), error);
        return colours::Folder();
    }
    if (g_d.characters.empty() || which != g_firstCommand + kShowFolder) {
        return "";
    }
    std::error_code error;
    std::filesystem::create_directories(PathOf(ExportsFolder()), error);
    return ExportsFolder();
}

void Begin(const std::vector<int> &values, bool again) {
    const int stage = g.stage;
    const std::string said = g.said;
    const int saidFor = g.saidFor;
    g = State();
    g.character = Character(values);
    g.background = Background(values);
    g.stage = !Plain() ? g.background : again ? stage : 0;
    if (again) {
        g.said = said;
        g.saidFor = saidFor;
    } else {
        ui = Ui();
    }
    ui.picking = false;
}
uint32_t Key() {
    return static_cast<uint32_t>(g.character) | static_cast<uint32_t>(g.stage) << 8;
}
bool Changed(const std::vector<int> &values) {
    // (a plain background needs no other stage)
    const int background = Background(values);
    const bool changed = Character(values) != g.character || (background < Stages() && background != g.stage);
    g.changedFor = changed ? g.changedFor + 1 : 0;
    return g.changedFor > kSettledFor;
}

void Choose(Board &b) {
    g_d.choose(b, g.character, g.stage);
}
bool ChooseMatch(Board &b, int character, int stage) {
    if (!g_d.choose || g_d.ready(b)) {
        return true;
    }
    g_d.choose(b, character, stage);
    return false;
}
uint32_t Presses(uint64_t frame) {
    const int at = static_cast<int>(frame % 40);
    return at < g_d.press ? static_cast<uint32_t>(kInButton1) : g_d.walk && at >= 20 && at < 26 ? static_cast<uint32_t>(kInDown) : 0u;
}
int StageCount() {
    return static_cast<int>(g_d.stages.size());
}
bool Arrived(Board &b) {
    g.readyFor = g_d.ready(b) ? g.readyFor + 1 : 0;
    return g.readyFor > kArrivedFor;
}

void TakeControls(Board &b) {
    if (ui.readAt != b.frame) {
        ui.readAt = b.frame;
        ui.held = (b.inputs[0] & 0xFFu) | (b.system & kSysStart1 ? kUiStart : 0u);
    }
    b.inputs[1] = 0;
    b.system &= ~static_cast<uint32_t>(kSysStart1 | kSysStart2);
    if (!ui.playing) {
        b.inputs[0] = 0;
    }
}

int SlowedBy(const std::vector<int> &values) {
    return ui.playing ? SlowBy(values) : 1;
}

void BeforeFrame(Board &b, const std::vector<int> &given) {
    std::vector<int> values = given; // (with what the panel changes this frame)
    if (!g.begun) {
        g.begun = true;
        g_d.begin(b);
        for (int choice = 1; choice < g_choices; choice++) {
            if (AnimationAt(b, choice)) {
                g.all.push_back(choice);
            }
        }
        ui.held = ui.before = ~0u; // (what is held as it begins is let go first)
        if (g_editing) {
            colour_editor::Begin(b, g.character);
        } else {
            colour_editor::End(b);
        }
    } else {
        Steer(b, values);
    }
    if (g_editing) {
        // (the part chosen, shown by the animation that has it)
        if (const int wanted = colour_editor::WantedAnimation(); wanted >= -1) {
            SetChoice(values, kAnimation, wanted + 1);
            ui.paused = false;
        }
        if (colour_editor::WantsPicture()) {
            g.exportWanted = kSavePicture;
        }
        if (const std::string said = colour_editor::Said(); !said.empty()) {
            Say(said);
        }
        colour_editor::Frame(b);
    }
    if (Background(values) == g.stage || Background(values) >= Stages()) {
        g.background = Background(values);
    }
    g.size = Pick(kSizes, Value(values, kSize));
    // (where the board has it, at its own size, and on a floor: a shadow may be in its character's own palettes)
    const bool own = g.size == 4 && !ui.panX && !ui.panY && !Plain();
    NeoVideo::Parts &parts = b.video.parts;
    parts.on = true;
    parts.kind = g_d.kind;
    parts.made = Compose;
    parts.of = &b;
    b.oneFrameLess = false; // (its picture is of a frame not run yet: the viewer's is made of what it knows of this one)
    // (where the character stands in the picture this frame makes: as the last left it)
    g_d.anchor(b, g.anchorX, g.anchorY);
    g_d.keep(b, own);
    ShowAnimation(b, values);
    MakePanel(b, values);
}

const Panel &ShownPanel() {
    return g_panel;
}

void AfterFrame(Board &b, const std::vector<int> &values) {
    if (const int wanted = g.exportWanted; wanted && !Looking()) {
        g.exportWanted = 0;
        if (wanted == kSaveAnimation && g_writing) {
            Say("STILL SAVING THE LAST ONE");
        } else if (wanted == kSavePicture) {
            ExportPicture(b, values);
        } else {
            ExportAnimation(b, values);
        }
    }
    if (g.named > 0) {
        g.named--;
    }
    TakeSaid();
    Report(b);
}

void Off(Board &b, bool going) {
    if (g_reporting != Reporting::Not && g_reporting != Reporting::Over) {
        printf("model: lost at frame %llu\n", static_cast<unsigned long long>(b.frame));
        g_reporting = Reporting::Over;
    }
    if (b.video.parts.on) {
        b.video.parts = {};
        g.choice = 0;
    }
    if (g_editing) {
        colours::Preview(nullptr); // (until the editor is at its character again: its colours are not another's)
    }
    if (!going) {
        colour_editor::End(b);
    }
    g_panel = Panel();
    if (g.saidFor > 0) {
        g_panel.note = g.said;
    }
    if (g.exportWanted) {
        g.exportWanted = 0;
        Say("START THE VIEWER FIRST");
    }
    TakeSaid();
}

void Register(const Description &description, Game &game, bool editor) {
    g_d = description;
    g_choices = 1 + g_d.lists * g_d.perList;
    g_firstCommand = static_cast<int>(game.commands.size());
    game.pages.push_back({kPage, kModesPage,
                          "One character by itself, on a stage or a plain colour, at any size, standing or going through any of its "
                          "animations a frame at a time.",
                          false});
    game.pages.push_back({kExportPage, kPage, "Save the character shown, or every frame of the animation shown, as pictures and a GIF.", false});
    game.commands.push_back({kPage, "Start",
                             "Shows the character chosen below by itself, with a panel to go through everything here on the picture "
                             "itself. Start on the controls plays as the character, and goes back to the panel."});
    game.commands.push_back({kPage, "Leave the viewer", "Ends the viewer: the game starts again from its beginning."});
    game.commands.push_back({kPage, "Reset options",
                             "Puts every choice of this page back: the first character and stage, its own size, standing, full speed, "
                             "repeating at once, one animation only."});
    game.commands.push_back({kExportPage, "Save picture",
                             "Saves the character as it is shown now, by itself on nothing, as a PNG in the exports folder beside your "
                             "saves, at the export size chosen on this page."});
    game.commands.push_back({kExportPage, "Save animation",
                             "Saves every frame of the animation shown, by itself on nothing, in a folder of its own in the exports "
                             "folder beside your saves: each frame as a PNG, all of them on one sheet, a looping animated PNG and GIF "
                             "with the game's own timing (slowed as the viewer's Speed is), and a list of the frames' times for other "
                             "programs."});
    game.commands.push_back({kExportPage, "Show pictures folder",
                             "Opens the exports folder beside your saves (where Save picture and Save animation write) in your file "
                             "manager."});
    if (editor) {
        g_editCommand = static_cast<int>(game.commands.size());
        game.pages.push_back({colour_editor::kPage, kModesPage,
                              "A character's colours changed while you watch: point at one on the character, and slide it and its shades to another.",
                              false});
        game.commands.push_back({colour_editor::kPage, "Start",
                                 "The model viewer's character with a panel to change its colours, a set for each button that chooses it. What you make "
                                 "is kept as you go and used in every fight (Display, Custom colours). Start on the controls tries it in play."});
        game.commands.push_back({colour_editor::kPage, "Show palettes folder",
                                 "Opens the folder your colours are kept in, a text file a character, to share them or put in someone else's."});
        game.commands.push_back({colour_editor::kPage, "Load colour files again", "Reads the palettes folder again, for files changed while the game runs."});
    }
    std::vector<std::string> backgrounds(g_d.stages.begin(), g_d.stages.end()), animations = {"Standing"};
    for (const PlainColour &plain : kPlain) {
        backgrounds.push_back(plain.name);
    }
    for (int choice = 1; choice < g_choices; choice++) {
        animations.push_back(AnimationName(choice));
    }
    const auto add = [&](Choice c, const char *page, const char *title, const char *words, std::vector<std::string> choices) {
        g_at[c] = game.features.size();
        // (for this run only: the launcher has no use for them, and a viewer begins as its page says each time)
        game.features.push_back({kNames[c], page, title, words, recomp::kFeatureSession, std::move(choices)});
    };
    add(kCharacter, kPage, "Character", "Who is shown. Changed while viewing, the viewer starts again with them.",
        {g_d.characters.begin(), g_d.characters.end()});
    add(kBackground, kPage, "Background", "The stage behind the character, or a plain colour (Green: for a video editor to take out).", std::move(backgrounds));
    add(kSize, kPage, "Size", "How large the character is shown: the game's own size, up to 25 times it, or down to a quarter.",
        {"1x", "1.5x", "2x", "3x", "4x", "6x", "8x", "12x", "16x", "25x", "0.25x", "0.5x", "0.75x"});
    add(kAnimation, kPage, "Animation",
        "What the character does: stands as in a fight, or goes through one of its animations over and over. They are named by a "
        "letter and a number (B34), the game's own number for each; the ones a character has not got are passed over.",
        std::move(animations));
    add(kPlayAll, kPage, "Play all", "Every animation the character has, one after another, from the one chosen.", {});
    add(kSpeed, kPage, "Speed", "How fast the animations go, and the game while you play as the character.", {"Full", "1/2", "1/4", "1/8"});
    add(kRepeat, kPage, "Repeat after", "How long an animation's last frame stays before it starts again.",
        {"At once", "1 second", "2 seconds", "3 seconds", "4 seconds", "5 seconds", "6 seconds", "7 seconds", "8 seconds", "9 seconds", "10 seconds"});
    add(kPanelOn, kPage, "Panel", "The panel on the picture while viewing (the D button shows it and puts it away).", {"Shown", "Hidden"});
    add(kExportSize, kExportPage, "Export size", "How large the saved pictures are, the board's pixels kept square.",
        {"1x", "2x", "3x", "4x", "6x", "8x", "12x", "16x"});
    add(kExportSvg, kExportPage, "SVG pictures too", "An SVG beside each PNG, which scales to any size exactly.", {});
}

} // namespace neogecomp::model
