// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// The King of Fighters 2003: its facts for the training mode (runtime/fight.h).
//
// KOF 2003 is not built as KOF '97 to 2002 are: its fighters are objects of a pool (80 of 180 bytes from 100000, each
// with its name at +10; a fighter takes two), three a side there at once, the pointers at 107D1C and 107D3C saying which
// is on. Life, the power gauge and what a side holds are in the cartridge's own RAM (the NEO-PVC's, 2FE000), one block a
// side (2FE800, 2FEC00) and one a fighter. All found from the game's own code and checked in its memory as it runs here.
#include <algorithm>
#include <cstring>

#include "../../../runtime/fight.h"
#include "../../../runtime/native68k.h"
#include "../../../runtime/places.h"
#include "songs.h"
#include "model_facts.h"

namespace neogecomp {

namespace {
    // (which screen: 3 a fight, its intro and its result too; 2 from How to play to the order select)
    constexpr uint32_t kScreen = 0x10791C;
    // (the fighter now on, a long each side, FFFFFFFF while there is none; and which of its team it is, 0 the first)
    constexpr uint32_t kFighterOn = 0x107D1C, kFighterSpace = 0x20, kTurn = 0x107D1A;
    // (the clock: seconds in BCD, then the frames of the second; nought while no round is under way: FF while it is)
    constexpr uint32_t kClock = 0x107D62, kUnderWay = 0x107D5E;
    // (the team's three picks, FF until made; and the same in the order they fight in, FF one that is not there)
    constexpr uint32_t kPicks = 0x107D0C, kOrder = 0x107D12;
    // (who plays a side: FF a person; and the mode's bits: 0 a team's, 2 a home console's practice)
    constexpr uint32_t kPerson = 0x107D0A, kPersonBefore = 0x107A40, kMode = 0x107860;
    constexpr uint32_t kCameraX = 0x1087BC, kCameraY = 0x1087C0;
    constexpr uint32_t kPool = 0x100000, kObjectSize = 0x180, kObjects = 0x50;

    uint8_t Pvc(const Board &b, uint32_t address) {
        return b.pvc.ram[address & 0x1FFF];
    }
    int PvcWord(const Board &b, uint32_t address) {
        return Pvc(b, address) << 8 | Pvc(b, address + 1);
    }
    void SetPvcWord(Board &b, uint32_t address, int value) {
        b.pvc.ram[address & 0x1FFF] = static_cast<uint8_t>(value >> 8);
        b.pvc.ram[(address & 0x1FFF) + 1] = static_cast<uint8_t>(value);
    }

    bool IsOn(const Board &b, int p) {
        return fight::Word(b, kFighterOn + static_cast<uint32_t>(p) * kFighterSpace) >= 0;
    }
    uint32_t Fighter(const Board &b, int p) {
        const uint32_t low = static_cast<uint32_t>(fight::Word(b, kFighterOn + 2 + static_cast<uint32_t>(p) * kFighterSpace)) & 0xFFFF;
        return IsOn(b, p) ? 0x100000 | low : (p ? 0x101B00 : 0x101080);
    }
    uint32_t Side(int p) {
        return p ? 0x2FEC00 : 0x2FE800;
    }
    // (the block of a side's fighter: what is left of its life at +1C; bit 7 of its first byte set once it is beaten)
    uint32_t Own(int p, int turn) {
        return Side(p) + 0x100 * static_cast<uint32_t>(1 + (turn < 3 ? turn : 0));
    }
    uint32_t OwnOn(const Board &b, int p) {
        return Own(p, fight::Byte(b, kTurn + static_cast<uint32_t>(p)) & 3);
    }
    // (a fighter alone on its side, in a home console's single modes, has three lives' worth: 150, a team's 70 each)
    constexpr int kLife = 0x70, kAloneLife = 0x150;
    bool Alone(const Board &b, int p) {
        return fight::Byte(b, kOrder + 2 + 3 * static_cast<uint32_t>(p)) == 0xFF;
    }
    // (the most stocks a side can hold now: three, and one more for each of its team beaten, five at most; three for a
    // fighter alone: the game's own count at 028492)
    int MostStocks(const Board &b, int p) {
        int most = 3;
        for (int n = 0; n < 3 && !Alone(b, p); n++) {
            most += Pvc(b, Own(p, n)) >> 7;
        }
        return most < 5 ? most : 5;
    }

    // An object of the pool by its name (eight letters at +10, the first cleared as the object goes)
    uint32_t Named(const Board &b, const char *name) {
        for (uint32_t n = 0; n < kObjects; n++) {
            const uint32_t at = kPool + n * kObjectSize;
            if (!std::memcmp(&b.ram[(at & 0xFFFF) + 0x10], name, 8)) {
                return at;
            }
        }
        return 0;
    }

