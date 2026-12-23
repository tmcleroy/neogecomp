# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Tommy McLeroy. Part of neogeocomp.
#
# HarmonyOS app: SDL3 and neogeocomp's game, as libSDL3.so and libmain.so (SDL loads libmain.so and calls its
# SDL_main when the XComponent's surface is made: SDL/docs/README-harmonyos.md).
cmake_minimum_required(VERSION 3.16)
project(neogeocomp_ohos C CXX)

# (DevEco's debug build mode otherwise makes this a Debug native build: the 68000 interpreter and the SDL/GLES code are
# several times slower on a phone. The game is a release build even in the debug HAP.)
set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)

if(DEFINED PACKAGE_FIND_FILE)
    include(${PACKAGE_FIND_FILE})
endif()

# (SDL 3.5's source. Default: a checkout beside the neogeocomp repo, ../SDL. Override with -DNEOGECOMP_SDL_ROOT=...)
set(NEOGECOMP_SDL_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../../../../../SDL" CACHE PATH "SDL3 source checkout (default: ../SDL beside the neogeocomp repository)")
add_subdirectory("${NEOGECOMP_SDL_ROOT}" SDL)

# (every game's facts are built in: Metal Slug is the default, the launcher chooses another at run time; no translated
# code, so the board's interpreters run the game)
set(GAME mslug CACHE STRING "" FORCE)
set(NEOGECOMP_GAME_ONLY ON CACHE BOOL "" FORCE)
set(NEOGECOMP_MULTI_GAME ON CACHE BOOL "" FORCE)
# (libarchive's rar reader does not configure under the HarmonyOS NDK: zip and 7z sets only)
set(RECOMP_ARCHIVE_RAR OFF CACHE BOOL "" FORCE)
set(NEOGECOMP_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../../../.." CACHE PATH "" FORCE)
add_subdirectory("${NEOGECOMP_ROOT}" neogeocomp)
