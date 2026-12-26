#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
"""The training dummy's Record and Replay (runtime/fight.cpp), played through in a fighting game and judged frame by frame:
a recording made with player 1's controls must come back as the same moves. No window, no GPU, no translated code needed.

    tools/check_dummy.py [GAME...]      each game named (none: every fighting game); make check-dummy [GAME=<id>]
    tools/check_dummy.py --self-test    its judging, on made-up frames (no game needed; make check runs it)

    --roms DIR   the ROM sets (../neogeo-roms)     --jobs N   games at a time (4)
    --out DIR    logs and states (work/check-dummy) --built DIR  neogecomp-headless of each game as DIR/<id>, made
                 already (else built here: tools/build_headless.sh into build/check-dummy)

A match of two of the game's fighters is reached as a training session reaches it and its state kept. Then, in one run (the
recordings are the program's, kept through the loading of a state):
  record   Coin tapped twice and player 1's controls worked: down, a jump, a step back and one forward, a crouch, a quarter
           circle and A, B, C, down. Player 2 must be given every press on its frame, and jump and attack; the recording
           must be as long as what was pressed
  replay   Coin tapped once: three passes over, each with every press on its frame (left and right turned round while the
           dummy stands on player 1's other side), its jump leaving and reaching the ground on the recording's frames
  again    the state loaded and the replay begun on the frame the recording's first press had: every byte of work RAM must be
           what it was as the recording was made, frame for frame. Then begun 1, 2, 3 and 4 frames later (some games do
           part of their work every fourth frame only: a pass waits, three frames at most, for its recording's beat): in
           the air, attacking and moved across on the same frames, to the pixel
  side     the dummy on player 1's other side: the presses turned round, the jump as recorded, and the first step back and
           forward going the other way
  loaded   a state loaded in the middle of a recording: nothing goes on recording or replaying, and what was made of it
           plays
  menu     Record and Replay by the menu's Dummy does row in place of Coin
What the main program adds around the frames (run-ahead, the input lag readout, Start over, the menu's chord) is checked
by tools/check_dummy.sh in one game, as it is the same code in all."""
import argparse
import concurrent.futures
import os
from pathlib import Path
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
UP, DOWN, LEFT, RIGHT, A, B, C = (1 << n for n in range(7))
COIN = 4  # (--press's third word: machine/inputs.h, kSysCoin1)
FREE, BUSY = 0, 1  # (fight::Act)
RECORDING, PLAYING = 1, 2
LINE = re.compile(r'^dummy-frame \d+ fight (\d) read (\d) mode (\d) slot \d at (\d+) len (\d+) two (\w+) x (-?\d+) (-?\d+) '
                  r'air \d (\d) act \d (\d) ram (\w+)', re.M)
KEYS = ('fight', 'read', 'mode', 'at', 'len', 'two', 'x1', 'x2', 'air', 'act', 'ram')

# What is recorded: the frame from the recording's first, for how many, and what is held (the dummy stands on the right:
# left is towards player 1). It ends as it begins, with a tap of down once the last attack is over, so that a pass begins
# standing where the one before it ended
MOVES = [(30, 3, DOWN), (60, 4, UP), (150, 20, RIGHT), (190, 20, LEFT), (230, 30, DOWN), (290, 4, DOWN), (294, 4, DOWN | LEFT),
         (298, 6, LEFT), (301, 3, LEFT | A), (400, 3, B), (470, 3, C), (560, 3, DOWN)]
FIRST = MOVES[0][0]
LENGTH = MOVES[-1][0] + MOVES[-1][1]
PASS = LENGTH - FIRST  # (a replay starts at the first press)
CUT = 3  # (the recording a state is loaded in the middle of: this many of the moves)
TAP = 16  # (frames from a single tap of Coin to its replay: fight.cpp's kTapWindow, over)


def held(n, moves=MOVES):
    bits = 0
    for start, count, press in moves:
        if start <= n < start + count:
            bits |= press
    return bits


def turned(bits):
    sides = bits & (LEFT | RIGHT)
    return bits ^ (LEFT | RIGHT) if sides in (LEFT, RIGHT) else bits


def wrong_presses(log, begin, first=FIRST, count=PASS, moves=MOVES):
    """The frames of a pass (from `begin`) on which player 2 was not given the recording's press: `first` on, turned round
    while the dummy stands left of player 1. (The game reads its controls somewhere in the frame: on one in which the two
    pass each other, either way round is right.)"""
    bad = []
    for n in range(count):
        want = held(first + n, moves)
        sides = {f['x2'] >= f['x1'] for f in log[begin + n - 1:begin + n + 1]}
        if log[begin + n]['two'] not in [want if right else turned(want) for right in sides]:
            bad.append(n)
    return bad


