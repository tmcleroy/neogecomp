// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// The fighting games' free play and training mode (runtime/fight.h). What the tools keep from frame to frame is in the
// board's featureWords, kept and put back with the board's state, so run-ahead, rewind, Start over and online play's
// rollback see the same tools as the frames they go back to. The recordings themselves are kept here, written a frame
// at a place: a frame run again writes what it wrote before. What is only drawn (the frame meter's cells, the boxes as
// tested) is kept by frame number, so a frame run again draws what it drew.
#include "fight.h"

#include "hit_boxes.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace neogecomp::fight {

namespace {
    Facts g_facts;

    // The features this file adds, by what they are (their places in the game's list: g_at)
    enum Feature {
        kFreePlay,
        kClock, kHealth, kPower, kCombo, kHistory, kFrameData, kFrameMeter,
        kDummyDoes, kCoinKeys, kDummySlot, kRecordStart,
        kReplayStart, kDummyGuard, kDummyReversal, kReversalRandom, kStartIn, kSecret,
        kWide, kWalls, kSelectTime, kFeatures
    };
    int g_at[kFeatures];
    int Value(const std::vector<int> &values, Feature f) {
        const int at = g_at[f];
        return at >= 0 && static_cast<size_t>(at) < values.size() ? values[static_cast<size_t>(at)] : -1;
    }
    // (a choice's first is the default, as the menu has it: several of these are on at first)
    int Health(const std::vector<int> &v) { return Value(v, kHealth); } // 0 after each combo, 1 always full, 2 off
    bool PowerOn(const std::vector<int> &v) { return Value(v, kPower) == 0; }
    bool ComboOn(const std::vector<int> &v) { return Value(v, kCombo) == 0; }
    bool FrameDataOn(const std::vector<int> &v) { return Value(v, kFrameData) == 0; }
    bool FrameMeterOn(const std::vector<int> &v) { return Value(v, kFrameMeter) > 0; }
    bool CoinKeysOn(const std::vector<int> &v) { return Value(v, kCoinKeys) == 0; }
    // What the dummy is told to do (the Dummy page's one choice, in this order; the first: player 2's own controls)
    enum Way { kOwn, kStands, kCrouches, kJumps, kRecords, kReplays, kReplaysAny };
    Way MenuWay(const std::vector<int> &v) {
        return static_cast<Way>(std::clamp(Value(v, kDummyDoes), 0, static_cast<int>(kReplaysAny)));
    }
    enum Guard { kGuardOff, kGuardAlways, kGuardAfterHit, kGuardRandom, kGuardFirst, kGuardStanding, kGuardCrouching };
    enum Reversal { kReversalOff, kAfterGuarding, kAfterHit, kAfterEither };

    // What the tools keep (Board::featureWords)
    enum Kept {
        kSession,       // 1 in a training session (Start training, or Start in: Training; Reset and any other start end it),
                        // 2 in one online for two players (Game::trainingTogether); kViewer and what it shows, in the
                        // model viewer
        kWay,           // what the dummy is doing (Way: the Dummy page's row, or what Coin made of it)
        kMenuWay,       //   and the page's row as it was last seen (a change made there is the dummy's way from then on)
        kWayBefore,     //   what Coin's taps go back to
        kCountdown,     // frames before a recording starts to keep what player 1 does
        kChoosing,      // at the select screen, the side player 1's controls choose for (+1; 0 elsewhere), and what they held
        kHeldOver,      //   as the side last changed (not passed on until let go)
        kMeterNext, kMeterStart, kMeterIdle, // the frame meter: the next cell's place, where this exchange began, frames both were free
        kSystemBefore,  // player 1's Coin last frame (its edge)
        kTaps,          // frames since Coin was last tapped (low 16 bits) and taps since (high)
        kMode,          // 0, kRecording, kPlaying (again and again), kAnswering (once)
        kSlot,          // the recording kMode is about
        kAt,            // where recording or playback is
        kSecretSet,     // the bits of Facts::secretAt the Secret characters switch set (the game had them clear; once a
                        //   recording's length: read masked by secretBits)
        kSpare1,        // (a recording's length once; left, so that older save states still fit)
        kSelectClock,   // the select screen's time as last seen (its byte, 100 above it, the frames it has stood from bit 9 and its
                        //   steps let through from bit 16: Facts::selectClock)
        kGuardFor,      // frames the dummy still guards for (After a hit)
        kLifeBefore,    // each fighter's life last frame (16 bits each)
        kSinceHit1, kSinceHit2,          // frames since each fighter last took damage
        kComboDamage1, kComboHits1, kLastDamage1, kLastHits1, // the combo player 1 is taking, and the last one
        kComboDamage2, kComboHits2, kLastDamage2, kLastHits2,
        kRandom,
        kNoteFrames, kNote,
        kGuardThis,     // At random: whether this attack is guarded (decided as it begins); First hit only: not guarded yet
        kThreatFor,     // frames the threat lasts for yet (it is over once gone for a moment)
        kStepped,       // the frame (+1) the dummy's controls were last worked out for
        kOut,           // what the tools put in the game's controls this frame (kOut bits)
        kOutHeld,       //   the dummy's controls
        kTested,        // the frame (+1) the boxes were last read as the game tested them, and what they showed (kOutAttack
        kTestedBits,    //   bits)
        kFightingBefore, kPointKept, kClockSeen, // (Start over: its point kept once a round, as the round gets under way)
        kActBefore,     // each fighter's Act last frame (8 bits each)
        kMoveFrom1, kFirstOut1, kLastOut1, kHitAt1,  // player 1's move: when it began, its attack's first and last frames
        kMoveFrom2, kFirstOut2, kLastOut2, kHitAt2,  //   out, and when it hit or was guarded (frame + 1; 0 none)
        kFreeAt1, kFreeAt2,                          // when each fighter was last free again (frame + 1)
        kShown1, kShown2, kShownAdvantage, kShownWho, // the frame data shown: startup | active << 10 | recovery << 20,
                                                      // the advantage (+ 1000), whose move and how it ended
        kShownAt1, kShownAt2,                         // the frame (+1) each fighter's numbers were made (shown for kShownFor)
        kContact,       // each fighter's attack landing this frame (kOutAttack bits): out as the game tested it, gone after
        kGuardedAt,     // the frame (+1) the dummy last guarded an attack that landed
        kTestRounds,    // (checks, NEOGECOMP_TEST_KO: rounds begun, whether one was fought last frame, both lives were whole
        kTestFrames,    //   in it and one was not since; the frames of this one)
        kWords
    };
    static_assert(kWords <= 64, "Board::featureWords holds 64");
    constexpr uint32_t kRecording = 1, kPlaying = 2, kAnswering = 3;
    constexpr uint32_t kOutDummy = 1, kOutStillOne = 2, kOutNoCoin = 4, kOutChoosing = 8, kOutHeldOver = 16;
    // (kTestedBits: each fighter's attack or throw out, a projectile's attack out from each side)
    constexpr uint32_t kOutAttack1 = 1, kOutAttack2 = 2, kOutShot1 = 4, kOutShot2 = 8;
    const std::vector<int> *g_values = nullptr;
    constexpr uint32_t kMaxRecording = 60 * 30; // (half a minute each)
    std::vector<uint8_t> g_recordings[3] = {std::vector<uint8_t>(kMaxRecording), std::vector<uint8_t>(kMaxRecording),
                                            std::vector<uint8_t>(kMaxRecording)};
    // The recordings and their lengths are the program's, not the board's: Start over, rewind, a save state loaded or
    // training started again leave them as they are. One being made is kept apart and goes to its slot once it is over
    // (or left by going back to before it), so one with nothing pressed in it leaves the slot's as it was. The frames
    // the input lag's measure runs, its controls made up, write none of it (Looking)
    uint32_t g_lengths[3] = {};
    // The board's frame, in fours, each recording began on: a replay's passes start on the same beat, for some games
    // (Fatal Fury 2) do part of their work every other frame or every fourth, and a move begun off it goes another way than
    // it was recorded
    uint32_t g_phases[3] = {};
    struct Making {
        bool on = false;
        uint32_t slot = 0, length = 0;
        uint64_t begun = 0; // (the board's frame)
        uint32_t phase = 0; // (the board's frame, in fours, its first frame was made on: g_phases)
        std::vector<uint8_t> held = std::vector<uint8_t>(kMaxRecording);
    } g_making;
    enum Note { kNoteNone, kNoteRecording, kNoteRecorded, kNotePlaying, kNoteStopped, kNoteNothing };

    // The boxes as the game tested them (drawn), kept by frame
    struct Tested {
        uint64_t frame = ~0ull;
        std::vector<HitBox> boxes;
    } g_tested[4];

    bool Fighting(const Board &b) {
        return g_facts.fighting && g_facts.fighting(b);
    }
    // A training session is on (Start training, Start in: Training; kept with the board: a Reset or any other start ends it).
    // The tools that change the game, and the dummy, work only in one
    constexpr uint32_t kViewer = 3; // (the low byte; above it, model::Key: whose viewer it is)
    bool Training(const Board &b) {
        return b.featureWords[kSession] != 0 && (b.featureWords[kSession] & 0xFF) != kViewer;
    }
    // The model viewer is on, or on its way there
    bool Viewing(const Board &b) {
        return b.featureWords[kSession] == (kViewer | model::Key() << 8);
    }
    // (online, for two: each player their own side, no dummy)
    bool Together(const Board &b) {
        return b.featureWords[kSession] == 2;
    }
    // The readouts that only show things (the combo counter, the input history, the frame data and meter): in a session,
    // and while a match replay is watched, as their own switches say
    bool Showing(const Board &b) {
        return Training(b) || Watching();
    }
    Act ActOf(const Board &b, int player) {
        return g_facts.act ? g_facts.act(b, player) : Act::Free;
    }
    Act Before(const uint32_t *w, int player) {
        return static_cast<Act>((w[kActBefore] >> (8 * player)) & 0xFF);
    }
    uint32_t TestedBits(const std::vector<HitBox> &boxes) {
        uint32_t bits = 0;
        for (const HitBox &box : boxes) {
            if (box.owner > 1) {
                continue;
            }
            if (box.kind == HitBox::Attack || box.kind == HitBox::Throw) {
                bits |= box.owner ? kOutAttack2 : kOutAttack1;
            } else if (box.kind == HitBox::ShotAttack) {
                bits |= box.owner ? kOutShot2 : kOutShot1;
            }
        }
        return bits;
    }
    // What the boxes showed this frame: as the game tested them (its box test's hook), or, where it did not test them
    // this frame, as they are now
    uint32_t OutNow(const Board &b) {
        const uint32_t *w = b.featureWords;
        if (w[kTested] == static_cast<uint32_t>(b.frame + 1)) {
            return w[kTestedBits];
        }
        if (!g_facts.boxes) {
            return 0;
        }
        static std::vector<HitBox> boxes;
        boxes.clear();
        g_facts.boxes(b, boxes);
        return TestedBits(boxes);
    }

