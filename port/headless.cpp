// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// The board with no window: the checks' runner. Runs the game's set for some frames and writes what it is asked for.
//   --rom FOLDER                       where the sets are (default: rom)
//   --config FILE                      a game.cfg (default: the one built in)
//   --frames N                         frames to run (default 600)
//   --cpu interpreter|blocks|native|check   how the 68000 is run (native: its translated code where there is some)
//   --z80 interpreter|native           how the Z80 is run (native, the default: its translated code where it matches)
//   --shot FRAME:file.png              the picture after that frame
//   --panel-shot FRAME:file.png        ... with the model viewer's or colour editor's panel over it, as in a window 1280
//                                      wide (--panel-shot-crt: as on an arcade monitor)
//   --press FRAME:COUNT:P1:P2:SYSTEM   controls held for COUNT frames from FRAME (hex bits: machine/inputs.h)
//   --hash-log FILE                    each frame's state hash, a line a frame
//   --wav FILE                         the sound, stereo 16-bit
//   --record-entries FILE              places the game's code reached by computed jumps, added to FILE
//   --record-z80-entries FILE          the same for the Z80 (a line each: "sm1 0123" or "m1 0123", the program mapped)
//   --dump-z80 FRAME:file              the Z80's 64 KB as it sees them after that frame (its RAM in them), and in
//                                      file.program the program it had mapped (sm1 or m1)
//   --state-log FILE                   each frame's hash of the whole board's saved state (every chip, every register)
//   --dump FRAME:file                  work RAM after that frame
//   --dump-video FRAME:file            video RAM after that frame (68 KB, words with the high byte first), then the
//                                      palettes in use: for finding what a game's sprites are
//   --ramlog FILE F1-F2                work RAM after each frame F1..F2, 64 KB a frame (as the MiSTer core's simulation writes it)
//   --save-state FRAME:file / --load-state file
//   --reload N                         after N frames run, --load-state's state loaded again, as a player loads one (what the
//                                      program keeps itself, the dummy's recordings, stays). With one, --press and
//                                      --feature-at count the frames run, not the board's: they go on past it
//                                      (more than once: each a load of its own; tools/check_dummy.py)
//   --feature-at FRAME:NAME=VALUE      a feature set before that frame, as in the menu
//   --match CHARACTER:STAGE:FILE       in a fighting game, after --training: player 1 made that character and the match
//                                      put on that stage (their numbers in the model viewer's lists), run on until the
//                                      fighters may move, its state saved to FILE, "match: FRAME of STAGES" said, and quit
//   --match-button N[:PRESSES]         the button both sides are chosen with there (0 to 3; A unless said; 03: A and
//                                      D together), a set of colours;
//                                      A for so many presses first, through the menus before the characters, and
//                                      every other one after, for a menu that takes nothing else
//   --features                         the game's own features run (with their defaults)
//   --aes                              the home console (needs an AES BIOS)
//   --backup FILE                      the board's battery RAM (eeprom.bin): read and written as --card's file is
//   --region japan|usa|europe          the country the board is for (default: the BIOS's own; or --feature region=1..3)
//   --card FILE                        its memory card: read from the file if it is there, and written to it at the end
//   --training                         as Start in Training: the game's first command begun (a training session) and
//                                      the board run to its select screen with the controls the game gives (--features)
//   --command FRAME:WHICH              the menu's command WHICH of the game's (Game::commands), before that frame; at frame
//                                      0 one that begins a mode, in place of --training's (--training)
//   --begin                            as Begin now: the board begins at the stage --feature start_stage chose (--features)
//   --saves DIR                        the folder the game's own files go under (the model viewer's exports)
//   --give-person FRAME:SIDE           before that frame, a side the computer plays (0 or 1) made a person's as Coin does
//                                      in a match replay (Game::givenToPerson): that side's --press must then move it
//   --box-log FILE F1-F2               after each frame F1..F2: the frame, the hit boxes as the overlay draws them on
//                                      the picture shown then (those of the frame before, Hw::kPictureLag), this frame's
//                                      as at full size (Game::hitBoxesUnzoomed; none for a game that does not zoom),
//                                      work RAM, all of VRAM and the picture's sprite by pixel
//                                      (NeoVideo::spriteOwners: the checks' tools/check_zoom_boxes.py)
//   --stage NAME                       fight on another game's stage (runtime/guest.h): its name in the settings file, as
//                                      wakuwak7-1, "random", with --guest ID=PATH a guest's ROM set (none: --rom's folder)
//   --stage-check                      the other stage waited for, and at the end how well its camera kept with the
//                                      game's; fails if it was not shown or did not
//   --no-overlay                       KOF '98's cartridge as the MiSTer core has it: no overlay at 000100
//   --dump-program FILE / --dump-bios FILE   the translators' images (the program's first MB; the BIOS): then quits
//   --z80-ramlog FILE F1-F2            after each frame F1..F2: the Z80's RAM (F800-FFFF, 2 KB), for timing songs
//   --only-song NN                     the first piece of music the game asks for played as song NN (hex) instead, and
//                                      every sound command after it sent as one the driver does nothing for: the song heard on its own, to time it
//                                      (the custom soundtrack's song lists; NEOGECOMP_SOUNDTRACK_LOG lists the music)
//   --dump-set DIR                     the cartridge as loaded (decrypted), a file a region, and DIR/set.txt, for the
//                                      MiSTer core's simulation: then quits
#include "../machine/neogeo.h"
#include "../machine/read_file.h"
#include "../runtime/game.h"
#include "../runtime/guest.h"
#include "../runtime/model.h"
#include "../runtime/model_panel.h"
#include "../runtime/romset.h"
#include "../runtime/state.h"
#include "png_write.h"
#include "scene_split.h"
#include "state_file.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

