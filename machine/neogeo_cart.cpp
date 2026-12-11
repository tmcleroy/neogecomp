// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
// The cartridges with more than ROM on them: Garou's, with SNK's CMC42 (its sprites and fix tiles encrypted) and the
// SMA chip (its program scrambled, its own banking and a random number generator); KOF '98's, its program scrambled and
// an ALTERA chip (EPM7128S) beside 242-P1 that lays other words over 000100-000103 when told to; and Matrimelee's, with
// the CMC50 (sprites, fix tiles and the Z80's program encrypted), the NEO-PCM2 (its samples scrambled) and its
// program's banks out of order, and KOF 2002's, the same chips with its own keys. Plain cartridges (KOF '97, The Last
// Blade 2, Waku Waku 7, Breakers Revenge) have nothing here.
//
// Garou's and Matrimelee's ported from vornoff's Neo Geo Launcher (MIT, https://github.com/vornoff/neogeo-launcher,
// src/cart_prot.c), itself a port of MAME's src/devices/bus/neogeo/prot_cmc.cpp, prot_sma.cpp, prot_pcm2.cpp and
// prot_kof2k2.cpp (KOF 2002's from MAME's kof2k2.cpp); KOF '98's from MAME's src/devices/bus/neogeo/prot_kof98.cpp
// (all BSD-3-Clause; copyright-holders: S. Smith, David Haywood, Fabio Priuli, iq_132). Algorithms only: the
// decryption is done at load from the player's own set. The three games' sprite keys are not here: each is found at
// load from the set's own sprites (CmcSolveKey); the Z80 program's key is the sum of its ROM's first 64 KB.
//
// The MiSTer core (the reference this port is held to) decrypts nothing itself: its loader takes sets already decrypted
// (the same data these algorithms make from MAME's set), and the core has only the run-time parts: the SMA, and
// NEO-CMC's fix-layer banking (rtl/video/neo_cmc.v; romsets.xml's cmc: Garou 1, a bank for each line; Matrimelee 2, for
// each six columns; KOF 2002 none: not banked), which the video does as video.fixBankType (machine/neogeo_video.cpp).
// It has no KOF '98 overlay.
#include "neogeo.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <vector>

#include <zlib.h>

namespace neogecomp {

namespace {
#include "../third_party/neogeo-launcher/cart_prot_tables.inc"

    // MAME's bitswap: the bits named from the result's highest to its lowest
    uint32_t Bitswap(uint32_t v, std::initializer_list<int> bits) {
        uint32_t r = 0;
        int n = static_cast<int>(bits.size());
        for (int b : bits) {
            r |= ((v >> b) & 1u) << --n;
        }
        return r;
    }

    // ---- CMC42 ----
    struct CmcTables {
        const uint8_t *type0_t03, *type0_t12, *type1_t03, *type1_t12, *xor8_15a, *xor8_15b, *xor16_23a, *xor16_23b, *xor0_7;
    };
    const CmcTables kCmc42{kof99_type0_t03, kof99_type0_t12, kof99_type1_t03, kof99_type1_t12, kof99_address_8_15_xor1,
                           kof99_address_8_15_xor2, kof99_address_16_23_xor1, kof99_address_16_23_xor2, kof99_address_0_7_xor};
    const CmcTables kCmc50{kof2000_type0_t03, kof2000_type0_t12, kof2000_type1_t03, kof2000_type1_t12, kof2000_address_8_15_xor1,
                           kof2000_address_8_15_xor2, kof2000_address_16_23_xor1, kof2000_address_16_23_xor2, kof2000_address_0_7_xor};

