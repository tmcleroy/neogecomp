// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp.
//
// The port's words in Korean (port/i18n.h): each English text, then what it is in Korean. A text left out stays in English
// (most still are: recomp-common's own table has the shared menu's and launcher's).
#pragma once

#include "../recomp-common/i18n.h"

namespace port {

inline constexpr recomp::i18n::Entry kKorean[] = {
    {"This game also needs neogeo.zip (the Neo Geo's BIOS), with {} in it. Put neogeo.zip in the same folder as {}.", "이 게임에는 {} 파일이 들어 있는 neogeo.zip(네오지오 BIOS)도 필요합니다. neogeo.zip을 {}와(과) 같은 폴더에 넣어 주세요."},
    {"This game also needs neogeo.zip (the Neo Geo's BIOS), with {} in it. Choose neogeo.zip and {}.zip together.", "이 게임에는 {} 파일이 들어 있는 neogeo.zip(네오지오 BIOS)도 필요합니다. neogeo.zip과 {}.zip을 함께 선택해 주세요."},
    // (View in 3D and Play in 3D: port/view3d.h)
    {"View in 3D", "3D로 보기"},
    {"The picture as it is now as flat cut-outs at their own depths, to turn, pull apart and photograph, here in the game's window. The game waits. Not online.", "지금 화면을 각각의 깊이에 놓인 평면 조각으로 보여 주며, 게임 창에서 돌리고 벌리고 사진을 찍을 수 있습니다. 게임은 멈춰 있습니다. 온라인에서는 사용할 수 없습니다."},
    {"Not during an online match.", "온라인 대전 중에는 사용할 수 없습니다."},
    {"This graphics driver can't draw it.", "이 그래픽 드라이버로는 그릴 수 없습니다."},
    {"VIEW IN 3D", "3D로 보기"},
    {"What is in the picture", "화면에 있는 것"},
    {"The board's layers", "기판의 레이어"},
    {"hidden", "숨김"},
    {"Stage behind", "뒤쪽 스테이지"},
    {"Shadows and the rest", "그림자와 나머지"},
    {"Hit boxes", "판정 박스"},
    {"Readout", "출력"},
    {"Panel", "상태 표시"},
    {"Objects", "오브젝트"},
    {"Left stick / arrows / drag: turn", "왼쪽 스틱 / 방향키 / 드래그: 회전"},
    {"Right stick / WASD / right drag: move", "오른쪽 스틱 / WASD / 오른쪽 드래그: 이동"},
    {"Triggers / Q E / wheel: zoom", "트리거 / Q E / 휠: 확대·축소"},
    {"Up Down / PgUp PgDn: choose a layer", "위 아래 / PgUp PgDn: 레이어 선택"},
    {"A / Space: hide or show it", "A / 스페이스: 숨기기 또는 보이기"},
    {"Left Right / - =: spread", "왼쪽 오른쪽 / - =: 간격"},
    {"X / Tab: other layers", "X / Tab: 다른 레이어"},
    {"Y / R: from the front", "Y / R: 정면에서 보기"},
    {"RB / F12: photo", "RB / F12: 사진"},
    {"LB / H: hide this list", "LB / H: 이 목록 숨기기"},
    {"B / Esc: back", "B / Esc: 뒤로"},
    {"Play in 3D", "3D로 플레이"},
    {"Stop playing in 3D", "3D 플레이 끝내기"},
    {"The game's own flat picture again.", "게임 본래의 평면 화면으로 돌아갑니다."},
    {"Start / P: play in 3D", "Start / P: 3D로 플레이"},
    {"The game played as flat cut-outs at their own depths, seen a little from one side, the health bars kept flat where the game tells them apart. To choose the angle, View in 3D, then Start or P. Only the picture is changed. Not online.", "게임을 각각의 깊이에 놓인 평면 조각으로, 약간 옆에서 보며 플레이합니다. 게임이 구분해 주는 경우 체력 바는 평면으로 유지됩니다. 각도를 고르려면 3D로 보기에서 Start 또는 P를 누르세요. 화면만 바뀝니다. 온라인에서는 사용할 수 없습니다."},
    {"SCREENSHOT NOT SAVED", "스크린샷 저장 실패"},
    {"Scenery", "배경"},
    {"Fix layer", "고정 레이어"},
    {"Backdrop", "배경색"},
    {"There is no picture to take apart yet.", "아직 나눌 화면이 없습니다."},
    {"Stage in front", "앞쪽 스테이지"},
};

} // namespace port
