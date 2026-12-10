#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
#
# The neogecomp icon, written as icon.svg: the four buttons of the Neo Geo's controls (A red, B yellow, C green,
# D blue), short round buttons standing in the arc the pad has them in, seen from above at an angle, flat colours
# (no shine) with a dark outline round each. The hardware's shapes and colours only, drawn from scratch: no letters,
# no maker's logo.
#
#   python3 assets/icon/icon.py && <recomp-common>/tools/make_icons.sh assets/icon/icon.svg assets/icon
#
# The tile and the light follow recomp-common's docs/ICONS.md; the floor is its isometric 2:1 (a circle on it is an
# ellipse half as tall as wide). The SVG has only plain shapes (no transform=), as make_icons.sh's renderer needs; the
# tile, the only shape with rx="224", is what make_icons.sh leaves out of icon_png.h.
import os

TILE, OUTLINE = '#0d1016', '#05070a'
# (each button: its top, its side, the side's far half in shade)
COLOURS = {'A': ('#e3343c', '#a8232a', '#86191f'), 'B': ('#f5c923', '#c09713', '#9a780c'),
           'C': ('#74c24e', '#4f9234', '#3c7326'), 'D': ('#2f9fdc', '#1f74a8', '#185c86')}
# (where each stands on the floor, in button widths: as on the pad, C and D at the back, A and B at the front)
PLACES = {'C': (0.10, 0.0), 'D': (1.12, 0.08), 'A': (0.0, 1.06), 'B': (1.0, 1.18)}
R, H, FLAT = 0.52, 0.42, 0.5   # (a button's radius and height, in button widths; the floor's squash)
OUTLINE_W = 10                 # (pixels)
FILL = 0.86                    # (of the tile, across or down, whichever is more)


def floor(u, v):
    return (u - v, (u + v) * 0.5)


spots = {k: floor(u, v) for k, (u, v) in PLACES.items()}
left = min(x for x, _ in spots.values()) - R
right = max(x for x, _ in spots.values()) + R
top = min(y for _, y in spots.values()) - R * FLAT
bottom = max(y for _, y in spots.values()) + R * FLAT + H
scale = FILL * 1024 / max(right - left, bottom - top)
ox, oy = 512 - scale * (left + right) / 2, 512 - scale * (top + bottom) / 2

out = ['<svg xmlns="http://www.w3.org/2000/svg" width="1024" height="1024" viewBox="0 0 1024 1024">',
       '<!-- Made by icon.py: edit that, not this. -->',
       '<rect width="1024" height="1024" rx="224" fill="%s"/>' % TILE]
for k in sorted(spots, key=lambda k: spots[k][1]):  # (the back ones first)
    lit, side, shade = COLOURS[k]
    cx, cy = ox + scale * spots[k][0], oy + scale * spots[k][1]
    r, ry, h, o = scale * R, scale * R * FLAT, scale * H, OUTLINE_W
    # The outline: the button's whole shape, a little larger, behind it
    out.append('<rect x="%.1f" y="%.1f" width="%.1f" height="%.1f" fill="%s"/>' % (cx - r - o, cy, 2 * (r + o), h, OUTLINE))
    out.append('<ellipse cx="%.1f" cy="%.1f" rx="%.1f" ry="%.1f" fill="%s"/>' % (cx, cy + h, r + o, ry + o, OUTLINE))
    out.append('<ellipse cx="%.1f" cy="%.1f" rx="%.1f" ry="%.1f" fill="%s"/>' % (cx, cy, r + o, ry + o, OUTLINE))
    # Its side, then its top
    out.append('<rect x="%.1f" y="%.1f" width="%.1f" height="%.1f" fill="%s"/>' % (cx - r, cy, 2 * r, h, side))
    out.append('<ellipse cx="%.1f" cy="%.1f" rx="%.1f" ry="%.1f" fill="%s"/>' % (cx, cy + h, r, ry, side))
    out.append('<ellipse cx="%.1f" cy="%.1f" rx="%.1f" ry="%.1f" fill="%s"/>' % (cx, cy, r, ry, lit))
out.append('</svg>')

with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'icon.svg'), 'w') as f:
    f.write('\n'.join(out) + '\n')
