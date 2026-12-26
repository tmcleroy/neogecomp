#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
"""The colour editor's parts of each character (runtime/colour_parts.h, Seen), for a game whose pictures nothing in the
toolkit reads: the palettes each character's animations have, told by the model viewer as it goes through them all. Run it
for every character first, its words in FOLDER/v.<character>.log:
  NEOGECOMP_REPORT_MODEL=1 HEADLESS --roms ROMS --command 0:1 --frames 60000 --feature model_character=N --feature model_all=1
then
  tools/colour_parts.py FOLDER GAME [--from FIRST:COUNT] [--leave 10,11] [--shared N] > games/GAME/src/colour_parts.h
--from: the palettes are a side's, from FIRST on (hex): written as places in its set. Without it, a game that has every
character's on the board all the time: written as they are there. --leave: palettes (hex) that are not a character's;
--shared: one that more than N of the characters have is left out (2)."""
import argparse
import collections
import glob
import os
import re

a = argparse.ArgumentParser()
a.add_argument('folder')
a.add_argument('game')
a.add_argument('--from', dest='first', default='')
a.add_argument('--leave', default='')
a.add_argument('--same', default='', help='2A=28: a darker stage\'s, of the other')
a.add_argument('--shared', type=int, default=2)
a.add_argument('--least', type=int, default=300, help='pixels in all its animations')
o = a.parse_args()
first, count = (int(x, 16) for x in o.first.split(':')) if o.first else (0, 0x100)
same = {int(x.split('=')[0], 16): int(x.split('=')[1], 16) for x in o.same.split(',') if x}
leave = {int(x, 16) for x in o.leave.split(',') if x}

names = []
for path in sorted(glob.glob(f'games/{o.game}/src/*')):
    found = re.search(r'm\.characters = \{(.*?)\};', open(path, encoding='utf-8').read(), re.S)
    if found:
        names = re.findall(r'"([^"]*)"', found.group(1))
per_list = 256
for path in sorted(glob.glob(f'games/{o.game}/src/*')):
    found = re.search(r'm\.perList = (\d+)', open(path, encoding='utf-8').read())
    per_list = int(found.group(1)) if found else per_list

seen = []  # by character: palette -> [pixels in all, most a frame, the animation that has them]
for character in range(len(names)):
    palettes = collections.defaultdict(lambda: [0, 0.0, -2])
    path = f'{o.folder}/v.{character}.log'
    if not os.path.exists(path):
        raise SystemExit(f'colour_parts.py: no {path}')
    for line in open(path, encoding='utf-8', errors='replace'):
        said = re.match(r'model: ([A-Z])(\d+) (\d+) \d+((?: [0-9A-F]+:\d+)+)$', line.rstrip())
        if not said:
            continue
        animation = (ord(said.group(1)) - ord('A')) * per_list + int(said.group(2))
        frames = max(int(said.group(3)) - 1, 1)
        for word in said.group(4).split():
            palette, pixels = word.split(':')
            p = palettes[same.get(int(palette, 16), int(palette, 16))]
            p[0] += int(pixels)
            if int(pixels) / frames > p[1]:
                p[1], p[2] = int(pixels) / frames, animation
    if not palettes:
        raise SystemExit(f'colour_parts.py: nothing seen of character {character}')
    seen.append(palettes)

mine = [{p: v for p, v in s.items() if first <= p < first + count and p not in leave and v[0] >= o.least} for s in seen]
having = collections.Counter(p for s in mine for p in s)
body = [max(s, key=lambda p: s[p][0]) for s in mine]
print('// SPDX-License-Identifier: GPL-3.0-only\n// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.')
print('// Made by tools/colour_parts.py from a run of the model viewer: ' + ("the palettes of a side's set" if o.first else "the board's palettes") +
      " each character's\n// animations have, the most seen first, and the animation that shows each best (runtime/colour_parts.h).")
print('#pragma once\n\n#include "../../../runtime/colour_parts.h"\n')
print(f'namespace neogecomp::{"g3countb" if o.game == "3countb" else o.game} {{\n\ninline const colours::Seen kColourParts = {{')
for n, s in enumerate(mine):
    kept = [p for p in sorted(s, key=lambda p: -s[p][0]) if o.first or p == body[n] or (having[p] <= o.shared and p not in body)]
    print('    {' + ', '.join(f'{{0x{p - first:02X}, {s[p][2]}}}' for p in kept[:24]) + '}, // ' + names[n])
print(f'}};\n\n}} // namespace neogecomp::{"g3countb" if o.game == "3countb" else o.game}')