    // ---- The boxes ----
    // A fighter's (and a projectile's) are six bytes each: its id, then the place from the object's and half the width and
    // height, the place in twos. Four from +A0, each tested while its bit of +4F is set; the body at +B8, which is where
    // a throw takes hold too; a throw at +BE, there only as it is tested
    bool IsAttack(const Board &b, uint32_t at, int id) {
        // (the ids that attack, a bit each: the game's own two tables of 128, one for all and one for each kind of object)
        auto Long = [&](uint32_t a) {
            return a + 3 < b.program.size() ? static_cast<uint32_t>(b.program[a]) << 24 | static_cast<uint32_t>(b.program[a + 1]) << 16 |
                                                  static_cast<uint32_t>(b.program[a + 2]) << 8 | b.program[a + 3]
                                            : 0u;
        };
        const uint32_t own = Long(0x06C62E + 4 * (fight::Byte(b, at + 0x1F) & 0x3Fu));
        const uint32_t word = 4 * static_cast<uint32_t>(id >> 5), bit = 1u << (id & 31);
        return ((Long(0x015D86 + word) | Long(own + word)) & bit) != 0;
    }
    void ReadObject(const Board &b, uint32_t at, bool shot, std::vector<HitBox> &out) {
        const int flags = fight::Byte(b, at + 0x0F), side = fight::Word(b, at + 0x1C);
        const bool right = (flags & 2) != 0, fixed = (flags & 8) != 0;
        // (as the game's own drawing of its boxes, left in the program, puts them: 0F8C12; half the depth at +2C is height)
        const int x = fight::Word(b, at + 0x24) - (fixed ? 0 : fight::Word(b, kCameraX));
        const int y = 239 + (fixed ? 0 : fight::Word(b, kCameraY)) - fight::Word(b, at + 0x28) - (fight::Word(b, at + 0x2C) >> 1);
        const int scaleX = fight::Byte(b, at + 0x30) + 1, scaleY = fight::Byte(b, at + 0x32) + 1;
        auto add = [&](uint32_t box, HitBox::Kind kind) {
            const int dx = 2 * static_cast<int8_t>(fight::Byte(b, box + 2)) * scaleX / 256;
            const int dy = 2 * static_cast<int8_t>(fight::Byte(b, box + 3)) * scaleY / 256;
            const int cx = x + (right ? dx : -dx), cy = y - (flags & 4 ? -dy : dy);
            const int w = fight::Byte(b, box + 4) * scaleX / 256, h = fight::Byte(b, box + 5) * scaleY / 256;
            if (w && h) {
                out.push_back({static_cast<float>(cx - w), static_cast<float>(cy - h), static_cast<float>(cx + w),
                               static_cast<float>(cy + h), kind, static_cast<uint8_t>(side & 5 ? 0 : 1)});
            }
        };
        if (!shot && fight::Byte(b, at + 0xB9)) {
            add(at + 0xB8, HitBox::Push);
        }
        // (an attack that has landed stays where it was, bits 2 and 3 of +0C set: the game tests it no more)
        const bool spent = (fight::Byte(b, at + 0x0C) & 0x0C) != 0;
        for (uint32_t n = 0; n < 4; n++) {
            const uint32_t box = at + 0xA0 + 6 * n;
            const int id = fight::Byte(b, box) & 0x7F;
            if (!(fight::Byte(b, at + 0x4F) >> n & 1) || !id) {
                continue;
            }
            if (IsAttack(b, at, id)) {
                if (!spent) {
                    add(box, shot ? HitBox::ShotAttack : HitBox::Attack);
                }
            } else if (id < 0x0F) {
                add(box, shot ? HitBox::ShotHurt : HitBox::Hurt);
            } else if (id < 0x1C) {
                add(box, HitBox::ShotHurt);
            } else if (id < 0x20) {
                add(box, HitBox::Guard);
            }
        }
        if (!shot && fight::Byte(b, at + 0xBE)) {
            add(at + 0xBE, HitBox::Throw);
        }
    }
    void Boxes(const Board &b, std::vector<HitBox> &out) {
        // (the picture is zoomed only as a fight's intro begins: the scale back at FFFF before anyone can move)
        if (fight::Word(b, 0x1087C4) != -1) {
            return;
        }
        const uint32_t on[2] = {Fighter(b, 0), Fighter(b, 1)};
        for (int p = 0; p < 2; p++) {
            if (IsOn(b, p)) {
                ReadObject(b, on[p], false, out);
            }
        }
        // (the objects tested this frame: how many, then the low half of each one's place. Gone once they are tested)
        const int count = fight::Word(b, 0x10A3DE);
        for (int n = 0; n < count && n < static_cast<int>(kObjects); n++) {
            const uint32_t at = 0x100000 | (static_cast<uint32_t>(fight::Word(b, 0x10A3E0 + 2 * static_cast<uint32_t>(n))) & 0xFFFF);
            if (at != on[0] && at != on[1]) {
                ReadObject(b, at, true, out);
            }
        }
    }

