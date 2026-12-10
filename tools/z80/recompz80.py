#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Tommy McLeroy. Part of neogecomp; from cps2recomp: https://github.com/tmcleroy/cps2recomp
"""Translates a piece of the Z80's sound program to C++ (as tools/m68k/recomp.py does the 68000 program).

  recompz80.py --program work/<id>/m1.bin --name m1 --limit 8000 --entries work/<id>/entries_z80.txt --out work/<id>/gen

The program is the Z80's 64 KB as it sees them (the headless runner's --dump-z80) or a ROM laid out from address 0;
--base and --limit say which part of it is the piece: on the Neo Geo the fixed half of a sound ROM (0000-7FFF: the
cartridge's M1, or the board's SM1 that runs at power-on), a bank of one, or code a driver put in its RAM (F800-FFFF).
Starting from the reset, the interrupt addresses (38h, the NMI's 66h) and the entries file's lines for the piece's
program (`--tag`: the program the board had mapped when the run saw them, as the runner's --record-z80-entries writes
them; the targets of computed jumps and returns), every instruction that fixed jumps and calls lead to is decoded, cut
into blocks and gathered into routines. Nothing outside the piece is taken in: a jump out of it leaves the routine.
The table keeps the bytes each block was made from: the code runs only while the Z80 sees them (runtime/native_z80.h).

Output, in the folder the 68000's code is in: z80_<name>_NNN.cpp (the routines), z80_<name>_decl.h,
z80_<name>_table.cpp (the piece), and z80_table.cpp (every piece there, made again each time).
"""

import argparse
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import z80  # noqa: E402

BASE = 0
LIMIT = 0x10000
NAME = "z80"
ROUTINE_BLOCKS = 400
FILE_LINES = 12000


def discover(mem, entries, ops=None):
    insns, starts, calls, work = {}, set(), set(), []

    def start(addr):
        if BASE <= addr < LIMIT and addr not in starts:
            starts.add(addr)
            work.append(addr)

    for e in entries:
        start(e)
    while work:
        addr = work.pop()
        while addr not in insns and addr < LIMIT:
            insn = insns[addr] = z80.decode(mem, addr, ops)
            nxt = addr + insn.length
            flow = insn.flow
            if flow in ("cond", "djnz", "branch"):
                start(insn.target)
            elif flow in ("call", "ccall"):
                start(insn.target)
                if BASE <= insn.target < LIMIT:
                    calls.add(insn.target)
                start(nxt)
            elif flow == "end":
                start(nxt)
            elif flow == "repeat":
                starts.add(addr)  # (it goes round by coming back to its own start)
            if flow in ("branch", "call", "return", "jump", "stop", "end"):
                break
            addr = nxt
    return insns, starts, calls


class Block:
    def __init__(self, addr):
        self.addr = addr
        self.insns = []
        self.end = addr
        self.succ = []
        self.routine = None


def make_blocks(insns, starts):
    blocks = {}
    for s in sorted(starts):
        if s not in insns:
            continue
        block = Block(s)
        addr = s
        while True:
            insn = insns[addr]
            block.insns.append(insn)
            nxt = addr + insn.length
            block.end = nxt
            if insn.flow in ("cond", "djnz", "branch"):
                block.succ.append(insn.target)
            if insn.flow in ("branch", "return", "jump", "stop"):
                break
            if insn.flow in ("call", "end") or nxt in starts or nxt not in insns:
                block.succ.append(nxt)
                break
            addr = nxt
        blocks[s] = block
    return blocks


def make_routines(blocks, first, rest):
    routines = []
    pending = list(first) + list(rest)
    done = set()
    for head in first:
        if head in blocks:
            blocks[head].routine = head
    i = 0
    while i < len(pending):
        head = pending[i]
        i += 1
        if head not in blocks or head in done:
            continue
        done.add(head)
        if blocks[head].routine is None:
            blocks[head].routine = head
        elif blocks[head].routine != head:
            continue
        members, work = [head], [head]
        while work:
            for s in blocks[work.pop()].succ:
                target = blocks.get(s)
                if target is None or target.routine is not None:
                    continue
                if len(members) >= ROUTINE_BLOCKS:
                    target.routine = s
                    pending.append(s)
                    continue
                target.routine = head
                members.append(s)
                work.append(s)
        routines.append((head, sorted(members)))
    return routines


