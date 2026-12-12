// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// Waku Waku 7: its facts for the training mode (runtime/fight.h).
//
// Where Waku Waku 7 keeps its fighters, their life, power and boxes: found in the game's own code and memory as it runs
// here. peon2's fbneo-training-mode (games/wakuwak7) gave the first places to look (life, the gauge and its stocks, the
// facing, the clock); a description only, no code taken from it. There is no public hit box viewer for the game: the
// boxes are as its own test reads them (the routines at 0C1412 to 0C1A04, 0B7CBE and 002416).
#include "../../../runtime/fight.h"
#include "../../../runtime/native68k.h"

#include <iterator>

namespace neogecomp {

namespace {
    // The fighters' blocks (player 1's, player 2's: 0x140 apart). In each: +04 x and +08 height above the ground (longs,
    // in 1/256 pixels), +18 bit 0 facing left, +1E the frame's place in the fighter's box table, +2A the frame's
    // description, +3E the attack's, +42 the attack spent (set as it lands), +44 its hits left, +4A life (a word,
    // 0xFFE4 full), +4E the fighter's attack not tested, +56 the gauge, +58 its stocks, +1A and +76 what it is doing
    constexpr uint32_t kPlayer1 = 0x100100, kSpace = 0x140;
    uint32_t Block(int player) {
        return kPlayer1 + static_cast<uint32_t>(player) * kSpace;
    }
    // Each side's projectiles: six objects as the fighters' (the same fields), 0x6E apart; in use while their first word
    // is not 0
    constexpr uint32_t kShots[2] = {0x100380, 0x100614};
    constexpr uint32_t kShotSpace = 0x6E;
    constexpr int kShotCount = 6;
    // The scene (6: a match, its rounds' intros and ends too), the round's clock (a word counting down by 10 a frame,
    // 655 a second shown) and the screen's left edge in the stage
    constexpr uint32_t kClock = 0x100B02, kScreenLeft = 0x106C68;
    // The most stocks each side's gauge holds
    constexpr uint32_t kStocksMost = 0x1065E8;
    constexpr int kLifeFull = 0xFFE4;
    // The ground's line on the screen
    constexpr int kGround = 196;
    // The zoom: the point across the picture is drawn about (a word), and the scales across and down (words, 256 at full
    // size), as the object drawing routine at 03C984 reads them (copied to 105AC4 at 049F34)
    constexpr uint32_t kZoomCentre = 0x106C54, kZoom = 0x106C58;

    // The program's tables (the first megabyte's)
    uint32_t ProgramLong(const Board &b, uint32_t address) {
        if (address + 4 > b.program.size() || address >= 0x100000) {
            return 0;
        }
        const uint8_t *p = &b.program[address];
        return static_cast<uint32_t>(p[0]) << 24 | static_cast<uint32_t>(p[1]) << 16 | static_cast<uint32_t>(p[2]) << 8 | p[3];
    }
    int ProgramWord(const Board &b, uint32_t address) {
        if (address + 2 > b.program.size() || address >= 0x100000) {
            return 0;
        }
        return static_cast<int16_t>(b.program[address] << 8 | b.program[address + 1]);
    }
    uint32_t Long(const Board &b, uint32_t address) {
        return static_cast<uint32_t>(fight::Word(b, address) & 0xFFFF) << 16 | static_cast<uint32_t>(fight::Word(b, address + 2) & 0xFFFF);
    }
    // (a place: a long in 1/256 pixels)
    int Long256(const Board &b, uint32_t address) {
        return static_cast<int32_t>(Long(b, address)) >> 8;
    }

    // A round under way (its intro and KO too): the words at 1016C0, 1016C8 and 1016D0 are 1 in every round, one player's
    // or two's, and 0 everywhere else (the attract show, How to play with its demonstration fight, the choice of
    // characters). (6 at 100B44, taken before for this, is the stage of a one-player game: 0 in two players' rounds,
    // 6 for a part of How to play)
    bool Fighting(const Board &b) {
        return fight::GameRunning(b, kPlayer1) && fight::Word(b, 0x1016C0) == 1 && fight::Word(b, 0x1016C8) == 1 &&
               fight::Word(b, 0x1016D0) == 1;
    }