    void CmcDecrypt(const CmcTables &t, uint8_t &r0, uint8_t &r1, uint8_t c0, uint8_t c1, const uint8_t *hi, const uint8_t *lo,
                    const uint8_t *table1, int base, int invert) {
        const uint8_t tmp = table1[(base & 0xFF) ^ t.xor0_7[(base >> 8) & 0xFF]];
        const uint8_t xor0 = static_cast<uint8_t>((hi[(base >> 8) & 0xFF] & 0xFE) | (tmp & 0x01));
        const uint8_t xor1 = static_cast<uint8_t>((tmp & 0xFE) | (lo[(base >> 8) & 0xFF] & 0x01));
        if (invert) {
            r0 = c1 ^ xor0;
            r1 = c0 ^ xor1;
        } else {
            r0 = c0 ^ xor0;
            r1 = c1 ^ xor1;
        }
    }

    // The first step, the same for every game of the chip: each 4-byte word decrypted where it is, by its address
    void CmcDecryptWord(const CmcTables &t, const uint8_t *in, uint8_t *out, int p) {
        CmcDecrypt(t, out[0], out[3], in[0], in[3], t.type0_t03, t.type0_t12, t.type1_t03, p, (p >> 8) & 1);
        CmcDecrypt(t, out[1], out[2], in[1], in[2], t.type0_t12, t.type0_t03, t.type1_t12, p, ((p >> 16) ^ t.xor16_23b[(p >> 8) & 0xFF]) & 1);
    }

    // The second: where word p's bytes come from, moved by the game's own byte (`extraXor`, the sprite key)
    int CmcWordFrom(const CmcTables &t, int p, int extraXor, size_t size) {
        const int words = static_cast<int>(size / 4);
        int base = p ^ extraXor;
        base ^= t.xor8_15a[(base >> 16) & 0xFF] << 8;
        base ^= t.xor8_15b[base & 0xFF] << 8;
        base ^= t.xor16_23a[base & 0xFF] << 16;
        base ^= t.xor16_23b[(base >> 8) & 0xFF] << 16;
        base ^= t.xor0_7[(base >> 8) & 0xFF];
        if (size == 0x3000000) {
            return p < 0x2000000 / 4 ? (base & (0x2000000 / 4 - 1)) : 0x2000000 / 4 + (base & (0x1000000 / 4 - 1));
        }
        if (size == 0x6000000) {
            return p < 0x4000000 / 4 ? (base & (0x4000000 / 4 - 1)) : 0x4000000 / 4 + (base & (0x1000000 / 4 - 1));
        }
        return base & (words - 1);
    }

    void CmcGfxDecrypt(const CmcTables &t, std::vector<uint8_t> &rom, int extraXor) {
        const int words = static_cast<int>(rom.size() / 4);
        std::vector<uint8_t> buf(rom.size());
        for (int p = 0; p < words; p++) {
            CmcDecryptWord(t, &rom[4 * static_cast<size_t>(p)], &buf[4 * static_cast<size_t>(p)], p);
        }
        for (int p = 0; p < words; p++) {
            std::memcpy(&rom[4 * static_cast<size_t>(p)], &buf[4 * static_cast<size_t>(CmcWordFrom(t, p, extraXor, rom.size()))], 4);
        }
    }

    // The game's sprite key, found from the player's own set at load and never stored: each of the 256 values a key can
    // have is tried on a small slice of the sprites (4 KB from 64 KB before their end, among the fix tiles cut from
    // there), decrypted alone, and the one whose slice has the CRC-32 game.cfg gives (`sprite_check`: a checksum of
    // decrypted tiles, as the set's files have theirs, not the key) is the key. Exactly one must: none, or more than
    // one, is a set this is not. -1 when none is found
    constexpr size_t kCheckFromEnd = 0x10000, kCheckSize = 0x1000;
    int CmcSolveKey(const CmcTables &t, const std::vector<uint8_t> &rom, uint32_t check, size_t fromEnd = kCheckFromEnd) {
        if (rom.size() < fromEnd || fromEnd < kCheckSize || rom.size() % 4 || fromEnd % 4) {
            return -1;
        }
        const int from = static_cast<int>((rom.size() - fromEnd) / 4), count = static_cast<int>(kCheckSize / 4);
        std::vector<uint8_t> slice(kCheckSize);
        int found = -1;
        for (int key = 0; key < 256; key++) {
            for (int w = 0; w < count; w++) {
                const size_t at = static_cast<size_t>(CmcWordFrom(t, from + w, key, rom.size()));
                CmcDecryptWord(t, &rom[4 * at], &slice[4 * static_cast<size_t>(w)], static_cast<int>(at));
            }
            if (static_cast<uint32_t>(crc32(0, slice.data(), static_cast<uInt>(slice.size()))) == check) {
                if (found >= 0) {
                    return -1;
                }
                found = key;
            }
        }
        return found;
    }

