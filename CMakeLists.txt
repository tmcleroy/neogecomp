# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
cmake_minimum_required(VERSION 3.20)
project(neogecomp CXX)
# (the source root, independent of CMAKE_SOURCE_DIR: the project can be added as a subdirectory of a HarmonyOS app)
if(NOT DEFINED NEOGECOMP_ROOT)
  set(NEOGECOMP_ROOT ${CMAKE_CURRENT_SOURCE_DIR})
endif()
option(NEOGECOMP_GAME_ONLY "only the game's program (a HarmonyOS app): no headless runner" OFF)
option(NEOGECOMP_MULTI_GAME "build every game into the game program, chosen at run time (the HarmonyOS launcher)" OFF)
# (Windows: the programs' icon, a resource script, recomp_icon below)
if(WIN32)
  enable_language(RC)
endif()
# The icon in a Windows program (assets/icon/icon.ico: recomp-common tools/make_icons.sh), Explorer's and the task bar's
function(recomp_icon target)
  if(WIN32)
    set(rc "${CMAKE_BINARY_DIR}/icon.rc")
    if(NOT EXISTS "${rc}")
      file(WRITE "${rc}" "1 ICON \"${NEOGECOMP_ROOT}/assets/icon/icon.ico\"\n")
    endif()
    target_sources(${target} PRIVATE "${rc}")
    set_property(SOURCE "${rc}" APPEND PROPERTY OBJECT_DEPENDS "${NEOGECOMP_ROOT}/assets/icon/icon.ico")
  endif()
endfunction()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()
add_compile_options(-Wall -Wextra -Wno-unused-parameter)
# (Android and HarmonyOS: every library goes into a game's shared library; its calls of its own functions are not
# interposed: below, where the game is made)
if(ANDROID OR OHOS)
  set(CMAKE_POSITION_INDEPENDENT_CODE ON)
  add_compile_options(-fno-semantic-interposition)
endif()

find_package(ZLIB REQUIRED)
# (the ROM sets' .zip and .7z: recomp-common/archive.h)
include(recomp-common/archive.cmake)