    fight::Facts Facts() {
        fight::Facts f;
        // (Start training: player 2 can join only once the team select is up (its How to play is player 1's alone), and the
        // select's clock (16 seconds, 107D62) is running from then: the cursors take a press 60 frames after both joined.
        // Later, the clock ran out as player 2's team was being picked, and the game picked the rest itself)
        f.selectAfterJoin = SelectAfterJoin(60);
        // (a side's choice is done once its team is picked; or its one fighter, in a home console's single modes and for the
        // ones that fight alone, 22 and 23, or the pair, 24 its second)
        f.selectClock = 0x107D62;
        f.chosen = [](const Board &b, int p) {
            const uint32_t at = kPicks + 3 * static_cast<uint32_t>(p);
            const int first = fight::Byte(b, at) & 0x3F, second = fight::Byte(b, at + 1) & 0x3F;
            const bool one = !(fight::Byte(b, kMode) & 1) || first == 0x22 || first == 0x23;
            return fight::Byte(b, one ? at : second == 0x24 ? at + 1 : at + 2) != 0xFF;
        };
        // (then the order they fight in, both sides at once: the select's own object counts each side's at +130 and +134,
        // three once it is made)
        f.laterBegun = [](const Board &b) { return Named(b, "ORDRINFO") && Named(b, "SEL DIR "); };
        f.laterChosen = [](const Board &b, int p) {
            const uint32_t at = Named(b, "SEL DIR ");
            return !at || fight::Byte(b, at + 0x130 + 4 * static_cast<uint32_t>(p)) >= 3;
        };
        // (a side the computer plays: its objects' bit for a side of the computer's (4, 8) made a person's (1, 2), the object
        // that plays it sent to the game's own routine that takes an object away, and the side's byte a person's)
        f.givenToPerson = [](Board &b, int p) {
            const uint32_t person = kPerson + static_cast<uint32_t>(p);
            const int computers = p ? 8 : 4, persons = p ? 2 : 1;
            for (uint32_t n = 0; n < kObjects; n++) {
                const uint32_t at = kPool + n * kObjectSize;
                const int side = fight::Word(b, at + 0x1C);
                if (!fight::Byte(b, at + 0x10) || (side & 0x0F) != computers) {
                    continue;
                }
                if (!std::memcmp(&b.ram[(at & 0xFFFF) + 0x10], "SEQUENCE", 8)) {
                    fight::SetWord(b, at, 0);
                    fight::SetWord(b, at + 2, 0xFFC8);
                }
                fight::SetWord(b, at + 0x1C, static_cast<uint16_t>((side & ~0x0F) | persons));
            }
            if (fight::Byte(b, person) != 0xFF) {
                fight::SetByte(b, person, 0xFF);
                // (the fight's main task, at 107900, keeps the two bytes as the fight began: one that differs is a new
                // challenger come in, and the match is begun again; 00BF2E)
                fight::SetByte(b, kPersonBefore + static_cast<uint32_t>(p), 0xFF);
                SetPvcWord(b, p ? 0x2FF008 : 0x2FF004, 0xFFFF);
                SetPvcWord(b, p ? 0x2FF00A : 0x2FF006, 0xFFFF);
            }
        };
        // (from the fighters' walking on to the last of the result; a fighter changing places with its partner is no end)
        f.fighting = [](const Board &b) {
            return fight::GameRunning(b, 0x101080) && fight::Word(b, kScreen) == 3 && (fight::Byte(b, kUnderWay) != 0 || (IsOn(b, 0) && IsOn(b, 1)));
        };
        // (a team battle is one round, its fighters changing within it)
        f.round = [](const Board &) { return 1; };
        f.roundIsMatch = true;
        f.screenX = [](const Board &b, int p) { return fight::Word(b, Fighter(b, p) + 0x24) - fight::Word(b, kCameraX); };
        f.airborne = [](const Board &b, int p) { return fight::Word(b, Fighter(b, p) + 0x28) > 0; };
        f.facingRight = [](const Board &b, int p) { return (fight::Byte(b, Fighter(b, p) + 0x0F) & 2) != 0; };
        f.life = [](const Board &b, int p) {
            const int life = PvcWord(b, OwnOn(b, p) + 0x1C);
            return Alone(b, p) ? (life * kLife + kAloneLife - 1) / kAloneLife : life;
        };
        f.setLife = [](Board &b, int p, int life) {
            SetPvcWord(b, OwnOn(b, p) + 0x1C, Alone(b, p) ? life * (kAloneLife / kLife) : life);
        };
        f.lifeFull = kLife;
        f.fillPower = [](Board &b, int p) {
            const int most = MostStocks(b, p);
            uint8_t &stocks = b.pvc.ram[(Side(p) + 4) & 0x1FFF];
            if (stocks < most) {
                stocks = static_cast<uint8_t>(most);
            }
        };
        f.clockValue = [](const Board &b) { return fight::Word(b, kClock) & 0xFFFF; };
        f.holdClock = [](Board &b) {
            const uint8_t seconds = fight::Byte(b, kClock);
            if (fight::Byte(b, kUnderWay) && seconds && seconds < 0x60) {
                fight::SetByte(b, kClock, 0x60);
            }
        };
        f.act = [](const Board &b, int p) {
            if (!fight::Byte(b, kUnderWay)) {
                return fight::Act::Free; // (before and after the round: no move's frames)
            }
            const uint32_t at = Fighter(b, p);
            // (hit this frame: the attack's id at +CC, and at +D2 the box it met, a guard's being 1C to 1F)
            if (fight::Byte(b, at + 0xCC)) {
                const int met = fight::Byte(b, at + 0xD2) & 0x7F;
                return met >= 0x1C && met < 0x20 ? fight::Act::Guard : fight::Act::Hit;
            }
            const int reel = fight::Byte(b, at + 0xDB);
            if (reel & 3) {
                return fight::Act::Hit;
            }
            // (bit 3 while an attack it guarded holds it; bit 2 alone is the guard it takes as one comes near, left at will)
            if (reel & 8) {
                return fight::Act::Guard;
            }
            // (what the game's own test for a move with the partner asks for, 02449A: no attack, roll or change going on;
            // but a jump, its bit 4 of +D7, which a fighter can attack from)
            auto Long = [&](uint32_t a) {
                return static_cast<uint32_t>(fight::Word(b, a) & 0xFFFF) << 16 | static_cast<uint32_t>(fight::Word(b, a + 2) & 0xFFFF);
            };
            const bool busy = (Long(at + 0xD4) & 0x003F04E8) || (Long(at + 0xD8) & 0x08000000) || (fight::Byte(b, at + 0xDC) & 0x80);
            return busy ? fight::Act::Busy : fight::Act::Free;
        };
        // (an attack that lands is noted at +C4 until the next frame: the id of the box it met, FF for a throw)
        f.landed = [](const Board &b, int p) {
            const int met = fight::Byte(b, Fighter(b, p) + 0xC4) & 0x7F;
            return met && met < 0x20 && (met < 0x0F || met >= 0x1C);
        };
        f.boxes = Boxes;
        f.boxKinds = 1u << HitBox::Hurt | 1u << HitBox::Attack | 1u << HitBox::Guard | 1u << HitBox::Push | 1u << HitBox::Throw |
                     1u << HitBox::ShotHurt | 1u << HitBox::ShotAttack;
        // (the routine that tests every throw and attack of the frame)
        // The stage keeps its planes whole in VRAM, the columns on the picture chained to the first of them there: the main
        // plane, which goes as the camera does, in 48 columns from 49, 73 or 93 on by the stage, and what is in front of it
        // (or behind) in the columns from 1 on, of any height; a few stages have a low piece of the ground more, before the
        // main plane or after it. A chain that reaches an edge of the picture goes on past it.
        f.stageColumns = [](Board &b) {
            auto &video = b.video;
            const auto &v = video.s.vram;
            const int camera = fight::Word(b, kCameraX);
            video.viewLeft = std::clamp(-NeoVideo::kMargin, -camera, 768 - camera - NeoVideo::kWideWidth);
            constexpr int kNear = 49, kLow = 57, kAfter = 97, kFighters = 121, kLast = 141;
            int main = 0;
            for (int n = kLast - 1; n >= 1; --n) { // (the main plane's first, before the others are gone through)
                const int rows = v[0x8200 + n] & 63;
                if ((v[0x8200 + n] & 64) || rows < 4 || (n >= kFighters && rows != 32) || !(v[0x8201 + n] & 64)) {
                    continue;
                }
                int count = 1;
                while (n + count < kLast && (v[0x8200 + n + count] & 64)) {
                    ++count;
                }
                const int x = ((v[0x8400 + n] >> 7) + 128) % 512 - 128;
                if (n >= kNear && rows == 32) {
                    main = n - (camera + x) / 16;
                }
                const int first = rows == 32 && n >= kNear && main ? main : n < kNear ? 1 : n >= kAfter ? kAfter : kLow;
                const int end = first == main ? main + 48 : n < kNear ? kNear : n >= kAfter ? kFighters : main;
                for (int j = first; j < end; ++j) {
                    const int px = x + (j - n) * 16;
                    const bool left = j < n && x <= 0 && px + 16 > video.viewLeft;
                    const bool right = j >= n + count && x + 16 * count >= NeoVideo::kWidth && px < video.viewLeft + NeoVideo::kWideWidth;
                    if (left || right) {
                        auto &col = video.extra.emplace_back();
                        col.anchor = n;
                        col.x = px;
                        std::copy_n(&v[64 * j], 64, col.words);
                    }
                }
            }
        };
        f.start = [](Board &) {
            static bool added = false;
            if (!added) {
                added = true;
                // Adjust the screen bounds before the game applies the
                // fighter's own offset. Keep the original 768-pixel stage.
                AddHook(0x02725C, "wide left wall", [](M68K &c) {
                    if (fight::WideArena(static_cast<Board &>(c.bus))) {
                        c.d[0] -= std::clamp(static_cast<int>(c.d[0] & 65535), 0, NeoVideo::kMargin);
                    }
                    return false;
                });
                AddHook(0x027274, "wide right wall", [](M68K &c) {
                    if (fight::WideArena(static_cast<Board &>(c.bus))) {
                        c.d[2] += std::clamp(768 - static_cast<int>(c.d[2] & 65535), 0, NeoVideo::kMargin);
                    }
                    return false;
                });
                AddHook(0x0159F0, "boxes tested", fight::BoxesTested);
                AddHook(0x026FA4, "the model viewer's frame", kof2003::ModelStep);
            }
        };
        f.model = &kof2003::Model(Fighter); // (model_facts.h)
        f.colours = &kof2003::Colours();
        static const guest::Stages stages = [] {
            guest::Stages t;
            // (the panel's words are in the fix layer; the first palettes are the fighters', 7F their shadows)
            t.scenery = [](int, uint8_t palette) { return palette >= 0xC0; };
            t.fighter = [](int, uint8_t palette) { return palette >= 0x10 && palette < 0x70; };
            t.camera = [](const Board &b, guest::Camera &c) {
                c = {fight::Word(b, kCameraX), 0, 768 - NeoVideo::kWidth, fight::Word(b, kCameraY)};
            };
            t.aim = [](Board &b, int x, int up) {
                fight::SetWord(b, kCameraX, static_cast<uint16_t>(x));
                fight::SetWord(b, kCameraY, static_cast<uint16_t>(up));
                fight::SetWord(b, Fighter(b, 0) + 0x24, static_cast<uint16_t>(x + 130));
                fight::SetWord(b, Fighter(b, 1) + 0x24, static_cast<uint16_t>(x + 190));
            };
            t.floor = 204;
            for (uint16_t song = 0x21; song <= 0x34; song++) {
                t.tunes.push_back(song);
            }
            return t;
        }();
        f.stages = &stages;
        return f;
    }
} // namespace

const Game &ThisGame() {
    static const Game game = [] {
        Game g = fight::MakeGame(Facts());
        // (the sound driver is KOF 2002's, SNK's of 2000, its table of the commands' kinds at the same place)
        // (a byte follows each of 15 to 1F: the number of a sound or a voice of that kind; the driver's own table, 0D7B)
        g.soundtrack = {Soundtrack::Driver::SnkTable, 0x307C, 0x20, 0, 0, 0x20, 0x0A};
        // (the driver takes the byte after each of these as a voice's or a sound's number or a setting, not as music)
        g.soundtrack.paramCmds = 1u << 0x0E | 1u << 0x15 | 1u << 0x16 | 1u << 0x17 | 1u << 0x18 | 1u << 0x19 | 1u << 0x1A | 1u << 0x1B | 1u << 0x1C | 1u << 0x1D | 1u << 0x1E | 1u << 0x1F;
        g.soundtrack.twoParamCmds = 1u << 0x14; // (a bank's command and its voice, both)
        g.songs = GameSongs();
        return g;
    }();
    return game;
}

} // namespace neogecomp
