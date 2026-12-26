# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
# The everyday commands (docs/BUILDING.md). A game's program is built with its translated code when work/<id>/gen
# holds it (tools/translate68k.sh, tools/translatez80.sh: made from your own ROM set), and without it otherwise: then
# it runs the game in the board's interpreters, which is what CI builds, having no game.
#
#   make [GAME=<id>]   one game's program, build/<id>/<id> (kof97 unless named)
#   make games         every game's program
#   make launcher      the collection's launcher, build/collection/build/neogecomp-launcher
#   make audit         nothing from a game, no keys, no personal paths, the license lines (tools/audit.sh)
#   make check-common  the copy of recomp-common is as recomp-common gave it (tools/sync-common.sh --check)
#   make check-catalog every game has a catalog entry (games/<id>/game.toml) and it is right
#   make smoke         the programs built start, with no game and no window (tools/ci_smoke.sh)
#   make check         the four above, and check-dummy's judging on made-up frames (no game needed)
#   make check-dummy [GAME=<id>]  a fighting game's training dummy: what it records comes back the same, frame by frame
#                      (tools/check_dummy.py; without GAME every fighting game; ROMS: ../neogeo-roms unless given)
#   make collection    every game and the launcher together in build/collection (tools/collection.sh)
#   make app           the macOS app with every game (tools/make_app.sh --collection)
# These two stop unless every game has its translated code (tools/check_gen.sh names those that have none and the
# command that makes it); INTERPRETED=1 builds them anyway, marked "interpreted". To install Neogecomp, use the
# release zip or tools/release/macos.sh.
#   make android       the Android app with every game (build/release/Neogecomp-android.apk: tools/release/android.sh)
GAME_GIVEN := $(filter command line environment,$(origin GAME))
GAME ?= kof97
ROMS ?= ../neogeo-roms
BUILD_TYPE ?= Release
CMAKE_FLAGS ?=
# ccache, where there is one (NO_CCACHE=1: not): one cache for every tree of this repository, on this machine and on
# the fleet worker alike (~/.cache/neogecomp/ccache/dev; the releases' are beside it, one a system: tools/release/lib.sh),
# so a build after a change compiles only what the change touched, even in a new worktree. (cps2recomp's layout)
CCACHE_ARGS := $(if $(NO_CCACHE),,$(if $(shell command -v ccache 2>/dev/null),-DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER_LAUNCHER=ccache))
ifneq ($(CCACHE_ARGS),)
export CCACHE_DIR ?= $(HOME)/.cache/neogecomp/ccache/dev
export CCACHE_BASEDIR ?= $(CURDIR)
export CCACHE_MAXSIZE ?= 4G
else
CCACHE_ARGS := -UCMAKE_C_COMPILER_LAUNCHER -UCMAKE_CXX_COMPILER_LAUNCHER
endif
export CCACHE_ARGS
GAMES := $(notdir $(patsubst %/game.cfg,%,$(wildcard games/*/game.cfg)))

.PHONY: all game games launcher audit check-common check-catalog smoke check check-dummy check-dummy-self collection app android

all: game

game:
	cmake -S . -B build/$(GAME) -G Ninja -DGAME=$(GAME) -DCMAKE_BUILD_TYPE=$(BUILD_TYPE) $(CCACHE_ARGS) $(CMAKE_FLAGS)
	ninja -C build/$(GAME) game

games:
	cmake -S . -B build/games -G Ninja -DGAME=$(GAME) -DGAMES="$(GAMES)" -DGAMES_OUT=$(CURDIR)/build -DCMAKE_BUILD_TYPE=$(BUILD_TYPE) $(CCACHE_ARGS) $(CMAKE_FLAGS)
	ninja -C build/games $(GAMES)

launcher:
	cmake -S . -B build/collection/build -G Ninja -DGAME=$(GAME) -DCOLLECTION=ON -DCMAKE_BUILD_TYPE=$(BUILD_TYPE) $(CCACHE_ARGS) $(CMAKE_FLAGS)
	ninja -C build/collection/build launcher

audit:
	@tools/audit.sh

check-common:
	@tools/sync-common.sh --check

check-catalog:
	@python3 recomp-common/launcher/catalog/check_manifest.py --require .

smoke:
	@tools/ci_smoke.sh

check: audit check-common check-catalog smoke check-dummy-self

check-dummy:
	@tools/check_dummy.py --roms $(ROMS) $(if $(GAME_GIVEN),$(GAME))

check-dummy-self:
	@tools/check_dummy.py --self-test

collection:
	tools/collection.sh

app: collection
	tools/make_app.sh --collection

android:
	tools/release/android.sh
