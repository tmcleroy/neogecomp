#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Tommy McLeroy. Part of neogecomp; from cps2recomp: https://github.com/tmcleroy/cps2recomp
"""Translates the game's 68000 program to C++.

  recomp.py --program work/<id>/program.bin --entries work/<id>/entries.txt --out work/<id>/gen

The program is the deciphered ROM (the port writes it: --dump-program). Starting from the reset vector and
the addresses in the entries file (places the game was seen to reach by computed jumps, interrupts and
returns; the port adds to it with --record-entries), every instruction that can be reached by fixed branches
and calls is decoded. The instructions are cut into blocks (a block starts wherever control can arrive) and
the blocks gathered into routines: a call's target starts one, and it takes in what its branches reach.
Each routine becomes a C++ function (runtime/native68k.h says how they are written).

Output: native_NNN.cpp (the routines), native_decl.h, native_table.cpp (which block is in which routine).
"""

import argparse
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import guess as guesser  # noqa: E402
import m68k  # noqa: E402

ACCESS_TIMES = False

ROUTINE_BLOCKS = 600      # a routine takes in at most this many blocks
FILE_LINES = 12000        # about this many lines to a generated file


class Based:
    """A program that is not at 0 in the 68000's map (the BIOS, at C00000), indexed by its addresses there"""

    def __init__(self, data, base):
        self.data, self.base = data, base

    def __len__(self):
        return self.base + len(self.data)

    def __getitem__(self, at):
        if isinstance(at, slice):
            start = (at.start or 0) - self.base
            stop = (len(self) if at.stop is None else at.stop) - self.base
            if start < 0:
                raise IndexError(at)
            return self.data[start:stop]
        if at < self.base:
            raise IndexError(at)
        return self.data[at - self.base]


def find_tables(mem, insns, limit):
    """Jump tables the compiler's switch idiom leaves: 'move.w T(pc,dN.w),dM' followed by 'jmp T(pc,dM.w)' (or
    'jsr', a call by the table), the table of 16-bit offsets from T. The table runs up to the first place it sends to."""
    found = []
    for addr, insn in insns.items():
        if not (insn.flow == "jump" and insn.text.startswith("jmp $") or insn.flow == "calli" and insn.text.startswith("jsr $")) \
                or "(pc," not in insn.text:
            continue
        base = int(insn.text[5:insn.text.index("(")], 16)
        targets = []
        at = base
        end = limit
        while at + 2 <= end and len(targets) < 512:
            offset = (mem[at] << 8) | mem[at + 1]
            target = base + m68k.sext16(offset)
            if target & 1 or target < base or target >= limit or target - base > 0x4000:
                break
            targets.append(target)
            end = min(end, target)
            at += 2
        # (one entry is a table too when it sends to just after itself)
        if len(targets) >= 2 or targets == [base + 2]:
            found += targets
    return found


def decode(mem, addr):
    """The instruction at addr, as m68k.decode has it; but a word of 0000 (ori.b #0,d0, which does nothing) is taken
    for empty memory, never code, and left to the interpreter. Without that a guess (guess.py) in the PGM's empty
    space between its BIOS and the game (0x20000-0xFFFFF) was followed through the whole of it: one routine of
    ori.b #0,d0, 48 MB of C++ that GCC takes hours to compile; zero padding in the games' own programs gave smaller
    ones in every game."""
    if mem[addr:addr + 2] == b"\0\0":
        insn = m68k.Insn(addr)
        insn.interp = True
        insn.flow = "stop"
        insn.uses = m68k.ALL
        insn.emit = None
        return insn
    return m68k.decode(mem, addr)


def discover(mem, entries, limit, tables=True, stop=(), low=0):
    """Decodes everything reachable. Returns (insns by address, block starts, call targets). Nothing is followed into
    the places in `stop` (but for the entries)."""
    insns = {}
    starts = set()
    calls = set()
    work = []
    stop = set(stop) - set(entries)

    def start(addr):
        if low <= addr < limit and not addr & 1 and addr not in starts and addr not in stop:
            starts.add(addr)
            work.append(addr)

    for e in entries:
        start(e)
    seen_tables = set()
    while True:
        while work:
            addr = work.pop()
            while addr not in insns:  # (until it runs into code already decoded)
                insn = insns[addr] = decode(mem, addr)
                nxt = addr + insn.length
                if insn.flow in ("next", "cond", "dbcc"):
                    if insn.flow != "next":
                        start(insn.target)
                    if nxt >= limit:
                        start(nxt)
                        break
                    addr = nxt
                    continue
                if insn.flow == "branch":
                    start(insn.target)
                elif insn.flow == "call":
                    start(insn.target)
                    if low <= insn.target < limit:
                        calls.add(insn.target)
                    start(nxt)
                elif insn.flow in ("calli", "end"):
                    start(nxt)
                break
        if not tables:
            break
        fresh = [t for t in find_tables(mem, insns, limit) if t not in seen_tables]
        if not fresh:
            break
        for t in fresh:
            seen_tables.add(t)
            start(t)
    return insns, starts, calls