def differ(log, one, two, count, what):
    return [n for n in range(count) if what(log[one + n], log[one]) != what(log[two + n], log[two])]


def in_air(f, _):
    return f['air']


def acting(f, _):
    return f['act']


def begins(log, start, end, mode):
    return next((n for n in range(start, end) if log[n]['mode'] == mode), None)


class Script:
    """The run's frames, counted from the state's: what is pressed when, and where each part of it is. `side`: how the
    dummy gets to player 1's other side (find_side); `free`: the frame from the state's on which the dummy may move"""

    def __init__(self, side, free=0):
        self.press, self.reloads, self.features = [], [], []
        self.end = 0
        lead = free + 40
        # record, and the replay after it, three times over
        self.record = lead
        self.twice(self.record)
        self.moves(self.record, MOVES)
        self.tap(self.record + LENGTH + 20)
        begin = self.on_beat(self.record + LENGTH + 20 + TAP, self.record)
        self.replay = [begin, self.on_beat(begin + PASS, self.record), self.on_beat(self.on_beat(begin + PASS, self.record) + PASS, self.record)]
        self.end = self.replay[-1] + PASS + 10
        # again, from the state: begun on the recording's own frame, then later
        self.again = []
        for late in range(5):
            start = self.load()
            self.tap(start + lead + FIRST - TAP + late)
            self.again.append(self.on_beat(start + lead + FIRST + late, start + lead))
            self.end = self.again[-1] + PASS + 10
        # the other side
        self.side = None
        if side:
            start = self.load()
            self.press.append((start + free, side[1], *side[0], 0))
            self.tap(start + free + SIDE_FRAMES)
            self.side = self.on_beat(start + free + SIDE_FRAMES + TAP, start + lead)
            self.end = self.side + PASS + 10
        # a state loaded in the middle of a recording
        cut = self.load()
        self.twice(cut + lead)
        self.moves(cut + lead, MOVES[:CUT])
        self.end = cut + lead + MOVES[CUT - 1][0] + MOVES[CUT - 1][1] + 10
        self.loaded = self.load()
        self.tap(self.loaded + free + 100)
        self.loaded_replay = self.on_beat(self.loaded + free + 100 + TAP, self.loaded + lead)
        self.end = self.loaded_replay + 160
        # by the menu
        start = self.load()
        self.menu = start + lead
        self.features = [(self.menu, 'dummy_does', 4), (self.menu + LENGTH + 20, 'dummy_does', 5)]
        self.moves(self.menu, MOVES)
        self.menu_replay = self.on_beat(self.menu + LENGTH + 20, self.menu)
        self.end = self.menu_replay + PASS + 10

    @staticmethod
    def on_beat(at, record):
        """The first frame from `at` on that is a whole number of fours from the recording's first press (`record`: the
        recording's first frame, or the same frame from the same state): where fight.cpp's replays wait to begin"""
        return at + (record + FIRST - at) % 4

    def load(self):
        self.reloads.append(self.end)
        return self.end

    def tap(self, at):
        self.press.append((at, 3, 0, 0, COIN))

    def twice(self, at):
        self.tap(at - 8)
        self.tap(at)

    def moves(self, at, moves):
        self.press += [(at + start, count, bits, 0, 0) for start, count, bits in moves]


# The ways to the dummy's other side, tried in turn: who holds what (player 1, the dummy on player 2's own controls) and
# for how many frames; then left to stand
SIDE_FRAMES = 480
SIDES = [((UP | RIGHT, UP | LEFT), n) for n in (60, 110, 160)] + [((UP | RIGHT, 0), n) for n in (110, 200, 330)] + \
        [((0, UP | LEFT), n) for n in (110, 200, 330)] + [((RIGHT, UP | LEFT), n) for n in (110, 200, 330)] + \
        [((UP | RIGHT, LEFT), n) for n in (110, 200, 330)]


