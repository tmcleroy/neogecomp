# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
cmake_minimum_required(VERSION 3.20)
project(neogecomp CXX)
# (Windows: the programs' icon, a resource script, recomp_icon below)
if(WIN32)
  enable_language(RC)
endif()
# The icon in a Windows program (assets/icon/icon.ico: recomp-common tools/make_icons.sh), Explorer's and the task bar's
function(recomp_icon target)
  if(WIN32)
    set(rc "${CMAKE_BINARY_DIR}/icon.rc")
    if(NOT EXISTS "${rc}")
      file(WRITE "${rc}" "1 ICON \"${CMAKE_SOURCE_DIR}/assets/icon/icon.ico\"\n")
    endif()
    target_sources(${target} PRIVATE "${rc}")
    set_property(SOURCE "${rc}" APPEND PROPERTY OBJECT_DEPENDS "${CMAKE_SOURCE_DIR}/assets/icon/icon.ico")
  endif()
endfunction()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()
add_compile_options(-Wall -Wextra -Wno-unused-parameter)
# (Android: every library goes into a game's shared library, lib<id>.so; its calls of its own functions are not
# interposed: below, where the game is made)
if(ANDROID)
  set(CMAKE_POSITION_INDEPENDENT_CODE ON)
  add_compile_options(-fno-semantic-interposition)
endif()

find_package(ZLIB REQUIRED)
# (the ROM sets' .zip and .7z: recomp-common/archive.h)
include(recomp-common/archive.cmake)

add_library(neogecomp_machine STATIC
  runtime/romset.cpp
  # The Neo Geo: a 68000, its video, and the sound side (a Z80 and ymfm's YM2610)
  machine/m68k.cpp
  machine/neogeo.cpp
  machine/neogeo_cart.cpp
  machine/neogeo_video.cpp
  machine/neogeo_sound.cpp
  machine/z80.cpp
  third_party/ymfm_opn.cpp
  third_party/ymfm_ssg.cpp
  third_party/ymfm_adpcm.cpp
  runtime/recomp68k.cpp
  runtime/recomp_z80.cpp
)
set_source_files_properties(third_party/ymfm_opn.cpp third_party/ymfm_ssg.cpp third_party/ymfm_adpcm.cpp
                            PROPERTIES COMPILE_OPTIONS "-w")
option(CHECK68K "translated 68000 code run a block at a time against the interpreter (--cpu check)" OFF)
if(CHECK68K)
  add_compile_definitions(NEOGECOMP_CHECK68K)
endif()
target_include_directories(neogecomp_machine PUBLIC machine)
target_link_libraries(neogecomp_machine PUBLIC ZLIB::ZLIB recomp_archive)

# The game's game.cfg, built into the programs; and every game's (the collection's launcher)
set(GAME kof97 CACHE STRING "the game whose translations are linked in")
file(READ ${CMAKE_SOURCE_DIR}/games/${GAME}/game.cfg GAME_CFG_TEXT)
set(M68K_BOARD ON)
add_compile_definitions(NEOGECOMP_68K)