    // ---- The controls ----
    // Left and right swapped (a recording made on one side played on the other)
    uint8_t Mirrored(uint8_t held) {
        const uint8_t lr = held & (kInLeft | kInRight);
        return static_cast<uint8_t>((held & ~(kInLeft | kInRight)) | ((lr & kInLeft) ? kInRight : 0) | ((lr & kInRight) ? kInLeft : 0));
    }
    uint32_t NextRandom(Board &b) {
        uint32_t &r = b.featureWords[kRandom];
        r = r * 1103515245u + 12345u;
        return r >> 16;
    }
    void SetNote(Board &b, Note note) {
        b.featureWords[kNote] = note;
        b.featureWords[kNoteFrames] = 90;
    }
    uint32_t Length(uint32_t slot) {
        return g_lengths[std::min<uint32_t>(slot, 2)];
    }
    // (checks, tools/check_dummy.sh: NEOGECOMP_REPORT_DUMMY=1 says each recording made, its controls as FRAMESxBITS)
    bool ReportsDummy() {
        static const bool on = getenv("NEOGECOMP_REPORT_DUMMY") != nullptr;
        return on;
    }
    void ReportRecording(uint32_t slot, uint32_t length) {
        if (!ReportsDummy()) {
            return;
        }
        std::string line;
        for (uint32_t i = 0; i < length;) {
            uint32_t n = i;
            while (n < length && g_recordings[slot][n] == g_recordings[slot][i]) {
                n++;
            }
            char run[24];
            snprintf(run, sizeof run, " %ux%02X", n - i, g_recordings[slot][i]);
            line += run;
            i = n;
        }
        static std::string said; // (run-ahead's frames come to a recording's end first, and then the game's own)
        if (line != said) {
            fprintf(stderr, "dummy: recorded %u:%s\n", slot + 1, line.c_str());
            said = line;
        }
    }
    // The recording being made is over: put in its slot, without the standing about after the last press (which is only the
    // time it took to work the menu or Coin). False: nothing was pressed in it, and the slot keeps what it had
    bool KeepRecording(uint32_t slot, uint32_t length) {
        while (length && g_making.held[length - 1] == 0) {
            length--;
        }
        if (!Looking()) {
            g_making.on = false;
            if (length) {
                std::copy_n(g_making.held.begin(), length, g_recordings[slot].begin());
                g_lengths[slot] = length;
                g_phases[slot] = g_making.phase;
                ReportRecording(slot, length);
            }
        }
        return length != 0;
    }
    uint32_t ChosenSlot(const std::vector<int> &values) {
        return static_cast<uint32_t>(std::clamp(Value(values, kDummySlot), 0, 2));
    }
    // The recording to play: the chosen one, or (any: one of those made) one of those made, picked as playback begins
    uint32_t SlotToPlay(Board &b, const std::vector<int> &values, bool any) {
        if (!any) {
            return ChosenSlot(values);
        }
        uint32_t made[3], count = 0;
        for (uint32_t s = 0; s < 3; s++) {
            if (Length(s)) {
                made[count++] = s;
            }
        }
        return count ? made[NextRandom(b) % count] : ChosenSlot(values);
    }
    // Where a playback of a recording begins: its first press (Replays start: at the first press), or its beginning
    uint32_t First(uint32_t slot, const std::vector<int> &values) {
        const uint32_t length = Length(slot);
        uint32_t first = 0;
        if (Value(values, kReplayStart) == 0) {
            while (first < length && g_recordings[slot][first] == 0) {
                first++;
            }
        }
        return first < length ? first : 0;
    }
    void StartPlaying(Board &b, uint32_t mode, uint32_t slot, const std::vector<int> &values) {
        uint32_t *w = b.featureWords;
        w[kMode] = Length(slot) ? mode : 0;
        w[kSlot] = slot;
        w[kAt] = First(slot, values);
        // (checks: said once for each playback asked for, not each time round or in frames run again)
        static uint64_t saidAt = 0;
        if (ReportsDummy() && mode == kPlaying && w[kMode] && !Looking() && (b.frame > saidAt + 4 || b.frame + 4 < saidAt)) {
            fprintf(stderr, "dummy: playing %u\n", slot + 1);
        }
        if (mode == kPlaying && !Looking()) {
            saidAt = b.frame;
        }
    }

    // Start training (the Training mode page's command, and Start in's Training): the board made anew is a training
    // session (kSession, set as the board is made) and is run on unseen, Start pressed for player 1 and then player 2,
    // until the BIOS has both playing (its BIOS_PLAYER_MOD1 and 2, 10FDB6 and 10FDB7, 1 for a player in the game). The
    // game then shows its How to play (an MVS's, as a game begins), run through unseen with nothing pressed, to the first
    // choice of the match (KOF '97's mode, the others' characters): Facts::selectAfterJoin frames after both joined, the
    // same every time (nothing pressed)
    struct Run {
        bool on = false;      // (the run to the first choice is under way)
        uint32_t pending = 0; // (the next board made is a session's: its kSession)
        uint32_t frames = 0, joined = 0;
        bool begin = false; // (the model viewer's: its choices still to be taken)
        bool view = false; // (the model viewer's: on past the select screen, to its round)
    } g_run;
    // (the model viewer's way from the select screen to its round)
    bool Choosing(const Board &b) {
        return g_run.on && g_run.view && Viewing(b) && g_run.joined > static_cast<uint32_t>(g_facts.selectAfterJoin);
    }
    constexpr uint32_t kRunMost = 60 * 180;
    int Unseen(Board &b, const std::vector<int> &) {
        if (!g_run.on) {
            return -1;
        }
        // (a Reset in the run ends the session, and the run with it)
        if (!b.featureWords[kSession]) {
            g_run.on = false;
            return -1;
        }
        // (given up after three minutes: the game left where it is, seen)
        if (++g_run.frames > kRunMost) {
            g_run.on = false;
            return -1;
        }
        // (the BIOS's own start-up first: until it has given the cartridge its vectors, nothing pressed)
        if (!b.l.cartVectors) {
            return 0;
        }
        const uint8_t one = b.ram[0xFDB6], two = b.ram[0xFDB7];
        if (g_run.joined || (one == 1 && two == 1)) {
            if (++g_run.joined > static_cast<uint32_t>(g_facts.selectAfterJoin)) {
                if (getenv("NEOGECOMP_REPORT_SELECT")) {
                    fprintf(stderr, "handed over: %llu\n", static_cast<unsigned long long>(b.frame)); // (the game handed over here)
                }
                if (g_run.view) {
                    return static_cast<int>(model::Presses(g_run.frames));
                }
                g_run.on = false;
                return -1;
            }
            return 0;
        }
        // (pressed for 4 frames of every 10: the BIOS sees Start go down)
        if (g_run.frames % 10 >= 4) {
            return 0;
        }
        if (g_facts.joinTogether) {
            return kUnseenStart | kUnseenStart2;
        }
        return one != 1 ? kUnseenStart : kUnseenStart2;
    }

    // Checks (tools/check_match_replay.sh): NEOGECOMP_TEST_KO="1,2,2" names the side that loses each round in turn (1 or
    // 2, the list taken again from its start; 0 neither): the other is kept whole, and the loser is left with one point of
    // life once the round has been fought for six seconds, so the other wins it with its next hit (or the clock), and
    // made-up play ends its matches in a minute or so. Kept with the board (a match replay played with the same setting
    // goes as the match did). Before the frame, as the controls are: the board as a kept match's
    // hashes have it
    constexpr uint32_t kTestAfter = 360; // (frames of a round fought first: a match is long enough to be kept)
    void TestKnockOut(Board &b, bool fighting) {
        static const char *pattern = getenv("NEOGECOMP_TEST_KO");
        if (!pattern || !*pattern || !g_facts.life || !g_facts.setLife) {
            return;
        }
        static std::vector<int> sides;
        if (sides.empty()) {
            for (const char *c = pattern; *c; c++) {
                if (*c >= '0' && *c <= '2') {
                    sides.push_back(*c - '0');
                }
            }
            if (sides.empty()) {
                sides.push_back(0);
            }
        }
        // (a round begins as a round is fought again, or as both fighters' life is made whole again while it is: some
        // games go from one round to the next, or KOF from one fighter to the next, without a frame out of rounds)
        uint32_t &w = b.featureWords[kTestRounds], &frames = b.featureWords[kTestFrames];
        const bool before = (w & 1) != 0, hurtBefore = (w & 2) != 0, wholeSeen = (w & 4) != 0;
        const bool whole = g_facts.life(b, 0) >= g_facts.lifeFull && g_facts.life(b, 1) >= g_facts.lifeFull;
        uint32_t rounds = w >> 3;
        const bool begins = fighting && (!before || (hurtBefore && whole));
        if (begins) {
            rounds++;
        }
        // (hurt: a life down after both were whole in this round; not the frames before a game fills them, as KOF 2001's
        // fight begins three frames before its fighters have their life)
        const bool seen = fighting && (whole || (wholeSeen && !begins));
        w = rounds << 3 | (seen ? 4u : 0u) | (seen && !whole ? 2u : 0u) | (fighting ? 1u : 0u);
        frames = begins || !fighting ? 0 : frames + 1;
        if (!fighting || !rounds) {
            return;
        }
        const int side = sides[(rounds - 1) % sides.size()];
        if (side != 1 && side != 2) {
            return;
        }
        const int loser = side - 1, winner = 1 - loser;
        if (g_facts.life(b, winner) > 0 && g_facts.life(b, winner) < g_facts.lifeFull) {
            g_facts.setLife(b, winner, g_facts.lifeFull);
            // (made whole here, not by a new round beginning)
            if (g_facts.life(b, loser) >= g_facts.lifeFull) {
                w &= ~2u;
            }
        }
        if (frames >= kTestAfter && g_facts.life(b, loser) > 1) {
            g_facts.setLife(b, loser, 1);
        }
    }

    void Scenery(Board &b) {
        b.video.extra.clear();
        b.video.layers.clear();
        b.video.ringCount = 0;
        b.video.viewLeft = -NeoVideo::kMargin;
        if (!b.video.widePicture.empty() && g_facts.stageColumns) {
            g_facts.stageColumns(b);
            // (drawn among the board's sprites, so in their order: the first Fatal Fury's nearest plane is its first object)
            std::stable_sort(b.video.layers.begin(), b.video.layers.end(), [](const auto &one, const auto &two) { return one.first < two.first; });
        }
    }