    // The fix layer's tiles, at the end of the (decrypted) sprite ROM
    void CmcFixFromSprites(const std::vector<uint8_t> &rom, std::vector<uint8_t> &fix, uint32_t size) {
        fix.assign(size, 0);
        const uint8_t *src = rom.data() + rom.size() - size;
        for (uint32_t i = 0; i < size; i++) {
            fix[i] = src[(i & ~0x1Fu) + ((i & 7) << 2) + ((~i & 8) >> 2) + ((i & 0x10) >> 4)];
        }
    }

    // ---- CMC50's Z80 program ----
    // Each 64 KB block's addresses scrambled with a key: the sum of the first 64 KB's bytes as they are in the ROM
    int M1AddressScramble(int address, uint16_t key) {
        static constexpr int kP1[8][16] = {
            {15, 14, 10, 7, 1, 2, 3, 8, 0, 12, 11, 13, 6, 9, 5, 4}, {7, 1, 8, 11, 15, 9, 2, 3, 5, 13, 4, 14, 10, 0, 6, 12},
            {8, 6, 14, 3, 10, 7, 15, 1, 4, 0, 2, 5, 13, 11, 12, 9}, {2, 8, 15, 9, 3, 4, 11, 7, 13, 6, 0, 10, 1, 12, 14, 5},
            {1, 13, 6, 15, 14, 3, 8, 10, 9, 4, 7, 12, 5, 2, 0, 11}, {11, 15, 3, 4, 7, 0, 9, 2, 6, 14, 12, 1, 8, 5, 10, 13},
            {10, 5, 13, 8, 6, 15, 1, 14, 11, 9, 3, 0, 12, 7, 4, 2}, {9, 3, 7, 0, 2, 12, 4, 11, 14, 10, 5, 8, 15, 13, 1, 6},
        };
        const int block = (address >> 16) & 7;
        uint32_t aux = static_cast<uint32_t>(address & 0xFFFF);
        aux ^= Bitswap(key, {12, 0, 2, 4, 8, 15, 7, 13, 10, 1, 3, 6, 11, 9, 14, 5});
        const int *q = kP1[block];
        aux = Bitswap(aux, {q[15], q[14], q[13], q[12], q[11], q[10], q[9], q[8], q[7], q[6], q[5], q[4], q[3], q[2], q[1], q[0]});
        aux ^= m1_address_0_7_xor[(aux >> 8) & 0xFF];
        aux ^= static_cast<uint32_t>(m1_address_8_15_xor[aux & 0xFF]) << 8;
        aux = Bitswap(aux, {7, 15, 14, 6, 5, 13, 12, 4, 11, 3, 10, 2, 9, 1, 8, 0});
        return block << 16 | static_cast<int>(aux);
    }
    // (MAME decrypts into 512 KB, the ROM's own 128 KB followed by nothing; as the address scramble keeps each 64 KB
    // block in itself, the first 128 KB come from the ROM alone, and only they are kept: past them the Z80's banks see the
    // ROM again, as a 128 KB chip on the board would be seen. The core is given what its loader is given, the decrypted
    // ROM of the ROM's size)
    void Cmc50M1Decrypt(std::vector<uint8_t> &m1) {
        const size_t size = m1.size();
        std::vector<uint8_t> rom(std::max<size_t>(size, 0x80000), 0);
        std::memcpy(rom.data(), m1.data(), size);
        uint16_t key = 0;
        for (int i = 0; i < 0x10000; i++) {
            key = static_cast<uint16_t>(key + rom[i]);
        }
        for (size_t i = 0; i < size; i++) {
            m1[i] = rom[static_cast<size_t>(M1AddressScramble(static_cast<int>(i), key))];
        }
    }

