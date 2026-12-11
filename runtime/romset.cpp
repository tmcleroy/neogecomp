// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
#include "romset.h"
#include "romset_source.h"

#include "../machine/neogeo.h"

#include <zlib.h>

#include <dirent.h>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <sys/stat.h>

namespace neogecomp {

using namespace romset;

namespace {
    std::string Trim(const std::string &s) {
        const size_t a = s.find_first_not_of(" \t\r");
        if (a == std::string::npos) {
            return {};
        }
        return s.substr(a, s.find_last_not_of(" \t\r") - a + 1);
    }

} // namespace

void ParseGameConfig(const std::string &text, GameConfig &config) {
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#') {
            continue;
        }
        const size_t eq = line.find('=');
        if (eq == std::string::npos) {
            continue;
        }
        config[Trim(line.substr(0, eq))] = Trim(line.substr(eq + 1));
    }
}

bool ReadGameConfig(const std::string &path, GameConfig &config, std::string &error) {
    std::ifstream in(path);
    if (!in) {
        error = "cannot read " + path;
        return false;
    }
    std::stringstream text;
    text << in.rdbuf();
    ParseGameConfig(text.str(), config);
    return true;
}

namespace {
    // Where each file of each set loads (vornoff's Neo Geo Launcher's table, from MAME's neogeo.cpp): region 0 the
    // program (16-bit words held low byte first), 1 the sprites (two files a pair, byte by byte), 2 and 3 the ADPCM-A and
    // -B samples, 4 the program loaded a byte to each word
    struct CartLoad {
        const char *file;
        uint8_t region;
        uint32_t src, dst, len, crc;
    };
    struct CartLayout {
        const char *name;
        uint32_t size[4];
        int first, count;
    };
#include "../third_party/neogeo-launcher/cart_layouts.inc"

    const CartLayout *FindLayout(const std::string &set) {
        for (const CartLayout &layout : cart_layouts) {
            if (set == layout.name) {
                return &layout;
            }
        }
        return nullptr;
    }

    // The board's own ROMs, from MAME's neogeo set (every game's parent): the MVS BIOS (Asia/Europe version 6, one slot:
    // the one FBNeo and Fightcade start with), the board's fix tiles and sound driver, and the sprites' zoom table
    struct BoardRom {
        const char *name;
        uint32_t crc, size;
    };
    constexpr BoardRom kBios{"sp-s2.sp1", 0x9036d879, 0x20000};
    // Optional AES (home console) BIOS ROMs from MAME's neogeo set (Export English preferred, then Japan; or a 128 KB aes.rom)
    constexpr BoardRom kAesBiosExport{"neo-epo.bin", 0xd27a71f1, 0x20000};
    constexpr BoardRom kAesBiosJapan{"neo-po.bin", 0x16d0c132, 0x20000};
    constexpr BoardRom kBoardFix{"sfix.sfix", 0xc2ea0cfd, 0x20000};
    constexpr BoardRom kBoardSound{"sm1.sm1", 0x94416d67, 0x20000};
    constexpr BoardRom kZoom{"000-lo.lo", 0x5a86cff2, 0x20000};
} // namespace

