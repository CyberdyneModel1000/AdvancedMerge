// 테마, 비교 색상, 우클릭 메뉴를 바꾸는 설정 창.
// 색을 바꾸는 즉시 뒤의 비교 화면에 반영되고, 취소하면 열기 전으로 돌아간다.

#pragma once

#include "Settings.h"

#include <windows.h>

// 색이나 테마가 바뀔 때마다 owner 에게 이 메시지를 보낸다
const UINT WM_SETTINGS_PREVIEW = WM_APP + 1;

// 확인을 누르면 true, 취소하면 settings 를 원래대로 돌리고 false 를 돌려준다
bool ShowSettingsWindow(HWND owner, Settings& settings);
