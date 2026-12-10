#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
#
# The hit boxes against the fighters' own sprites at every zoom. Reads a box log (neogecomp-headless --box-log: after
# each frame the boxes the overlay draws on the picture shown then, the boxes of the frame as at full size, work RAM,
# VRAM, and the sprite each pixel of the picture is from) and puts the overlay's zoom against the game's own:
#   - the overlay's: each frame's boxes as drawn against the same boxes at full size (the frame before's: the picture
#     shown is that frame's, Hw::kPictureLag) give the scale and offset it drew them with, across and down;
#   - the game's: each fighter's shadow, a row of short sprites side by side, numbered one after another, that the game
#     draws under the fighter from its own place, as it draws its body: at full size it is where the fighter's place is
#     (its left a set distance from the fighter's x on the screen, its top a set height above the ground's line, the
#     camera's rise added), so zoomed, it shows where the game put that place.
# Each zoomed frame, the fighter's place at full size is put through the overlay's scale and offset and measured against
# where the shadow shows it, in pixels on the picture: more than 2 off (the box's rounding to a pixel and the shadow's
# sprites' own), and the check fails. A box zoomed about the wrong point, at the wrong scale or a frame late is many
# pixels off as the zoom changes.
#   tools/check_zoom_boxes.py GAME LOG [--verbose]
# GAME: one of the games in GAMES below (where its fighters and its camera are, and its zoom), as their facts in
# games/<id>/src/game.cpp have them.
import struct
import sys
from collections import defaultdict

W, H = 320, 224
LIMIT = 2.0
# What the check reads of each game, as its facts in games/<id>/src/game.cpp have them: a fighter's x in the stage and
# the camera's (the fighter's place across on the screen at full size: the one less the other), whether the fighter
# stands on the ground free to act (its shadow then where standing puts it), the camera's rise, and the zoom as a byte
# (FF: full size; less, zoomed out: the frames are grouped by it)
FREE_WW7 = {0x00, 0x02, 0x03, 0x05, 0x06, 0x07, 0x09, 0x0A, 0x0D, 0x0E, 0x11, 0x12, 0x14, 0x16, 0x17, 0x19, 0x1A, 0x1C,
            0x1D, 0x2B, 0x2C, 0x2D, 0x2E}