class Game:
    def __init__(self, game, program, roms, out):
        self.game, self.roms, self.out = game, roms, out
        self.program = program
        self.bad, self.lines = [], []
        out.mkdir(parents=True, exist_ok=True)

    def say(self, name, wrong, right=''):
        self.lines.append(f'    {name}: ' + (f'FAIL: {wrong}' if wrong else f'ok{right and ": " + right}'))
        if wrong:
            self.bad.append(name)

    def run(self, name, *arguments):
        command = [str(self.program), '--roms', str(self.roms), '--features', *map(str, arguments)]
        # (no translated code in the build: the interpreters)
        done = subprocess.run(command, capture_output=True, text=True, env=dict(os.environ, NEOGECOMP_DUMMY_LOG='1'))
        (self.out / f'{name}.log').write_text(done.stdout + done.stderr)
        if done.returncode:
            raise RuntimeError(f'{name}: the program stopped: ' + (done.stderr.strip().splitlines() or ['nothing said'])[-1])
        return done.stdout, [dict(zip(KEYS, (int(v, 16) if k == 'two' else v if k == 'ram' else int(v) for k, v in zip(KEYS, row))))
                             for row in LINE.findall(done.stderr)]

    def presses(self, presses):
        return [a for at, count, one, two, system in presses
                for a in ('--press', f'{self.first + at}:{count}:{one:x}:{two:x}:{system:x}')]

    def to_the_match(self):
        """A state of two fighters who may move"""
        self.state = self.out / 'match.state'
        for choice in (['--feature', 'select_time=2'], []):  # (some games' matches wait for the select screen's clock)
            try:
                said, _ = self.run('match', '--training', *choice, '--match', f'1:0:{self.state}', '--frames', 14000)
            except RuntimeError:
                if not choice:
                    raise
                continue
            found = re.search(r'^match: (\d+) of', said, re.M)
            if found:
                self.first = int(found.group(1)) + 1
                return
        raise RuntimeError('no match reached')

    def find_free(self):
        """The first frame from the state's on which the dummy may move, and goes on so (a round can begin with their poses)"""
        _, log = self.run('free', '--load-state', self.state, '--frames', 600)
        busy = [n for n, f in enumerate(log) if f['act'] != FREE or f['air']]
        self.free = busy[-1] + 1 if busy else 0
        if self.free > len(log) - 60:
            raise RuntimeError('the dummy is never free to move')

    def find_side(self):
        for n, (who, count) in enumerate(SIDES):
            _, log = self.run('side', '--load-state', self.state, '--frames', self.free + SIDE_FRAMES, *self.presses([(self.free, count, *who, 0)]))
            rest = log[-60:]
            if all(f['x2'] < f['x1'] - 8 and not f['air'] and f['act'] == FREE for f in rest):
                return SIDES[n]
        return None

    def check(self):
        self.to_the_match()
        self.find_free()
        script = Script(self.find_side(), self.free)
        log = self.run('dummy', '--load-state', self.state, '--frames', script.end, *self.presses(script.press),
                       *[a for r in script.reloads for a in ('--reload', r)],
                       *[a for at, name, value in script.features for a in ('--feature-at', f'{self.first + at}:{name}={value}')])[1]
        if len(log) != script.end:
            raise RuntimeError(f'{len(log)} frames logged of {script.end}')
        judge(self, log, script)


def runs(frames):
    """[3, 4, 5, 9] as 3-5, 9 (the first few)"""
    out = []
    for n in frames:
        if out and out[-1][1] == n - 1:
            out[-1][1] = n
        else:
            out.append([n, n])
    return ', '.join(f'{a}-{b}' if a != b else str(a) for a, b in out[:4]) + (' ...' if len(out) > 4 else '')