    // The model viewer's frame: on its way (what is chosen written over the players' choices), or there
    void BeforeViewer(Board &b, const std::vector<int> &values) {
        uint32_t &session = b.featureWords[kSession];
        if (session == kViewer && g_run.begin) {
            g_run.begin = false;
            model::Begin(values, false); // (the board just made for it: with the choices as they are now)
            session |= model::Key() << 8;
        } else if ((session & 0xFF) == kViewer && !Viewing(b)) {
            session = 0; // (a state saved in another viewer: its match is played on as any)
        }
        if (Viewing(b) && !g_run.on && model::Changed(values) && b.HasKept(Board::kViewerSlot)) {
            // (another character or stage: back to the select screen as it was kept on the way, not the board from its start)
            b.PutBack(Board::kViewerSlot);
            model::Off(b, true);
            model::Begin(values, true);
            b.featureWords[kSession] = kViewer | model::Key() << 8;
            g_run = Run{};
            g_run.on = g_run.view = true;
            g_run.joined = static_cast<uint32_t>(g_facts.selectAfterJoin) + 1;
        }
        if (Choosing(b)) {
            if (!b.HasKept(Board::kViewerSlot)) {
                b.KeepNow(true, Board::kViewerSlot);
            }
            model::Choose(b);
            g_run.on = !model::Arrived(b);
        }
        if (!Viewing(b) || g_run.on || !Fighting(b)) {
            model::Off(b, Viewing(b));
            return;
        }
        for (int p = 0; p < 2 && g_facts.setLife; p++) {
            g_facts.setLife(b, p, g_facts.lifeFull);
        }
        if (g_facts.holdClock) {
            g_facts.holdClock(b);
        }
        model::BeforeFrame(b, values);
    }

    bool Chosen(const Board &b, int p);
    // (the BIOS's own: a side with a player in a game)
    bool SidePlays(const Board &b, int p) {
        return Byte(b, 0x10FDB6 + static_cast<uint32_t>(p)) == 1;
    }
    // The select screen's time held, while a side that plays has not chosen (Character select time): a step of its byte,
    // binary or decimal, is taken back, from the second on (KOF '94 takes no button in the first half of the second its
    // first number stands). Anything else the game does with it (set as the screen comes up, cleared as it goes) stands
    void HoldSelectClock(Board &b, const std::vector<int> &values) {
        uint32_t &seen = b.featureWords[kSelectClock];
        const int set = Value(values, kSelectTime);
        const bool held = g_facts.selectClock && (set == 1 || (set == 0 && Training(b))) && !g_run.on && !Viewing(b) &&
                          g_facts.chosen && (!g_facts.selecting || g_facts.selecting(b)) && !Fighting(b) &&
                          ((SidePlays(b, 0) && !Chosen(b, 0)) || (SidePlays(b, 1) && !Chosen(b, 1)));
        if (!held) {
            seen = 0;
            return;
        }
        // (one clock, or a side's own: that of the first side still to choose, and the other's with it while they run together)
        const bool second = g_facts.selectClockSpace && !(SidePlays(b, 0) && !Chosen(b, 0));
        const uint32_t clock = g_facts.selectClock + (second ? g_facts.selectClockSpace : 0);
        const uint8_t now = Byte(b, clock), was = static_cast<uint8_t>(seen);
        const uint8_t next = static_cast<uint8_t>(was + g_facts.selectClockStep);
        const bool tens = g_facts.selectClockStep == -1 && was && !(was & 15) && now == was - 7; // (decimal digits: 10 to 09)
        const bool step = (seen & 0x100) && was && (now == next || tens);
        const uint32_t stood = (seen >> 9) & 15, passed = seen >> 16;
        if (!step) {
            // (still, or set anew: how long it has stood)
            seen = now == was && (seen & 0x100) ? (seen & ~0x1E00u) | std::min(stood + 1, 15u) << 9 : 0x100u | now;
        } else if (!g_facts.selectClockFirst && stood < 10) {
            seen = 0x100u | now; // (the same byte counts a wait down, a step a frame, before some select screens come up)
        } else if (passed < static_cast<uint32_t>(std::max(g_facts.selectClockFirst, 1))) {
            seen = 0x100u | now | (passed + 1) << 16;
        } else {
            const uint32_t other = g_facts.selectClock + g_facts.selectClockSpace;
            if (other != clock && Byte(b, other) == now) {
                SetByte(b, other, was);
            }
            SetByte(b, clock, was);
            seen |= 0x1E00;
        }
    }

    void BeforeFrame(Board &b, const std::vector<int> &values) {
        if (g_facts.colours) {
            colours::BeforeFrame(values);
        }
        if (g_facts.strip.first || g_facts.stageColumns) {
            b.video.strip = g_facts.strip;
            b.video.Wide(Value(values, kWide) > 0 && Fighting(b) && !Viewing(b));
            b.video.beforeScene = nullptr;
            if (!b.video.widePicture.empty() && g_facts.stageAtPicture) {
                b.video.beforeScene = [](void *board) { Scenery(*static_cast<Board *>(board)); };
                b.video.beforeSceneOf = &b;
            } else {
                Scenery(b);
            }
        }
        g_values = &values;
        TestKnockOut(b, Fighting(b));
        // Free play: the MVS BIOS's own (its hardware setting: DIP switch 7); on while Start training runs the game
        // to its choice of characters
        if (Value(values, kFreePlay) == 0 || g_run.on) {
            b.dips &= ~0x40u;
        } else {
            b.dips |= 0x40u;
        }
        // Secret characters: the game's own flag, as its code at the select screen sets it. Only once the game's own code
        // runs (its vectors mapped): the BIOS's work RAM test before it reads the byte back and stops at an error
        if (g_facts.secretAt && b.l.cartVectors && b.frame >= 600) {
            const uint8_t had = Byte(b, g_facts.secretAt);
            uint32_t &set = b.featureWords[kSecretSet];
            if (Value(values, kSecret) > 0) {
                if ((had & g_facts.secretBits) != g_facts.secretBits) {
                    set |= g_facts.secretBits & ~had;
                    SetByte(b, g_facts.secretAt, had | g_facts.secretBits);
                }
            } else if (set) {
                SetByte(b, g_facts.secretAt, had & ~static_cast<uint8_t>(set & g_facts.secretBits));
                set = 0;
            }
        }
        HoldSelectClock(b, values);
        if (g_facts.model) {
            BeforeViewer(b, values);
        }
        if (g_facts.stages) {
            guest::BeforeFrame(b, values, Fighting(b) && !Viewing(b) && !g_run.on);
        }
    }

    // The tools' controls put in over the players': worked out the first time the game reads the controls in a frame
    // (Step), then kept for the frame's later reads
    uint32_t CoinBit(const Board &b) {
        return b.aes ? static_cast<uint32_t>(Board::kSelect1) : static_cast<uint32_t>(kSysCoin1); // (a home console's Coin is Select)
    }
    void Step(Board &b, const std::vector<int> &values);
    void AfterInputRead(Board &b) {
        // (none of the tools while Start training runs the game to its match: its How to play is a fight of the game's own)
        if (!g_values || g_run.on || Viewing(b)) {
            if (Choosing(b)) {
                b.inputs[1] = b.inputs[0]; // (one press chooses for both)
            } else if (Viewing(b) && !g_run.on) {
                model::TakeControls(b);
            }
            return;
        }
        uint32_t *w = b.featureWords;
        if (w[kStepped] != static_cast<uint32_t>(b.frame + 1)) {
            w[kStepped] = static_cast<uint32_t>(b.frame + 1);
            w[kOut] = 0;
            Step(b, *g_values);
        }
        const uint32_t out = w[kOut];
        if (out & kOutChoosing) {
            // (player 1's controls choose for player 2: what they held as they chose for player 1 is not passed on)
            b.inputs[1] |= w[kOutHeld];
            b.inputs[0] = 0;
        }
        if (out & kOutHeldOver) {
            b.inputs[0] &= ~w[kHeldOver]; // (what chose for player 2, still held as player 1's own choice comes up again)
        }
        if (out & kOutDummy) {
            b.inputs[1] = w[kOutHeld];
        }
        if (out & kOutStillOne) {
            b.inputs[0] = 0;
        }
        if (out & kOutNoCoin) {
            b.system &= ~CoinBit(b);
        }
    }

    // At a select screen (as cps2recomp's session does): until player 1 has chosen, player 1's controls work player 1
    // alone; once it has and player 2 has not, they work player 2. Then, where the game asks both sides for more at once
    // (Facts::laterBegun: KOF 2002's order, The Last Blade 2's Power or Speed, Garou's T.O.P.), the same again: player 1's
    // own choice, then player 2's. As the side changes, what is held is passed on only once it is let go (or the button
    // that chose for one side would choose for the other at once)
    bool Chosen(const Board &b, int p) {
        if (g_facts.laterBegun && g_facts.laterChosen && g_facts.laterBegun(b)) {
            return g_facts.laterChosen(b, p);
        }
        return g_facts.chosen(b, p);
    }
    // (checks, tools/check_select.sh: NEOGECOMP_REPORT_SELECT=1 says the frame each side's choice is made: "select: 1 F"
    // once player 1's controls go over to player 2, "select: 2 F" once both have chosen; "handed over: F" as Start training
    // hands the game over; run with run-ahead off)
    void ReportSelect(const Board &b, bool at) {
        static const bool on = getenv("NEOGECOMP_REPORT_SELECT") != nullptr;
        static int before = 0;
        if (!on) {
            return;
        }
        const int now = !at ? 0 : Chosen(b, 0) && Chosen(b, 1) ? 2 : Chosen(b, 0) ? 1 : 0;
        if (now > before) {
            fprintf(stderr, "select: %d %llu\n", now, static_cast<unsigned long long>(b.frame));
        }
        before = now;
    }
    void Choose(Board &b) {
        uint32_t *w = b.featureWords;
        const bool at = g_facts.chosen && (!g_facts.selecting || g_facts.selecting(b));
        const uint32_t side = at && Chosen(b, 0) && !Chosen(b, 1) ? 2 : 1;
        ReportSelect(b, at);
        if (!at && !w[kChoosing]) {
            return;
        }
        const uint32_t held = b.inputs[0] & 0xFFu;
        // (the first frame at the select: nothing held over; the side changed: all that is held; else what is still held)
        const uint32_t over = !w[kChoosing] ? 0 : w[kChoosing] != side ? held : w[kHeldOver] & held;
        w[kHeldOver] = over;
        w[kChoosing] = at ? side : 0;
        if (side == 2) {
            w[kOutHeld] = held & ~over;
            w[kOut] = kOutChoosing;
        } else if (over) {
            w[kOut] = kOutHeldOver;
        }
    }

