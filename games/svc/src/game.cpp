// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// SNK vs. Capcom: SVC Chaos: its facts for the training mode (runtime/fight.h).
//
// SVC Chaos is built on the engine of KOF '97 to 2002, with larger blocks: the fighters' are at 10A100 and 10A380, the
// projectiles' among 64 from 100100, 280 bytes each. The place, the facing, the box slots' status, life's and the gauge's
// words and what a fighter may do now are where KOF 2002 has them (games/kof2002/src); the boxes moved to +262, 6 bytes
// each, their places in twos, and several ids changed their kind. All found from the game's own code and checked in its
// memory as it runs here; the fbneo-training-mode scripts' addresses were a guide to where life and the boxes are.
#include "../../../runtime/fight.h"
#include "../../../runtime/native68k.h"
#include "../../../runtime/places.h"
#include "songs.h"
#include "../../../runtime/kof_wide.h"
#include "../../../runtime/kof_model.h"

namespace neogecomp {

namespace {
    constexpr uint32_t kPlayer1 = 0x10A100, kSpace = 0x280;
    uint32_t Block(int player) {
        return kPlayer1 + static_cast<uint32_t>(player) * kSpace;
    }
    // (the round's clock: seconds in BCD, then the frames of the second)
    constexpr uint32_t kClock = 0x10AC14;
    // (what the round has come to, 10AC18 to 10AC1B: bit 6 of the last is set from the fighters' being let go to the end
    // of the result; bits 0 and 1 of the first as the winner's pose begins; 10B4B7 is nought outside a fight)
    constexpr uint32_t kResult = 0x10AC18, kUnderWay = 0x10AC1B, kPhase = 0x10B4B7;
    // (each side's fighter as picked, FF until it is; and the rounds fought and the stages done, from nought)
    constexpr uint32_t kPick = 0x10AC28, kPickSpace = 0x24, kRounds = 0x10ABE4, kStages = 0x10AC00;
    constexpr uint32_t kScreenLeft = 0x10B4CE;
    // (the objects that attack and those that can be hit this frame: the low half of each one's place, and how many bytes
    // of them. Taken away as they are tested)
    constexpr uint32_t kAttackers = 0x10C322, kAttackersSize = 0x10C422, kTargets = 0x10C3A2, kTargetsSize = 0x10C424;
    constexpr int kLife = 0xE0, kGauge = 0x6300;

    // (the fighters whose throw was tested this frame, a bit each: a throw is tried in the fighter's own turn, 00293C,
    // before the frame's other boxes are, and its box stays written in the block long after)
    unsigned g_throws = 0;

    // What each box id is, by the test's own tables: which ids attack and how (002588), and which each of those can meet
    // (002822 to 002849). 38 and 39 meet only an attack (a counter's), 3A to 3F only one another (shots that clash)
    int Kind(int id) {
        if (id == 0 || id > 0x3F) {
            return -1;
        }
        if (id == 0x0A || id == 0x0B || id == 0x38 || id == 0x39) {
            return HitBox::Guard;
        }
        if (id >= 0x3A) {
            return HitBox::ShotHurt;
        }
        return id == 5 || id == 6 || (id >= 0x0C && id != 0x17) ? HitBox::Attack : HitBox::Hurt;
    }