GAMES = {
    # (the fighters' blocks: a long each at 10E344; in one, +80 x, +88 height, +152 1 while free; the camera's x and rise
    # at 10E572 and 10E576; the zoom at 10E57A)
    'lastbld2': dict(
        x=lambda m, p: word(m, long(m, 0x10E344 + 4 * p) + 0x80),
        camera=lambda m: word(m, 0x10E572),
        standing=lambda m, p: word(m, long(m, 0x10E344 + 4 * p) + 0x88) == 0 and m[(long(m, 0x10E344 + 4 * p) + 0x152) & 0xFFFF] == 1,
        rise=lambda m: word(m, 0x10E576),
        # (its shadow: one chain of sprites, whose first goes blank as it shrinks: the row's place is the chain's)
        shadow_head=True,
        zoom=lambda m: m[0xE57A]),
    # (the fighters' blocks at 100100, 0x140 apart: +04 x and +08 height (longs, 1/256 pixels), +1A what it is doing; the
    # screen's left and right edges in the stage at 106C68 and 106C6A, 320 apart at full size; no camera rise)
    'wakuwak7': dict(
        x=lambda m, p: long(m, 0x100104 + 0x140 * p) >> 8,
        camera=lambda m: word(m, 0x106C68),
        standing=lambda m, p: long(m, 0x100108 + 0x140 * p) == 0 and word(m, 0x10011A + 0x140 * p) & 0xFFFF in FREE_WW7,
        rise=lambda m: 0,
        # (its shadow: zoomed, at times a wider picture with a blank sprite first: the row's place is its first drawn
        # sprite's)
        shadow_head=False,
        zoom=lambda m: min(0xFF, 320 * 256 // max(320, word(m, 0x106C6A) - word(m, 0x106C68)) - 1)),
    # (the fighters' blocks: a long each at 100A46; in one, +4E x, +50 y (E0 on the ground), +FF the state's flags (20:
    # free); the camera's middle across at 106906 and its height at 106908 (120 on the ground); the zoom out at 10690C
    # (over 16: 0 full size, 50 at most))
    'samsho2': dict(
        x=lambda m, p: word(m, long(m, 0x100A46 + 4 * p) + 0x4E),
        camera=lambda m: word(m, 0x106906),
        standing=lambda m, p: word(m, long(m, 0x100A46 + 4 * p) + 0x50) == 0xE0 and m[(long(m, 0x100A46 + 4 * p) + 0xFF) & 0xFFFF] & 0x20 != 0,
        rise=lambda m: 0x120 - word(m, 0x106908),
        shadow_head=True,
        zoom=lambda m: 0xFF - ((word(m, 0x10690C) >> 4) & 0xFF)),
}


def records(path):
    with open(path, 'rb') as f:
        while True:
            head = f.read(16)
            if len(head) < 16:
                return
            magic, frame, shown, full = struct.unpack('<4I', head)
            if magic != 0x46584F42:
                raise SystemExit('%s: not a box log' % path)

            def boxes(n):
                out = []
                for _ in range(n):
                    x0, y0, x1, y1 = struct.unpack('<4f', f.read(16))
                    kind, owner = f.read(4)[:2]
                    out.append((x0, y0, x1, y1, kind, owner))
                return out
            shown_boxes = boxes(shown)
            full_boxes = boxes(full)
            ram = f.read(0x10000)
            vram = f.read(0x20000)
            owners = struct.unpack('<%dH' % (W * H), f.read(W * H * 2))
            yield frame, shown_boxes, full_boxes, ram, vram, owners


def word(ram, address):
    v = ram[address & 0xFFFF] << 8 | ram[(address + 1) & 0xFFFF]
    return v - 0x10000 if v & 0x8000 else v


def long(ram, address):
    return (word(ram, address) & 0xFFFF) << 16 | (word(ram, address + 2) & 0xFFFF)


def sprite_place(vrams, n, pixels, head_left):
    """Where a sprite is on the picture, its left and top, as SCB2 to SCB4 have them, or (`head_left`) its chain's
    first's: from the VRAM that drew the picture, the frame before's or this frame's, whichever puts the sprite where its
    pixels are (`pixels`: their left and top)."""
    def scb(vram, block, k):
        at = 2 * (block + k)
        return vram[at] | vram[at + 1] << 8
    for vram in vrams:
        head = n
        while head > 0 and scb(vram, 0x8200, head) & 0x40:
            head -= 1
        scb3 = scb(vram, 0x8200, head)
        if not scb3 & 0x3F:
            continue
        first = scb(vram, 0x8400, head) >> 7
        left = first + sum(((scb(vram, 0x8000, k) >> 8) & 0xF) + 1 for k in range(head, n))
        top = ((0x200 - (scb3 >> 7)) - 16 + 256) % 512 - 256
        # (the sprite's own width, as its shrink makes it: a sprite drawn where the other VRAM has the one beside it is
        # not taken for it)
        wide = ((scb(vram, 0x8000, n) >> 8) & 0xF) + 1
        if left % 512 <= pixels[0] % 512 < left % 512 + wide and top <= pixels[1] < top + 64:
            return ((first if head_left else left) + 64) % 512 - 64, top
    return None


def shadows(owners, vrams, head_left=True):
    """Rows of short sprites side by side, numbered one after another: (left, top) of each."""
    ext = {}
    for i, n in enumerate(owners):
        if n:
            x, y = i % W, i // W
            e = ext.get(n)
            if e:
                e[0], e[1], e[2], e[3] = min(e[0], x), max(e[1], x), min(e[2], y), max(e[3], y)
            else:
                ext[n] = [x, x, y, y]
    out, run = [], []
    for n in sorted(ext) + [None]:
        e = ext.get(n)
        short = e is not None and e[3] - e[2] < 24
        if run and short and n == run[-1] + 1 and abs(e[0] - ext[run[-1]][1] - 1) <= 1 and abs(e[3] - ext[run[-1]][3]) <= 8:
            run.append(n)
            continue
        if len(run) >= 3:
            es = [ext[k] for k in run]
            x0, x1 = min(e[0] for e in es), max(e[1] for e in es) + 1
            tall = max(e[3] for e in es) + 1 - min(e[2] for e in es)
            place = sprite_place(vrams, run[0], (ext[run[0]][0], min(e[2] for e in es)), head_left)
            if 28 <= x1 - x0 <= 160 and tall <= 24 and x0 > 0 and x1 < W and place is not None:
                out.append(place)
        run = [n] if short else []
    return out


def fit(pairs):
    """The scale and offset that take the full size's values to those drawn (least squares; exact for the overlay's)."""
    n = len(pairs)
    sx = sum(a for a, _ in pairs)
    sy = sum(b for _, b in pairs)
    sxx = sum(a * a for a, _ in pairs)
    sxy = sum(a * b for a, b in pairs)
    d = n * sxx - sx * sx
    if n < 2 or abs(d) < 1e-6:
        return 1.0, (sy - sx) / n if n else 0.0
    scale = (n * sxy - sx * sy) / d
    return scale, (sy - scale * sx) / n


def main():
    args = [a for a in sys.argv[1:] if a != '--verbose']
    verbose = '--verbose' in sys.argv
    if len(args) != 2 or args[0] not in GAMES:
        raise SystemExit('usage: tools/check_zoom_boxes.py GAME LOG [--verbose]   (GAME: %s)' % ', '.join(GAMES))
    g = GAMES[args[0]]
    seen = []  # (frame, player, zoom, overlay's (scale, offset) across and down, the place at full size, the shadow's)
    last = None
    places = defaultdict(list)  # (each fighter's place, frame by frame: still, or moving)
    for frame, shown, full, ram, vram, owners in records(args[1]):
        was, last = last, (full, ram, vram)
        if was is None or not shown:
            continue
        full_was, ram_was, vram_was = was
        if len(full_was) != len(shown) or any(a[4] != b[4] or a[5] != b[5] for a, b in zip(full_was, shown)):
            continue  # (not the same boxes: a frame not kept)
        across = fit([(a[k], b[k]) for a, b in zip(full_was, shown) for k in (0, 2)])
        down = fit([(a[k], b[k]) for a, b in zip(full_was, shown) for k in (1, 3)])
        zoom = g['zoom'](ram_was)
        camera_y = g['rise'](ram_was)
        rows = shadows(owners, (vram_was, vram), g['shadow_head'])
        x = [g['x'](ram_was, p) for p in (0, 1)]
        for p in (0, 1):
            places[p].append(x[p])
            # (a fighter standing still on the ground, the other well away: its own shadow under it, and none other)
            if not g['standing'](ram_was, p) or places[p][-3:] != [x[p]] * 3 or abs(x[0] - x[1]) < 120:
                continue
            place = x[p] - g['camera'](ram_was)
            # (where the game has its shadow at full size, and at the most zoom (half again of what a zoom moves it by))
            near = [r for r in rows if abs(r[0] - place) < 120 and camera_y + 170 <= r[1] <= camera_y + 215]
            if len(near) == 1:
                seen.append((frame, p, zoom, across, down, place, camera_y, near[0]))
    # (at full size: the shadow's left against the fighter's place, and its top against the ground's line)
    full = defaultdict(lambda: ([], []))
    for frame, p, zoom, across, down, place, camera_y, (left, top) in seen:
        if zoom == 0xFF:
            full[p][0].append(left - place)
            full[p][1].append(top - camera_y)
    if len(full) < 2 or min(len(v[0]) for v in full.values()) < 10:
        print('FAIL: too few frames at full size with a fighter standing over its shadow: nothing measured')
        return 1

    def most_often(values):
        return max(set(values), key=values.count)
    base = {p: (most_often(full[p][0]), most_often(full[p][1])) for p in full}
    print('full size: player 1\'s shadow\'s left %+.1f across from its place, its top %d down (the camera\'s rise added); '
          'player 2\'s %+.1f, %d' % (base[0][0], base[0][1], base[1][0], base[1][1]))
    groups = defaultdict(list)
    for frame, p, zoom, across, down, place, camera_y, (left, top) in seen:
        if zoom == 0xFF:
            continue
        # (the place at full size, through the overlay's zoom; the shadow's top as full size has it, likewise)
        want_x = across[1] + across[0] * (place + base[p][0])
        want_y = down[1] + down[0] * (base[p][1] + camera_y)
        groups[zoom & 0xF8].append((abs(left - want_x), abs(top - want_y), frame, p, zoom, left - want_x, top - want_y))
    if not groups:
        print('FAIL: no zoomed frames with a fighter standing over its shadow: nothing measured')
        return 1
    print('zoom  frames  across (most, mean)  down (most, mean)   (pixels on the picture)')
    worst = 0.0
    for z in sorted(groups, reverse=True):
        v = groups[z]
        ax, ay = max(e[0] for e in v), max(e[1] for e in v)
        worst = max(worst, ax, ay)
        print('  %02X+ %5d    %5.1f  %5.1f          %5.1f  %5.1f      %s' % (
            z, len(v), ax, sum(e[0] for e in v) / len(v), ay, sum(e[1] for e in v) / len(v),
            'ok' if max(ax, ay) <= LIMIT else 'FAIL'))
        if verbose:
            for e in v:
                if max(e[0], e[1]) > LIMIT / 2:
                    print('        frame %d player %d zoom %02X: across %+.1f, down %+.1f' % (e[2], e[3] + 1, e[4], e[5], e[6]))
    count = sum(len(v) for v in groups.values())
    if worst > LIMIT:
        print('FAIL: the boxes are off their fighters as the picture zooms (%.1f pixels at the most, %d frames)' % (worst, count))
        return 1
    print('ok: %d zoomed frames, the boxes within %.1f pixels of where the game draws their fighters' % (count, worst))
    return 0


if __name__ == '__main__':
    sys.exit(main())