    constexpr uint32_t kTapWindow = 15; // (frames a second tap of Coin may follow the first in)
    constexpr int32_t kRecordCounts[] = {0, 60, 180};

    void Step(Board &b, const std::vector<int> &values) {
        uint32_t *w = b.featureWords;
        const uint32_t coin = b.system & CoinBit(b), coinPressed = coin & ~w[kSystemBefore];
        w[kSystemBefore] = coin;
        if (w[kNoteFrames]) {
            w[kNoteFrames]--;
        }
        if (!Training(b) || Together(b)) {
            w[kMode] = 0;
            w[kChoosing] = 0;
            return;
        }
        if (!Fighting(b)) {
            // (outside a round: the select screens, player 1's controls for both sides in turn)
            if (w[kMode] == kAnswering) {
                w[kMode] = 0;
            }
            w[kTaps] = 0;
            Choose(b);
            return;
        }
        w[kChoosing] = 0;
        w[kOut] = kOutDummy | (CoinKeysOn(values) ? kOutNoCoin : 0);
        // What the dummy is told to do: the Dummy page's row (as it was changed there), or what Coin made of it. Coin:
        // tapped twice, record (or, recording, stop: back to what it was); tapped once, replay (while recording: what was
        // just recorded; replaying: stop)
        const Way was = static_cast<Way>(w[kWay]);
        const Way menu = MenuWay(values);
        if (menu != w[kMenuWay]) {
            w[kMenuWay] = menu;
            w[kWay] = menu;
        }
        Way way = static_cast<Way>(w[kWay]);
        const auto recordOrReplay = [](Way x) { return x == kRecords || x == kReplays || x == kReplaysAny; };
        if (!recordOrReplay(way)) {
            w[kWayBefore] = way;
        }
        uint32_t since = w[kTaps] & 0xFFFF, taps = w[kTaps] >> 16;
        since = std::min<uint32_t>(since + 1, 0xFFFF);
        if (coinPressed && CoinKeysOn(values)) {
            taps++;
            since = 0;
        }
        if (taps >= 2) {
            taps = 0;
            way = way == kRecords ? static_cast<Way>(w[kWayBefore]) : kRecords;
        } else if (taps == 1 && since > kTapWindow) {
            taps = 0;
            if (way == kReplays || way == kReplaysAny) {
                way = static_cast<Way>(w[kWayBefore]);
            } else if (way == kRecords || Length(0) || Length(1) || Length(2)) { // (recording: stopped, and what it made played)
                way = kReplays;
            } else {
                SetNote(b, kNoteNothing); // (nothing to replay: the dummy goes on as it was, jumping, crouching or its own)
                static uint64_t saidAt = ~0ull;
                if (ReportsDummy() && !Looking() && b.frame != saidAt) {
                    fprintf(stderr, "dummy: nothing to replay, still %u\n", static_cast<unsigned>(way));
                    saidAt = b.frame;
                }
            }
        }
        w[kTaps] = since | taps << 16;
        w[kWay] = way;
        if (way != was) {
            SetNote(b, way == kRecords ? kNoteRecording : (way == kReplays || way == kReplaysAny) ? kNotePlaying : kNoteStopped);
        }
        // (a recording under way that the board knows nothing of: the game went back to before it, by Start over, rewind or
        // a state loaded. What it had is kept; but not where its first frame is only run again, as Early frame does)
        if (g_making.on && w[kMode] != kRecording && !Looking()) {
            if (g_making.begun == b.frame) {
                g_making.on = false;
            } else {
                KeepRecording(g_making.slot, g_making.length);
            }
        }
        // Recording begins (after the count down chosen) and ends
        if (way == kRecords && w[kMode] != kRecording) {
            w[kMode] = kRecording;
            w[kSlot] = ChosenSlot(values);
            w[kAt] = 0;
            if (!Looking()) {
                g_making.on = true;
                g_making.slot = w[kSlot];
                g_making.length = 0;
                g_making.begun = b.frame;
            }
            w[kCountdown] = static_cast<uint32_t>(kRecordCounts[std::clamp(Value(values, kRecordStart), 0, 2)]);
        }
        if (way != kRecords && w[kMode] == kRecording) {
            w[kMode] = 0;
            SetNote(b, KeepRecording(w[kSlot], w[kAt]) ? kNoteRecorded : kNoteNothing);
        }
        const bool replaying = way == kReplays || way == kReplaysAny;
        if (replaying && w[kMode] != kPlaying && w[kMode] != kAnswering) {
            StartPlaying(b, kPlaying, SlotToPlay(b, values, way == kReplaysAny), values);
            if (!w[kMode] && way != was) {
                SetNote(b, kNoteNothing);
            }
        }
        if (!replaying && w[kMode] == kPlaying) {
            w[kMode] = 0;
        }
        const bool dummyOnRight = g_facts.screenX ? g_facts.screenX(b, 1) >= g_facts.screenX(b, 0) : true;
        const uint8_t away = dummyOnRight ? kInRight : kInLeft;
        uint8_t held = 0;
        if (w[kMode] == kRecording) {
            // (player 1 drives the dummy, player 1's own fighter standing still; kept as if the dummy stood on the right)
            held = static_cast<uint8_t>(b.inputs[0]);
            w[kOut] |= kOutStillOne;
            if (w[kCountdown] > 0) {
                w[kCountdown]--;
            } else if (w[kAt] < kMaxRecording) {
                if (!Looking()) {
                    g_making.on = true;
                    g_making.slot = w[kSlot];
                    if (w[kAt] == 0) {
                        g_making.phase = static_cast<uint32_t>(b.frame & 3);
                    }
                    g_making.held[w[kAt]] = dummyOnRight ? held : Mirrored(held);
                    g_making.length = w[kAt] + 1;
                }
                w[kAt]++;
            } else {
                w[kWay] = w[kWayBefore];
                w[kMode] = 0;
                SetNote(b, KeepRecording(w[kSlot], w[kAt]) ? kNoteRecorded : kNoteNothing);
            }
            w[kOutHeld] = held;
            return;
        }
        // The dummy's answer: its recording, once, as it comes out of a guard or a hit
        const int reversal = Value(values, kDummyReversal);
        const Act dummyAct = ActOf(b, 1), dummyBefore = Before(w, 1);
        // (after guarding: the first frame it can act after an attack it guarded landed)
        const bool guarded = w[kGuardedAt] && dummyAct == Act::Free;
        if (guarded) {
            w[kGuardedAt] = 0;
        }
        if (reversal > 0 && g_facts.act && w[kMode] != kAnswering && dummyAct == Act::Free &&
            ((guarded && reversal != kAfterHit) || (dummyBefore == Act::Hit && reversal != kAfterGuarding))) {
            // (Answers now and then: one time in two, with any slot that has a recording)
            const bool sometimes = Value(values, kReversalRandom) > 0;
            if (!sometimes || (NextRandom(b) & 1)) {
                StartPlaying(b, kAnswering, SlotToPlay(b, values, way == kReplaysAny || sometimes), values);
            }
        }
        if ((w[kMode] == kPlaying || w[kMode] == kAnswering) && Length(w[kSlot])) {
            const uint32_t length = Length(w[kSlot]);
            // (a pass waits, three frames at most, for the beat its first press was recorded on; an answer cannot)
            const bool early = w[kMode] == kPlaying && w[kAt] == First(w[kSlot], values) && ((static_cast<uint32_t>(b.frame) - g_phases[w[kSlot]] - w[kAt]) & 3);
            const uint8_t kept = early ? 0 : g_recordings[w[kSlot]][w[kAt] % length];
            held = dummyOnRight ? kept : Mirrored(kept);
            if (!early && ++w[kAt] >= length) {
                w[kAt] = First(w[kSlot], values);
                if (w[kMode] == kAnswering) {
                    w[kMode] = 0;
                } else if (way == kReplaysAny) {
                    StartPlaying(b, kPlaying, SlotToPlay(b, values, true), values); // (the next one at random)
                }
            }
        } else {
            w[kMode] = 0;
            if (way == kCrouches) {
                held = kInDown;
            } else if (way == kJumps) {
                held = kInUp;
            } else if (way == kOwn) {
                held = static_cast<uint8_t>(b.inputs[1]); // (nothing chosen: player 2's own controls)
            }
        }
        // The guard: back (and down, against an attack from the ground) while player 1 threatens: in a move of its own
        // near the dummy, its attack out, or a projectile of its
        const int guard = Value(values, kDummyGuard);
        const uint32_t out = OutNow(b);
        const int distance = g_facts.screenX ? std::abs(g_facts.screenX(b, 1) - g_facts.screenX(b, 0)) : 0;
        const bool threat = (out & (kOutAttack1 | kOutShot1)) || (ActOf(b, 0) == Act::Busy && distance < 200);
        if (threat && !w[kThreatFor]) {
            w[kGuardThis] = guard == kGuardRandom ? (NextRandom(b) & 1) : 1; // (a new threat)
        }
        w[kThreatFor] = threat ? 20 : (w[kThreatFor] ? w[kThreatFor] - 1 : 0);
        if (guard == kGuardFirst && (w[kContact] & kOutAttack1)) {
            w[kGuardThis] = 0; // (the first guarded: the rest let through until the threat is over)
        }
        if (w[kGuardFor]) {
            w[kGuardFor]--;
        }
        bool guarding = false;
        switch (guard) {
        case kGuardAlways: case kGuardStanding: case kGuardCrouching: guarding = threat; break;
        case kGuardAfterHit: guarding = threat && w[kGuardFor] > 0; break;
        case kGuardRandom: case kGuardFirst: guarding = threat && w[kGuardThis]; break;
        default: break;
        }
        // (not in the middle of its answer)
        if (guarding && w[kMode] != kAnswering) {
            const bool low = guard == kGuardCrouching || (guard != kGuardStanding && !(g_facts.airborne && g_facts.airborne(b, 0)));
            held = static_cast<uint8_t>(away | (low ? kInDown : 0));
        }
        w[kOutHeld] = held;
    }