# The game's translations (work/<game>/gen, made by tools/translate68k.sh and tools/translatez80.sh from the player's
# files; never committed). The other hardware's has none. (WORK_DIR: another folder of them; one with none, for the
# collection's launcher and for builds with no translated code: tools/release/lib.sh)
set(WORK_DIR ${CMAKE_SOURCE_DIR}/work CACHE PATH "the folder of each game's translations (<game>/gen)")
file(GLOB GEN_SOURCES CONFIGURE_DEPENDS ${WORK_DIR}/${GAME}/gen/*.cpp)
file(GLOB Z80_TABLE CONFIGURE_DEPENDS ${WORK_DIR}/${GAME}/gen/z80_table.cpp)
# (the BIOS's code translated: bios_*.cpp beside the cartridge's; the Z80's sound programs: z80_*.cpp, tools/translatez80.sh)
file(GLOB BIOS_TABLE CONFIGURE_DEPENDS ${WORK_DIR}/${GAME}/gen/bios_table.cpp)
file(GLOB CART_TABLE CONFIGURE_DEPENDS ${WORK_DIR}/${GAME}/gen/native_table.cpp)
if(GEN_SOURCES AND NOT Z80_TABLE)
  list(APPEND GEN_SOURCES runtime/no_z80_blocks.cpp)
endif()
if(GEN_SOURCES AND NOT BIOS_TABLE)
  list(APPEND GEN_SOURCES runtime/no_bios68k.cpp)
endif()
if(GEN_SOURCES AND NOT CART_TABLE)
  list(APPEND GEN_SOURCES runtime/no_blocks68k.cpp)
endif()
if(GEN_SOURCES)
  add_library(neogecomp_gen STATIC ${GEN_SOURCES})
  target_include_directories(neogecomp_gen PRIVATE machine runtime)
  target_compile_options(neogecomp_gen PRIVATE -O2 -Wno-unused-variable -Wno-unused-label -Wno-unused-but-set-variable)
else()
  add_library(neogecomp_gen STATIC runtime/no_blocks68k.cpp runtime/no_bios68k.cpp runtime/no_z80_blocks.cpp)
endif()
# (the board's runtime needs the translations' tables (kZ80Code and the rest) and the translations call the board:
# each needs the other, so CMake links them again after each other. GNU ld, unlike Apple's, takes a symbol only from
# a library that comes after the one asking for it.)
target_link_libraries(neogecomp_machine PUBLIC neogecomp_gen)
target_link_libraries(neogecomp_gen PUBLIC neogecomp_machine)

file(CONFIGURE OUTPUT ${CMAKE_BINARY_DIR}/generated/game_cfg.inc CONTENT "R\"cfg(${GAME_CFG_TEXT})cfg\"\n" @ONLY)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/games/${GAME}/game.cfg)
file(GLOB ALL_GAME_CFGS CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/games/*/game.cfg)
set(ALL_GAMES_INC "")
foreach(cfg ${ALL_GAME_CFGS})
  get_filename_component(dir ${cfg} DIRECTORY)
  get_filename_component(id ${dir} NAME)
  file(READ ${cfg} text)
  string(APPEND ALL_GAMES_INC "{\"${id}\", R\"cfg(${text})cfg\"},\n")
endforeach()
file(CONFIGURE OUTPUT ${CMAKE_BINARY_DIR}/generated/all_games.inc CONTENT "${ALL_GAMES_INC}" @ONLY)
add_library(neogecomp_game_config STATIC runtime/game_config.cpp)
target_include_directories(neogecomp_game_config PRIVATE ${CMAKE_BINARY_DIR}/generated)

add_executable(neogecomp-headless port/headless.cpp)
target_link_libraries(neogecomp-headless neogecomp_machine neogecomp_gen neogecomp_game_config neogecomp_game)

# The 68000 interpreter's self-test (tests/m68k_test.cpp: spelunkomp issue #198's cases): built only when asked for
add_executable(m68k-test EXCLUDE_FROM_ALL tests/m68k_test.cpp machine/m68k.cpp runtime/no_blocks68k.cpp)
# Run-ahead's Auto on made-up frame times (tests/auto_ahead_test.cpp, port/auto_ahead.h): built only when asked for
add_executable(auto-ahead-test EXCLUDE_FROM_ALL tests/auto_ahead_test.cpp)
# Early frame's chord and pacing rules (tests/early_frame_test.cpp, port/early_frame.h): built only when asked for
add_executable(early-frame-test EXCLUDE_FROM_ALL tests/early_frame_test.cpp)
# A set checked as the launcher checks it (tests/romset_test.cpp; tools/check_split_sets.sh runs it): built only when
# asked for
add_executable(romset-test EXCLUDE_FROM_ALL tests/romset_test.cpp)
target_link_libraries(romset-test neogecomp_machine neogecomp_gen neogecomp_game_config)