    // An object's boxes: its frame's list of six box ids (the box table's at 0DFB48: x, width, y, height, each a word,
    // from the object's place, x for an object facing right, y upwards). The list's places: 0, 2, 4 where it is hit (head,
    // body, legs), 6 where a hit counts double, 8 its attack, A its body (pushing)
    enum Slot { kHead, kBody, kLegs, kDouble, kAttack, kPush };
    // (`table`: the object's set of box lists: which, kept at 1017AC, by the object's kind: 0 player 1, 2 player 1's
    // projectiles, 4 player 2, 6 player 2's projectiles)
    void ObjectBoxes(const Board &b, uint32_t object, uint32_t table, bool shot, uint8_t owner, std::vector<HitBox> &out) {
        const uint32_t set = ProgramLong(b, 0x1B144 + (static_cast<uint32_t>(fight::Word(b, 0x1017AC + table)) & 0xFFFF));
        if (!set) {
            return;
        }
        const uint32_t list = ProgramLong(b, set + (static_cast<uint32_t>(fight::Word(b, object + 0x1E)) & 0xFFFF));
        if (!list) {
            return;
        }
        const int x = Long256(b, object + 4) - fight::Word(b, kScreenLeft), y = Long256(b, object + 8);
        const int flags = fight::Word(b, object + 0x18);
        // (the attack: out while the frame says so, not spent, with a hit left, its object's attacks tested; a frame that
        // takes hold at once, a throw's, has no box)
        const uint32_t frameAt = Long(b, object + 0x2A) & 0xFFFFFF, attackAt = Long(b, object + 0x3E) & 0xFFFFFF;
        const bool attackOut = fight::Word(b, object + 0x42) == 0 && frameAt + 0x10 <= b.program.size() &&
                               frameAt < 0x100000 && b.program[frameAt + 0xF] != 0 && !(ProgramWord(b, frameAt + 0xA) & 0x1000) &&
                               (fight::Word(b, object + 0x44) != 0 || (attackAt + 4 < b.program.size() && attackAt < 0x100000 && b.program[attackAt + 4] != 0)) &&
                               (shot || fight::Word(b, object + 0x4E) == 0);
        // (not hit at all: the game's tests pass it by)
        const int doing = fight::Word(b, object + 0x76);
        const bool hittable = fight::Word(b, object + 0x84) == 0 && doing != 0x4E && doing != 0x4F;
        for (int slot = shot ? kAttack : kHead; slot <= (shot ? kAttack : kPush); slot++) {
            const uint32_t id = static_cast<uint32_t>(ProgramWord(b, list + 2 * static_cast<uint32_t>(slot))) & 0xFFFF;
            if (!id) {
                continue;
            }
            HitBox::Kind kind;
            if (slot == kAttack) {
                if (!attackOut) {
                    continue;
                }
                kind = shot ? HitBox::ShotAttack : HitBox::Attack;
            } else if (slot == kPush) {
                kind = HitBox::Push;
            } else {
                if (!hittable) {
                    continue;
                }
                kind = HitBox::Hurt;
            }
            const uint32_t at = 0xDFB48 + id * 8;
            const int dx = ProgramWord(b, at), w = ProgramWord(b, at + 2), dy = ProgramWord(b, at + 4), h = ProgramWord(b, at + 6);
            // (turned about the object's place when it faces left, or is upside down: as the game's test turns them)
            const int x0 = (flags & 1) ? x - dx - w + 1 : x + dx;
            const int y0 = (flags & 2) ? y - dy - h + 1 : y + dy;
            HitBox box{static_cast<float>(x0), static_cast<float>(kGround - (y0 + h)), static_cast<float>(x0 + w),
                       static_cast<float>(kGround - y0), kind};
            box.owner = owner;
            out.push_back(box);
        }
    }

    void BoxesNow(const Board &b, std::vector<HitBox> &out) {
        for (int p = 0; p < 2; p++) {
            ObjectBoxes(b, Block(p), p ? 4 : 0, false, static_cast<uint8_t>(p), out);
        }
        for (int p = 0; p < 2; p++) {
            for (int n = 0; n < kShotCount; n++) {
                const uint32_t shot = kShots[p] + static_cast<uint32_t>(n) * kShotSpace;
                if (fight::Word(b, shot) != 0) {
                    ObjectBoxes(b, shot, p ? 6 : 2, true, static_cast<uint8_t>(p), out);
                }
            }
        }
    }

    // The fighters' attacks as the game tested them this frame, and whether each landed (kept by frame, as fight.cpp keeps
    // what it draws). The game moves each fighter on to its next frame after the test: an attack on its last frame out is
    // gone after the frame without having landed. The toolkit takes an attack out as tested and gone after as one that
    // landed (hit or guarded), so such an attack is kept in the boxes read after the frame unless it did land
    struct TestedAttacks {
        uint64_t frame = ~0ull;
        bool out[2] = {}, landed[2] = {};
        HitBox box[2] = {};
    } g_attacks[4];
    bool g_inTest = false;