# The board's code, the features every game has and the program's own code are the same for every game: compiled once
# for all the games of a build (GAMES, below) as objects, each game's libraries made of them as each game's were
# before, so each program is linked from the same objects in the same order as when it was built on its own.
add_library(neogecomp_machine_objects OBJECT
  runtime/romset.cpp
  # The Neo Geo: a 68000, its video, and the sound side (a Z80 and ymfm's YM2610)
  machine/m68k.cpp
  machine/neogeo.cpp
  machine/neogeo_cart.cpp
  machine/neogeo_bootleg.cpp
  machine/neogeo_video.cpp
  machine/neogeo_sound.cpp
  machine/soundtrack.cpp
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
target_include_directories(neogecomp_machine_objects PUBLIC machine)
target_link_libraries(neogecomp_machine_objects PUBLIC ZLIB::ZLIB recomp_archive)
add_compile_definitions(NEOGECOMP_68K)

# The game (GAME), or several games built in this one folder (GAMES, a list: make games, tools/collection.sh, the
# release scripts), the shared code compiled once for all of them. With GAMES, GAME is still the one the headless
# runner, the self-tests and the launcher are built for (its libraries are made too when it is not one of them), and
# each game's program is made as <id>, in GAMES_OUT/<id>/ when that is given (make games: build/<id>/<id>, where the
# checks look).
set(GAME kof97 CACHE STRING "the game whose translations are linked in")
set(GAMES "" CACHE STRING "several game ids (spaces or semicolons between them), built together in this folder (in place of GAME)")
string(REPLACE " " ";" GAMES "${GAMES}")
list(REMOVE_ITEM GAMES "")
set(GAMES_OUT "" CACHE PATH "with GAMES: each game's program put in GAMES_OUT/<id>/ (empty: this folder)")
# The game's game.cfg, built into the programs; and every game's (the collection's launcher)
file(READ ${NEOGECOMP_ROOT}/games/${GAME}/game.cfg GAME_CFG_TEXT)

# The game's translations (work/<game>/gen, made by tools/translate68k.sh and tools/translatez80.sh from the player's
# files; never committed). The other hardware's has none. (WORK_DIR: another folder of them; one with none, for the
# collection's launcher and for builds with no translated code: tools/release/lib.sh)
set(WORK_DIR ${NEOGECOMP_ROOT}/work CACHE PATH "the folder of each game's translations (<game>/gen)")

file(GLOB ALL_GAME_CFGS CONFIGURE_DEPENDS ${NEOGECOMP_ROOT}/games/*/game.cfg)
set(ALL_GAMES_INC "")
foreach(cfg ${ALL_GAME_CFGS})
  get_filename_component(dir ${cfg} DIRECTORY)
  get_filename_component(id ${dir} NAME)
  file(READ ${cfg} text)
  string(APPEND ALL_GAMES_INC "{\"${id}\", R\"cfg(${text})cfg\"},\n")
endforeach()
file(CONFIGURE OUTPUT ${CMAKE_BINARY_DIR}/generated/all_games.inc CONTENT "${ALL_GAMES_INC}" @ONLY)

# (runtime/fight.cpp: fighting games; runtime/beat.cpp: beat-'em-ups; runtime/shmup.cpp: shoot-'em-ups; runtime/runngun.cpp: run-and-guns; runtime/sports.cpp: arcade sports)
add_library(neogecomp_common_objects OBJECT runtime/features.cpp runtime/board_settings.cpp runtime/fight.cpp
    runtime/beat.cpp runtime/shmup.cpp runtime/runngun.cpp runtime/sports.cpp runtime/model.cpp
            recomp-common/settings.cpp recomp-common/menu.cpp)
target_link_libraries(neogecomp_common_objects PRIVATE neogecomp_machine_objects)

# The game program and the launcher need SDL3; without it only the board, the headless runner and the checks are built
find_package(SDL3 CONFIG)
# (on HarmonyOS, SDL3 is built first by the app's CMake: add_subdirectory(SDL), which already made the target)
if(NOT SDL3_FOUND AND TARGET SDL3::SDL3)
  set(SDL3_FOUND TRUE)
endif()
# (the version both players of an online match must have: VERSION)
file(STRINGS ${NEOGECOMP_ROOT}/VERSION RECOMP_VERSION LIMIT_COUNT 1)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${NEOGECOMP_ROOT}/VERSION)
# (the gamepad's buttons that open the in-game menu until the player chooses, on the launcher's Controllers page: Guide,
# or Start and Select together. Not the left stick's click, which a player of a shooting game presses by accident.
# The game's, for a game started on its own, and the launcher's: recomp-common/menu_buttons.h)
set(LAUNCHER_MENU_BUTTON guide)
include(recomp-common/switchres.cmake)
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
target_compile_options(video_encoders PRIVATE -w -include "${NEOGECOMP_ROOT}/port/faac_config.h")
set_target_properties(video_encoders PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(UNIX AND NOT APPLE)
  target_link_libraries(video_encoders PRIVATE m)
endif()
# (a custom soundtrack made from a Neo Geo CD: port/cd_audio.cpp reads .chd with libchdr, port/ngcd_soundtrack.cpp
# writes Ogg Vorbis)
set(CHDR_USE_SYSTEM_ZLIB ON)
include(port/libchdr.cmake)
include(port/vorbis.cmake)
# (online play: port/netplay.cpp, with the launcher's own way of finding this machine's addresses and starting curl;
# a touch screen's controls: port/touch.cpp; a crash's log: port/crash_log.cpp;
# an arcade monitor's modes, synced to the screen: recomp-common/arcade_screen.cpp, with Switchres on Windows,
# downloaded: recomp-common/switchres.cmake)
set(GAME_PORT_SOURCES port/main.cpp port/match_replay.cpp port/user_cheats.cpp port/scene.cpp port/video_record.cpp port/crash_log.cpp port/gpu_base.cpp port/shading.cpp ${GAME_GPU} port/netplay.cpp port/touch.cpp port/soundtrack.cpp port/decoders.cpp port/cd_audio.cpp port/ngcd_soundtrack.cpp port/content.cpp
    recomp-common/launcher/src/online.cpp recomp-common/launcher/src/run_program.cpp recomp-common/arcade_screen.cpp)
set_source_files_properties(port/decoders.cpp PROPERTIES COMPILE_OPTIONS "-w")
# (Android: a library, lib<id>.so, which the game's activity loads and calls the main of: android/, port/android.cpp,
# tools/release/android.sh)
if(ANDROID)
  list(APPEND GAME_PORT_SOURCES port/android.cpp)
endif()
if(OHOS)
  list(APPEND GAME_PORT_SOURCES port/ohos.cpp port/ohos_gl.cpp)
  # (OHOS defines __linux__, but its NDK has no DRM. recomp-common is another repository's unchanged copy, so its
  # Linux refresh clock is not compiled here; the generic no-op clock is. Do not edit recomp-common/.)
  set_source_files_properties(recomp-common/arcade_screen.cpp PROPERTIES COMPILE_OPTIONS "-U__linux__")
endif()
# The program's own code, with translated code and without (NEOGECOMP_INTERPRETED_BUILD: port/build_note.h)
foreach(port neogecomp_port_objects neogecomp_port_objects_interpreted)
  add_library(${port} OBJECT ${GAME_PORT_SOURCES})
  target_link_libraries(${port} PRIVATE neogecomp_machine_objects SDL3::SDL3 video_encoders chdr-static ogg_vorbis)
  target_compile_definitions(${port} PRIVATE RECOMP_VERSION="${RECOMP_VERSION}"
                             RECOMP_MENU_BUTTON_DEFAULT="${LAUNCHER_MENU_BUTTON}")
  recomp_switchres(${port})
endforeach()
# (no translations: the program runs the game on the interpreters, and says so as it starts and to the launcher,
# port/build_note.h. CI's builds are these; the app's and the releases' never are, unless asked: tools/check_gen.sh)
target_compile_definitions(neogecomp_port_objects_interpreted PRIVATE NEOGECOMP_INTERPRETED_BUILD=1)
endif()

# A game's libraries and program: <prefix>machine, <prefix>gen, <prefix>game_config, <prefix>game (static libraries;
# the machine's and the features' made of the shared objects) and the program, the target <program> (named <id>)
function(neogecomp_game id prefix program)
  file(READ ${NEOGECOMP_ROOT}/games/${id}/game.cfg cfg_text)
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${NEOGECOMP_ROOT}/games/${id}/game.cfg)

  add_library(${prefix}machine STATIC $<TARGET_OBJECTS:neogecomp_machine_objects>)
  target_include_directories(${prefix}machine PUBLIC machine)
  target_link_libraries(${prefix}machine PUBLIC ZLIB::ZLIB recomp_archive)

  file(GLOB gen_sources CONFIGURE_DEPENDS ${WORK_DIR}/${id}/gen/*.cpp)
  file(GLOB z80_table CONFIGURE_DEPENDS ${WORK_DIR}/${id}/gen/z80_table.cpp)
  # (the BIOS's code translated: bios_*.cpp beside the cartridge's; the Z80's sound programs: z80_*.cpp, tools/translatez80.sh)
  file(GLOB bios_table CONFIGURE_DEPENDS ${WORK_DIR}/${id}/gen/bios_table.cpp)
  file(GLOB cart_table CONFIGURE_DEPENDS ${WORK_DIR}/${id}/gen/native_table.cpp)
  if(gen_sources AND NOT z80_table)
    list(APPEND gen_sources runtime/no_z80_blocks.cpp)
  endif()
  if(gen_sources AND NOT bios_table)
    list(APPEND gen_sources runtime/no_bios68k.cpp)
  endif()
  if(gen_sources AND NOT cart_table)
    list(APPEND gen_sources runtime/no_blocks68k.cpp)
  endif()
  if(gen_sources)
    add_library(${prefix}gen STATIC ${gen_sources})
    target_include_directories(${prefix}gen PRIVATE machine runtime)
    target_compile_options(${prefix}gen PRIVATE -O2 -Wno-unused-variable -Wno-unused-label -Wno-unused-but-set-variable)
  else()
    add_library(${prefix}gen STATIC runtime/no_blocks68k.cpp runtime/no_bios68k.cpp runtime/no_z80_blocks.cpp)
  endif()
  # (the board's runtime needs the translations' tables (kZ80Code and the rest) and the translations call the board:
  # each needs the other, so CMake links them again after each other. GNU ld, unlike Apple's, takes a symbol only from
  # a library that comes after the one asking for it.)
  target_link_libraries(${prefix}machine PUBLIC ${prefix}gen)
  target_link_libraries(${prefix}gen PUBLIC ${prefix}machine)

  file(CONFIGURE OUTPUT ${CMAKE_BINARY_DIR}/generated/${id}/game_cfg.inc CONTENT "R\"cfg(${cfg_text})cfg\"\n" @ONLY)
  add_library(${prefix}game_config STATIC runtime/game_config.cpp)
  target_include_directories(${prefix}game_config PRIVATE ${CMAKE_BINARY_DIR}/generated/${id} ${CMAKE_BINARY_DIR}/generated)
  target_link_libraries(${prefix}game_config PUBLIC ${prefix}machine)

  # The game's own sources (its features and what they do), with the features every game has
  file(GLOB game_sources CONFIGURE_DEPENDS ${NEOGECOMP_ROOT}/games/${id}/src/*.cpp)
  # (an object library of its own too, so that its objects come first in the library, as they did: CMake puts a
  # target's own sources after the objects it is given; the order decides the program's layout)
  add_library(${prefix}game_own OBJECT ${game_sources})
  target_link_libraries(${prefix}game_own PRIVATE ${prefix}machine ${prefix}game_config)
  add_library(${prefix}game STATIC $<TARGET_OBJECTS:${prefix}game_own> $<TARGET_OBJECTS:neogecomp_common_objects>)
  set_target_properties(${prefix}game PROPERTIES LINKER_LANGUAGE CXX)
  target_link_libraries(${prefix}game PUBLIC ${prefix}machine ${prefix}game_config) # (runtime/board_settings.cpp: game.cfg)

  if(NOT SDL3_FOUND)
    return()
  endif()
  if(gen_sources)
    set(port neogecomp_port_objects)
  else()
    set(port neogecomp_port_objects_interpreted)
    message(STATUS "${id}: interpreted build: no translated code in ${WORK_DIR}/${id}/gen")
  endif()
  if(ANDROID)
    add_library(${program} SHARED $<TARGET_OBJECTS:${port}>)
  elseif(OHOS)
    add_library(${program} SHARED $<TARGET_OBJECTS:${port}>)
  else()
    add_executable(${program} $<TARGET_OBJECTS:${port}>)
  endif()
  set_target_properties(${program} PROPERTIES OUTPUT_NAME ${id})
  if(OHOS)
    set_target_properties(${program} PROPERTIES OUTPUT_NAME main)
  endif()
  if(GAMES AND GAMES_OUT)
    set_target_properties(${program} PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${GAMES_OUT}/${id} LIBRARY_OUTPUT_DIRECTORY ${GAMES_OUT}/${id})
  endif()
  recomp_icon(${program})
  target_link_libraries(${program} PRIVATE ${prefix}game ${prefix}machine ${prefix}gen ${prefix}game_config SDL3::SDL3 video_encoders)
  target_link_libraries(${program} PRIVATE chdr-static ogg_vorbis)
  if(ANDROID)
    # (the system's log; and the library's calls of its own functions kept inside it, not through the PLT: as
    # Soulcalibur II's Android build found, that is several per cent of a frame)
    target_link_libraries(${program} PRIVATE log android)
    target_link_options(${program} PRIVATE -Wl,-Bsymbolic)
  endif()
  if(OHOS)
    # (port/ohos.cpp's output to hilog: a line at a time, as Android's; and port/ohos_gl.cpp's GLES presenter)
    target_link_libraries(${program} PRIVATE hilog_ndk.z GLESv3 EGL)
  endif()
  if(WIN32)
    target_link_libraries(${program} PRIVATE ws2_32 iphlpapi)
  endif()
  recomp_switchres(${program})
endfunction()

# The games: GAME's libraries keep their names (neogecomp_machine, neogecomp_gen, neogecomp_game_config,
# neogecomp_game) and its program is the target `game`; with GAMES, every game's are neogecomp_<id>_machine and the
# rest, and its program the target <id>
if(NEOGECOMP_MULTI_GAME)
  # One program with every game's own facts built in, chosen at run time (the HarmonyOS launcher): ThisGame is
  # renamed to ThisGame_<id> in each game's sources, and runtime/game_select.cpp picks one from SelectedGameId().
  if(NOT SDL3_FOUND)
    message(FATAL_ERROR "NEOGECOMP_MULTI_GAME needs SDL3")
  endif()
  file(CONFIGURE OUTPUT ${CMAKE_BINARY_DIR}/generated/game_cfg.inc CONTENT "R\"cfg(${GAME_CFG_TEXT})cfg\"\n" @ONLY)
  add_library(neogecomp_multi_machine STATIC $<TARGET_OBJECTS:neogecomp_machine_objects>)
  target_include_directories(neogecomp_multi_machine PUBLIC machine)
  target_link_libraries(neogecomp_multi_machine PUBLIC ZLIB::ZLIB recomp_archive)
  add_library(neogecomp_multi_gen STATIC runtime/no_blocks68k.cpp runtime/no_bios68k.cpp runtime/no_z80_blocks.cpp)
  target_link_libraries(neogecomp_multi_machine PUBLIC neogecomp_multi_gen)
  target_link_libraries(neogecomp_multi_gen PUBLIC neogecomp_multi_machine)

  add_library(neogecomp_multi_game_config STATIC runtime/game_config.cpp)
  target_include_directories(neogecomp_multi_game_config PRIVATE ${CMAKE_BINARY_DIR}/generated)
  target_compile_definitions(neogecomp_multi_game_config PRIVATE NEOGECOMP_DEFAULT_GAME="${GAME}")
  target_link_libraries(neogecomp_multi_game_config PUBLIC neogecomp_multi_machine)

  set(GAME_SOURCES "")
  set(GAME_SELECT_EXTERN "")
  set(GAME_SELECT_CASES "")
  foreach(cfg ${ALL_GAME_CFGS})
    get_filename_component(game_dir ${cfg} DIRECTORY)
    get_filename_component(game_id ${game_dir} NAME)
    file(GLOB game_sources CONFIGURE_DEPENDS ${game_dir}/src/*.cpp)
    if(game_sources)
      set_source_files_properties(${game_sources} PROPERTIES COMPILE_DEFINITIONS "ThisGame=ThisGame_${game_id}")
      list(APPEND GAME_SOURCES ${game_sources})
      string(APPEND GAME_SELECT_EXTERN "extern const Game &ThisGame_${game_id}();\n")
      string(APPEND GAME_SELECT_CASES "    if (id == \"${game_id}\") return ThisGame_${game_id}();\n")
    endif()
  endforeach()
  file(CONFIGURE OUTPUT ${CMAKE_BINARY_DIR}/generated/game_this.inc CONTENT "${GAME_SELECT_EXTERN}\nconst Game &ThisGame() {\n    const std::string &id = SelectedGameId();\n${GAME_SELECT_CASES}    return ThisGame_${GAME}();\n}\n" @ONLY)
  add_library(neogecomp_multi_game_own OBJECT ${GAME_SOURCES} runtime/game_select.cpp)
  target_include_directories(neogecomp_multi_game_own PRIVATE ${CMAKE_BINARY_DIR}/generated)
  target_link_libraries(neogecomp_multi_game_own PRIVATE neogecomp_multi_machine neogecomp_multi_game_config)
  add_library(neogecomp_multi_game STATIC $<TARGET_OBJECTS:neogecomp_multi_game_own> $<TARGET_OBJECTS:neogecomp_common_objects>)
  set_target_properties(neogecomp_multi_game PROPERTIES LINKER_LANGUAGE CXX)
  target_link_libraries(neogecomp_multi_game PUBLIC neogecomp_multi_machine neogecomp_multi_game_config)

  if(OHOS)
    add_library(game SHARED $<TARGET_OBJECTS:neogecomp_port_objects_interpreted>)
    set_target_properties(game PROPERTIES OUTPUT_NAME main)
    target_link_libraries(game PRIVATE hilog_ndk.z GLESv3 EGL)
  else()
    add_executable(game $<TARGET_OBJECTS:neogecomp_port_objects_interpreted>)
    set_target_properties(game PROPERTIES OUTPUT_NAME neogeocomp)
  endif()
  recomp_icon(game)
  target_link_libraries(game PRIVATE neogecomp_multi_game neogecomp_multi_machine neogecomp_multi_gen
      neogecomp_multi_game_config SDL3::SDL3 video_encoders chdr-static ogg_vorbis)
  set(P neogecomp_multi_)
else()
if(GAMES)
  set(_ids ${GAMES})
  if(NOT GAME IN_LIST _ids)
    list(APPEND _ids ${GAME})
  endif()
  foreach(id ${_ids})
    neogecomp_game(${id} neogecomp_${id}_ ${id})
  endforeach()
  set(P neogecomp_${GAME}_)
else()
  neogecomp_game(${GAME} neogecomp_ game)
  set(P neogecomp_)
endif()
endif()

if(NOT NEOGECOMP_GAME_ONLY)
add_executable(neogecomp-headless port/headless.cpp port/scene.cpp)
target_link_libraries(neogecomp-headless ${P}machine ${P}gen ${P}game_config ${P}game)

# The 68000 interpreter's self-test (tests/m68k_test.cpp: spelunkomp issue #198's cases): built only when asked for
add_executable(m68k-test EXCLUDE_FROM_ALL tests/m68k_test.cpp machine/m68k.cpp runtime/no_blocks68k.cpp)
# Run-ahead's Auto on made-up frame times (tests/auto_ahead_test.cpp, port/auto_ahead.h): built only when asked for
add_executable(auto-ahead-test EXCLUDE_FROM_ALL tests/auto_ahead_test.cpp)
# Early frame's chord and pacing rules (tests/early_frame_test.cpp, port/early_frame.h): built only when asked for
add_executable(early-frame-test EXCLUDE_FROM_ALL tests/early_frame_test.cpp)
# A set checked as the launcher checks it (tests/romset_test.cpp; tools/check_split_sets.sh runs it): built only when
# asked for
add_executable(romset-test EXCLUDE_FROM_ALL tests/romset_test.cpp)
target_link_libraries(romset-test ${P}machine ${P}gen ${P}game_config)
# The player's own cheat files read and made, on made-up files (tests/user_cheats_test.cpp): built only when asked for
add_executable(user-cheats-test EXCLUDE_FROM_ALL tests/user_cheats_test.cpp port/user_cheats.cpp)
# The Run-ahead row's settings kept by name (tests/run_ahead_settings_test.cpp): built only when asked for
add_executable(run-ahead-settings-test EXCLUDE_FROM_ALL tests/run_ahead_settings_test.cpp)
target_link_libraries(run-ahead-settings-test ${P}game ${P}machine ${P}gen ${P}game_config)

if(SDL3_FOUND)
# Spectating checked in one process, a host, a guest and viewers over loopback, on a made-up game (tests/netplay_watch_test.cpp):
# built only when asked for
add_executable(netplay-watch-test EXCLUDE_FROM_ALL tests/netplay_watch_test.cpp port/netplay.cpp
               recomp-common/launcher/src/online.cpp recomp-common/launcher/src/run_program.cpp)
target_link_libraries(netplay-watch-test PRIVATE ${P}game ${P}machine ${P}gen ${P}game_config SDL3::SDL3)
# The touch screen's controls (tests/touch_test.cpp, port/touch.h): built only when asked for
add_executable(touch-test EXCLUDE_FROM_ALL tests/touch_test.cpp port/touch.cpp)
target_link_libraries(touch-test PRIVATE SDL3::SDL3)
# A custom soundtrack's files repeated (tests/soundtrack_loop_test.cpp): built only when asked for
add_executable(soundtrack-loop-test EXCLUDE_FROM_ALL tests/soundtrack_loop_test.cpp port/soundtrack.cpp port/decoders.cpp port/content.cpp)
target_link_libraries(soundtrack-loop-test PRIVATE ${P}machine ${P}gen ${P}game_config SDL3::SDL3)
target_compile_definitions(netplay-watch-test PRIVATE RECOMP_VERSION="${RECOMP_VERSION}")
if(WIN32)
  target_link_libraries(netplay-watch-test PRIVATE ws2_32 iphlpapi)
endif()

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
  file(STRINGS ${NEOGECOMP_ROOT}/VERSION LAUNCHER_VERSION LIMIT_COUNT 1)
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${NEOGECOMP_ROOT}/VERSION)
endif()
set(LAUNCHER_PORT_SOURCES ${NEOGECOMP_ROOT}/launcher/src/description.cpp)
include(recomp-common/launcher/launcher.cmake)
target_link_libraries(launcher PRIVATE ${P}game_config ${P}machine ${P}gen)
set_target_properties(launcher PROPERTIES CXX_STANDARD 17)
recomp_icon(launcher)
endif()
endif()
endif()