using namespace neogecomp;

int main(int argc, char **argv) {
    std::string cardPath, backupPath, configPath, romFolder = "rom", cpuMode = "native", z80Mode = "native", hashLog, entriesPath, wavPath, loadState;
    std::string z80EntriesPath, stateLog;
    std::map<uint64_t, std::string> z80Dumps;
    uint64_t frames = 600, lateCount = 0;
    int cpuSpeed = 1;
    std::vector<std::pair<uint64_t, int>> commands;
    bool features = false, noOverlay = false, aesMode = false;
    int region = 0; // (NeoGeo::Region)
    std::string programPath, biosPath, setFolder, ramLogPath, boxLogPath, z80LogPath;
    uint64_t ramFrom = 0, ramTo = 0, boxFrom = 0, boxTo = 0, z80From = 0, z80To = 0;
    bool training = false, begin = false;
    int onlySong = -1;
    uint32_t autoSeed = 0;
    std::set<uint64_t> reloads;
    std::multimap<uint64_t, std::pair<std::string, int>> featuresAt;
    std::vector<std::pair<std::string, int>> setFeatures;
    std::map<uint64_t, std::string> shots, panelShots[2], splits, dumps, videoDumps, saveStates, given;
    struct Press {
        uint64_t from, count;
        uint32_t p1, p2, system;
    };
    std::vector<Press> presses;
    struct Poke {
        uint64_t from, count;
        uint32_t address;
        std::string bytes;
    };
    std::vector<Poke> pokes;
    int matchCharacter = 0, matchStage = 0, matchFirst = 0;
    uint32_t matchButtons = kInButton1;
    std::string matchFile, stageName;
    bool stageCheck = false;
    for (int i = 1; i < argc; i++) {
        const std::string a = argv[i];
        auto next = [&]() -> std::string {
            if (i + 1 >= argc) {
                fprintf(stderr, "%s needs a value\n", a.c_str());
                exit(2);
            }
            return argv[++i];
        };
        auto frameAnd = [&](std::map<uint64_t, std::string> &into) {
            const std::string v = next();
            const size_t colon = v.find(':');
            into[strtoull(v.c_str(), nullptr, 10)] = v.substr(colon + 1);
        };
        if (a == "--stage") {
            stageName = next();
            features = true;
        } else if (a == "--stage-check") {
            stageCheck = true;
        } else if (a == "--guest") {
            const std::string v = next();
            guest::SetFor(v.substr(0, v.find('=')), v.substr(v.find('=') + 1));
        } else if (a == "--rom" || a == "--roms") {
            romFolder = next();
        } else if (a == "--ramlog") {
            ramLogPath = next();
            const std::string range = next();
            ramFrom = strtoull(range.c_str(), nullptr, 10);
            ramTo = strtoull(range.substr(range.find('-') + 1).c_str(), nullptr, 10);
        } else if (a == "--z80-ramlog") {
            z80LogPath = next();
            const std::string range = next();
            z80From = strtoull(range.c_str(), nullptr, 10);
            z80To = strtoull(range.substr(range.find('-') + 1).c_str(), nullptr, 10);
        } else if (a == "--box-log") {
            boxLogPath = next();
            const std::string range = next();
            boxFrom = strtoull(range.c_str(), nullptr, 10);
            boxTo = strtoull(range.substr(range.find('-') + 1).c_str(), nullptr, 10);
        } else if (a == "--training") {
            training = true;
            features = true;
        } else if (a == "--begin") {
            begin = features = true;
        } else if (a == "--saves") {
            SetSavesDir(next());
        } else if (a == "--command") {
            // (FRAME:WHICH; at frame 0: before the board's start, the board run to it as --training's is)
            const std::string v = next();
            commands.push_back({strtoull(v.c_str(), nullptr, 10), atoi(v.substr(v.find(':') + 1).c_str())});
            training = features = true;
        } else if (a == "--dump-set") {
            setFolder = next();
        } else if (a == "--dump-program") {
            programPath = next();
        } else if (a == "--dump-bios") {
            biosPath = next();
        } else if (a == "--auto") {
            autoSeed = static_cast<uint32_t>(strtoul(next().c_str(), nullptr, 10));
            features = true; // (free play: Start begins a game)
        } else if (a == "--config") {
            configPath = next();
        } else if (a == "--frames") {
            frames = strtoull(next().c_str(), nullptr, 10);
        } else if (a == "--cpu") {
            cpuMode = next();
        } else if (a == "--cpu-speed") {
            cpuSpeed = atoi(next().c_str());
        } else if (a == "--z80") {
            z80Mode = next();
        } else if (a == "--record-z80-entries") {
            z80EntriesPath = next();
        } else if (a == "--dump-z80") {
            frameAnd(z80Dumps);
        } else if (a == "--state-log") {
            stateLog = next();
        } else if (a == "--shot") {
            frameAnd(shots);
        } else if (a == "--panel-shot" || a == "--panel-shot-crt") {
            frameAnd(panelShots[a == "--panel-shot-crt"]);
        } else if (a == "--split") { // (FRAME:FOLDER: the scene export at a frame, port/scene_split.h; told of on stdout)
            frameAnd(splits);
        } else if (a == "--dump") {
            frameAnd(dumps);
        } else if (a == "--dump-video") {
            frameAnd(videoDumps);
        } else if (a == "--save-state") {
            frameAnd(saveStates);
        } else if (a == "--give-person") {
            frameAnd(given);
        } else if (a == "--load-state") {
            loadState = next();
        } else if (a == "--reload") {
            reloads.insert(strtoull(next().c_str(), nullptr, 10));
        } else if (a == "--feature-at") {
            features = true;
            const std::string v = next();
            const size_t colon = v.find(':'), equals = v.find('=');
            if (colon == std::string::npos || equals == std::string::npos || equals < colon) {
                fprintf(stderr, "--feature-at FRAME:NAME=VALUE\n");
                return 2;
            }
            featuresAt.insert({strtoull(v.c_str(), nullptr, 10), {v.substr(colon + 1, equals - colon - 1), atoi(v.substr(equals + 1).c_str())}});
        } else if (a == "--hash-log") {
            hashLog = next();
        } else if (a == "--only-song") {
            onlySong = static_cast<int>(strtol(next().c_str(), nullptr, 16));
        } else if (a == "--wav") {
            wavPath = next();
        } else if (a == "--record-entries") {
            entriesPath = next();
        } else if (a == "--no-overlay") {
            noOverlay = true;
        } else if (a == "--card") {
            cardPath = next();
        } else if (a == "--aes") {
            aesMode = true;
        } else if (a == "--backup") {
            backupPath = next();
        } else if (a == "--region") {
            const std::string v = next();
            region = v == "japan" ? 1 : v == "usa" ? 2 : v == "europe" ? 3 : 0;
            if (!region) {
                fprintf(stderr, "--region japan|usa|europe\n");
                return 2;
            }
        } else if (a == "--match") {
            const std::string v = next();
            char file[1024] = {};
            if (sscanf(v.c_str(), "%d:%d:%1023[^\n]", &matchCharacter, &matchStage, file) != 3) {
                fprintf(stderr, "--match CHARACTER:STAGE:FILE\n");
                return 2;
            }
            matchFile = file;
            training = features = true;
        } else if (a == "--match-button") {
            const std::string v = next();
            matchButtons = 0;
            for (size_t n = 0; n < v.size() && v[n] >= '0' && v[n] <= '3'; n++) {
                matchButtons |= static_cast<uint32_t>(kInButton1) << (v[n] - '0');
            }
            matchFirst = v.find(':') == std::string::npos ? 0 : atoi(v.substr(v.find(':') + 1).c_str());
        } else if (a == "--features") {
            features = true;
        } else if (a == "--feature") {
            features = true;
            const std::string v = next();
            setFeatures.push_back({v.substr(0, v.find('=')), atoi(v.substr(v.find('=') + 1).c_str())});
        } else if (a == "--poke") {
            // (FRAME:COUNT:ADDRESS:BYTES, hex: written to work RAM before each of those frames, to find what an address does)
            Poke p{};
            unsigned long long from = 0, count = 0;
            char bytes[65] = {};
            if (sscanf(next().c_str(), "%llu:%llu:%x:%64[0-9A-Fa-f]", &from, &count, &p.address, bytes) != 4) {
                fprintf(stderr, "--poke FRAME:COUNT:ADDRESS:BYTES\n");
                return 2;
            }
            p.from = from;
            p.count = count;
            p.bytes = bytes;
            pokes.push_back(p);
        } else if (a == "--press") {
            Press p{};
            unsigned long long from = 0, count = 0;
            if (sscanf(next().c_str(), "%llu:%llu:%x:%x:%x", &from, &count, &p.p1, &p.p2, &p.system) < 3) {
                fprintf(stderr, "--press FRAME:COUNT:P1[:P2[:SYSTEM]]\n");
                return 2;
            }
            p.from = from;
            p.count = count;
            presses.push_back(p);
        } else {
            fprintf(stderr, "unknown argument %s\n", a.c_str());
            return 2;
        }
    }

    guest::SetsIn(romFolder);
    guest::Look();
    guest::Check(stageCheck);
    // (random, or a game's id: any of its; or one of its stages)
    if (const size_t of = FeatureIndex("guest_game"); !stageName.empty() && of < AllFeatures().size()) {
        const std::vector<std::string> &games = AllFeatures()[of].ids;
        const auto game = std::find(games.begin(), games.end(), stageName.substr(0, stageName.find('-')));
        if (game != games.end()) {
            setFeatures.push_back({"guest_game", static_cast<int>(game - games.begin())});
            stageName = stageName.find('-') == std::string::npos ? "" : stageName;
        }
    }
    if (!stageName.empty()) {
        const size_t at = FeatureIndex("guest_stage");
        const std::vector<std::string> ids = at < AllFeatures().size() ? AllFeatures()[at].ids : std::vector<std::string>{};
        const auto it = std::find(ids.begin(), ids.end(), stageName);
        if (it == ids.end()) {
            fprintf(stderr, "no stage %s; there are:", stageName.c_str());
            for (const std::string &id : ids) {
                fprintf(stderr, " %s", id.c_str());
            }
            fprintf(stderr, "\n");
            return 2;
        }
        setFeatures.push_back({"guest_stage", static_cast<int>(it - ids.begin())});
    }
    GameConfig config;
    std::string error;
    if (configPath.empty()) {
        ParseGameConfig(BuiltInGameConfig(), config);
    } else if (!ReadGameConfig(configPath, config, error)) {
        fprintf(stderr, "%s\n", error.c_str());
        return 1;
    }
    auto board = std::make_unique<NeoGeo>();
    if (!LoadSet(romFolder, config, *board, error)) {
        fprintf(stderr, "%s\n", error.c_str());
        return 1;
    }
    // (KOF '98's cartridge as the MiSTer core has it, with no overlay at 000100: machine/neogeo_cart.cpp)
    board->overlayOff = noOverlay;
    board->SetCpuSpeed(cpuSpeed);
    for (const auto &[name, val] : setFeatures) {
        if (name == "system_mode" && val == 1) {
            aesMode = true;
        }
        if (name == "region" && val >= 0 && val <= 3) {
            region = val;
        }
    }
    if (region) {
        board->region = static_cast<NeoGeo::Region>(region);
        board->Reset();
    }
    if (aesMode) {
        if (!board->HasAesBios()) {
            fprintf(stderr, "AES mode requested, but no AES BIOS (neo-epo.bin, neo-po.bin or aes.rom) found\n");
            return 1;
        }
        board->aes = true;
        board->Reset();
    }
    if (std::vector<uint8_t> data; !backupPath.empty() && ReadWholeFile(backupPath, data) && data.size() == board->backup.size()) {
        board->backup = data;
    }
    if (std::vector<uint8_t> data; !cardPath.empty() && ReadWholeFile(cardPath, data) && data.size() == board->card.size()) {
        board->card = data;
    }
    if (!setFolder.empty()) {
        // (each region as the board holds it: the program's words low byte first, as the core's loader's "swap" mode
        // leaves them; the sprites' two files of a pair a byte each in turn, as its "even" and "odd"; the rest as they are)
        std::string list = "# written by neogecomp-headless --dump-set: the cartridge as the port loaded it. region file offset mode\n";
        auto write = [&](const char *region, const char *name, const uint8_t *data, size_t size) {
            if (!size) {
                return;
            }
            if (FILE *f = fopen((setFolder + "/" + name).c_str(), "wb")) {
                fwrite(data, 1, size, f);
                fclose(f);
            }
            list += std::string(region) + " " + name + " 0 raw\n";
        };
        const size_t first = std::min<size_t>(board->program.size(), 0x100000);
        write("p1", "p1.bin", board->program.data(), first);
        write("p2", "p2.bin", board->program.data() + first, board->program.size() - first);
        write("s1", "s1.bin", board->fix.data(), board->fix.size());
        write("m1", "m1.bin", board->m1.data(), board->m1.size());
        write("v", "v.bin", board->adpcmA.data(), board->adpcmA.size());
        write("c", "c.bin", board->sprites.data(), board->sprites.size());
        if (FILE *f = fopen((setFolder + "/set.txt").c_str(), "w")) {
            fputs(list.c_str(), f);
            fclose(f);
        }
        printf("adpcmB %zu bytes%s\n", board->adpcmB.size(), board->adpcmB.empty() || board->adpcmB == board->adpcmA ? " (none or the same as v)" : " (DIFFERENT from v)");
        return 0;
    }
    if (!biosPath.empty()) {
        // (the BIOS translator's image: the 128 KB at C00000)
        if (FILE *f = fopen(biosPath.c_str(), "wb")) {
            fwrite(board->bios.data(), 1, board->bios.size(), f);
            fclose(f);
        }
        if (programPath.empty()) {
            return 0;
        }
    }
    if (!programPath.empty()) {
        // (the translator's image: the 68000's first megabyte, the cartridge's P ROM as the CPU sees it)
        if (FILE *f = fopen(programPath.c_str(), "wb")) {
            fwrite(board->program.data(), 1, getenv("NEOGECOMP_DUMP_ALL") ? board->program.size() : std::min<size_t>(board->program.size(), 0x100000), f);
            fclose(f);
        }
        return 0;
    }
    board->cpu.keepHistory = getenv("NEOGECOMP_HISTORY") != nullptr;
    // (the game's pieces of music, as the program finds them: NEOGECOMP_SOUNDTRACK_LOG and --only-song)
    board->soundtrack.FindMusic(board->m1, ThisGame().soundtrack);
    board->soundtrack.onlySong = onlySong;
    if (getenv("NEOGECOMP_SOUNDTRACK_LOG")) {
        fprintf(stderr, "soundtrack: music");
        for (uint16_t song : board->soundtrack.MusicSongs()) {
            fprintf(stderr, " %02X", song);
        }
        fprintf(stderr, " (--only-song sends %02X after it)\n", board->soundtrack.Nothing());
    }
    if (const char *watch = getenv("NEOGECOMP_WATCH")) {
        // (NEOGECOMP_WATCH=low:high, hex: the interpreter's writes there reported)
        board->cpu.watchLow = static_cast<uint32_t>(strtoul(watch, nullptr, 16));
        const char *colon = strchr(watch, ':');
        board->cpu.watchHigh = colon ? static_cast<uint32_t>(strtoul(colon + 1, nullptr, 16)) : board->cpu.watchLow;
    }
    board->mode = cpuMode == "interpreter" ? M68K::Mode::Interpreter : cpuMode == "blocks" ? M68K::Mode::Blocks : cpuMode == "check" ? M68K::Mode::Check
                                                                                                                  : M68K::Mode::Native;
    board->cpu.recording = !entriesPath.empty();
    board->sound.z80Mode = z80Mode == "interpreter" ? Z80::Mode::Interpreter : Z80::Mode::Native;
    board->sound.z80.recording = !z80EntriesPath.empty();
    if (ThisGame().wire) {
        ThisGame().wire(*board);
    }
    std::vector<int> values;
    if (features) {
        values.assign(AllFeatures().size(), 0);
        for (const auto &[name, value] : setFeatures) {
            const size_t at = FeatureIndex(name);
            if (at >= values.size()) {
                fprintf(stderr, "no feature %s\n", name.c_str());
                return 2;
            }
            values[at] = value;
        }
        // (Start in Training: the command begun before the board's start, which makes it a session's)
        if (training && ThisGame().command) {
            const auto first = std::find_if(commands.begin(), commands.end(), [](const auto &c) { return c.first == 0; });
            ThisGame().command(first == commands.end() ? 0 : first->second);
        }
        if (begin && ThisGame().beginNow) {
            ThisGame().beginNow();
        }
        if (ThisGame().start) {
            ThisGame().start(*board);
        }
    }
    if (!loadState.empty()) {
        std::vector<uint8_t> bytes;
        if (FILE *f = fopen(loadState.c_str(), "rb")) {
            fseek(f, 0, SEEK_END);
            bytes.resize(static_cast<size_t>(ftell(f)));
            fseek(f, 0, SEEK_SET);
            if (fread(bytes.data(), 1, bytes.size(), f) != bytes.size()) {
                bytes.clear();
            }
            fclose(f);
        }
        if (bytes.empty() || !UnpackState(bytes)) {
            fprintf(stderr, "cannot read %s\n", loadState.c_str());
            return 1;
        }
        Archive ar(bytes, false);
        board->Serialize(ar);
        if (!ar.Ok()) {
            fprintf(stderr, "%s: not a state of this build\n", loadState.c_str());
            return 1;
        }
    }
    FILE *hashes = hashLog.empty() ? nullptr : fopen(hashLog.c_str(), "w");
    FILE *ramLog = ramLogPath.empty() ? nullptr : fopen(ramLogPath.c_str(), "wb");
    FILE *z80Log = z80LogPath.empty() ? nullptr : fopen(z80LogPath.c_str(), "wb");
    FILE *states = stateLog.empty() ? nullptr : fopen(stateLog.c_str(), "w");
    FILE *boxLog = boxLogPath.empty() ? nullptr : fopen(boxLogPath.c_str(), "wb");
    std::vector<HitBox> boxesBefore, boxesNow, boxesFull;
    if (boxLog) {
        board->video.spriteOwners.assign(static_cast<size_t>(NeoVideo::kWidth) * NeoVideo::kHeight, 0);
    }
    std::vector<uint8_t> stateBytes;
    std::vector<int16_t> wav;
    std::vector<uint32_t> picture(static_cast<size_t>(NeoVideo::kWidth) * NeoVideo::kHeight);
    const auto began = std::chrono::steady_clock::now();
    const uint64_t first = board->frame;
    // The --press controls of frame f, as the MiSTer core's simulation sets them: at the frame's first
    // cycle. fx68k takes a read's data 2.75 cycles after its bus cycle begins (ReadTime), and the port runs a frame's
    // last instruction to its end, so a read beginning 2 cycles or less before the frame's end sees the next frame's
    // controls, as on the sim (The Last Blade 2's BIOS reads them at 1 cycle before it and 1 after it now and then:
    // core frames 4631 and 2145 of the fight run). Not with --auto or --features (their controls are made each frame)
    struct PressedFor {
        NeoGeo *board;
        const std::vector<Press> *presses;
        void Set(uint64_t f) const {
            board->inputs[0] = board->inputs[1] = 0;
            board->system = 0;
            for (const Press &p : *presses) {
                if (f >= p.from && f < p.from + p.count) {
                    board->inputs[0] |= p.p1;
                    board->inputs[1] |= p.p2;
                    board->system |= p.system;
                }
            }
        }
    } pressedFor{board.get(), &presses};
    if (!autoSeed && !features) {
        board->onInputRead = [](void *context) {
            const PressedFor &p = *static_cast<const PressedFor *>(context);
            const NeoGeo &b = *p.board;
            p.Set(b.frame + (b.cpu.ReadTime() + 2 >= b.l.frameStart + b.l.frameLength ? 1 : 0));
        };
        board->onInputReadContext = &pressedFor;
    }
    board->video.keepShown = !splits.empty();
    // (--reload: the frames counted as they are run, the board's own going back with each load)
    std::vector<uint8_t> toReload;
    if (!reloads.empty()) {
        Archive ar(toReload, true);
        board->Serialize(ar);
    }
    uint64_t turns = 0;
    while ((reloads.empty() ? board->frame - first : turns) < frames) {
        if (reloads.count(turns)) {
            Archive ar(toReload, false);
            board->Serialize(ar);
        }
        const uint64_t f = reloads.empty() ? board->frame : first + turns;
        turns++;
        pressedFor.Set(f);
        if (autoSeed) {
            // (made-up play: new controls every few frames for both players, Start pressed now and then, both
            // players joined: every mode's code reached in time)
            static uint32_t r = autoSeed * 2654435761u;
            static uint32_t held[2];
            auto next = [&]() { return r = r * 1103515245u + 12345u, r >> 16; };
            if (f % 6 == 0) {
                held[0] = next() & 0xFF;
                held[1] = next() & 0xFF;
                if ((held[0] & 3) == 3) held[0] &= ~2u;
                if ((held[1] & 3) == 3) held[1] &= ~2u;
                if ((held[0] & 12) == 12) held[0] &= ~8u;
                if ((held[1] & 12) == 12) held[1] &= ~8u;
            }
            board->inputs[0] |= held[0];
            board->inputs[1] |= held[1];
            if (f % 300 < 4) {
                board->system |= kSysStart1 | ((f / 300) % 3 == 0 ? kSysStart2 : 0);
            }
        }
        if (const auto it = given.find(f); it != given.end() && ThisGame().givenToPerson) {
            ThisGame().givenToPerson(*board, atoi(it->second.c_str()));
        }
        for (const auto &[at, which] : commands) {
            if (at && at == f && ThisGame().commandNow) {
                ThisGame().commandNow(*board, which);
            }
        }
        for (auto [at, value] = std::pair<size_t, int>{0, 0}; TakeFeatureValue(at, value);) {
            values[at] = value;
        }
        for (auto [it, end] = featuresAt.equal_range(f); it != end; ++it) {
            const size_t at = FeatureIndex(it->second.first);
            if (at >= values.size()) {
                fprintf(stderr, "no feature %s\n", it->second.first.c_str());
                return 2;
            }
            values[at] = it->second.second;
        }
        if (features && ThisGame().beforeFrame) {
            ThisGame().beforeFrame(*board, values);
        }
        // (a run unseen to where a mode begins: the game's controls, as the port gives them)
        bool onTheWay = false;
        if ((training || begin) && ThisGame().unseen) {
            if (const int bits = ThisGame().unseen(*board, values); bits >= 0) {
                onTheWay = true;
                board->inputs[0] = static_cast<uint32_t>(bits) & 0xFFFFu;
                board->inputs[1] = 0;
                board->system = (bits & kUnseenStart ? kSysStart1 : 0u) | (bits & kUnseenStart2 ? kSysStart2 : 0u) | (bits & kUnseenCoin ? kSysCoin1 : 0u);
            }
        }
        if (!matchFile.empty() && !onTheWay) {
            static int readyFor = 0;
            if (model::ChooseMatch(*board, matchCharacter, matchStage)) {
                if (++readyFor > 60) {
                    printf("match: %llu of %d\n", static_cast<unsigned long long>(f), model::StageCount());
                    saveStates[f + 1] = matchFile;
                    frames = f + 1 - first;
                }
            } else {
                readyFor = std::max(0, readyFor - 30); // (one frame a second not ready, as Savage Reign's held clock has it, is no matter)
                if (f + 1 - first == frames) { // (a clock that stands still never says so: the last frame asked for, then)
                    printf("match: %llu of %d\n", static_cast<unsigned long long>(f), model::StageCount());
                    saveStates[f + 1] = matchFile;
                }
                const uint32_t pressed = model::Presses(f);
                static int presses = 0;
                static bool before = false;
                const bool now = (pressed & kInButton1) != 0;
                presses += now && !before;
                before = now;
                board->inputs[0] |= now && presses > matchFirst && (presses - matchFirst) % 2 ? (pressed & ~static_cast<uint32_t>(kInButton1)) | matchButtons : pressed;
            }
        }
        for (const Poke &p : pokes) {
            for (size_t n = 0; f >= p.from && f < p.from + p.count && n + 1 < p.bytes.size(); n += 2) {
                board->ram[(p.address + n / 2) & 0xFFFF] = static_cast<uint8_t>(strtoul(p.bytes.substr(n, 2).c_str(), nullptr, 16));
            }
        }
        board->RunFrame();
        if (board->frameLate) {
            lateCount++;
        }
        if (features && ThisGame().afterFrame) {
            ThisGame().afterFrame(*board, values);
            if (model::Reported()) {
                break;
            }
        }
        if (features && getenv("NEOGECOMP_OVERLAY") && ThisGame().overlay) {
            std::vector<OverlayText> words;
            ThisGame().overlay(*board, values, words);
            for (const OverlayText &t : words) {
                printf("frame %llu: %s\n", static_cast<unsigned long long>(board->frame), t.words.c_str());
            }
        }
        const uint64_t done = board->frame;
        if (const char *every = getenv("NEOGECOMP_PC_EVERY"); every && done % strtoull(every, nullptr, 10) == 0) {
            printf("frame %llu pc %06X\n", static_cast<unsigned long long>(done), board->cpu.pc);
        }
        guest::MixSound(*board, board->SoundOut());
        if (!wavPath.empty()) {
            wav.insert(wav.end(), board->SoundOut().begin(), board->SoundOut().end());
        }
        board->SoundOut().clear();
        if (hashes) {
            fprintf(hashes, "%llu %016llx\n", static_cast<unsigned long long>(done), static_cast<unsigned long long>(board->StateHash()));
        }
        if (const auto it = shots.find(done); it != shots.end()) {
            board->Picture(picture.data());
            const auto &wide = board->video.widePicture;
            WritePng(it->second.c_str(), wide.empty() ? picture.data() : wide.data(),
                     wide.empty() ? NeoVideo::kWidth : NeoVideo::kWideWidth, NeoVideo::kHeight);
        }
        for (int crt = 0; crt < 2; crt++) {
            const auto it = panelShots[crt].find(done);
            if (it == panelShots[crt].end()) {
                continue;
            }
            // (the picture as a window 1280 wide has it, or as a television its own size, the panel over it)
            const int times = crt ? 1 : 4, w = NeoVideo::kWidth * times, h = NeoVideo::kHeight * times;
            board->Picture(picture.data());
            std::vector<uint32_t> large(static_cast<size_t>(w) * h);
            for (size_t n = 0; n < large.size(); n++) {
                large[n] = picture[n / w / times * NeoVideo::kWidth + n % w / times];
            }
            if (ThisGame().panel && ThisGame().panel().Any()) {
                ThisGame().panel().Draw(large.data(), w, h, crt != 0);
            }
            WritePng(it->second.c_str(), large.data(), w, h);
        }
        if (!splits.empty()) {
            static port::SceneSplit split;
            static std::vector<HitBox> boxes, boxesOf; // (the picture's: those of the frame before)
            boxes.swap(boxesOf);
            boxesOf.clear();
            if (features && ThisGame().hitBoxes) {
                ThisGame().hitBoxes(*board, boxesOf);
            }
            const auto from = std::chrono::steady_clock::now();
            split.Watch(board->video, boxes);
            const auto watched = std::chrono::steady_clock::now();
            if (const auto it = splits.find(done); it != splits.end()) {
                board->Picture(picture.data());
                const auto &wide = board->video.widePicture;
                port::Scene scene;
                scene.frame = done;
                const auto ms = [](auto a, auto b) { return std::chrono::duration<double, std::milli>(b - a).count(); };
                const auto begin = std::chrono::steady_clock::now();
                const bool taken = split.Take(board->video, wide.empty() ? picture : wide, !wide.empty(), scene);
                const auto end = std::chrono::steady_clock::now();
                printf("split %llu: %s, watch %.3f ms, take %.3f ms", static_cast<unsigned long long>(done), taken ? "taken" : "NOT taken", ms(from, watched), ms(begin, end));
                for (const auto *list : {&scene.layers, &scene.parts}) {
                    std::vector<uint32_t> made(scene.picture.size(), scene.backdrop);
                    for (const port::SceneLayer &layer : *list) {
                        size_t has = 0;
                        for (size_t i = 0; i < made.size(); i++) {
                            if (layer.pixels[i] >> 24) {
                                made[i] = layer.pixels[i] & 0xFFFFFFu;
                                has++;
                            }
                        }
                        printf(" %s=%zu", layer.name.c_str(), has);
                    }
                    size_t wrong = 0;
                    for (size_t i = 0; i < made.size(); i++) {
                        wrong += made[i] != (scene.picture[i] & 0xFFFFFFu);
                    }
                    printf(" [%zu wrong]", wrong);
                }
                printf("\n");
                static port::SceneExport out;
                out.Save(scene, it->second + "/", std::to_string(done));
            }
        }
        if (states) {
            stateBytes.clear();
            Archive ar(stateBytes, true);
            board->Serialize(ar);
            uint64_t h = 0xCBF29CE484222325ull;
            for (const uint8_t b : stateBytes) {
                h = (h ^ b) * 0x100000001B3ull;
            }
            fprintf(states, "%llu %016llx\n", static_cast<unsigned long long>(done), static_cast<unsigned long long>(h));
        }
        if (const auto it = z80Dumps.find(done); it != z80Dumps.end()) {
            std::vector<uint8_t> image;
            board->sound.Image(image);
            if (FILE *out = fopen(it->second.c_str(), "wb")) {
                fwrite(image.data(), 1, image.size(), out);
                fclose(out);
            }
            // (and beside it which program the Z80 had mapped: the board's SM1 or the cartridge's M1)
            if (FILE *out = fopen((it->second + ".program").c_str(), "w")) {
                fprintf(out, "%s\n", board->sound.BoardRom() ? "sm1" : "m1");
                fclose(out);
            }
        }
        if (boxLog) {
            boxesBefore.swap(boxesNow);
            boxesNow.clear();
            if (features && ThisGame().hitBoxes) {
                ThisGame().hitBoxes(*board, boxesNow);
            }
            boxesFull.clear();
            if (features && ThisGame().hitBoxesUnzoomed) {
                ThisGame().hitBoxesUnzoomed(*board, boxesFull);
            }
            if (done >= boxFrom && done <= boxTo) {
                // (a record: "BOXF", the frame, the counts of boxes shown and of this frame's at full size, each box as 4 floats and
                // its kind and owner (a byte each, 2 more of padding), then work RAM, then VRAM's 64 K words)
                auto put = [&](const std::vector<HitBox> &list) {
                    for (const HitBox &h : list) {
                        const float corners[4] = {h.x0, h.y0, h.x1, h.y1};
                        const uint8_t more[4] = {static_cast<uint8_t>(h.kind), h.owner, 0, 0};
                        fwrite(corners, 4, 4, boxLog);
                        fwrite(more, 1, 4, boxLog);
                    }
                };
                const uint32_t head[4] = {0x46584F42u, static_cast<uint32_t>(done), static_cast<uint32_t>(boxesBefore.size()),
                                          static_cast<uint32_t>(boxesFull.size())};
                fwrite(head, 4, 4, boxLog);
                put(boxesBefore);
                put(boxesFull);
                fwrite(board->ram.data(), 1, board->ram.size(), boxLog);
                fwrite(board->video.s.vram, 2, 0x10000, boxLog);
                fwrite(board->video.spriteOwners.data(), 2, board->video.spriteOwners.size(), boxLog);
            }
        }
        if (z80Log && done >= z80From && done <= z80To) {
            std::vector<uint8_t> image;
            board->sound.Image(image);
            fwrite(image.data() + 0xF800, 1, 0x800, z80Log);
        }
        if (ramLog && done >= ramFrom && done <= ramTo) {
            fwrite(board->ram.data(), 1, board->ram.size(), ramLog);
        }
        if (const auto it = dumps.find(done); it != dumps.end()) {
            if (FILE *out = fopen(it->second.c_str(), "wb")) {
                fwrite(board->ram.data(), 1, board->ram.size(), out);
                fclose(out);
            }
        }
        if (const auto it = videoDumps.find(done); it != videoDumps.end()) {
            if (FILE *out = fopen(it->second.c_str(), "wb")) {
                const auto words = [out](const uint16_t *from, size_t count) {
                    for (size_t n = 0; n < count; n++) {
                        fputc(from[n] >> 8, out);
                        fputc(from[n] & 0xFF, out);
                    }
                };
                words(board->video.s.vram, 0x8800);
                words(board->video.s.palette[board->video.s.paletteBank], 0x1000);
                fclose(out);
            }
        }
        if (const auto it = saveStates.find(done); it != saveStates.end()) {
            std::vector<uint8_t> bytes, packed;
            Archive ar(bytes, true);
            board->Serialize(ar);
            if (PackState(bytes, packed)) {
                if (FILE *out = fopen(it->second.c_str(), "wb")) {
                    fwrite(packed.data(), 1, packed.size(), out);
                    fclose(out);
                }
            }
        }
    }
    if (hashes) {
        fclose(hashes);
    }
    if (z80Log) {
        fclose(z80Log);
    }
    if (ramLog) {
        fclose(ramLog);
    }
    if (boxLog) {
        fclose(boxLog);
    }
    if (states) {
        fclose(states);
    }
    if (!wavPath.empty()) {
        if (FILE *out = fopen(wavPath.c_str(), "wb")) {
            const uint32_t rate = NeoSound::kSampleRate, bytes = static_cast<uint32_t>(wav.size() * 2), riff = 36 + bytes, fmt = 16,
                           byteRate = rate * 4;
            const uint16_t pcm = 1, channels = 2, align = 4, bits = 16;
            fwrite("RIFF", 1, 4, out);
            fwrite(&riff, 4, 1, out);
            fwrite("WAVEfmt ", 1, 8, out);
            fwrite(&fmt, 4, 1, out);
            fwrite(&pcm, 2, 1, out);
            fwrite(&channels, 2, 1, out);
            fwrite(&rate, 4, 1, out);
            fwrite(&byteRate, 4, 1, out);
            fwrite(&align, 2, 1, out);
            fwrite(&bits, 2, 1, out);
            fwrite("data", 1, 4, out);
            fwrite(&bytes, 4, 1, out);
            fwrite(wav.data(), 2, wav.size(), out);
            fclose(out);
        }
        long long peak = 0;
        for (int16_t s : wav) {
            peak = std::max<long long>(peak, std::abs(static_cast<int>(s)));
        }
        fprintf(stderr, "sound: %zu samples at %u Hz, peak %lld\n", wav.size(), NeoSound::kSampleRate, peak);
    }
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count();
    const uint64_t ran = board->frame - first;
    fprintf(stderr, "%llu frames in %.2f s (%.0f fps); pc %06X; %llu instructions interpreted; %u watchdog resets; %llu late frames; z80 pc %04X\n",
            static_cast<unsigned long long>(ran), seconds, seconds > 0 ? ran / seconds : 0.0, board->cpu.pc,
            static_cast<unsigned long long>(board->cpu.interpreted), board->l.resets, static_cast<unsigned long long>(lateCount), board->sound.z80.pc);
    {
        const Z80 &z = board->sound.z80;
        const uint64_t all = z.interpretedCycles + z.nativeCycles;
        fprintf(stderr, "z80: %llu cycles interpreted, %llu translated (%.1f%% translated)\n", static_cast<unsigned long long>(z.interpretedCycles),
                static_cast<unsigned long long>(z.nativeCycles), all ? 100.0 * static_cast<double>(z.nativeCycles) / static_cast<double>(all) : 0.0);
    }
    if (!z80EntriesPath.empty()) {
        // (a place each line: the program mapped then, the board's SM1 or the cartridge's M1, and the address)
        std::set<std::pair<std::string, uint32_t>> entries;
        for (const uint32_t e : board->sound.z80.newEntries) {
            entries.insert({(e >> 16) == 0 ? "sm1" : "m1", e & 0xFFFF});
        }
        if (FILE *in = fopen(z80EntriesPath.c_str(), "r")) {
            char line[64], name[16];
            unsigned address = 0;
            while (fgets(line, sizeof line, in)) {
                if (line[0] != '#' && sscanf(line, "%15s %x", name, &address) == 2) {
                    entries.insert({name, address & 0xFFFF});
                }
            }
            fclose(in);
        }
        if (FILE *out = fopen(z80EntriesPath.c_str(), "w")) {
            fprintf(out, "# Places the Z80's code was seen to reach in ways the translator cannot follow: the program mapped, the address\n");
            for (const auto &[name, address] : entries) {
                fprintf(out, "%s %04X\n", name.c_str(), address);
            }
            fclose(out);
        }
    }
    if (!entriesPath.empty()) {
        std::set<uint32_t> entries(board->cpu.newEntries.begin(), board->cpu.newEntries.end());
        if (FILE *in = fopen(entriesPath.c_str(), "r")) {
            char line[64];
            while (fgets(line, sizeof line, in)) {
                if (line[0] != '#' && line[0] != '\n') {
                    entries.insert(static_cast<uint32_t>(strtoul(line, nullptr, 16)));
                }
            }
            fclose(in);
        }
        if (FILE *out = fopen(entriesPath.c_str(), "w")) {
            fprintf(out, "# Places the game's code was seen to reach in ways the translator cannot follow\n");
            for (uint32_t e : entries) {
                fprintf(out, "%06X\n", e);
            }
            fclose(out);
        }
    }
    // (--card's file: the memory card as the run leaves it)
    if (!backupPath.empty()) {
        if (FILE *f = OpenFile(backupPath, "wb")) {
            fwrite(board->backup.data(), 1, board->backup.size(), f);
            fclose(f);
        }
    }
    if (!cardPath.empty()) {
        if (FILE *f = OpenFile(cardPath, "wb")) {
            fwrite(board->card.data(), 1, board->card.size(), f);
            fclose(f);
        }
    }
    if (const char *path = getenv("NEOGECOMP_BACKUP_OUT")) {
        if (FILE *f = fopen(path, "wb")) {
            fwrite(board->backup.data(), 1, board->backup.size(), f);
            fclose(f);
        }
    }
    if (stageCheck && !guest::Report(stdout)) {
        return 1;
    }
    return 0;
}