bool LoadSet(const std::string &where, const GameConfig &config, NeoGeo &board, std::string &error) {
    auto value = [&](const char *key) {
        const auto it = config.find(key);
        return it == config.end() ? std::string() : it->second;
    };
    const std::string set = value("rom_set");
    const CartLayout *layout = FindLayout(set);
    if (!layout) {
        error = "this build does not know how the " + set + " set loads";
        return false;
    }
    const std::string parents = value("rom_parent").empty() ? "neogeo" : value("rom_parent");
    const std::vector<std::string> places = Places(where, set, parents);
    std::string missing, first;
    for (const std::string &place : places) {
        Source source;
        if (!source.Open(place)) {
            continue;
        }
        source.OpenParents(place, where, parents);
        if (first.empty()) {
            first = missing;
        }
        missing.clear();
        // The cartridge's program, sprites and samples, each file where MAME loads it
        board.program.assign(layout->size[0], 0);
        board.sprites.assign(layout->size[1], 0);
        board.adpcmA.assign(layout->size[2], 0);
        board.adpcmB.assign(layout->size[3], 0);
        std::vector<uint8_t> data;
        for (int i = 0; i < layout->count && missing.empty(); i++) {
            const CartLoad &e = cart_loads[layout->first + i];
            if (!source.FindAny(e.crc, data) || e.src + e.len > data.size()) {
                missing = e.file;
                break;
            }
            const uint8_t *d = data.data() + e.src;
            switch (e.region) {
            case 0:
                for (uint32_t k = 0; k < e.len && e.dst + (k ^ 1) < board.program.size(); k++) {
                    board.program[e.dst + (k ^ 1)] = d[k];
                }
                break;
            case 4:
                for (uint32_t k = 0; k < e.len; k++) {
                    const size_t at = e.dst + ((k >> 1) << 2) + ((k & 1) ^ 1);
                    if (at < board.program.size()) {
                        board.program[at] = d[k];
                    }
                }
                break;
            case 1:
                for (uint32_t k = 0; k < e.len; k++) {
                    const size_t at = (e.dst & ~1u) + 2 * static_cast<size_t>(k) + (e.dst & 1);
                    if (at < board.sprites.size()) {
                        board.sprites[at] = d[k];
                    }
                }
                break;
            case 2:
                if (e.dst + e.len <= board.adpcmA.size()) {
                    std::memcpy(board.adpcmA.data() + e.dst, d, e.len);
                }
                break;
            case 3:
                if (e.dst + e.len <= board.adpcmB.size()) {
                    std::memcpy(board.adpcmB.data() + e.dst, d, e.len);
                }
                break;
            default: break;
            }
        }
        if (!missing.empty()) {
            continue;
        }
        // The fix layer's tiles and the sound driver (game.cfg's `fix` and `sound_program`: file:crc)
        auto one = [&](const char *key, std::vector<uint8_t> &into) {
            std::string name;
            uint32_t crc = 0;
            if (!ParseFile(value(key), name, crc) || !source.FindAny(crc, into)) {
                missing = name.empty() ? key : name;
                return false;
            }
            return true;
        };
        if (!value("fix").empty() && !one("fix", board.fix)) {
            continue;
        }
        if (!one("sound_program", board.m1)) {
            continue;
        }
        auto boardRom = [&](const BoardRom &rom, std::vector<uint8_t> &into) {
            if (!source.FindAny(rom.crc, into) || into.size() < rom.size) {
                missing = rom.name;
                return false;
            }
            return true;
        };
        if (!boardRom(kBios, board.mvsBios) || !boardRom(kBoardFix, board.boardFix) || !boardRom(kBoardSound, board.boardM1)) {
            continue;
        }
        SwapWords(board.mvsBios.data(), board.mvsBios.size());
        // Optional AES (home console) BIOS: Export (neo-epo.bin), Japan (neo-po.bin), or a 128 KB aes.rom by name
        board.aesBios.clear();
        if (source.FindAny(kAesBiosExport.crc, board.aesBios) && board.aesBios.size() >= kAesBiosExport.size) {
            board.aesBios.resize(kAesBiosExport.size);
            SwapWords(board.aesBios.data(), board.aesBios.size());
        } else if (source.FindAny(kAesBiosJapan.crc, board.aesBios) && board.aesBios.size() >= kAesBiosJapan.size) {
            board.aesBios.resize(kAesBiosJapan.size);
            SwapWords(board.aesBios.data(), board.aesBios.size());
        } else if (source.FindByName("aes.rom", kBios.size, board.aesBios)) {
            SwapWords(board.aesBios.data(), board.aesBios.size());
        } else {
            board.aesBios.clear();
        }
        std::vector<uint8_t> zoom;
        if (!boardRom(kZoom, zoom)) {
            continue;
        }
        std::memcpy(board.video.zoomY, zoom.data(), sizeof board.video.zoomY);
        // (a cartridge with its own chips: game.cfg's `cart`, its decryption done here, once)
        if (!board.Protect(value("cart"), value("sprite_check"))) {
            error = "the " + set + " set: its cartridge (" + value("cart") + ") is not one neogecomp knows, or its sprites are not the ones expected";
            return false;
        }
        board.portWait = static_cast<uint8_t>(std::atoi(value("port_wait").c_str()));
        board.setName = set;
        board.Reset();
        return true;
    }
    missing = first.empty() ? missing : first;
    error = missing.empty() ? "no " + set + " set in " + where : "the " + set + " set in " + where + " has no " + missing + " with the checksum expected" + ParentsNeeded(parents);
    return false;
}

} // namespace neogecomp