class Block:
    def __init__(self, addr):
        self.addr = addr
        self.insns = []
        self.end = addr
        self.succ = []       # blocks control goes to within a routine (branches, running on, after a call)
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
            if insn.flow in ("cond", "dbcc"):
                block.succ.append(insn.target)
            if insn.flow in ("next", "cond", "dbcc"):
                if nxt in starts or nxt not in insns:
                    block.succ.append(nxt)
                    break
                addr = nxt
                continue
            if insn.flow == "branch":
                block.succ.append(insn.target)
            elif insn.flow in ("call", "calli", "end"):
                block.succ.append(nxt)
            break
        blocks[s] = block
    return blocks


def make_routines(blocks, first, rest):
    """Each block goes to one routine. first: the addresses that start routines whatever reaches them (call
    targets); rest: the other places control arrives, which start one only if no routine took them in."""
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
        members = [head]
        work = [head]
        while work:
            block = blocks[work.pop()]
            for s in block.succ:
                target = blocks.get(s)
                if target is None or target.routine is not None:
                    continue
                if len(members) >= ROUTINE_BLOCKS:
                    # (too big: what is left starts a routine of its own)
                    target.routine = s
                    pending.append(s)
                    continue
                target.routine = head
                members.append(s)
                work.append(s)
        routines.append((head, sorted(members)))
    return routines


TIME_EVERY_INSTRUCTION = True


def liveness(block):
    """For each instruction of the block, whether the flags it sets are wanted. At the block's end and at
    every way out of it all flags are (the state must be whole wherever the routine can be left). With the time
    looked at after every instruction (TIME) every instruction's end is a way out: an interrupt taken there pushes
    the status register, flags and all, so every flag is wanted (a flag left unset showed in Breakers Revenge's
    stack as the frames went on)."""
    if TIME_EVERY_INSTRUCTION:
        return [True] * len(block.insns)
    live = m68k.ALL
    wanted = [True] * len(block.insns)
    for n in range(len(block.insns) - 1, -1, -1):
        insn = block.insns[n]
        if insn.flow != "next" or insn.interp:
            live = m68k.ALL
        wanted[n] = bool(insn.defs & live)
        live = (live & ~insn.kills) | insn.uses
        if insn.interp:
            live = m68k.ALL
    return wanted



def directly(insn, mem, nxt):
    """C++ for the few instructions the translator has no emitter for but that need no interpreter: traps,
    the return from an exception, a constant moved to the status register. None for any other."""
    if not insn.interp or insn.text == "?":
        return None
    op = (mem[insn.addr] << 8) | mem[insn.addr + 1]
    # (rte and move to sr are privileged: in user mode the interpreter takes the privilege violation)
    if op == 0x4E73:  # rte
        return ["if (!c.supervisor) {", "    c.Interpret(0x%Xu);" % insn.addr, "    return;", "}",
                "c.ReturnFromException();", "c.cycles += 20;"]
    if op & 0xFFF0 == 0x4E40:  # trap #n
        return ["c.Trap(%d, 0x%Xu);" % (op & 15, nxt), "c.cycles += 34;"]  # (34: the 68000 manual and the interpreter)
    if op == 0x46FC:  # move #value,sr
        value = (mem[insn.addr + 2] << 8) | mem[insn.addr + 3]
        return ["if (!c.supervisor) {", "    c.Interpret(0x%Xu);" % insn.addr, "    return;", "}",
                "c.pc = 0x%Xu;" % nxt, "c.MoveToSR(0x%04X);" % value, "c.cycles += 16;"]
    return None