    // ---- Frame data ----
    // A move of player p's: from the frame it left Free to the frame it is Free again; its attack's first and last frames
    // out; whether it hit or was guarded. Shown once both fighters can act again: startup (to the first frame out, that
    // one counted), active, recovery, and the advantage (frames the attacker can act before the other: + or -)
    void FrameData(Board &b, const Act act[2], uint32_t out) {
        uint32_t *w = b.featureWords;
        const uint32_t now = static_cast<uint32_t>(b.frame + 1), contact = w[kContact];
        for (int p = 0; p < 2; p++) {
            const Act before = Before(w, p);
            uint32_t &from = w[p ? kMoveFrom2 : kMoveFrom1], &first = w[p ? kFirstOut2 : kFirstOut1];
            uint32_t &last = w[p ? kLastOut2 : kLastOut1], &hitAt = w[p ? kHitAt2 : kHitAt1];
            if (act[p] == Act::Busy && before == Act::Free) {
                from = now;
                first = last = hitAt = 0;
            }
            // (its attack out: while busy, and on while it is out after the move can be cancelled, as a jab can)
            if (from && act[p] != Act::Hit && act[p] != Act::Guard && (out & (p ? kOutAttack2 : kOutAttack1))) {
                if (!first) {
                    first = now;
                }
                last = now;
            }
            const Act other = act[1 - p], otherBefore = Before(w, 1 - p);
            (void)otherBefore;
            // (it landed: hit, or guarded unless the other reels from it)
            // (bit 31: guarded until the other reels; bit 30: the other was seen to reel or guard from it, as it must
            // within two frames, or it was no contact: an attack's last active frame gone with the move's next frame
            // after the test, as in Waku Waku 7 and Breakers)
            if (from && !hitAt && (contact & (p ? kOutAttack2 : kOutAttack1))) {
                hitAt = now | 0x80000000u;
            }
            if (hitAt && (other == Act::Hit || other == Act::Guard)) {
                hitAt |= 0x40000000u;
            }
            if (hitAt && other == Act::Hit) {
                hitAt &= ~0x80000000u;
            }
            if (hitAt && !(hitAt & 0x40000000u) && now - (hitAt & 0x3FFFFFFFu) >= 2) {
                hitAt = 0;
            }
            if (act[p] == Act::Free && before != Act::Free) {
                w[p ? kFreeAt2 : kFreeAt1] = now;
            }
        }
        for (int p = 0; p < 2; p++) {
            uint32_t &from = w[p ? kMoveFrom2 : kMoveFrom1];
            const uint32_t first = w[p ? kFirstOut2 : kFirstOut1], last = w[p ? kLastOut2 : kLastOut1];
            const uint32_t hitAt = w[p ? kHitAt2 : kHitAt1], freeAt = w[p ? kFreeAt2 : kFreeAt1];
            if (!from || act[p] != Act::Free || (out & (p ? kOutAttack2 : kOutAttack1))) {
                continue;
            }
            if (!first) {
                from = 0; // (a move with no attack: a jump, a dash, a taunt)
                continue;
            }
            // (hit or guarded: shown once the other can act too)
            if (hitAt && act[1 - p] != Act::Free && now - freeAt < 240) {
                continue;
            }
            const uint32_t startup = first - from + 1, active = last - first + 1;
            const uint32_t recovery = freeAt > last ? freeAt - last - 1 : 0;
            w[p ? kShown2 : kShown1] = std::min(startup, 1023u) | std::min(active, 1023u) << 10 | std::min(recovery, 1023u) << 20;
            w[p ? kShownAt2 : kShownAt1] = now;
            // (the other free again: when it last was, or, never held by the attack, from the frame it landed)
            const uint32_t otherFree = std::max(w[p ? kFreeAt1 : kFreeAt2], hitAt & 0x3FFFFFFFu);
            w[kShownAdvantage] = hitAt ? static_cast<uint32_t>(1000 + static_cast<int>(otherFree) - static_cast<int>(freeAt)) : 0;
            w[kShownWho] = static_cast<uint32_t>(p) | (hitAt ? ((hitAt & 0x80000000u) ? 4u : 2u) : 0u);
            from = 0;
        }
    }

    // The frame meter's cells (drawn only), a column of them for each frame either fighter was not free, kept by the
    // column's place (kMeterNext counts them), so a frame run again writes the column it wrote before
    enum Cell : uint8_t { kCellNone, kCellFree, kCellStartup, kCellActive, kCellRecovery, kCellHit, kCellGuard };
    constexpr int kMeterCells = 50; // (cps2recomp's 60 cells of 6 pixels across 384; 50 across the Neo Geo's 320)
    constexpr uint32_t kShownFor = 300;     // (frames a move's numbers stay up: cps2recomp's)
    constexpr float kFramesY = 0.72f;       // (where the frame data's lines are: cps2recomp's)
    constexpr uint32_t kMeterIdleMost = 30; // (frames with both fighters free after which the meter starts afresh)
    struct MeterColumn {
        uint64_t column = ~0ull;
        uint8_t cell[2] = {};
    } g_meter[256];
    Cell CellOf(const Board &b, int p, Act act, uint32_t out) {
        switch (act) {
        case Act::Hit: return kCellHit;
        case Act::Guard: return kCellGuard;
        case Act::Free: return kCellFree;
        default: break;
        }
        if (out & (p ? kOutAttack2 : kOutAttack1)) {
            return kCellActive;
        }
        return b.featureWords[p ? kFirstOut2 : kFirstOut1] ? kCellRecovery : kCellStartup;
    }
    // The meter stands still while both fighters are free (so it can be read once an exchange is over), and starts afresh
    // at the next action after a while of that
    void MeterFrame(Board &b, const Act act[2], uint32_t out) {
        uint32_t *w = b.featureWords;
        if (act[0] == Act::Free && act[1] == Act::Free) {
            w[kMeterIdle] = std::min(w[kMeterIdle] + 1, kMeterIdleMost);
            return;
        }
        if (w[kMeterIdle] >= kMeterIdleMost) {
            w[kMeterStart] = w[kMeterNext];
        }
        w[kMeterIdle] = 0;
        MeterColumn &m = g_meter[w[kMeterNext] % std::size(g_meter)];
        m.column = w[kMeterNext]++;
        for (int p = 0; p < 2; p++) {
            m.cell[p] = CellOf(b, p, act[p], out);
        }
    }

    // (checks, tools/check_dummy.py: NEOGECOMP_DUMMY_LOG=1 says each frame run: the board's frame, whether a round is
    // fought, whether the game read its controls, what the dummy is at (kMode), its slot, where in the recording, the slot's
    // length, what player 2 was given; then of each fighter its place across, whether it is off the ground and its Act; and
    // work RAM as a whole)
    void LogDummy(const Board &b) {
        static const bool on = getenv("NEOGECOMP_DUMMY_LOG") != nullptr;
        if (!on) {
            return;
        }
        const uint32_t *w = b.featureWords;
        const bool fighting = Fighting(b), read = w[kStepped] == static_cast<uint32_t>(b.frame);
        uint64_t ram = 0xCBF29CE484222325ull;
        for (const uint8_t byte : b.ram) {
            ram = (ram ^ byte) * 0x100000001B3ull;
        }
        const auto x = [&](int p) { return fighting && g_facts.screenX ? g_facts.screenX(b, p) : 0; };
        const auto air = [&](int p) { return fighting && g_facts.airborne && g_facts.airborne(b, p) ? 1 : 0; };
        const auto act = [&](int p) { return fighting ? static_cast<int>(ActOf(b, p)) : 0; };
        fprintf(stderr, "dummy-frame %llu fight %d read %d mode %u slot %u at %u len %u two %02x x %d %d air %d %d act %d %d ram %016llx\n",
                static_cast<unsigned long long>(b.frame), fighting, read, w[kMode], w[kSlot], w[kAt], Length(w[kSlot]),
                read && (w[kOut] & kOutDummy) ? w[kOutHeld] & 0xFF : 0, x(0), x(1), air(0), air(1), act(0), act(1),
                static_cast<unsigned long long>(ram));
    }

    void AfterFrame(Board &b, const std::vector<int> &values) {
        LogDummy(b);
        if (Viewing(b)) {
            if (!g_run.on) {
                model::AfterFrame(b, values);
            }
            return;
        }
        uint32_t *w = b.featureWords;
        const bool fighting = Fighting(b), session = Training(b);
        // Each fighter's life: a fall is a hit taken; the combo's damage counted until the fighter is left alone
        for (int p = 0; p < 2 && g_facts.life && fighting; p++) {
            const int life = g_facts.life(b, p), before = static_cast<int>((w[kLifeBefore] >> (16 * p)) & 0xFFFF);
            uint32_t &since = w[p ? kSinceHit2 : kSinceHit1];
            uint32_t &damage = w[p ? kComboDamage2 : kComboDamage1], &hits = w[p ? kComboHits2 : kComboHits1];
            const bool reeling = g_facts.act && g_facts.act(b, p) == Act::Hit;
            if (w[kFightingBefore] && life < before && before - life < g_facts.lifeFull) {
                damage += static_cast<uint32_t>(before - life);
                hits++;
                since = 0;
                if (p == 1) {
                    w[kGuardFor] = 60; // (After a hit: from now until a second goes by without one)
                }
            } else if (reeling) {
                since = std::min<uint32_t>(since, 1);
            } else if (since < 0xFFFF) {
                since++;
            }
            // (the combo over: the fighter no longer reeling, for a moment)
            if (since == 20 && damage) {
                w[p ? kLastDamage2 : kLastDamage1] = damage;
                w[p ? kLastHits2 : kLastHits1] = hits;
                damage = hits = 0;
            }
            // Life back after each combo, or kept full
            const int health = Health(values);
            if (session && g_facts.setLife && life > 0 && health >= 0 && health != 2 && (health == 1 || since >= 30) &&
                life < g_facts.lifeFull) {
                g_facts.setLife(b, p, g_facts.lifeFull);
            }
        }
        w[kLifeBefore] = 0;
        if (g_facts.life && fighting) {
            w[kLifeBefore] = static_cast<uint32_t>(g_facts.life(b, 0) & 0xFFFF) | static_cast<uint32_t>(g_facts.life(b, 1) & 0xFFFF) << 16;
        }
        if (fighting && session && PowerOn(values) && g_facts.fillPower) {
            g_facts.fillPower(b, 0);
            g_facts.fillPower(b, 1);
        }
        if (fighting && session && Value(values, kClock) <= 0 && g_facts.holdClock) {
            g_facts.holdClock(b);
        }
        // An attack landing: out as the game tested its boxes this frame, and gone after it (the game takes it in as it
        // lands: hit or guarded)
        w[kContact] = 0;
        if (fighting && g_facts.boxes && w[kTested] == static_cast<uint32_t>(b.frame + 1)) {
            static std::vector<HitBox> after;
            after.clear();
            g_facts.boxes(b, after);
            w[kContact] = w[kTestedBits] & ~TestedBits(after) & (kOutAttack1 | kOutAttack2);
            if (g_facts.landed) {
                w[kContact] = (g_facts.landed(b, 0) ? kOutAttack1 : 0u) | (g_facts.landed(b, 1) ? kOutAttack2 : 0u);
            }
            if ((w[kContact] & kOutAttack1) && !(g_facts.act && g_facts.act(b, 1) == Act::Hit)) {
                w[kGuardedAt] = static_cast<uint32_t>(b.frame + 1);
            }
        }
        // Frame data and the frame meter
        if (fighting && g_facts.act) {
            const Act act[2] = {g_facts.act(b, 0), g_facts.act(b, 1)};
            const uint32_t out = OutNow(b);
            FrameData(b, act, out);
            MeterFrame(b, act, out);
            w[kActBefore] = static_cast<uint32_t>(act[0]) | static_cast<uint32_t>(act[1]) << 8;
        } else {
            w[kActBefore] = 0;
        }
        if (!fighting) {
            w[kPointKept] = 0;
            w[kMeterIdle] = kMeterIdleMost; // (the next round's meter begins afresh)
        }
        w[kFightingBefore] = fighting;
    }