    void ReadObject(const Board &b, uint32_t at, bool shot, std::vector<HitBox> &out) {
        const bool right = (fight::Byte(b, at + 0x31) & 1) != 0;
        const int x = fight::Word(b, at + 0x18) - fight::Word(b, kScreenLeft), y = fight::Word(b, at + 0x26) - 16;
        const uint8_t owner = fight::Byte(b, at + 0x171) & 1;
        // (the place of the four boxes that attack and are hit counts in twos, that of the push and throw boxes in ones:
        // 002CEE, 002E34)
        auto add = [&](uint32_t box, int kind, int scale) {
            const int dx = scale * static_cast<int8_t>(fight::Byte(b, box + 1)), dy = scale * static_cast<int8_t>(fight::Byte(b, box + 2));
            const int w = fight::Byte(b, box + 3), h = fight::Byte(b, box + 4);
            if (w && h) {
                const int cx = x + (right ? -dx : dx), cy = y + dy;
                out.push_back({static_cast<float>(cx - w), static_cast<float>(cy - h), static_cast<float>(cx + w),
                               static_cast<float>(cy + h), static_cast<HitBox::Kind>(kind), owner});
            }
        };
        const int status = fight::Byte(b, at + 0x7C);
        for (uint32_t n = 0; n < 4; n++) {
            const uint32_t box = at + 0x262 + 6 * n;
            int kind = status >> n & 1 ? Kind(fight::Byte(b, box)) : -1;
            if (shot) {
                kind = kind == HitBox::Attack ? HitBox::ShotAttack : kind == HitBox::Hurt ? HitBox::ShotHurt : kind;
            }
            if (kind >= 0) {
                add(box, kind, 2);
            }
        }
        if (shot) {
            return;
        }
        if (fight::Byte(b, at + 0x27A) != 0xFF) {
            add(at + 0x27A, HitBox::Push, 1);
        }
        if (g_throws & (1u << owner)) {
            add(at + 0x188, HitBox::Throw, 1);
        }
        // (what a throw's test asks of who it takes hold of, 002950: not reeling, not just up, not out of every throw's reach)
        if (static_cast<int8_t>(fight::Byte(b, at + 0x18D)) >= 0 && !(fight::Byte(b, at + 0xE3) & 0x20) && !fight::Byte(b, at + 0x1D4) &&
            (fight::Byte(b, at + 0x7E) & 3) != 1) {
            add(at + 0x18D, HitBox::Throwable, 1);
        }
    }
    void Boxes(const Board &b, std::vector<HitBox> &out) {
        ReadObject(b, Block(0), false, out);
        ReadObject(b, Block(1), false, out);
        uint32_t seen[64];
        int count = 0;
        auto list = [&](uint32_t from, uint32_t size) {
            const int bytes = fight::Word(b, size);
            for (int n = 0; n < bytes && n < 0x80; n += 2) {
                const uint32_t at = 0x100000 | (static_cast<uint32_t>(fight::Word(b, from + static_cast<uint32_t>(n))) & 0xFFFF);
                bool had = at == Block(0) || at == Block(1) || count == 64;
                for (int k = 0; k < count; k++) {
                    had = had || seen[k] == at;
                }
                if (!had) {
                    seen[count++] = at;
                    ReadObject(b, at, true, out);
                }
            }
        };
        list(kAttackers, kAttackersSize);
        list(kTargets, kTargetsSize);
    }
    bool ThrowTested(M68K &c) {
        if (c.a[4] == Block(0) || c.a[4] == Block(1)) {
            g_throws |= c.a[4] == Block(1) ? 2u : 1u;
        }
        return false;
    }
    bool BoxesTested(M68K &c) {
        const bool done = fight::BoxesTested(c);
        g_throws = 0;
        return done;
    }

    // The model viewer (runtime/kof_model.h): the same engine, each side with one fighter, its number at kPick as it is
    // picked; the match's stage is at 10ABDC
    const model::Description &Model() {
        static const model::Description d = [] {
            fight::KofModel k;
            k.lists = 0x0A17E4; // (7464)
            k.records = 0x0A24D2;
            k.pictures = {0x200002, BankAt(0x500000)}; // (7252)
            k.pieces = {0x0A172C, BankAt(0x300000)}; // (7480, 7868)
            k.bank = BankAt(0x400000);
            k.stand = 0x028C94;
            k.step = 0x012276;
            k.nothing = 0x012274;
            k.shadows = {0x012322};
            k.player1 = kPlayer1;
            k.playerSpace = kSpace;
            k.screenLeft = kScreenLeft;
            k.teams[0] = kPick;
            k.teams[1] = kPick + kPickSpace;
            k.team = 1;
            k.order = 8; // (17E68)
            k.own = {{0x10, 0x2F}}; // (20: the second player's too, which is not drawn; its effects' are from there on)
            k.neither.clear();
            k.stage = 0x10ABDC; // (from the table at E469)
            k.phase = kPhase;
            model::Description m = fight::KofDescription(k);
            m.characters = {"Kyo Kusanagi", "Iori Yagami", "Ryo Sakazaki", "Terry Bogard", "Mai Shiranui", "Kasumi Todoh",
                            "Kim Kaphwan", "Mr. Karate", "Choi Bounge", "Earthquake", "Genjuro Kibagami", "Shiki",
                            "Geese Howard", "Mars People", "Goenitz", "Athena", "Ryu", "Ken", "Chun-Li", "Guile", "Dhalsim",
                            "Balrog", "Vega", "Sagat", "M. Bison", "Akuma", "Hugo", "Tessa", "Zero", "Demitri", "Dan",
                            "Red Arremer", "Orochi Iori", "Serious Mr. Karate", "Violent Ken", "Shin Akuma"};
            m.stages = {"Factory", "Railway", "Cathedral", "Forest", "Ruins", "Future city", "Shrine", "Heaven", "Hell",
                            "Fenced cage"};
            return m;
        }();
        return d;
    }