    // ---- NEO-PCM2 (the samples' bytes scrambled) ----
    // The two cartridges' own values (MAME's prot_pcm2.cpp table, entries 0 and 1, the only ones a game here uses; the
    // others are other games'): the address the samples start from, the XOR on the address, and 8 bytes XORed on the
    // data. Not found at load as the sprite keys are: that would need known plaintext in the samples, and the decrypted
    // ADPCM-A data has none to speak of (no run of a byte 4 KB long in Matrimelee's 16 MB, two in KOF 2002's), and the
    // space to search (two 24-bit values and 8 bytes) is far past trying every value
    enum class Pcm2 { Kof2002, Matrim };
    void Pcm2Swap(std::vector<uint8_t> &ym, Pcm2 kind) {
        static constexpr uint32_t kAddrs[2][2] = {{0x000000, 0xa5000}, {0xffce20, 0x01000}};
        static constexpr uint8_t kXor[2][8] = {{0xf9, 0xe0, 0x5d, 0xf3, 0xea, 0x92, 0xbe, 0xef}, {0xc4, 0x83, 0xa8, 0x5f, 0x21, 0x27, 0x64, 0xaf}};
        const int value = static_cast<int>(kind);
        if (ym.size() < 0x1000000) {
            return;
        }
        const std::vector<uint8_t> buf(ym.begin(), ym.begin() + 0x1000000);
        for (uint32_t i = 0; i < 0x1000000; i++) {
            uint32_t j = Bitswap(i, {23, 22, 21, 20, 19, 18, 17, 0, 15, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 16});
            j ^= kAddrs[value][1];
            const uint32_t d = (i + kAddrs[value][0]) & 0xFFFFFF;
            ym[j] = buf[d] ^ kXor[value][j & 7];
        }
    }

    // ---- KOF 2002's program (and Matrimelee's): the 4 MB above the first MB in 512 KB parts out of order ----
    void Kof2002Decrypt68k(std::vector<uint8_t> &p) {
        static constexpr uint32_t kSec[8] = {0x100000, 0x280000, 0x300000, 0x180000, 0x000000, 0x380000, 0x200000, 0x080000};
        const std::vector<uint8_t> src(p.begin() + 0x100000, p.begin() + 0x500000);
        for (uint32_t i = 0; i < 8; i++) {
            std::memcpy(&p[0x100000 + i * 0x80000], &src[kSec[i]], 0x80000);
        }
    }

    // ---- SMA (Garou's) ----
    uint16_t Pw(const std::vector<uint8_t> &p, uint32_t i) {
        return static_cast<uint16_t>(p[2 * i] << 8 | p[2 * i + 1]);
    }
    void Spw(std::vector<uint8_t> &p, uint32_t i, uint16_t v) {
        p[2 * i] = static_cast<uint8_t>(v >> 8);
        p[2 * i + 1] = static_cast<uint8_t>(v);
    }

    void GarouDecrypt68k(std::vector<uint8_t> &p) {
        // (the data lines across the banks, from 100000)
        for (uint32_t i = 0x100000 / 2; i < (0x100000 + 0x800000) / 2; i++) {
            Spw(p, i, static_cast<uint16_t>(Bitswap(Pw(p, i), {13, 12, 14, 10, 8, 2, 3, 1, 5, 9, 11, 4, 15, 0, 6, 7})));
        }
        // (the fixed part, 000000-0BFFFF, from 710000)
        for (uint32_t i = 0; i < 0x0C0000 / 2; i++) {
            Spw(p, i, Pw(p, 0x710000 / 2 + Bitswap(i, {18, 4, 5, 16, 14, 7, 9, 6, 13, 17, 15, 3, 1, 2, 12, 11, 8, 10, 0})));
        }
        // (the banks' address lines, in blocks of 32 KB)
        std::vector<uint16_t> block(0x8000 / 2);
        for (uint32_t i = 0; i < 0x800000 / 2; i += 0x8000 / 2) {
            for (uint32_t j = 0; j < 0x8000 / 2; j++) {
                block[j] = Pw(p, 0x100000 / 2 + i + j);
            }
            for (uint32_t j = 0; j < 0x8000 / 2; j++) {
                Spw(p, 0x100000 / 2 + i + j, block[Bitswap(j, {9, 4, 8, 3, 13, 6, 2, 7, 0, 12, 1, 11, 10, 5})]);
            }
        }
    }

