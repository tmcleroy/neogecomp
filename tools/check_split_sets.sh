#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
# MAME's split and merged sets, made from the player's own (non-merged) sets and checked as the launcher checks a
# set (tests/romset_test.cpp): for each game with a parent (game.cfg's rom_parent), its split zip with the parent's
# beside it, chosen and in a folder; the split zip alone, which must say what it needs; and the merged parent zip.
# The parent is the player's own set where they have it (its files the clone shares are left out of the clone's),
# made up from the clone's own files where they don't (all but the program's then go in it). The same again with the
# sets kept as .7z (the clone's, the parent's, both, or one of each kind), where 7zz (7-Zip) is installed.
#   tools/check_split_sets.sh [ROM_FOLDER]   (default ../neogeo-roms). Run from the repository's top.
set -eu
cd "$(dirname "$0")/.."
ROMS="${1:-../neogeo-roms}"
B=build/romtest
cmake -S . -B "$B" -G Ninja -DCMAKE_BUILD_TYPE=Release >/dev/null
ninja -C "$B" romset-test >/dev/null
OUT="$B/split"
rm -rf "$OUT" && mkdir -p "$OUT"
tested=0
# (a zip's files as a 7z: its folder unpacked and packed again, solid or not; $3: 7zz's own options)
to7z() { # zip, 7z, [options]
    x=$(mktemp -d "$OUT/x.XXXXXX")
    out="$(cd "$(dirname "$2")" && pwd)/$(basename "$2")"
    if 7zz x -bso0 -bsp0 -o"$x" "$1" && (cd "$x" && 7zz a -bso0 -bsp0 ${3:-} "$out" . >/dev/null); then rm -rf "$x"; else rm -rf "$x"; return 1; fi
}
HAVE7=0
command -v 7zz >/dev/null 2>&1 && HAVE7=1
[ "$HAVE7" = 1 ] || echo "7zz not installed: the .7z cases are skipped"
tested7=0
for cfg in games/*/game.cfg; do
    parents=$(sed -n 's/^rom_parent = //p' "$cfg")
    [ -n "$parents" ] || continue
    set_name=$(sed -n 's/^rom_set = //p' "$cfg")
    full="$ROMS/$set_name.zip"
    [ -f "$full" ] || { echo "$set_name: no $full, not checked"; continue; }
    parent=${parents%% *}
    d="$OUT/$set_name"
    mkdir -p "$d/split" "$d/alone" "$d/merged"
    python3 -I - "$cfg" "$full" "$ROMS/$parent.zip" "$d" "$set_name" "$parent" <<'EOF'
import os, sys, zipfile
cfg, full, real_parent, d, name, parent = sys.argv[1:]
program = set()
for line in open(cfg):
    if line.startswith("program = "):
        for one in line.split("=", 1)[1].split():
            program.add(int(one.split("@")[0].split(":")[1], 16))
child = zipfile.ZipFile(full)
if os.path.exists(real_parent):
    theirs = zipfile.ZipFile(real_parent)
    shared = {i.CRC for i in theirs.infolist()}
    parent_files = [(theirs, i) for i in theirs.infolist()]
else:
    shared = {i.CRC for i in child.infolist() if i.CRC not in program}
    parent_files = [(child, i) for i in child.infolist() if i.CRC in shared]
own = [i for i in child.infolist() if i.CRC not in shared]
assert own and parent_files, "nothing to split"
def write(path, files):
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as z:
        for source, info in files:
            z.writestr(info.filename, source.read(info))
write(f"{d}/split/{name}.zip", [(child, i) for i in own])
write(f"{d}/split/{parent}.zip", parent_files)
os.link(f"{d}/split/{name}.zip", f"{d}/alone/{name}.zip")
# (a merged set: the clone's own files in a folder named for it inside the parent's zip, as MAME's merged sets have)
with zipfile.ZipFile(f"{d}/merged/{parent}.zip", "w", zipfile.ZIP_DEFLATED) as z:
    for source, info in parent_files:
        z.writestr(info.filename, source.read(info))
    for info in own:
        z.writestr(f"{name}/{info.filename}", child.read(info))
print(f"{name}: {len(own)} own files, {len(parent_files)} in {parent}.zip")
EOF
    t="$B/romset-test"
    "$t" "$cfg" "$d/split/$set_name.zip" >/dev/null || { echo "$set_name: the split zip, chosen, is not usable: $("$t" "$cfg" "$d/split/$set_name.zip")"; exit 1; }
    "$t" "$cfg" "$d/split" >/dev/null || { echo "$set_name: a folder of the split zips is not usable"; exit 1; }
    if message=$("$t" "$cfg" "$d/alone/$set_name.zip"); then
        echo "$set_name: the split zip with no parent beside it was taken as usable"; exit 1
    fi
    echo "$message" | grep -q "split set also needs $parent.zip" || { echo "$set_name: the message does not name the parent: $message"; exit 1; }
    "$t" "$cfg" "$d/merged/$parent.zip" >/dev/null || { echo "$set_name: the merged zip, chosen, is not usable"; exit 1; }
    "$t" "$cfg" "$d/merged" >/dev/null || { echo "$set_name: a folder holding the merged zip is not usable"; exit 1; }
    "$t" "$cfg" "$full" >/dev/null || { echo "$set_name: the full set is not usable"; exit 1; }
    tested=$((tested + 1))
    [ "$HAVE7" = 1 ] || continue
    # the .7z cases: both as .7z; the clone's .7z with the parent's .zip; the merged parent as .7z; the whole set as .7z
    # (solid, and not solid)
    mkdir -p "$d/s7" "$d/mixed" "$d/m7" "$d/full7" "$d/full7ns"
    to7z "$d/split/$set_name.zip" "$d/s7/$set_name.7z" || { echo "$set_name: 7zz failed"; exit 1; }
    to7z "$d/split/$parent.zip" "$d/s7/$parent.7z" || { echo "$set_name: 7zz failed"; exit 1; }
    cp "$d/s7/$set_name.7z" "$d/mixed/" && cp "$d/split/$parent.zip" "$d/mixed/"
    to7z "$d/merged/$parent.zip" "$d/m7/$parent.7z" || { echo "$set_name: 7zz failed"; exit 1; }
    to7z "$full" "$d/full7/$set_name.7z" "-mx=3" || { echo "$set_name: 7zz failed"; exit 1; }
    to7z "$full" "$d/full7ns/$set_name.7z" "-mx=3 -ms=off" || { echo "$set_name: 7zz failed"; exit 1; }
    "$t" "$cfg" "$d/s7/$set_name.7z" >/dev/null || { echo "$set_name: the split 7z with the parent's 7z, chosen, is not usable: $("$t" "$cfg" "$d/s7/$set_name.7z")"; exit 1; }
    "$t" "$cfg" "$d/s7" >/dev/null || { echo "$set_name: a folder of the split 7zs is not usable"; exit 1; }
    "$t" "$cfg" "$d/mixed/$set_name.7z" >/dev/null || { echo "$set_name: the split 7z with the parent's zip is not usable"; exit 1; }
    "$t" "$cfg" "$d/mixed" >/dev/null || { echo "$set_name: a folder of a split 7z and its parent's zip is not usable"; exit 1; }
    rm "$d/s7/$parent.7z"
    if message=$("$t" "$cfg" "$d/s7/$set_name.7z"); then
        echo "$set_name: the split 7z with no parent beside it was taken as usable"; exit 1
    fi
    echo "$message" | grep -q "split set also needs $parent.zip or .7z" || { echo "$set_name: the message does not name the parent: $message"; exit 1; }
    "$t" "$cfg" "$d/m7/$parent.7z" >/dev/null || { echo "$set_name: the merged 7z, chosen, is not usable"; exit 1; }
    "$t" "$cfg" "$d/m7" >/dev/null || { echo "$set_name: a folder holding the merged 7z is not usable"; exit 1; }
    "$t" "$cfg" "$d/full7/$set_name.7z" >/dev/null || { echo "$set_name: the full set as a 7z is not usable"; exit 1; }
    "$t" "$cfg" "$d/full7ns/$set_name.7z" >/dev/null || { echo "$set_name: the full set as a non-solid 7z is not usable"; exit 1; }
    tested7=$((tested7 + 1))
done
[ "$tested" -gt 0 ] || { echo "no game with a parent had its set in $ROMS"; exit 1; }
[ "$HAVE7" = 0 ] || echo "ok: $tested7 games' sets as .7z (split with its parent, one of each kind, merged, whole solid and not) are usable"
echo "ok: $tested games' split and merged sets are usable; a split set alone names its parent"