def fname(head):
    return "zfn_%s_%04X" % (NAME, head)


def emit_routine(out, head, members, blocks, mem, entered):
    def label(addr):
        return "L_%04X" % addr

    def inside(addr):
        return addr in blocks and blocks[addr].routine == head

    def go(addr):
        return "ZGOTO(%s, 0x%04X);" % (label(addr), addr) if inside(addr) else "ZLEAVE(0x%04X);" % addr

    def call(target, nxt):
        block = blocks.get(target)
        if block is None or not inside(nxt):
            return "ZLEAVE(0x%04X);" % target
        return "ZCALL(%s, 0x%04X, %s, 0x%04X);" % (fname(block.routine), target, label(nxt), nxt)

    # (every instruction of the routine can be entered: the run comes back to the middle of a block when its time ran
    # out there, and the interpreter would otherwise do the rest of the block; `mids` says which, for the table)
    mids = []
    for addr in members:
        for insn in blocks[addr].insns[1:]:
            if insn.addr not in mids and insn.addr not in members:
                mids.append(insn.addr)
    entered.update((a, head) for a in mids if a not in entered)
    out.append("void %s(Z80 &c) {" % fname(head))
    out.append("    switch (c.pc) {")
    for addr in members:
        out.append("    case 0x%04X: goto %s;" % (addr, label(addr)))
    for addr in mids:
        out.append("    case 0x%04X: goto I_%04X;" % (addr, addr))
    out.append("    default: neogecomp::z80native::NotHere(c, 0x%04X);" % head)
    out.append("    }")
    placed = set()
    for index, addr in enumerate(members):
        block = blocks[addr]
        out.append("    ZBLOCK(%s, 0x%04X)" % (label(addr), addr))
        ended = False
        for n, insn in enumerate(block.insns):
            if n and insn.addr in mids and insn.addr not in placed:
                placed.add(insn.addr)
                out.append("    I_%04X:" % insn.addr)
            nxt = insn.addr + insn.length
            raw = " ".join("%02X" % mem[a] for a in range(insn.addr, nxt))
            out.append("    // %04X: %-20s %s" % (insn.addr, insn.text, raw))
            if insn.interp:
                out.append("    c.Interpret(0x%04X);" % insn.addr)
                out.append("    return;")
                ended = True
                continue
            out.append("    {")
            out.append("        c.refresh += %d;" % insn.refresh)
            for line in insn.lines:
                out.append("        " + line)
            flow = insn.flow
            if flow == "next":
                out.append("        c.cycles += %d;" % insn.cycles)
            elif flow == "cond":
                out.append("        if (%s) {" % insn.cond)
                out.append("            c.cycles += %d;" % insn.taken)
                out.append("            %s" % go(insn.target))
                out.append("        }")
                out.append("        c.cycles += %d;" % insn.cycles)
            elif flow == "djnz":
                out.append("        if (--c.r[0]) {")
                out.append("            c.cycles += %d;" % insn.taken)
                out.append("            %s" % go(insn.target))
                out.append("        }")
                out.append("        c.cycles += %d;" % insn.cycles)
            elif flow == "repeat":
                out.append("        if (again) {")
                out.append("            c.cycles += %d;" % insn.taken)
                out.append("            %s" % go(insn.addr))
                out.append("        }")
                out.append("        c.cycles += %d;" % insn.cycles)
            elif flow == "cret":
                out.append("        if (%s) {" % insn.cond)
                out.append("            const uint16_t to = c.Pop();")
                out.append("            c.cycles += %d;" % insn.taken)
                out.append("            ZLEAVE(to);")
                out.append("        }")
                out.append("        c.cycles += %d;" % insn.cycles)
            elif flow == "ccall":
                out.append("        if (%s) {" % insn.cond)
                out.append("            c.Push(0x%04X);" % nxt)
                out.append("            c.cycles += %d;" % insn.taken)
                out.append("            %s" % call(insn.target, nxt))
                out.append("        }")
                out.append("        c.cycles += %d;" % insn.cycles)
            elif flow == "branch":
                out.append("        c.cycles += %d;" % insn.cycles)
                out.append("        %s" % go(insn.target))
                ended = True
            elif flow == "call":
                out.append("        c.Push(0x%04X);" % nxt)
                out.append("        c.cycles += %d;" % insn.cycles)
                out.append("        %s" % call(insn.target, nxt))
                ended = True
            elif flow in ("return", "jump"):
                out.append("        c.cycles += %d;" % insn.cycles)
                out.append("        ZLEAVE(to);")
                ended = True
            elif flow == "end":
                out.append("        c.cycles += %d;" % insn.cycles)
                out.append("        ZLEAVE(0x%04X);" % nxt)
                ended = True
            out.append("    }")
            if not ended:
                out.append("    ZNEXT(0x%04X)" % nxt)
        if not ended:
            nxt = block.end
            following = members[index + 1] if index + 1 < len(members) else None
            if nxt == following and inside(nxt):
                out.append("    ZFALL(0x%04X);" % nxt)
            else:
                out.append("    %s" % go(nxt))
    out.append("}")
    out.append("")