def judge(game, log, script):
    """The run's log against what must have come of it (Game.say each part's verdict)"""
    def across(f, begin):
        return (f['x2'] - f['x1']) - (begin['x2'] - begin['x1'])

    def presses(begin, first=FIRST, count=PASS, moves=MOVES):
        bad = wrong_presses(log, begin, first, count, moves)
        return [f'{len(bad)} frames with other presses than recorded ({runs(bad)})'] if bad else []

    def air(begin):
        bad = differ(log, recorded, begin, PASS, in_air)
        return [f'in the air on other frames than recorded ({runs(bad)})'] if bad else []

    def playing(begin):
        # (up to three frames before its first press, for its beat)
        found = begins(log, begin - TAP - 7, begin + 30, PLAYING)
        return [] if found is not None and 0 <= begin - found < 4 else [f'the replay began {found - begin} frames from where it must' if found is not None else 'no replay']

    record = script.record
    recorded = record + FIRST
    wrong = [] if begins(log, 1, script.replay[0], RECORDING) == record else ['the recording did not begin on its frame']
    wrong += presses(record, 0, LENGTH)
    if log[script.replay[0]]['len'] != LENGTH:
        wrong.append(f"{log[script.replay[0]]['len']} frames kept of {LENGTH}")
    flown, busy = (sum(log[record + n][k] == 1 for n in range(LENGTH)) for k in ('air', 'act'))
    if not flown or not busy:
        wrong.append(f'the dummy jumped for {flown} frames and attacked for {busy}: nothing to judge a replay by')
    if not all(f['fight'] for f in log):
        wrong.append('not in a round throughout')
    game.say('record', '; '.join(wrong), f'{LENGTH} frames, {flown} in the air, {busy} in moves')

    for n in range(3):
        begin = script.replay[n]
        wrong = (playing(begin) if n == 0 else []) + presses(begin) + air(begin)
        game.say(f'replay, pass {n + 1}', '; '.join(wrong))

    for late, begin in enumerate(script.again):
        wrong = playing(begin) + presses(begin) + air(begin)
        if late == 0:
            bad = [n for n in range(PASS) if log[begin + n]['ram'] != log[recorded + n]['ram']]
            if bad:
                wrong.append(f'the game is not as it was recorded in {len(bad)} frames, from {bad[0]} on')
        else:
            bad = differ(log, recorded, begin, PASS, acting)
            if bad:
                wrong.append(f'in its moves on other frames than recorded ({runs(bad)})')
            apart = [abs(across(log[begin + n], log[begin]) - across(log[recorded + n], log[recorded])) for n in range(PASS)]
            if max(apart) > 1:
                wrong.append(f'up to {max(apart)} pixels from where it went as recorded, from frame {next(n for n in range(PASS) if apart[n] > 1)} on')
        game.say(f'again, {late} frames later' if late else 'again, from the same frame', '; '.join(wrong))

    if script.side is None:
        game.say('side', 'no way found to the other side')
    else:
        begin = script.side
        wrong = playing(begin) + presses(begin) + air(begin)
        # The step back and the one forward: neither the way it went as recorded, and one at least the other way (as far
        # apart as the game lets them stand, there is no step back)
        steps = [[across(log[at + start + count - FIRST], log[at + start - FIRST]) for at in (recorded, begin)] for start, count, _ in MOVES[2:4]]
        if any(a * b > 0 for a, b in steps) or not any(a * b < 0 for a, b in steps):
            wrong.append('not turned round: ' + ', '.join(f'{what} {b} pixels, {a} as recorded' for what, (a, b) in zip(('back', 'forward'), steps)))
        game.say('side', '; '.join(wrong))

    kept = MOVES[CUT - 1][0] + MOVES[CUT - 1][1]
    loaded = script.loaded
    wrong = [] if log[loaded - 1]['mode'] == RECORDING else ['not recording as the state was loaded']
    if any(log[n]['mode'] for n in range(loaded, loaded + 100)):
        wrong.append('recording or replaying went on after the state was loaded')
    begin = script.loaded_replay
    wrong += playing(begin) + presses(begin, FIRST, kept - FIRST, MOVES[:CUT])
    if log[begin]['len'] != kept:
        wrong.append(f"{log[begin]['len']} frames kept of {kept}")
    game.say('loaded', '; '.join(wrong))

    begin = script.menu_replay
    wrong = [] if log[script.menu]['mode'] == RECORDING else ['Record did not begin']
    wrong += presses(script.menu, 0, LENGTH)
    wrong += [] if log[begin]['mode'] == PLAYING else ['Replay did not begin']
    game.say('menu', '; '.join(wrong + presses(begin) + air(begin)))


def fighters():
    """Every fighting game's id: those whose sources make a fight::Facts game, a hack's by the game it takes in"""
    def makes(game):
        text = ''.join(p.read_text() for p in (ROOT / 'games' / game / 'src').glob('*.cpp'))
        base = re.search(r'^#include "\.\./\.\./(\w+)/src/game\.cpp"$', text, re.M)
        return 'fight::MakeGame' in text or bool(base and makes(base.group(1)))
    return [g for g in sorted(p.parent.name for p in ROOT.glob('games/*/game.cfg')) if makes(g)]


def one(game, program, roms, out):
    it = Game(game, program, roms, out)
    try:
        it.check()
    except RuntimeError as error:
        it.say('run', str(error))
    return it