    // Start over's point: kept once a round, the first frame its clock moves (the round under way, the fighters free)
    bool KeepPoint(const Board &b, const std::vector<int> &values) {
        uint32_t *w = const_cast<Board &>(b).featureWords;
        if (!Training(b) || !Fighting(b) || w[kPointKept] || !g_facts.clockValue || g_run.on) {
            return false;
        }
        const uint32_t clock = static_cast<uint32_t>(g_facts.clockValue(b)) | 0x80000000u;
        const bool moved = w[kClockSeen] && clock != w[kClockSeen];
        w[kClockSeen] = clock;
        if (moved) {
            w[kPointKept] = 1;
            w[kClockSeen] = 0;
        }
        return moved;
    }

    // ---- What is written over the picture ----
    // The controls as a fighting game's notation: the direction as a number on a keypad (5 none, 6 forward), then the
    // buttons
    std::string Notation(uint8_t held, bool facingLeft) {
        int x = (held & kInRight) ? 1 : (held & kInLeft) ? -1 : 0;
        if (facingLeft) {
            x = -x;
        }
        const int y = (held & kInUp) ? 1 : (held & kInDown) ? -1 : 0;
        static const char kPad[3][3] = {{'1', '2', '3'}, {'4', '5', '6'}, {'7', '8', '9'}};
        std::string s(1, kPad[y + 1][x + 1]);
        static const char *kButtons = "ABCD";
        for (int n = 0; n < 4; n++) {
            if (held & (kInButton1 << n)) {
                s += kButtons[n];
            }
        }
        return s;
    }
    struct History {
        struct Entry {
            uint8_t held;
            uint64_t from;
        };
        std::vector<Entry> entries;
    };
    History g_history[2];
    uint64_t g_historyFrame = 0;

    void Overlay(const Board &b, const std::vector<int> &values, std::vector<OverlayText> &out) {
        if (Viewing(b)) {
            return; // (its own panel)
        }
        const uint32_t *w = b.featureWords;
        const bool fighting = Fighting(b);
        // The input history: a line a change, newest at the top, with how many frames it was held
        if (const int history = Value(values, kHistory); history > 0 && Showing(b)) {
            if (b.frame < g_historyFrame) {
                g_history[0].entries.clear();
                g_history[1].entries.clear();
            }
            g_historyFrame = b.frame;
            for (int p = 0; p < 2; p++) {
                if (p == 1 && history == 1) {
                    break;
                }
                History &h = g_history[p];
                const uint8_t held = static_cast<uint8_t>(b.inputs[p]);
                if (h.entries.empty() || h.entries.back().held != held) {
                    h.entries.push_back({held, b.frame});
                    if (h.entries.size() > 32) {
                        h.entries.erase(h.entries.begin());
                    }
                }
                const bool facingLeft = fighting && g_facts.facingRight && !g_facts.facingRight(b, p);
                float y = 0.22f;
                int shown = 0;
                for (size_t n = h.entries.size(); n-- > 0 && shown < 12;) {
                    const History::Entry &e = h.entries[n];
                    const uint64_t until = n + 1 < h.entries.size() ? h.entries[n + 1].from : b.frame + 1;
                    const uint64_t frames = until - e.from;
                    if (e.held == 0 && n + 1 == h.entries.size() && frames > 30) {
                        continue; // (nothing held for a while: not a line of its own at the top)
                    }
                    char line[32];
                    const unsigned long long heldFor = std::min<uint64_t>(frames, 99);
                    const std::string notation = Notation(e.held, facingLeft);
                    if (p) {
                        snprintf(line, sizeof line, "%2llu %6s", heldFor, notation.c_str());
                    } else {
                        snprintf(line, sizeof line, "%-6s %2llu", notation.c_str(), heldFor);
                    }
                    out.push_back({p ? 0.985f : 0.015f, y, p ? 1 : -1, line, e.held ? 0xFFFFFFFFu : 0xFF909090u});
                    y += 0.045f;
                    shown++;
                }
            }
        }
        if (!fighting || !Showing(b)) {
            return;
        }
        // The combo readout: under the attacker's life bar, the combo being done (or the last); its damage as a share of
        // a full life bar, alike in every game whatever its life is counted in
        auto Percent = [](uint32_t damage) {
            return 100.0 * damage / std::max(1, g_facts.lifeFull);
        };
        if (ComboOn(values)) {
            for (int p = 0; p < 2; p++) {
                const uint32_t damage = w[p ? kComboDamage2 : kComboDamage1], hits = w[p ? kComboHits2 : kComboHits1];
                const uint32_t lastDamage = w[p ? kLastDamage2 : kLastDamage1], lastHits = w[p ? kLastHits2 : kLastHits1];
                char line[64];
                if (damage) {
                    snprintf(line, sizeof line, "%u HIT%s  %.1f%% DAMAGE", std::max<uint32_t>(hits, 1), hits > 1 ? "S" : "", Percent(damage));
                } else if (lastDamage) {
                    snprintf(line, sizeof line, "LAST %u HIT%s  %.1f%% DAMAGE", lastHits, lastHits > 1 ? "S" : "", Percent(lastDamage));
                } else {
                    continue;
                }
                const int side = 1 - p; // (the hits fighter p takes are the other's combo)
                out.push_back({side ? 0.985f : 0.015f, 0.15f, side ? 1 : -1, line, damage ? 0xFF40E0FFu : 0xFFC0C0C0u});
            }
        }
        // Frame data, as cps2recomp's (fight/frames.cpp Frames::Hud): beside each fighter, at the left for player 1 and the
        // right for player 2, 0.72 of the way down: the advantage ("+3 on hit") when its move hit or was guarded, and
        // under it that fighter's last move ("startup 5  active 3  recovery 9"), both gone five seconds after they were made
        if (FrameDataOn(values) && g_facts.act) {
            const uint32_t who = w[kShownWho], now = static_cast<uint32_t>(b.frame + 1);
            for (int p = 0; p < 2; p++) {
                const uint32_t shown = w[p ? kShown2 : kShown1], at = w[p ? kShownAt2 : kShownAt1];
                if (!shown || now - at >= kShownFor) {
                    continue;
                }
                const float x = p ? 0.97f : 0.03f;
                const int align = p ? 1 : -1;
                char line[64];
                if ((who & 6) && (who & 1) == static_cast<uint32_t>(p)) {
                    snprintf(line, sizeof line, "%+d on %s", static_cast<int>(w[kShownAdvantage]) - 1000, (who & 4) ? "guard" : "hit");
                    out.push_back({x, kFramesY, align, line, 0xFFFFFFFFu});
                }
                snprintf(line, sizeof line, "startup %u  active %u  recovery %u", shown & 1023, (shown >> 10) & 1023, shown >> 20);
                out.push_back({x, kFramesY + 0.065f, align, line, 0xFFFFFFFFu});
            }
        }
        // The dummy's recordings, and the notes Coin leaves
        if (!Training(b)) {
            return;
        }
        static const char *const kNotes[] = {"", "RECORDING  (COIN: STOP)", "RECORDED  (COIN: PLAY)", "PLAYING BACK  (COIN: STOP)",
                                             "STOPPED", "NOTHING RECORDED"};
        std::string line;
        if (w[kMode] == kRecording) {
            char words[64];
            snprintf(words, sizeof words, "RECORDING %u  %u.%u S  (COIN: STOP)", w[kSlot] + 1, w[kAt] / 60, w[kAt] % 60 / 6);
            line = words;
        } else if (w[kNoteFrames] && w[kNote] < std::size(kNotes)) {
            line = kNotes[w[kNote]];
        }
        if (!line.empty()) {
            out.push_back({0.5f, 0.24f, 0, line, w[kMode] == kRecording ? 0xFF4040FFu : 0xFF40FFFFu});
        }
    }