    // The characters' colours: eight palettes a set, sixteen apart, eight sets a character from 564538 on, to 10 on for
    // player 1 and 20 on for player 2; the next eight are its effects', the same in every colour, from 588538 on
    const colours::Description &Colours() {
        static const colours::Description d = [] {
            constexpr uint32_t kSets = BankAt(0x564538), kEffects = BankAt(0x588538);
            colours::Description c = fight::KofColours<Model>();
            c.sets = {"Colour 1", "Colour 2", "Colour 3", "Colour 4", "Colour 5", "Colour 6", "Colour 7", "Colour 8"}; // (A and C give 1, B and D 2)
            c.palette = [](const Board &b, int character, int set, int row, uint16_t out[]) {
                const uint32_t place = static_cast<uint32_t>(row < 8 ? 16 * (8 * character + set) + row : 64 * character + row - 8);
                return colours::InProgram(b, (row < 8 ? kSets : kEffects) + 32 * place, out);
            };
            c.loaded = nullptr;
            c.who = [](const Board &b, int side, int, int &character) {
                character = fight::Word(b, Block(side) + 0x70);
                return character >= 0 && character < static_cast<int>(Model().characters.size());
            };
            c.firstPalette[1] = 0x20;
            c.rows = 0xFFFF;
            return c;
        }();
        return d;
    }