def main():
    global BASE, LIMIT, NAME
    ap = argparse.ArgumentParser()
    ap.add_argument("--program", required=True)
    ap.add_argument("--entries", default=None)
    ap.add_argument("--out", required=True)
    ap.add_argument("--list", default=None)
    ap.add_argument("--opcodes", default=None, help="the program as opcode reads see it, where they decipher it another way")
    ap.add_argument("--name", default="z80", help="the piece's name (its files' and routines')")
    ap.add_argument("--tag", default=None, help="the program the entries file's lines for this piece name (default: the name)")
    ap.add_argument("--base", default="0", help="the start of the piece (hex)")
    ap.add_argument("--limit", default="10000", help="the end of the piece (hex)")
    args = ap.parse_args()
    BASE, LIMIT, NAME = int(args.base, 16), int(args.limit, 16), args.name
    z80.END = LIMIT
    tag = args.tag or args.name

    mem = open(args.program, "rb").read()
    mem = mem + bytes(0x10000 - len(mem)) if len(mem) < 0x10000 else mem[:0x10000]
    ops = open(args.opcodes, "rb").read() if args.opcodes else mem
    entries = [0x0000, 0x0038, 0x0066]  # reset; the interrupt (mode 1); the NMI
    outside = 0
    if args.entries and os.path.exists(args.entries):
        for line in open(args.entries):
            words = line.split("#")[0].split()
            if len(words) == 2 and words[0] == tag:
                e = int(words[1], 16)
                entries.append(e)
    picked = [e for e in dict.fromkeys(entries) if BASE <= e < LIMIT]
    outside = len(set(entries[3:]) - set(picked))
    entries = picked

    insns, starts, calls = discover(mem, entries, ops)
    blocks = make_blocks(insns, starts)
    first = sorted(calls)
    if BASE == 0 and 0 not in first:
        first = [0] + first
    routines = make_routines(blocks, first, [e for e in entries if e not in calls] + sorted(starts))

    os.makedirs(args.out, exist_ok=True)
    written = set()
    prefix = "z80_%s_" % NAME

    def write(name, text):
        path = os.path.join(args.out, name)
        written.add(name)
        if not os.path.exists(path) or open(path).read() != text:
            with open(path, "w") as f:
                f.write(text)

    decl_name = prefix + "decl.h"
    header = ["// Generated by tools/z80/recompz80.py from the game's sound program. Not for the repository.",
              '#include "native_z80.h"', '#include "%s"' % decl_name, "", "using namespace neogecomp;", ""]
    files, current = [], list(header)
    entered = {}  # (the instructions not starting a block, each with the routine that can be entered there)
    for head, members in routines:
        emit_routine(current, head, members, blocks, mem, entered)
        if len(current) > FILE_LINES:
            files.append(current)
            current = list(header)
    if len(current) > len(header):
        files.append(current)
    for n, lines in enumerate(files):
        write(prefix + "%03d.cpp" % n, "\n".join(lines) + "\n")
    decl = ["// Generated by tools/z80/recompz80.py", "#pragma once", '#include "native_z80.h"', ""]
    decl += ["void %s(neogecomp::Z80 &c);" % fname(head) for head, _ in routines]
    write(decl_name, "\n".join(decl) + "\n")
    table = ["// Generated by tools/z80/recompz80.py", '#include "native_z80.h"', '#include "%s"' % decl_name, "",
             "namespace neogecomp {", "", "static const Z80Entry kEntries[] = {"]
    starts_at = {a: blocks[a].routine for a in blocks}
    starts_at.update((a, h) for a, h in entered.items() if a not in starts_at)
    table += ["    {0x%04X, %s}," % (a, fname(h)) for a, h in sorted(starts_at.items())]
    table += ["};", "", "static const Z80Range kRanges[] = {"]
    table += ["    {0x%04X, 0x%04X}," % (a, blocks[a].end & 0xFFFF) for a in sorted(blocks)]
    table += ["};", "", "// (the bytes each range was made from, in turn)", "static const uint8_t kBytes[] = {"]
    for a in sorted(blocks):
        table.append("    " + ", ".join("0x%02X" % mem[x] for x in range(a, blocks[a].end)) + ",")
    table += ["};", "", "extern const Z80Code kZ80Piece_%s;" % NAME,
              "const Z80Code kZ80Piece_%s = {\"%s\", kEntries, sizeof(kEntries) / sizeof(kEntries[0]), kRanges," % (NAME, NAME),
              "                            sizeof(kRanges) / sizeof(kRanges[0]), kBytes};", "", "} // namespace neogecomp"]
    write(prefix + "table.cpp", "\n".join(table) + "\n")
    for name in os.listdir(args.out):
        if name.startswith(prefix) and name not in written:
            os.remove(os.path.join(args.out, name))
    # Every piece in the folder, listed (z80_table.cpp: what the runtime looks through)
    pieces = sorted(n[4:-len("_table.cpp")] for n in os.listdir(args.out)
                    if n.startswith("z80_") and n.endswith("_table.cpp") and n != "z80_table.cpp")
    listing = ["// Generated by tools/z80/recompz80.py: the pieces of translated Z80 code in this folder", '#include "native_z80.h"', "",
               "namespace neogecomp {", ""]
    listing += ["extern const Z80Code kZ80Piece_%s;" % p for p in pieces]
    listing += ["", "const Z80Code *const kZ80Pieces[] = {" + "".join("&kZ80Piece_%s, " % p for p in pieces) + "nullptr};",
                "const size_t kZ80PieceCount = %d;" % len(pieces), "", "} // namespace neogecomp"]
    write("z80_table.cpp", "\n".join(listing) + "\n")
    if args.list:
        with open(args.list, "w") as f:
            for addr in sorted(insns):
                insn = insns[addr]
                f.write("%s%04X  %s%s\n" % (">" if addr in starts else " ", addr, insn.text, "   ; interpreter" if insn.interp else ""))
    print("recompz80 %s: %d entries -> %d instructions (%d bytes) in %d blocks, %d routines; %d left to the interpreter%s"
          % (NAME, len(entries), len(insns), sum(i.length for i in insns.values()), len(blocks), len(routines),
             sum(1 for i in insns.values() if i.interp and i.flow == "stop"),
             "; %d of the entries are outside the piece" % outside if outside else ""))


if __name__ == "__main__":
    main()