    void Boxes(const Board &b, std::vector<HitBox> &out) {
        const size_t from = out.size();
        BoxesNow(b, out);
        const TestedAttacks &t = g_attacks[b.frame % std::size(g_attacks)];
        if (g_inTest || t.frame != b.frame) {
            return;
        }
        for (int p = 0; p < 2; p++) {
            if (!t.out[p] || t.landed[p]) {
                continue;
            }
            bool still = false;
            for (size_t n = from; n < out.size(); n++) {
                still = still || (out[n].kind == HitBox::Attack && out[n].owner == p);
            }
            if (!still) {
                out.push_back(t.box[p]);
            }
        }
    }

    // What a fighter is doing, by its state (+1A: the same numbers for every fighter below 60, its own moves from 60).
    // Free: the states in which a button starts a move at once, as each fighter's tables of what each button does in each
    // state have them (Rai's A at 0D367C): standing, crouching (and getting up), walking, in the air, landing, holding a
    // guard (16 17 19 1A 1C 1D: its pose before an attack lands and after the guard ends). Pressing a button frame by
    // frame shows a move's last frames give only a cancel into another move (a chain), and the fighter first free on the
    // frame its state goes back to one of these. Guard: held in a guard by an attack (18 standing, 1B crouching, 1E in the
    // air). Hit: reeling, knocked down, on the ground, getting up (30 to 5F) and held in a throw (100 on)
    fight::Act ActOf(int state) {
        switch (state) {
        case 0x00: case 0x02: case 0x03: case 0x05: case 0x06: case 0x07: case 0x09: case 0x0A: case 0x0D: case 0x0E:
        case 0x11: case 0x12: case 0x14: case 0x16: case 0x17: case 0x19: case 0x1A: case 0x1C: case 0x1D: case 0x2B:
        case 0x2C: case 0x2D: case 0x2E:
            return fight::Act::Free;
        case 0x18: case 0x1B: case 0x1E:
            return fight::Act::Guard;
        default:
            break;
        }
        if ((state >= 0x30 && state < 0x60) || state >= 0x100) {
            return fight::Act::Hit;
        }
        return fight::Act::Busy;
    }

    // The box test's hooks. The fighters' attack test (0B7CBE), as it begins for the first fighter tested this frame
    // (player 1's, or player 2's when player 1's attacks are not tested): both attacks are as they were before either
    // landed (one landing marks only its own spent)
    bool Tested(M68K &c) {
        Board &b = static_cast<Board &>(c.bus);
        if (!(c.a[1] == kPlayer1 || (c.a[1] == Block(1) && fight::Word(b, kPlayer1 + 0x4E) != 0)) || !Fighting(b)) {
            return false;
        }
        // (the board counts the frame as it ends: kept by the count then, as fight::BoxesTested keeps it)
        TestedAttacks &t = g_attacks[(b.frame + 1) % std::size(g_attacks)];
        t = TestedAttacks{};
        t.frame = b.frame + 1;
        static std::vector<HitBox> boxes;
        boxes.clear();
        g_inTest = true;
        BoxesNow(b, boxes);
        g_inTest = false;
        for (const HitBox &box : boxes) {
            if (box.kind == HitBox::Attack && box.owner < 2) {
                t.out[box.owner] = true;
                t.box[box.owner] = box;
            }
        }
        g_inTest = true;
        fight::BoxesTested(c);
        g_inTest = false;
        return false;
    }
    // An attack landing: its box met the other fighter's, and the game goes on to judge the hit or the guard (0B86AE, and
    // 0B8764 for the legs' box), the attacker in A1
    bool Landed(M68K &c) {
        Board &b = static_cast<Board &>(c.bus);
        TestedAttacks &t = g_attacks[(b.frame + 1) % std::size(g_attacks)];
        if (t.frame == b.frame + 1) {
            for (int p = 0; p < 2; p++) {
                if (c.a[1] == Block(p)) {
                    t.landed[p] = true;
                }
            }
        }
        return false;
    }