# The game's own sources (its features and what they do)
file(GLOB GAME_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/games/${GAME}/src/*.cpp)
# (runtime/fight.cpp: fighting games; runtime/beat.cpp: beat-'em-ups; runtime/shmup.cpp: shoot-'em-ups; runtime/runngun.cpp: run-and-guns; runtime/sports.cpp: arcade sports)
add_library(neogecomp_game STATIC ${GAME_SOURCES} runtime/features.cpp runtime/board_settings.cpp runtime/fight.cpp
    runtime/beat.cpp runtime/shmup.cpp runtime/runngun.cpp runtime/sports.cpp
            recomp-common/settings.cpp recomp-common/menu.cpp)
target_link_libraries(neogecomp_game PUBLIC neogecomp_machine neogecomp_game_config) # (runtime/board_settings.cpp: game.cfg)
# The Run-ahead row's settings kept by name (tests/run_ahead_settings_test.cpp): built only when asked for
add_executable(run-ahead-settings-test EXCLUDE_FROM_ALL tests/run_ahead_settings_test.cpp)
target_link_libraries(run-ahead-settings-test neogecomp_game neogecomp_machine neogecomp_gen neogecomp_game_config)
target_link_libraries(neogecomp_game_config PUBLIC neogecomp_machine)

# The game program and the launcher need SDL3; without it only the board, the headless runner and the checks are built
find_package(SDL3 CONFIG)
if(SDL3_FOUND)

set(GAME_GPU port/gpu_neo.cpp)
# The video recording's encoders (port/video_record.h), other projects' code compiled as it is: minih264 (H.264) and
# minimp4 (the MP4 file), CC0, in third_party/ and compiled by port/encoders*.c; and FAAC 2.2 (AAC), LGPL-2.1,
# downloaded (its release's archive, checked against its SHA-256) and compiled with port/faac_config.h: its plain C
# quantizer only, the SSE2 one left out, so that it is the same everywhere (cps2recomp's and sf3comp's, the same)
enable_language(C) # (the encoders are C)
include(FetchContent)
FetchContent_Declare(faac
    URL https://github.com/knik0/faac/archive/refs/tags/faac-2.2.tar.gz
    URL_HASH SHA256=a93963573907c83e26e8cfabbf80d3a9c360f06ea4ecf1ea6cb74a202494d8d9
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(faac) # (its sources only: it has no CMakeLists.txt, and its own build, meson's, is not used)
file(GLOB FAAC_SOURCES "${faac_SOURCE_DIR}/libfaac/*.c")
list(REMOVE_ITEM FAAC_SOURCES "${faac_SOURCE_DIR}/libfaac/quantize_sse.c")
add_library(video_encoders STATIC port/encoders.c port/encoders_mp4.c ${FAAC_SOURCES})
target_include_directories(video_encoders PUBLIC third_party "${faac_SOURCE_DIR}/include" PRIVATE "${faac_SOURCE_DIR}/libfaac")
# (minih264's colour description on, and its scalable video off: minih264e.h)
target_compile_definitions(video_encoders PRIVATE H264E_VUI_BT709=1 H264E_SVC_API=0 NDEBUG)
target_compile_options(video_encoders PRIVATE -w -include "${CMAKE_CURRENT_SOURCE_DIR}/port/faac_config.h")
set_target_properties(video_encoders PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(UNIX AND NOT APPLE)
  target_link_libraries(video_encoders PRIVATE m)
endif()
# (online play: port/netplay.cpp, with the launcher's own way of finding this machine's addresses and starting curl;
# a touch screen's controls: port/touch.cpp; a crash's log: port/crash_log.cpp;
# an arcade monitor's modes, synced to the screen: recomp-common/arcade_screen.cpp, with Switchres on Windows,
# downloaded: recomp-common/switchres.cmake)
set(GAME_PORT_SOURCES port/main.cpp port/match_replay.cpp port/scene.cpp port/video_record.cpp port/crash_log.cpp port/gpu_base.cpp port/shading.cpp ${GAME_GPU} port/netplay.cpp port/touch.cpp
    recomp-common/launcher/src/online.cpp recomp-common/launcher/src/run_program.cpp recomp-common/arcade_screen.cpp)
# (Android: a library, lib<id>.so, which the game's activity loads and calls the main of: android/, port/android.cpp,
# tools/release/android.sh)
if(ANDROID)
  add_library(game SHARED ${GAME_PORT_SOURCES} port/android.cpp)
else()
  add_executable(game ${GAME_PORT_SOURCES})
endif()
set_target_properties(game PROPERTIES OUTPUT_NAME ${GAME})
recomp_icon(game)
target_link_libraries(game PRIVATE neogecomp_game neogecomp_machine neogecomp_gen neogecomp_game_config SDL3::SDL3 video_encoders)
# (no translations: the program runs the game on the interpreters, and says so as it starts and to the launcher,
# port/build_note.h. CI's builds are these; the app's and the releases' never are, unless asked: tools/check_gen.sh)
if(NOT GEN_SOURCES)
  target_compile_definitions(game PRIVATE NEOGECOMP_INTERPRETED_BUILD=1)
  message(STATUS "${GAME}: interpreted build: no translated code in ${WORK_DIR}/${GAME}/gen")
endif()
if(ANDROID)
  # (the system's log; and the library's calls of its own functions kept inside it, not through the PLT: as
  # Soulcalibur II's Android build found, that is several per cent of a frame)
  target_link_libraries(game PRIVATE log android)
  target_link_options(game PRIVATE -Wl,-Bsymbolic)
endif()
# (the version both players of an online match must have: VERSION)
file(STRINGS ${CMAKE_SOURCE_DIR}/VERSION RECOMP_VERSION LIMIT_COUNT 1)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/VERSION)
target_compile_definitions(game PRIVATE RECOMP_VERSION="${RECOMP_VERSION}")
# Spectating checked in one process, a host, a guest and viewers over loopback, on a made-up game (tests/netplay_watch_test.cpp):
# built only when asked for
add_executable(netplay-watch-test EXCLUDE_FROM_ALL tests/netplay_watch_test.cpp port/netplay.cpp
               recomp-common/launcher/src/online.cpp recomp-common/launcher/src/run_program.cpp)
target_link_libraries(netplay-watch-test PRIVATE neogecomp_game neogecomp_machine neogecomp_gen neogecomp_game_config SDL3::SDL3)
target_compile_definitions(netplay-watch-test PRIVATE RECOMP_VERSION="${RECOMP_VERSION}")
if(WIN32)
  target_link_libraries(netplay-watch-test PRIVATE ws2_32 iphlpapi)
endif()
# (the gamepad's buttons that open the in-game menu until the player chooses, on the launcher's Controllers page: Guide,
# or Start and Select together. Not the left stick's click, which a player of a shooting game presses by accident.
# The game's, for a game started on its own, and the launcher's: recomp-common/menu_buttons.h)
set(LAUNCHER_MENU_BUTTON guide)
target_compile_definitions(game PRIVATE RECOMP_MENU_BUTTON_DEFAULT="${LAUNCHER_MENU_BUTTON}")
if(WIN32)
  target_link_libraries(game PRIVATE ws2_32 iphlpapi)
endif()
include(recomp-common/switchres.cmake)
recomp_switchres(game)

# The launcher the recomp ports share (recomp-common/launcher), described by launcher/src/description.cpp. Built for
# the collection, or for one game when asked (-DLAUNCHER=ON): a game's own build folder does not need it, and its
# fetched parts (Dear ImGui, the fonts) are 100 MB a folder
option(COLLECTION "the launcher is the collection's (every game in games/, each program beside it)" OFF)
option(LAUNCHER "build this game's own launcher too" OFF)
if(LAUNCHER OR COLLECTION)
function(game_cfg_value key out)
  string(REGEX MATCH "\n${key} = ([^\n]*)" _ "\n${GAME_CFG_TEXT}")
  set(${out} "${CMAKE_MATCH_1}" PARENT_SCOPE)
endfunction()
if(COLLECTION)
  set(LAUNCHER_COLLECTION ON)
  set(LAUNCHER_GAME_NAME "Neogecomp")
  set(LAUNCHER_APP_ID io.github.tmcleroy.neogecomp)
  set(LAUNCHER_DISCLAIMER "Not affiliated with SNK.")
  set(LAUNCHER_GAME_EXE neogecomp)
  set(LAUNCHER_HOME_ENV NEOGECOMP_HOME)
else()
  game_cfg_value(name LAUNCHER_GAME_NAME)
  game_cfg_value(app_id LAUNCHER_APP_ID)
  game_cfg_value(disclaimer LAUNCHER_DISCLAIMER)
  set(LAUNCHER_GAME_EXE ${GAME})
  string(TOUPPER "${GAME}_HOME" LAUNCHER_HOME_ENV)
endif()
if(COLLECTION)
  # (the collection updates itself from the releases: each system's manifest and archive, tools/release/lib.sh; the
  # Android app downloads the release's APK, checked against its SHA256SUMS.txt, and hands it to Android's installer:
  # android/, LauncherActivity.installPackage)
  set(LAUNCHER_UPDATE_REPO tmcleroy/neogecomp)
endif()
# (VERSION's, or the release scripts' COLLECTION_VERSION, which their manifests say too)
if(COLLECTION AND COLLECTION_VERSION)
  set(LAUNCHER_VERSION ${COLLECTION_VERSION})
else()
  file(STRINGS ${CMAKE_SOURCE_DIR}/VERSION LAUNCHER_VERSION LIMIT_COUNT 1)
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/VERSION)
endif()
set(LAUNCHER_PORT_SOURCES ${CMAKE_SOURCE_DIR}/launcher/src/description.cpp)
include(recomp-common/launcher/launcher.cmake)
target_link_libraries(launcher PRIVATE neogecomp_game_config neogecomp_machine neogecomp_gen)
set_target_properties(launcher PROPERTIES CXX_STANDARD 17)
recomp_icon(launcher)
endif()
endif()