    fight::Facts Facts() {
        fight::Facts f;
        // (Start training: the How to play, then the select screen, 626 frames after both players joined; its cursors take a press
        // some frames later)
        f.selectAfterJoin = SelectAfterJoin(660);
        // (a side's choice is its fighter, the colour with it: the byte is FF from the select screen's start until then)
        f.selectClock = 0x10CD6C;
        f.chosen = [](const Board &b, int p) { return fight::Byte(b, kPick + static_cast<uint32_t>(p) * kPickSpace) != 0xFF; };
        // (bit 7 of the byte at +171 is set while the computer plays the fighter, as KOF 2002's)
        f.givenToPerson = [](Board &b, int p) {
            fight::SetByte(b, Block(p) + 0x171, fight::Byte(b, Block(p) + 0x171) & 0x7F);
        };
        // (to the winner's pose: the next round's life is filled while what follows still runs)
        f.fighting = [](const Board &b) {
            return fight::GameRunning(b, kPlayer1) && fight::Byte(b, kPhase) && (fight::Byte(b, kUnderWay) & 0x40) && !(fight::Byte(b, kResult) & 3);
        };
        f.round = [](const Board &b) { return static_cast<int>(fight::Byte(b, kRounds)) + 1; };
        f.match = [](const Board &b) { return static_cast<int>(fight::Byte(b, kStages)); };
        f.screenX = [](const Board &b, int p) { return fight::Word(b, Block(p) + 0x18) - fight::Word(b, kScreenLeft); };
        f.airborne = [](const Board &b, int p) { return fight::Word(b, Block(p) + 0x20) > 0; };
        f.facingRight = [](const Board &b, int p) { return (fight::Byte(b, Block(p) + 0x31) & 1) != 0; };
        // (a knock out leaves it below nought)
        f.life = [](const Board &b, int p) {
            const int life = fight::Word(b, Block(p) + 0x138);
            return life > 0 ? life : 0;
        };
        f.setLife = [](Board &b, int p, int life) { fight::SetWord(b, Block(p) + 0x138, static_cast<uint16_t>(life)); };
        f.lifeFull = kLife;
        // (three levels of 2100: the third is MAX, begun as the game begins it once the gauge is full, 02A21C)
        f.fillPower = [](Board &b, int p) {
            fight::SetWord(b, Block(p) + 0xE8, kGauge);
            fight::SetByte(b, Block(p) + 0x11D, fight::Byte(b, Block(p) + 0x11D) | 0x20);
        };
        f.clockValue = [](const Board &b) { return fight::Word(b, kClock) & 0xFFFF; };
        f.holdClock = [](Board &b) {
            const uint8_t seconds = fight::Byte(b, kClock);
            if (seconds && seconds < 0x60) {
                fight::SetByte(b, kClock, 0x60);
            }
        };
        f.act = [](const Board &b, int p) {
            const uint32_t at = Block(p);
            // (bit 5 of +E3 while an attack holds it, bit 6 with it for one that hit or a throw; +1B0 the hits of the combo
            // it is in; +F4 what it may start now, bit 0 a normal attack)
            const int held = fight::Byte(b, at + 0xE3);
            if (fight::Byte(b, at + 0x1B0) || (held & 0x60) == 0x60) {
                return fight::Act::Hit;
            }
            if (held & 0x20) {
                return fight::Act::Guard;
            }
            return fight::Byte(b, at + 0xF4) & 1 ? fight::Act::Free : fight::Act::Busy;
        };
        f.boxes = Boxes;
        f.boxKinds = 1u << HitBox::Hurt | 1u << HitBox::Attack | 1u << HitBox::Guard | 1u << HitBox::Push | 1u << HitBox::Throw |
                     1u << HitBox::Throwable | 1u << HitBox::ShotHurt | 1u << HitBox::ShotAttack;
        // (the routine that tests every attack against every fighter and shot: an attack that lands is taken in there, its bit
        // cleared; and the one that tests a throw)
        f.stageColumns = [](Board &b) {
            fight::KofStage<0x10B4CE>(b);
            // SVC streams a narrower window than the 32-column ring.
            // Hidden slots can still contain the previous lap. Use the
            // column-major stage map when it matches the visible anchor.
            const auto &rom = b.program;
            const auto &v = b.video.s.vram;
            for (uint32_t p = 0x10B4CE; p < 0x10C4CE; p += 256) {
                const int first = (fight::Word(b, p + 0x5A) & 65535) - 0x8400;
                const int width = fight::Word(b, p + 0x62), height = fight::Word(b, p + 0x64);
                if (first < 1 || first + 32 > 381 || fight::Word(b, p + 0x60) != 32 ||
                    width < 32 || height < 1 || height > 32) {
                    continue;
                }
                const uint32_t map = (fight::Word(b, p + 0x68) & 255) << 16 | (fight::Word(b, p + 0x6A) & 65535);
                if (!map || map + width * height * 4 > rom.size()) {
                    continue;
                }
                auto word = [&](int x, int i) {
                    const uint32_t at = map + x * height * 4 + i * 2;
                    return rom[at] << 8 | rom[at + 1];
                };
                for (auto &col : b.video.extra) {
                    const int n = col.anchor;
                    if (n < first || n >= first + 32) {
                        continue;
                    }
                    const int scroll = fight::Word(b, p);
                    const int x = (scroll + col.x - b.video.sceneOffset[n] + 8) / 16;
                    const int anchorX = ((v[0x8400 + n] >> 7) + 128) % 512 - 128;
                    const int live = (scroll + anchorX + 8) / 16;
                    if (x < 0 || x >= width || live < 0 || live >= width) {
                        continue;
                    }
                    int matches = 0;
                    for (int i = 0; i < height * 2; i += 2) {
                        matches += v[64 * n + i] != 0 && v[64 * n + i] == word(live, i);
                    }
                    if (matches >= 4) {
                        for (int i = 0; i < height * 2; ++i) {
                            col.words[i] = word(x, i);
                        }
                    }
                }
            }
        };
        f.secretHooks = !kAlwaysSecret; // (a hack that has them at its own select screen: no switch, no hooks' work)
        f.start = [](Board &) {
            static bool added = false;
            if (!added) {
                added = true;
                AddHook(0x073EAA, "wide walls", fight::KofWalls);
                AddHook(0x074146, "wide camera", fight::KofCamera);
                // Secret characters: the select screen has two grids, each place's neighbours, fighter and position: A565E,
                // and A553E with the hidden fighters' places too, used only on a home console set for it (10FE80). The two
                // blocks that choose: the cursor's move, and where it is drawn
                AddHook(0x00DCDA, "the cursor's move", [](M68K &c) {
                    if (!fight::SecretOn()) {
                        return false;
                    }
                    const uint8_t way = c.bus.Read8(0x0A54E6 + (c.bus.Read8(c.a[4] + 0xD6) & 0xF));
                    if (way & 0x80) {
                        return false;
                    }
                    c.d[7] = way;
                    c.d[0] = (c.d[0] & ~0xFFFFu) | ((c.bus.Read16(c.a[4] + 0xD2) * 8u + way) & 0xFFFF);
                    c.a[0] = 0x0A553E;
                    c.pc = 0x00DD18;
                    return true;
                });
                AddHook(0x00DEDC, "the cursor's place", [](M68K &c) {
                    if (fight::SecretOn()) {
                        c.a[0] = 0x0A553E;
                    }
                    return false;
                });
                AddHook(0x0022E2, "boxes tested", BoxesTested);
                AddHook(0x012276, "the model viewer's frame", fight::KofModelStep);
                AddHook(0x00293C, "a throw tested", ThrowTested);
            }
        };
        f.model = &Model();
        f.colours = &Colours();
        static const guest::Stages stages = [] {
            guest::Stages s = fight::KofStages({0x30, 0x7F, {{0x21, 0x29}, {0x40, 0x40}}});
            // (the two have words first, the stage darkened behind them)
            s.begun = [](const Board &b) { return (fight::Byte(b, kUnderWay) & 0x40) != 0; };
            return s;
        }();
        f.stages = &stages;
        return f;
    }
} // namespace

const Game &ThisGame() {
    static const Game game = [] {
        Game g = fight::MakeGame(Facts());
        // (the sound driver is KOF 2003's, byte for byte, its table of the commands' kinds at the same place)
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