    // The frame meter, drawn as cps2recomp's (fight/frames.cpp Frames::Hud) in the board's own pixels: a row of 5 pixel
    // cells, 6 pixels apart, for each fighter, a frame a cell, in a dark box edged in its own colour, two rows tall, 193
    // pixels down and across the middle of the picture (cps2recomp's 384 pixels hold 60 cells; 320 hold 50, with the
    // same margin each side). From the left as an exchange begins (the newest at the right once it is full: it scrolls
    // then), standing still when both fighters are free
    void Marks(const Board &b, const std::vector<int> &values, std::vector<OverlayMark> &out) {
        if (!FrameMeterOn(values) || !Showing(b) || !Fighting(b) || !g_facts.act) {
            return;
        }
        constexpr int kCell = 6, kTop = 193, kPictureW = 320, kPictureH = 224;
        constexpr int start = (kPictureW - kMeterCells * kCell) / 2;
        // (cps2recomp's colours: free, startup, active, recovery, reeling from a hit, from a guarded one; red in the low
        // byte, and the alpha as the port's Overlay opacity takes it: 232 is cps2recomp's solid 255, 182 its 200)
        static constexpr uint8_t kRgb[][3] = {{0, 0, 0}, {40, 44, 56}, {60, 200, 110}, {240, 60, 60}, {70, 120, 250}, {250, 210, 60}, {90, 220, 230}};
        static_assert(sizeof kRgb / sizeof kRgb[0] == kCellGuard + 1);
        auto colour = [](uint8_t r, uint8_t g, uint8_t bl, uint32_t alpha) { return alpha << 24 | static_cast<uint32_t>(bl) << 16 | static_cast<uint32_t>(g) << 8 | r; };
        // (a box in board pixels, as fractions of the picture: a little over, so that no pixel is lost to rounding)
        auto box = [&](int x, int y, int w, int h, uint32_t fill) {
            out.push_back({(static_cast<float>(x) + 0.01f) / kPictureW, (static_cast<float>(y) + 0.01f) / kPictureH,
                           (static_cast<float>(x + w) + 0.01f) / kPictureW, (static_cast<float>(y + h) + 0.01f) / kPictureH, fill, 0});
        };
        const uint32_t *w = b.featureWords;
        const uint32_t next = w[kMeterNext], from = std::max(w[kMeterStart], next > kMeterCells ? next - kMeterCells : 0);
        if (next == from) {
            return;
        }
        const int bx = start - 2, by = kTop - 2, bw = kMeterCells * kCell + 3, bh = 2 * kCell + 3;
        box(bx, by, bw, bh, colour(10, 12, 18, 182));
        const uint32_t line = colour(10, 12, 18, 232);
        box(bx, by, bw, 1, line);
        box(bx, by + bh - 1, bw, 1, line);
        box(bx, by, 1, bh, line);
        box(bx + bw - 1, by, 1, bh, line);
        for (int p = 0; p < 2; p++) {
            for (uint32_t column = from; column < next; column++) {
                const MeterColumn &m = g_meter[column % std::size(g_meter)];
                const uint8_t c = m.column == column ? m.cell[p] : kCellNone;
                if (c != kCellNone) {
                    box(start + static_cast<int>(column - from) * kCell, kTop + p * kCell, kCell - 1, kCell - 1, colour(kRgb[c][0], kRgb[c][1], kRgb[c][2], 232));
                }
            }
        }
    }

    void HitBoxesUnzoomed(const Board &b, std::vector<HitBox> &out) {
        if (!Fighting(b) || !g_facts.boxes) {
            return;
        }
        const Tested &t = g_tested[b.frame % std::size(g_tested)];
        if (t.frame == b.frame) {
            out = t.boxes;
        } else {
            g_facts.boxes(b, out);
        }
    }

    void HitBoxes(const Board &b, std::vector<HitBox> &out) {
        HitBoxesUnzoomed(b, out);
        // (a game that zooms: the boxes where its zoomed picture has them)
        Facts::Zoom zoom;
        if (g_facts.zoom && g_facts.zoom(b, zoom)) {
            const float down = zoom.scaleY > 0 ? zoom.scaleY : zoom.scale;
            if (zoom.scale != 1.0f || down != 1.0f) {
                for (HitBox &box : out) {
                    box.x0 = zoom.x + (box.x0 - zoom.x) * zoom.scale;
                    box.x1 = zoom.x + (box.x1 - zoom.x) * zoom.scale;
                    box.y0 = zoom.y + (box.y0 - zoom.y) * down;
                    box.y1 = zoom.y + (box.y1 - zoom.y) * down;
                }
            }
        }
    }
} // namespace

bool GameRunning(const Board &b, uint32_t block) {
    if (!b.l.cartVectors || b.frame < 600) {
        return false;
    }
    const int first = Word(b, block) & 0xFFFF;
    return first != 0x5555 && first != 0xAAAA && first != static_cast<int>(block & 0xFFFF);
}

int ChoosingFor(const Board &b) {
    return static_cast<int>(b.featureWords[kChoosing]);
}

bool SecretOn() {
    return g_values && Value(*g_values, kSecret) > 0;
}

bool BoxesTested(M68K &c) {
    Board &b = static_cast<Board &>(c.bus);
    if (!g_facts.boxes || !Fighting(b)) {
        return false;
    }
    // (the board counts a frame as it ends: what is read after it, and in the next frame, is by the count then)
    const uint64_t frame = b.frame + 1;
    Tested &t = g_tested[frame % std::size(g_tested)];
    // (tested more than once in a frame, a fighter's and then each projectile's: every box any of the tests saw, an
    // attack that landed at the first one included)
    static std::vector<HitBox> now;
    now.clear();
    g_facts.boxes(b, now);
    if (t.frame != frame) {
        t.frame = frame;
        t.boxes = now;
    } else {
        for (const HitBox &one : now) {
            const bool seen = std::any_of(t.boxes.begin(), t.boxes.end(), [&one](const HitBox &o) {
                return o.kind == one.kind && o.owner == one.owner && o.x0 == one.x0 && o.y0 == one.y0 && o.x1 == one.x1 && o.y1 == one.y1;
            });
            if (!seen) {
                t.boxes.push_back(one);
            }
        }
    }
    uint32_t *w = b.featureWords;
    // (tested more than once in a frame: what any of the tests saw)
    if (w[kTested] != static_cast<uint32_t>(frame + 1)) {
        w[kTested] = static_cast<uint32_t>(frame + 1);
        w[kTestedBits] = 0;
    }
    w[kTestedBits] |= TestedBits(t.boxes);
    return false;
}

// ---- The KOF engine's boxes ----
namespace {
    void ReadKofBox(const KofBoxes &k, const Board &b, uint32_t block, uint32_t at, bool projectile, int screenLeft, uint8_t owner,
                    std::vector<HitBox> &out, int forceKind = -1) {
        const uint8_t id = Byte(b, block + at);
        const int dx = static_cast<int8_t>(Byte(b, block + at + 1)), dy = static_cast<int8_t>(Byte(b, block + at + 2));
        const int rx = Byte(b, block + at + 3), ry = Byte(b, block + at + 4);
        if (!rx && !ry && !dx && !dy) {
            return;
        }
        HitBox::Kind kind;
        if (forceKind >= 0) {
            kind = static_cast<HitBox::Kind>(forceKind);
        } else {
            if (id == 0 || id > k.kinds.size()) {
                return;
            }
            kind = k.kinds[id - 1];
            if (projectile) {
                kind = kind == HitBox::Attack ? HitBox::ShotAttack : kind == HitBox::Hurt ? HitBox::ShotHurt : kind;
            }
        }
        const int x = Word(b, block + k.x) - screenLeft, y = Word(b, block + k.y) - k.groundLevel;
        // (a box's x is given for a fighter facing left: turned about the fighter's place when it faces right)
        const bool right = Byte(b, block + k.facing) & 1;
        const int cx = x + (right ? -dx : dx), cy = y + dy;
        HitBox box{static_cast<float>(cx - rx), static_cast<float>(cy - ry), static_cast<float>(cx + rx), static_cast<float>(cy + ry), kind};
        box.owner = owner;
        out.push_back(box);
    }
    void ReadKofObject(const KofBoxes &k, const Board &b, uint32_t block, bool projectile, int screenLeft, std::vector<HitBox> &out) {
        const uint8_t status = Byte(b, block + k.status);
        const uint8_t owner = (Byte(b, block + k.side) & k.sideBit) != 0 ? 1 : 0;
        for (int n = 0; n < 4; n++) {
            if (!(status & (1u << n))) {
                continue;
            }
            // (an attack in the second slot is not one the game tests, but KOF '94's: left out, as the KOF hit box viewers do)
            const uint8_t id = Byte(b, block + k.slots[n]);
            if (n == 1 && !k.secondAttacks && id && id <= k.kinds.size() && k.kinds[id - 1] == HitBox::Attack) {
                continue;
            }
            ReadKofBox(k, b, block, k.slots[n], projectile, screenLeft, owner, out);
        }
        if (projectile) {
            return;
        }
        if (k.pushBox && Byte(b, block + k.pushBox) != 0xFF) {
            ReadKofBox(k, b, block, k.pushBox, false, screenLeft, owner, out, HitBox::Push);
        }
        if (k.throwBox && Byte(b, block + k.throwBoxId)) {
            ReadKofBox(k, b, block, k.throwBox, false, screenLeft, owner, out, HitBox::Throw);
        }
        if (k.throwableBox && static_cast<int8_t>(Byte(b, block + k.throwableBox)) >= 0) {
            ReadKofBox(k, b, block, k.throwableBox, false, screenLeft, owner, out, HitBox::Throwable);
        }
    }
} // namespace

void ReadKofBoxes(const KofBoxes &k, const Board &b, std::vector<HitBox> &out) {
    const int left = Word(b, k.screenLeft);
    for (int p = 0; p < 2; p++) {
        ReadKofObject(k, b, k.player1 + static_cast<uint32_t>(p) * k.playerSpace, false, left, out);
    }
    if (!k.projectiles) {
        return;
    }
    for (int n = 0; n < k.projectileCount; n++) {
        const uint32_t low = static_cast<uint32_t>(Word(b, k.projectiles + 2 * static_cast<uint32_t>(n))) & 0xFFFF;
        if (!low) {
            break;
        }
        const uint32_t block = 0x100000 | low;
        if (block == k.player1 || block == k.player1 + k.playerSpace || Word(b, block + 6) < 0) {
            continue;
        }
        ReadKofObject(k, b, block, true, left, out);
    }
}

unsigned KofBoxKinds(const KofBoxes &k) {
    unsigned kinds = 0;
    for (HitBox::Kind kind : k.kinds) {
        kinds |= 1u << kind;
    }
    kinds |= (k.pushBox ? 1u << HitBox::Push : 0) | (k.throwBox ? 1u << HitBox::Throw : 0) | (k.throwableBox ? 1u << HitBox::Throwable : 0);
    if (k.projectiles) {
        kinds |= 1u << HitBox::ShotAttack | 1u << HitBox::ShotHurt;
    }
    return kinds;
}

bool WideArena(const Board &b) {
    return !b.guest && g_values && Value(*g_values, kWide) && !Value(*g_values, kWalls) && Fighting(b);
}

bool WideShown(const Board &b) {
    if (b.guest) {
        return !b.noPicture;
    }
    return g_values && Value(*g_values, kWide) && Fighting(b);
}