def self_test():
    """The judging on a made-up game that does what it is told, and on ones broken in the ways a replay has been"""
    class Said:
        def __init__(self):
            self.bad = []

        def say(self, name, wrong, right=''):
            if wrong:
                self.bad.append(name)

    script = Script(SIDES[0])
    parts = {'record': (script.record, 0, MOVES), 'loaded': (script.loaded_replay, FIRST, MOVES[:CUT]),
             'side': (script.side, FIRST, MOVES), 'menu': (script.menu, 0, MOVES), 'menu replay': (script.menu_replay, FIRST, MOVES)}
    parts.update({f'pass {n}': (at, FIRST, MOVES) for n, at in enumerate(script.replay)})
    parts.update({f'again {n}': (at, FIRST, MOVES) for n, at in enumerate(script.again)})
    recordings = ('record', 'menu')
    cut = script.loaded - 10 - MOVES[CUT - 1][0] - MOVES[CUT - 1][1]

    def play(shift=0, drop=0, turn=True, beat=False, stuck=False):
        log = [dict(fight=1, read=1, mode=0, at=0, len=LENGTH, two=0, x1=100, x2=250, air=0, act=0, ram='') for _ in range(script.end)]
        for n in range(cut, script.loaded):
            log[n]['mode'] = RECORDING
        for n in range(script.loaded, script.menu):
            log[n]['len'] = MOVES[CUT - 1][0] + MOVES[CUT - 1][1]
        if stuck:
            log[script.loaded + 5]['mode'] = RECORDING
        for name, (at, first, moves) in parts.items():
            replayed = name not in recordings
            away = -1 if name == 'side' else 1
            if name == 'side':
                log[at - 1].update(x1=250, x2=100)
            place = 0
            for n in range(first, moves[-1][0] + moves[-1][1]):
                bits = held(n - shift if replayed else n, moves) & ~(drop if replayed else 0)
                sent = turned(bits) if away < 0 and turn else bits
                place += ((sent & RIGHT) // RIGHT - (sent & LEFT) // LEFT) * 2
                f = log[at + n - first]
                late = int(name[:4] == 'agai' and name[-1] in '13') if beat else 0  # (a replay begun off the beat of a game that takes the stick every other frame)
                f.update(two=sent, mode=PLAYING if replayed else RECORDING, x1=100 if away > 0 else 250, x2=(250 if away > 0 else 100) + place,
                         air=int(64 + late <= n < 100 + late and not (shift and replayed)), act=int(any(s <= n < s + 20 for s, _, b in moves if b & (A | B | C))),
                         ram=str((n, bits, late)))
        said = Said()
        judge(said, log, script)
        return said.bad

    wanted = [('as it should be', {}, lambda bad: not bad), ('a frame late', {'shift': 1}, lambda bad: 'replay, pass 1' in bad and 'side' in bad),
              ('A dropped', {'drop': A}, lambda bad: 'replay, pass 2' in bad and 'again, from the same frame' in bad),
              ('not turned round', {'turn': False}, lambda bad: bad == ['side']),
              ('off the stick\'s beat', {'beat': True}, lambda bad: bad == ['again, 1 frames later', 'again, 3 frames later']),
              ('recording on after a load', {'stuck': True}, lambda bad: bad == ['loaded'])]
    failed = 0
    for name, broken, right in wanted:
        bad = play(**broken)
        failed += not right(bad)
        print(f"  {'ok  ' if right(bad) else 'FAIL'} {name}: {', '.join(bad) or 'nothing'} found wrong")
    print('check_dummy self-test: ' + ('FAILED' if failed else 'ok'))
    return 1 if failed else 0


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('games', nargs='*')
    parser.add_argument('--roms', type=Path, default=ROOT / '../neogeo-roms')
    parser.add_argument('--out', type=Path, default=ROOT / 'work/check-dummy')
    parser.add_argument('--built', type=Path)
    parser.add_argument('--jobs', type=int, default=4)
    parser.add_argument('--self-test', action='store_true')
    args = parser.parse_args()
    if args.self_test:
        return self_test()
    every = fighters()
    games = args.games or every
    for game in games:
        if game not in every:
            print(f'{game}: no fighting game (no dummy)')
    games = [g for g in games if g in every]
    built = args.built or ROOT / 'build/check-dummy'
    if not args.built and games:
        subprocess.run([ROOT / 'tools/build_headless.sh', built, *games], check=True)
    failed = []
    with concurrent.futures.ThreadPoolExecutor(args.jobs) as pool:
        for it in pool.map(lambda g: one(g, built / g, args.roms, args.out / g), games):
            print(f"{it.game}: {'FAIL' if it.bad else 'ok'}")
            print('\n'.join(it.lines), flush=True)
            if it.bad:
                failed.append(f"{it.game} ({', '.join(it.bad)})")
    print(f'check_dummy: {len(games) - len(failed)} of {len(games)} games ok' + (f"; FAILED: {'; '.join(failed)}" if failed else ''))
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