    uint32_t GarouBank(uint16_t select) {
        static constexpr uint32_t kOffsets[64] = {
            0x000000, 0x100000, 0x200000, 0x300000, 0x280000, 0x380000, 0x2d0000, 0x3d0000, 0x2f0000, 0x3f0000, 0x400000,
            0x500000, 0x420000, 0x520000, 0x440000, 0x540000, 0x498000, 0x598000, 0x4a0000, 0x5a0000, 0x4a8000, 0x5a8000,
            0x4b0000, 0x5b0000, 0x4b8000, 0x5b8000, 0x4c0000, 0x5c0000, 0x4c8000, 0x5c8000, 0x4d0000, 0x5d0000, 0x458000,
            0x558000, 0x460000, 0x560000, 0x468000, 0x568000, 0x470000, 0x570000, 0x478000, 0x578000, 0x480000, 0x580000,
            0x488000, 0x588000, 0x490000, 0x590000, 0x5d0000, 0x5d8000, 0x5e0000, 0x5e8000, 0x5f0000, 0x5f8000, 0x600000};
        return 0x100000 + kOffsets[Bitswap(select, {12, 14, 6, 7, 9, 5})];
    }

    // ---- KOF '98's ----
    // 242-P1's 2 MB hold the program's first MB in two halves, its words moved about in each 512-byte block from 000800
    // (the two halves' 256 bytes changed over, and within them the words in an order of their own, which differs in
    // 080000-0BFFFF and from 0C0000 on); 242-SP2's 4 MB, the banks, then follow it at 100000
    void Kof98Decrypt68k(std::vector<uint8_t> &p) {
        static constexpr uint32_t kSec[] = {0x000000, 0x100000, 0x000004, 0x100004, 0x10000A, 0x00000A, 0x10000E, 0x00000E};
        static constexpr uint32_t kPos[] = {0x000, 0x004, 0x00A, 0x00E};
        const std::vector<uint8_t> d(p.begin(), p.begin() + 0x200000);
        auto move = [&](uint32_t to, uint32_t from) { std::memcpy(&p[to], &d[from], 2); };
        for (uint32_t i = 0x800; i < 0x100000; i += 0x200) {
            for (uint32_t j = 0; j < 0x100; j += 0x10) {
                for (uint32_t k = 0; k < 16; k += 2) {
                    move(i + j + k, i + j + kSec[k / 2] + 0x100);
                    move(i + j + k + 0x100, i + j + kSec[k / 2]);
                }
                if (i >= 0x080000 && i < 0x0C0000) {
                    for (uint32_t q : kPos) {
                        move(i + j + q, i + j + q);
                        move(i + j + q + 0x100, i + j + q + 0x100);
                    }
                } else if (i >= 0x0C0000) {
                    for (uint32_t q : kPos) {
                        move(i + j + q, i + j + q + 0x100);
                        move(i + j + q + 0x100, i + j + q);
                    }
                }
            }
            move(i + 0x000, i + 0x000);
            move(i + 0x002, i + 0x100000);
            move(i + 0x100, i + 0x100);
            move(i + 0x102, i + 0x100100);
        }
        std::memmove(&p[0x100000], &p[0x200000], 0x400000);
        p.resize(0x500000);
    }
} // namespace

bool NeoGeo::Protect(const std::string &kind, const std::string &spriteCheck) {
    const size_t atPos = spriteCheck.find('@');
    const uint32_t check = static_cast<uint32_t>(std::strtoul(spriteCheck.c_str(), nullptr, 16));
    const size_t checkFromEnd =
        atPos != std::string::npos ? static_cast<size_t>(std::strtoul(spriteCheck.c_str() + atPos + 1, nullptr, 16)) : kCheckFromEnd;
    if (kind.empty()) {
        cart = Cart::Plain;
        return true;
    }
    if (kind == "cmc42") {
        // Plain 68000, Z80 and ADPCM with SNK's CMC42 (sprites encrypted, 128 KB unbanked fix tiles cut from the
        // sprites' end: MAME's cmc42_neogeo_state with fixed_layer_bank_type 0, MiSTer romsets.xml with no cmc)
        if (sprites.size() < 0x20000) {
            return false;
        }
        const int key = CmcSolveKey(kCmc42, sprites, check, checkFromEnd);
        if (key < 0) {
            return false;
        }
        CmcGfxDecrypt(kCmc42, sprites, key);
        CmcFixFromSprites(sprites, fix, 0x20000);
        video.fixBankType = 0;
        cart = Cart::Plain;
        return true;
    }
    if (kind == "kof98" && program.size() >= 0x600000) {
        Kof98Decrypt68k(program);
        overlaidRom[0] = Pw(program, 0x100 / 2);
        overlaidRom[1] = Pw(program, 0x102 / 2);
        cart = Cart::Kof98;
        return true;
    }
    if (kind == "matrim" || kind == "kof2002") {
        // (as MAME's matrim and kof2002 (src/devices/bus/neogeo/kof2k2.cpp): the program's parts put in order, the samples
        // unscrambled, the sprites decrypted with the game's key, the fix tiles cut from the sprites' end, the Z80's
        // program decrypted. Their banking is the board's plain one, at 2FFFF0. The core's differs: any byte written to
        // 200000-2FFFFF banks, a bank past the 4 MB seen again from the first. Matrimelee's start (234-24A) writes 7 to
        // 2FFFF0 and 6 to 25FFF0, then the word it read at 2FFFF0 (0 in every bank) back, with nothing read from there
        // between: bank 0 either way)
        if (program.size() < 0x500000 || sprites.size() != 0x4000000 || adpcmA.size() < 0x1000000 || m1.size() < 0x10000) {
            return false;
        }
        const bool kof2002 = kind == "kof2002";
        const int key = CmcSolveKey(kCmc50, sprites, check);
        if (key < 0) {
            return false;
        }
        Kof2002Decrypt68k(program);
        Pcm2Swap(adpcmA, kof2002 ? Pcm2::Kof2002 : Pcm2::Matrim);
        CmcGfxDecrypt(kCmc50, sprites, key);
        if (kof2002) {
            // KOF 2002's fix tiles: the last 128 KB of the sprites, not banked. MAME's kof2002 has a 128 KB fixed region
            // and its cartridge's fixed_layer_bank_type 0; the MiSTer core is the same: romsets.xml gives kof2002 no cmc,
            // so its loader sets the CMC chip to 0, and neo_cmc.v with TYPE 0 holds BANK at 0 (`if(~^TYPE) BANK <= 0`):
            // sdram_mux.sv then reads every fix tile from the S region's first 128 KB, which is what a MiSTer kof2002
            // set's 128 KB srom holds (the same bytes as these)
            CmcFixFromSprites(sprites, fix, 0x20000);
            video.fixBankType = 0;
        } else {
            CmcFixFromSprites(sprites, fix, 0x80000);
            // (NEO-CMC's banking for each six columns: the core's neo_cmc TYPE 2, MAME's fixed_layer_bank_type 2)
            video.fixBankType = 2;
        }
        Cmc50M1Decrypt(m1);
        cart = Cart::Plain;
        return true;
    }
    if (kind != "garou" || program.size() < 0x900000) {
        return false;
    }
    const int key = CmcSolveKey(kCmc42, sprites, check);
    if (key < 0) {
        return false;
    }
    GarouDecrypt68k(program);
    CmcGfxDecrypt(kCmc42, sprites, key);
    // (Garou's larger fix set, banked a line at a time: 512 KB from the sprites' end)
    CmcFixFromSprites(sprites, fix, 0x80000);
    video.fixBankType = 1;
    cart = Cart::Sma;
    return true;
}

bool NeoGeo::CartRead(uint32_t a, uint16_t &value) {
    if (cart != Cart::Sma) {
        return false;
    }
    // The chip's random number generator as the MiSTer core's neo_sma.sv has it (the reference this port is held to):
    // a 16-bit shift register stepped at EVERY read of 200000-2FFFFF, not only at reads of its two addresses (MAME's
    // and FBNeo's rule, with which Garou's random choices part from the core's at its first one, frame 1130 of the
    // fight run). 2345 at power-on, kept through the watchdog's resets: so it is in step with the core's run over the
    // whole fight run. A read of the generator gives its value before that read's step.
    const uint16_t r = static_cast<uint16_t>(l.smaRandom);
    const uint16_t bit = ((r >> 2) ^ (r >> 3) ^ (r >> 5) ^ (r >> 6) ^ (r >> 7) ^ (r >> 11) ^ (r >> 12) ^ (r >> 15)) & 1;
    if (sideRun) {
        // (the check build's translated code on the side, beside the interpreter's run of the same instructions: the
        // read steps the generator only once, in the interpreter's, and the side run's block is not compared)
        sideReadUnsure = true;
    } else {
        l.smaRandom = static_cast<uint16_t>(r << 1 | bit);
    }
    if (a == 0x2FE446) {
        value = 0x9A37; // (the chip's own word, which the game checks)
        return true;
    }
    if (a == 0x2FFFCC || a == 0x2FFFF0) {
        value = r;
        return true;
    }
    return false;
}

bool NeoGeo::CartWrite(uint32_t a, uint16_t value) {
    if (cart == Cart::Kof98) {
        // KOF '98's overlay, as MAME has it from razoola's findings on the real board: 0090 written to 20AAAA and
        // 000100-000103 read 00C2 00FD; F0 and they read "NEO-" (the BIOS's check of the cartridge's header); anything
        // else (the game writes 00AA too) leaves them as they were. Not undone by the watchdog's reset (MAME's neither).
        // THE MISTER CORE HAS NO OVERLAY: its loader takes KOF '98's program already decrypted (a "prom" file or a
        // .neo) and nothing in the core answers at 20AAAA, so on it 000100 always reads the ROM's words ("NEO-GEO"),
        // the game's check (a flash chip's ID read: AA 55 90 and the words C2 FD looked for, before a match's first round, the
        // routine it builds at 10FC00) fails and 10E6CA holds FF where the board holds 0. What the game does with that
        // later (02B540: a change to the game's state at one point of play, its guard against copies) is the same on any
        // board without the chip. The port does as the cartridge: the overlay is on. overlayOff (neogecomp-headless
        // --no-overlay) does as the core, for the comparisons with it
        if ((a & ~1u) != 0x20AAAA) {
            return false;
        }
        if (!overlayOff && (value == 0x0090 || value == 0x00F0)) {
            l.overlay = value == 0x0090 ? 1 : 2;
            CartOverlay();
        }
        return true;
    }
    if (cart != Cart::Sma) {
        return false;
    }
    if ((a & ~1u) == 0x2FFFC0) {
        const uint32_t base = GarouBank(value);
        l.bankBase = base < program.size() ? base : 0x100000;
        return true;
    }
    return false;
}

void NeoGeo::CartOverlay() {
    if (cart != Cart::Kof98 || program.size() < 0x104) {
        return;
    }
    static constexpr uint16_t kWords[3][2] = {{0, 0}, {0x00C2, 0x00FD}, {0x4E45, 0x4F2D}};
    for (int i = 0; i < 2; i++) {
        Spw(program, 0x100 / 2 + i, l.overlay ? kWords[l.overlay][i] : overlaidRom[i]);
    }
}

} // namespace neogecomp