Game MakeGame(const Facts &facts) {
    g_facts = facts;
    std::fill(std::begin(g_at), std::end(g_at), -1);
    Game game;
    auto add = [&](Feature f, recomp::FeatureInfo info) {
        g_at[f] = static_cast<int>(game.features.size());
        game.features.push_back(std::move(info));
    };
    add(kFreePlay, {"free_play", "Game", "Free play",
                    "No coins: Start begins a game, and a second player joins with their own Start. The board's own free play, "
                    "its BIOS's: the game is as an arcade set to free play.",
                    0, {"On", "Off"}});
    if (facts.secretAt || facts.secretHooks) {
        // (the same row in every game that has one, so the launcher's page for every game has it once)
        add(kSecret, {"secret_characters", "Game", "Secret characters",
                      "The characters the game hides until a code is entered at the select screen are there to choose from "
                      "the start, as if the code had been entered. Some have no picture. Garou: past the ends of the row. KOF '98: "
                      "hold Start while choosing Rugal. KOF 2002: behind the timer, down from the third face of the third row. SVC "
                      "Chaos: in the empty middle. Off: as the arcade has it. Online, the host's choice.",
                      0, {}});
    }
    if (facts.selectClock) {
        add(kSelectTime, {"select_time", "Game", "Character select time",
                          "Unlimited: the clock at the character select screen stands still. In training sessions it is unless "
                          "this is Off. Off online.",
                          0, {"Unlimited in training", "Always unlimited", "Off"}});
    }
    add(kClock, {"training_clock", kTrainingPage, "Clock runs",
                 "In a training session the round's clock counts down as in a match. Off: it stays full.", 0, {}});
    if (facts.setLife) {
        add(kHealth, {"training_health", kTrainingPage, "Health refills",
                      "In a training session both fighters' life comes back after each combo (once a fighter is left alone for "
                      "half a second), or is kept full all the time.",
                      0, {"After each combo", "Always full", "Off"}});
    }
    if (facts.fillPower) {
        add(kPower, {"training_power", kTrainingPage, "Power refills",
                     "In a training session both fighters' power gauges are kept full (every stock too), for practising super "
                     "moves.",
                     0, {"On", "Off"}});
    }
    if (facts.life) {
        add(kCombo, {"training_combo", kTrainingPage, "Combo readout",
                     "Under the attacker's life bar: the hits and the damage of the combo being done, and of the last one.", 0,
                     {"On", "Off"}});
    }
    add(kHistory, {"training_history", kTrainingPage, "Input history",
                   "Each fighter's controls down the side of the picture as they change: the direction as a number (as on a "
                   "keypad, 6 towards the other fighter), the buttons, and how many frames each was held.",
                   0, {"Off", "Player 1", "Both players"}});
    if (facts.act) {
        add(kFrameData, {"training_frame_data", kTrainingPage, "Frame data",
                         "After each move: its startup (frames to its first frame out, that one counted), its active frames, its "
                         "recovery, and on a hit or a guard the advantage: how many frames sooner the attacker can act than the "
                         "other (+), or later (-). Read from the game's own state, frame by frame.",
                         0, {"On", "Off"}});
        add(kFrameMeter, {"training_frame_meter", kTrainingPage, "Frame meter",
                          "A row of cells for each fighter, a frame each: free to act (dark grey), a move's startup (green), its "
                          "attack out (red), its recovery (blue), reeling from a hit (yellow), from a guarded one (light blue). It "
                          "stands still once both fighters are free, so it can be read, and begins afresh with the next move.",
                          0, {}});
    }
    // The Dummy page: what the dummy does (one choice of them, Off the first), its recording, how it guards and answers.
    // (cps2recomp has them as six switches, one on at a time; here one dropdown: Way's order. A settings file of the
    // switches is read into it, port/main.cpp)
    add(kDummyDoes, {"dummy_does", kDummyPage, "Dummy does",
                     "What player 2 does in a training session. Stands, Crouches, Jumps (again and again): that, whatever its "
                     "controls do. Record: player 1's controls work player 2, and what they do is kept in the slot chosen (30 "
                     "seconds at most). Replay: player 2 does the recording over and over (any slot: each time from one picked at "
                     "random).",
                     0, {"Own controls", "Stands", "Crouches", "Jumps", "Record", "Replay", "Replay any slot"}});
    add(kCoinKeys, {"dummy_coin_keys", kDummyPage, "Coin records and replays",
                    "While fighting, player 1's Coin: tapped twice, Record starts (tapped twice again: it stops); tapped once, "
                    "Replay (while recording: the recording stops and plays at once; while replaying: it stops). Player 2 goes "
                    "back to what it was doing before. Off: Coin is a coin.",
                    0, {"On", "Off"}});
    add(kDummySlot, {"dummy_slot", kDummyPage, "Recording slot", "Which of three recordings Record makes and Replay plays.", 0,
                     {"1", "2", "3"}});
    add(kRecordStart, {"dummy_record_start", kDummyPage, "Recording starts",
                       "When Record begins to keep what player 1 does: at once, or after counting down one or three seconds, in "
                       "which player 1's controls already work player 2 (to put it where the recording should start from).",
                       0, {"At once", "After 1 second", "After 3 seconds"}});
    add(kReplayStart, {"dummy_replay_start", kDummyPage, "Replays start",
                       "Where Replay and the answer with the recording start: at the first thing pressed, without the standing "
                       "about before it (for an answer on the first frame it can act); or as recorded, with that wait kept (for "
                       "an answer that waits, or a timing). The standing about after the last press is never kept.",
                       0, {"At the first press", "As recorded"}});
    add(kDummyGuard, {"dummy_guard", kDummyPage, "Guards",
                      "Player 2 guards player 1's attacks, standing or crouching as each needs: always; only for a moment after "
                      "being hit (to see whether a combo really is one); one attack in two, at random; only the first attack "
                      "and not the ones that follow it (to see whether a string or a frame trap leaves a gap); or always, but "
                      "only standing or only crouching (so that lows, or overheads and jump-ins, hit).",
                      0, {"Off", "Always", "After a hit", "At random", "First hit only", "Standing only", "Crouching only"}});
    if (facts.act) {
        add(kDummyReversal, {"dummy_reversal", kDummyPage, "Answers with the recording",
                             "Player 2 plays the recording once as soon as it can act after guarding, after being hit (or knocked "
                             "down, or thrown), or both: record a reversal, a jab or a throw, and see what it beats.",
                             0, {"Off", "After guarding", "After being hit", "After either"}});
        add(kReversalRandom, {"dummy_reversal_random", kDummyPage, "Answers now and then",
                              "With an answer chosen: player 2 answers only one time in two, with any slot that has a recording, so "
                              "you cannot learn when or how it will.",
                              0, {}});
    }
    if (facts.boxes && facts.boxKinds) {
        for (const recomp::FeatureInfo &f : hitboxes::Features(facts.boxKinds)) {
            game.features.push_back(f);
        }
        game.hitBoxes = HitBoxes;
        if (facts.zoom) {
            game.hitBoxesUnzoomed = HitBoxesUnzoomed;
        }
    }
    add(kStartIn, {"start_in", "Game", "Start in",
                   "How the game starts. Arcade: as the board does, at its title. Training: straight into a training session "
                   "(a training session), at the start of a two-player match: choose your character (and the "
                   "game's mode or style, where it has one), then the dummy's with the same controls. The Training mode "
                   "page's Start training does the same while playing.",
                   0, {"Arcade", "Training"}});
    game.commands = {{kTrainingPage, "Start training",
                      "Starts a training session now: the board starts again and is run on unseen to the start of a two-player "
                      "match, as a training session. Choose your character (and the game's mode or style, "
                      "where it has one), then the dummy's with the same controls."}};
    game.command = [](int which) {
        // (the board made anew is a training session: its kSession is set as it is made, game.start)
        g_run = Run{};
        g_run.view = g_run.begin = model::IsStart(which);
        if (g_run.view) {
            model::Starting(which);
        }
        g_run.on = which == 0 || g_run.view;
        g_run.pending = which == 0 ? 1 : g_run.view ? kViewer : 0;
    };
    // (a training session's run presses Start for both players, as an MVS takes them: an AES's game goes to its own mode
    // select instead, so the session's board is an MVS; a Reset makes the System mode's again)
    game.commandOnMvs = [](int which) { return which == 0 || model::IsStart(which); };
    game.trainingTogether = []() {
        g_run = Run{};
        g_run.on = true;
        g_run.pending = 2;
    };
    game.startCommand = [](const std::vector<int> &values) { return Value(values, kStartIn) == 1 ? 0 : -1; };
    game.unseen = Unseen;
    game.beforeFrame = BeforeFrame;
    game.start = [](Board &b) {
        b.afterInputRead = AfterInputRead;
        b.featureWords[kSession] = g_run.pending; // (any other board made, a Reset's too, is not a session)
        g_run.pending = 0;
        if (g_facts.colours) {
            colours::Attach(b);
        }
        if (g_facts.start) {
            g_facts.start(b);
        }
    };
    game.givenToPerson = facts.givenToPerson;
    game.afterFrame = AfterFrame;
    game.overlay = Overlay;
    game.marks = Marks;
    game.keepPoint = KeepPoint;
    game.pointKeys = [](const Board &b, const std::vector<int> &) { return Training(b) || Viewing(b); };
    game.inTraining = [](const Board &b) { return Training(b); };
    game.menuOpened = [](Board &b) { b.featureWords[kTaps] = 0; }; // (a Coin tap waiting to be one or two: dropped)
    game.playing = [](Board &b) { return Fighting(b) && !Viewing(b); };
    if (facts.strip.first || facts.stageColumns) {
        add(kWide, {"widescreen", "Display", "Widescreen",
                    facts.boardsWalls ? "Show fights in 16:9. The fighters keep to the original fighting area. Experimental. Off online."
                                      : "Show fights in 16:9 and let the fighters move farther apart. Experimental. Off online.", 0, {}});
        if (!facts.boardsWalls) {
            add(kWalls, {"widescreen_walls", "Display", "Invisible walls",
                         "With widescreen on, keep the original fighting area and camera limits inside the wider picture.", 0, {}});
        }
    }
    if (facts.model) {
        game.commandNow = model::Command;
        game.commandFolder = model::CommandFolder;
        game.panel = []() -> const model::Panel & { return model::ShownPanel(); };
        game.slowedBy = [](const Board &b, const std::vector<int> &values) { return Viewing(b) && !g_run.on ? model::SlowedBy(values) : 1; };
        game.noAhead = [](const Board &b) { return Viewing(b); };
        model::Register(*facts.model, game, facts.colours != nullptr);
    }
    if (facts.colours && facts.model) {
        colours::Register(*facts.colours, facts.model->characters, game);
    }
    if (facts.stages) {
        guest::Register(facts, game);
    }
    game.round = facts.round;
    game.roundIsMatch = facts.roundIsMatch;
    game.match = facts.match;
    if (facts.life) {
        game.lives = [](const Board &b, int out[2]) {
            out[0] = g_facts.life(b, 0);
            out[1] = g_facts.life(b, 1);
        };
    }
    return game;
}

} // namespace neogecomp::fight