def emit_routine(out, head, members, blocks, mem, hooks=(), watches=(), entered=None):
    """A routine's C++. After every instruction the time is looked at (TIME), as the interpreter looks before each
    one, and every way out says how the last instruction ended for the interrupt lines (its tail, m68k.tail: what
    M68K::InstructionTail would say), so that the run loop takes an interrupt after the same instruction the
    interpreter would. Every instruction can be entered (the switch at the top): a run that stopped in the middle of a
    block comes back there."""
    def label(addr):
        return "L_%06X" % addr

    def inside(addr):
        return addr in blocks and blocks[addr].routine == head

    def go(addr):
        """Control to the block at addr, after an instruction that goes elsewhere (its tail: 4)"""
        if inside(addr):
            return "GOTO(%s, 0x%Xu);" % (label(addr), addr)
        return "LEAVE(0x%Xu);" % addr

    def run_on(addr, tl, following):
        """Control to the block at addr, after an instruction that ran on into it (its tail: tl)"""
        if inside(addr):
            if addr == following:
                return "FALL(0x%Xu, %s);" % (addr, tl)
            return "GOTO_ON(%s, 0x%Xu, %s);" % (label(addr), addr, tl)
        return "LEAVE_ON(0x%Xu, %s);" % (addr, tl)

    mids = []
    for addr in members:
        for insn in blocks[addr].insns[1:]:
            if insn.addr not in mids and insn.addr not in blocks:
                mids.append(insn.addr)
    if entered is not None:
        entered.update((a, head) for a in mids if a not in entered)
    out.append("void fn_%06X(M68K &c) {" % head)
    out.append("    switch (c.pc) {")
    for addr in members:
        out.append("    case 0x%X: goto %s;" % (addr, label(addr)))
    for addr in mids:
        out.append("    case 0x%X: goto I_%06X;" % (addr, addr))
    out.append("    default: neogecomp::native::NotHere(c, 0x%Xu);" % head)
    out.append("    }")
    placed = set()
    for index, addr in enumerate(members):
        block = blocks[addr]
        out.append("    BLOCK(%s, 0x%Xu)" % (label(addr), addr))
        if addr in hooks:
            out.append("    HOOK(0x%Xu)" % addr)
        wanted = liveness(block)
        ended = False
        tl = "c.LastTail()"
        for n, insn in enumerate(block.insns):
            nxt = insn.addr + insn.length
            op = (mem[insn.addr] << 8) | mem[insn.addr + 1]
            if n and insn.addr in mids and insn.addr not in placed:
                placed.add(insn.addr)
                out.append("    I_%06X:" % insn.addr)
            words = " ".join("%04X" % ((mem[a] << 8) | mem[a + 1]) for a in range(insn.addr, nxt, 2))
            out.append("    // %06X: %-22s %s" % (insn.addr, insn.text, words))
            if insn.addr in watches and not insn.interp:
                out.append("    WATCH(0x%Xu)" % insn.addr)  # (one the interpreter does tells it itself)
            last = n + 1 == len(block.insns)
            if insn.interp:
                # (the block ends here either way, as it does for the interpreter)
                direct = directly(insn, mem, nxt)
                if direct:
                    out.extend("    " + line for line in direct)
                    out.append("    c.SetTail(4);")  # (rte, trap, move to sr: as the interpreter has them)
                    tl = "4"
                else:
                    out.append("    c.Interpret(0x%Xu);" % insn.addr)  # (which sets the tail)
                    tl = "c.LastTail()"
                if insn.flow in ("stop", "end"):
                    out.append("    return;")
                    ended = True
                else:
                    out.append("    if (c.pc != 0x%Xu) {" % nxt)
                    out.append("        return;")
                    out.append("    }")
                    if not last:
                        out.append("    TIME(0x%Xu, %s)" % (nxt, tl))
                continue
            lines = insn.emit(wanted[n])
            lines = m68k.access_times(lines, insn.length, insn.text.startswith("move.")) if ACCESS_TIMES else m68k.no_access_times(lines)
            if insn.flow in ("cond", "dbcc"):
                tl = "4"
            else:
                t = m68k.tail(insn, op, m68k.no_access_times(lines))
                tl = str(t) if isinstance(t, int) else "c.LastTail()"
                if not isinstance(t, int):
                    lines = lines + ["c.SetTail(%s);" % t]
            if insn.flow == "cond":
                out.append("    if (%s) {" % insn.cond)
                out.append("        c.cycles += %d;" % insn.taken)
                out.append("        %s" % go(insn.target))
                out.append("    }")
                out.append("    c.cycles += %d;" % insn.not_taken)
                if not last:
                    out.append("    TIME(0x%Xu, 4)" % nxt)
                continue
            if insn.flow == "dbcc":
                r = insn.reg
                out.append("    if (%s) {" % insn.cond)
                out.append("        c.cycles += 12;")
                out.append("    } else {")
                out.append("        const uint32_t count = (c.d[%d] - 1) & 0xFFFF;" % r)
                out.append("        Set16(c.d[%d], count);" % r)
                out.append("        if (count != 0xFFFF) {")
                out.append("            c.cycles += 10;")
                out.append("            %s" % go(insn.target))
                out.append("        }")
                out.append("        c.cycles += 14;")
                out.append("    }")
                if not last:
                    out.append("    TIME(0x%Xu, 4)" % nxt)
                continue
            out.append("    {")
            for line in lines:
                out.append("        " + line)
            if insn.flow == "branch":
                out.append("        %s" % go(insn.target))
                ended = True
            elif insn.flow == "call":
                target = blocks.get(insn.target)
                if target is None:
                    out.append("        LEAVE(0x%Xu);" % insn.target)
                elif inside(nxt):
                    out.append("        CALL(fn_%06X, 0x%Xu, %s, 0x%Xu);" % (target.routine, insn.target, label(nxt), nxt))
                else:
                    out.append("        CALL_AWAY(fn_%06X, 0x%Xu);" % (target.routine, insn.target))
                ended = True
            elif insn.flow in ("jump", "calli", "return"):
                out.append("        LEAVE(to);")
                ended = True
            out.append("    }")
            if not ended and not last:
                out.append("    TIME(0x%Xu, %s)" % (nxt, tl))
        if not ended:
            nxt = block.end
            following = members[index + 1] if index + 1 < len(members) else None
            out.append("    %s" % run_on(nxt, tl, following))
    out.append("}")
    out.append("")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--program", required=True)
    ap.add_argument("--entries", default=None)
    ap.add_argument("--out", required=True)
    ap.add_argument("--limit", default=None, help="the end of the code (hex); default: the whole program")
    ap.add_argument("--base", default="0", help="where the program is in the 68000's map (hex): the BIOS's C00000")
    ap.add_argument("--name", default="native",
                    help="the image's name: its files' (NAME_NNN.cpp, NAME_decl.h, NAME_table.cpp) and its table's "
                         "(kNativeCode for the cartridge's, native; kNativeCode_NAME for another)")
    ap.add_argument("--no-tables", action="store_true", help="do not look for jump tables")
    ap.add_argument("--guess", default=None,
                    help="also translate code found by looking at the program (guess.py); the guesses are kept in this file")
    ap.add_argument("--data", default=None, help="the program as data (the port writes it beside the program)")
    ap.add_argument("--list", default=None, help="write the disassembly of everything decoded here")
    ap.add_argument("--hook-sources", default=None,
                    help="the game's sources (folders, with %s between): translated code stops by for a hook wherever they say "
                         "AddHook(0x...) or AddRewrite(0x...)" % os.pathsep)
    ap.add_argument("--hooks", default=None,
                    help="more places translated code stops by for a hook (files of them, hex, one a line, with %s between)" % os.pathsep)
    ap.add_argument("--watches", default=None,
                    help="instructions with a watch (lift.h, AddWatch): told before they run, with no block started there "
                         "(files of them, hex, one a line, with %s between)" % os.pathsep)
    ap.add_argument("--places", default=None,
                    help="for sources shared with another game: the list of where the places they name as At(0x...) are in "
                         "this one (a game's family.h: {0x..., 0x...} pairs)")
    ap.add_argument("--access-times", action="store_true",
                    help="tell the board where in each instruction its data accesses fall (M68K::At: a board whose "
                         "waits depend on the time of the bus cycle, the PGM's)")
    args = ap.parse_args()
    global ACCESS_TIMES
    ACCESS_TIMES = args.access_times
    # (on by itself for a game on the PGM: its game.cfg beside the hook sources says so)
    for folder in (args.hook_sources or "").split(os.pathsep):
        cfg = os.path.join(os.path.dirname(os.path.normpath(folder)), "game.cfg") if folder else ""
        if cfg and os.path.exists(cfg) and any(line.split("=")[0].strip() == "hardware" and line.split("=", 1)[1].strip() == "pgm"
                                               for line in open(cfg) if "=" in line):
            ACCESS_TIMES = True

    image = open(args.program, "rb").read()
    base = int(args.base, 16)
    mem = Based(image, base) if base else image
    limit = int(args.limit, 16) if args.limit else len(mem)
    reset = int.from_bytes(mem[base + 4:base + 8], "big")
    entries = [reset]
    if args.entries and os.path.exists(args.entries):
        for line in open(args.entries):
            line = line.split("#")[0].strip()
            if line:
                entries.append(int(line, 16))
    hooks = set()
    folders = [d for d in (args.hook_sources or "").split(os.pathsep) if d and os.path.isdir(d)]
    if folders:
        # AddHook(0x1234, ...), AddRewrite(kName, ...) or HookAt(0x1234), with "kName = 0x1234" somewhere in the sources;
        # a place may be At(0x1234): where that place of the game the sources were written for is in this one
        import re
        places = {}
        if args.places and os.path.exists(args.places):
            # (the list is between the lines "places: begin" and "places: end"; none: the sources' own game)
            text = open(args.places).read()
            if "places: begin" in text and "places: end" in text:
                text = text.split("places: begin", 1)[1].split("places: end", 1)[0]
                places = {int(a, 16): int(b, 16) for a, b in
                          re.findall(r"\{\s*0x([0-9A-Fa-f]+),\s*0x([0-9A-Fa-f]+)\s*\}", text)}

        def at(wrapped, value):
            if not wrapped or not places:
                return value
            if value not in places:
                sys.exit("recomp: the sources name At(0x%06X), and %s does not say where that is" % (value, args.places))
            return places[value]
        texts = [open(os.path.join(d, name)).read() for d in folders for name in sorted(os.listdir(d))
                 if name.endswith((".cpp", ".h"))]
        names = {}
        if args.places and os.path.exists(args.places):
            # (a game's family.h may name places of its own, written as they are: hooks the sources make there)
            names.update((n, int(v, 0)) for n, v in
                         re.findall(r"\b(k\w+)\s*=\s*(0x[0-9A-Fa-f]+|\d+)\b", open(args.places).read()))
        for text in texts:
            names.update((n, at(w, int(v, 16))) for n, w, v in
                         re.findall(r"\b(k\w+)\s*=\s*(?:\w+::)?(At\(\s*)?0x([0-9A-Fa-f]+)", text))
        for text in texts:
            for wrapped, where in re.findall(r"(?:Add(?:Hook|Rewrite)|HookAt)\(\s*(?:HookAt\(\s*)?(?:\w+::)?(At\(\s*)?(0x[0-9A-Fa-f]+|k\w+)",
                                             text):
                if where.startswith("0x"):
                    hooks.add(at(wrapped, int(where, 16)))
                elif where in names:
                    hooks.add(names[where])
                else:
                    sys.exit("recomp: the sources hook %s, and nothing says where that is" % where)
    for path in (args.hooks or "").split(os.pathsep):
        if path and os.path.exists(path):
            hooks |= {int(line, 16) for line in open(path).read().split()}
    hooks = sorted(hooks - {0})  # (0: a place the game does not have, lift.h's kNoPlace)
    watches = set()
    for path in (args.watches or "").split(os.pathsep):
        if path and os.path.exists(path):
            watches |= {int(line, 16) for line in open(path).read().split()}
    entries += hooks  # (a hook's place is a place to translate from)
    entries = [e for e in dict.fromkeys(entries) if base <= e < limit and not e & 1]

    insns, starts, calls = discover(mem, entries, limit, not args.no_tables, low=base)
    seen = len(insns)
    guessed = []
    if args.guess:
        # (guessing takes a minute or two, so the guesses are kept, and made again when the entries change)
        import hashlib
        key = hashlib.sha1(("%d " % limit + " ".join("%X" % e for e in sorted(entries))).encode()).hexdigest()
        lines = open(args.guess).read().split() if os.path.exists(args.guess) else []
        if lines and lines[0] == key:
            guessed = [int(v, 16) for v in lines[1:]]
        else:
            data = open(args.data, "rb").read() if args.data and os.path.exists(args.data) else mem
            code_end = max(insns) + 0x100 if insns else limit
            guessed = guesser.guess(mem, data, insns, base + 0x400 if not base else base + 0x80, min(limit, code_end))
            with open(args.guess, "w") as f:
                f.write(key + "\n" + "".join("%06X\n" % g for g in guessed))
        insns, starts, calls = discover(mem, entries + guessed, limit, not args.no_tables, low=base)
    blocks = make_blocks(insns, starts)
    # Routines start at the reset entry and at call targets; then at whatever else nothing took in
    first = [reset] + sorted(calls - {reset})
    routines = make_routines(blocks, first, [e for e in entries + guessed if e not in calls] + sorted(starts))
    leftover = [b.addr for b in blocks.values() if b.routine is None]
    assert not leftover, leftover[:8]

    os.makedirs(args.out, exist_ok=True)
    written = set()

    def write(name, text):
        path = os.path.join(args.out, name)
        written.add(name)
        if not os.path.exists(path) or open(path).read() != text:
            with open(path, "w") as f:
                f.write(text)

    name = args.name
    decl_name = "%s_decl.h" % name
    header = ['// Generated by neogecomp/tools/m68k/recomp.py from the game\'s program. Not for the repository.',
              '#include "native68k.h"', '#include "%s"' % decl_name, "",
              "using namespace neogecomp;", "using namespace neogecomp::native;", ""]
    files = []
    current = list(header)
    entered = {}  # (instructions not at a block's start, with the routine that can be entered there)
    for head, members in routines:
        emit_routine(current, head, members, blocks, mem, set(hooks), watches, entered)
        if len(current) > FILE_LINES:
            files.append(current)
            current = list(header)
    if len(current) > len(header):
        files.append(current)
    for n, lines in enumerate(files):
        write("%s_%03d.cpp" % (name, n), "\n".join(lines) + "\n")

    decl = ["// Generated by neogecomp/tools/m68k/recomp.py", "#pragma once", '#include "native68k.h"', ""]
    decl += ["void fn_%06X(neogecomp::M68K &c);" % head for head, _ in routines]
    write(decl_name, "\n".join(decl) + "\n")

    import zlib
    symbol = "kNativeCode" if name == "native" else "kNativeCode_%s" % name
    starts_at = {a: blocks[a].routine for a in blocks}
    starts_at.update((a, h) for a, h in entered.items() if a not in starts_at)
    table = ["// Generated by neogecomp/tools/m68k/recomp.py", '#include "native68k.h"', '#include "%s"' % decl_name, "",
             "namespace neogecomp {", "", "static const NativeEntry kEntries[] = {"]
    for addr, routine in sorted(starts_at.items()):
        table.append("    {0x%X, fn_%06X}," % (addr, routine))
    table += ["};", "", "static const NativeRange kRanges[] = {"]
    for addr in sorted(blocks):
        table.append("    {0x%X, 0x%X}," % (addr, blocks[addr].end))
    table += ["};", "", "static const uint32_t kHooks[] = {" + "".join("0x%X, " % h for h in hooks) + "0};", "",
              "// (made from the %d bytes at %06X whose CRC-32 is %08X: used only where the program loaded is those bytes)"
              % (len(image), base, zlib.crc32(image)),
              "extern const NativeCode %s;" % symbol,
              "const NativeCode %s = {kEntries, sizeof(kEntries) / sizeof(kEntries[0]), kRanges," % symbol,
              "                                sizeof(kRanges) / sizeof(kRanges[0]), kHooks, %d, 0x%Xu, 0x%Xu, 0x%08Xu};"
              % (len(hooks), base, len(image), zlib.crc32(image)), "",
              "} // namespace neogecomp"]
    write("%s_table.cpp" % name, "\n".join(table) + "\n")

    for old in os.listdir(args.out):
        if old.startswith(name + "_") and old not in written:
            os.remove(os.path.join(args.out, old))

    if args.list:
        with open(args.list, "w") as f:
            for addr in sorted(insns):
                insn = insns[addr]
                mark = ">" if addr in starts else " "
                f.write("%s%06X  %s%s\n" % (mark, addr, insn.text, "   ; interpreter" if insn.interp else ""))

    count = len(insns)
    by_interp = sum(1 for i in insns.values() if i.interp and not directly(i, mem, i.addr + i.length))
    not_code = sum(1 for i in insns.values() if i.interp and i.text == "?")
    size = sum(i.length for i in insns.values())
    print("recomp: %d entries -> %d instructions (%d bytes) in %d blocks, %d routines, %d files; %d left to the interpreter%s"
          % (len(entries), count, size, len(blocks), len(routines), len(files), by_interp,
             " (%d of them not instructions: data a guess took for code)" % not_code if not_code else ""))
    if args.guess:
        print("        of those, %d instructions from %d guessed entries" % (count - seen, len(guessed)))


if __name__ == "__main__":
    main()