    fight::Facts Facts() {
        fight::Facts f;
        // (Start training: its How to play, then the character select, frames after both players joined, nothing pressed)
        f.selectAfterJoin = 2620;
        // (the character select: each side's word at 100BDA and 100BDB is 7 while it chooses and 1 once it has chosen)
        f.selecting = [](const Board &b) {
            return (fight::Byte(b, 0x100BDA) == 7 || fight::Byte(b, 0x100BDA) == 1) && (fight::Byte(b, 0x100BDB) == 7 || fight::Byte(b, 0x100BDB) == 1);
        };
        f.chosen = [](const Board &b, int p) { return fight::Byte(b, 0x100BDA + static_cast<uint32_t>(p)) == 1; };
        f.fighting = Fighting;
        // (the round's number, the byte at 106985: 1 the first of a match, set back to 1 as the match ends; the scene stays
        // a round's from one round to the next, and the number goes on as it does)
        f.round = [](const Board &b) { return static_cast<int>(fight::Byte(b, 0x106985)); };
        // (... and the stage of a one-player game, the byte at 100BB8, counted on as a match is won: some of its matches
        // are of one round)
        f.match = [](const Board &b) { return static_cast<int>(fight::Byte(b, 0x100BB8)); };
        f.screenX = [](const Board &b, int p) { return Long256(b, Block(p) + 4) - fight::Word(b, kScreenLeft); };
        f.airborne = [](const Board &b, int p) { return Long256(b, Block(p) + 8) > 0; };
        f.facingRight = [](const Board &b, int p) { return (fight::Word(b, Block(p) + 0x18) & 1) == 0; };
        f.life = [](const Board &b, int p) { return fight::Word(b, Block(p) + 0x4A) & 0xFFFF; };
        f.setLife = [](Board &b, int p, int life) { fight::SetWord(b, Block(p) + 0x4A, static_cast<uint16_t>(life)); };
        f.lifeFull = kLifeFull;
        f.fillPower = [](Board &b, int p) {
            // (every stock the gauge holds: once they are all there the game keeps the gauge itself empty)
            const int most = fight::Word(b, kStocksMost + 2 * static_cast<uint32_t>(p));
            if (most > 0 && most < 10 && fight::Word(b, Block(p) + 0x58) < most) {
                fight::SetWord(b, Block(p) + 0x58, static_cast<uint16_t>(most));
            }
        };
        f.clockValue = [](const Board &b) { return fight::Word(b, kClock) & 0xFFFF; };
        // (held at 60 seconds once it has begun to count down: before that the round's intro keeps it at its start)
        f.holdClock = [](Board &b) {
            if (fight::Byte(b, kClock) < 0x9B) {
                fight::SetByte(b, kClock, 0x9B);
            }
        };
        f.act = [](const Board &b, int p) { return ActOf(fight::Word(b, Block(p) + 0x1A) & 0xFFFF); };
        // (the zoom out when the fighters part: the game draws its objects (the routine at 03C984) at
        // 106C54 + ((x - 320) * the scale across) >> 8 across, x a fighter's in the stage, and the scale at 106C58 (256 at
        // full size; 106C5A the scale down), copied there at 049F34. At full size 106C54 is 320 less the screen's left
        // edge (the word at 106C68), so the fighters' places on the screen are their x less that edge; zoomed, the point
        // the picture is scaled about is where x - 320 + 106C54 is the same zoomed or not. Down, about the ground's line, as
        // tools/check_zoom.sh measures it)
        f.zoom = [](const Board &b, fight::Facts::Zoom &z) {
            const int across = fight::Word(b, kZoom), down = fight::Word(b, kZoom + 2);
            if (across < 64 || across >= 256 || down < 64 || down > 256) {
                return false;
            }
            z.scale = static_cast<float>(across) / 256.0f;
            z.scaleY = static_cast<float>(down) / 256.0f;
            // (the place on the screen, pre, at full size: x less the left edge; zoomed: centre + (pre + left - 320) * s,
            // which is anchor + (pre - anchor) * s with this anchor)
            const float shift = static_cast<float>(fight::Word(b, kZoomCentre)) +
                                static_cast<float>(fight::Word(b, kScreenLeft) - 320) * z.scale;
            z.x = shift / (1.0f - z.scale);
            z.y = kGround;
            return true;
        };
        // (the word at +92 of a fighter's block is 1 while the computer plays it, and 0 for a person: the game then reads
        // the pad and not its script of moves, the routines at 0AC86C and 0B4300)
        f.givenToPerson = [](Board &b, int p) { fight::SetWord(b, Block(p) + 0x92, 0); };
        f.boxes = Boxes;
        f.boxKinds = 1u << HitBox::Hurt | 1u << HitBox::Attack | 1u << HitBox::Push | 1u << HitBox::ShotAttack;
        f.start = [](Board &) {
            static bool added = false;
            if (!added) {
                added = true;
                AddHook(0x0B7CBE, "boxes tested", Tested);
                AddHook(0x0B86AE, "attack landed", Landed);
                AddHook(0x0B8764, "attack landed low", Landed);
            }
        };
        return f;
    }
} // namespace

const Game &ThisGame() {
    static const Game game = [] {
        Game g = fight::MakeGame(Facts());
        g.soundtrack = {Soundtrack::Driver::SnkTable, 0x5E32, 0x00, 0, 0, 0x20, 0x0A};
        return g;
    }();
    return game;
}

} // namespace neogecomp
