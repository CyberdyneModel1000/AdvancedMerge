// 테마에 맞춰 직접 그리는 펼침 메뉴. 메뉴, 콤보박스의 목록, 우클릭 메뉴가 모두 이것을 쓴다.
// 항목은 Windows 의 메뉴(HMENU)로 만들어 넘기면 된다. 글자, 흐림, 고른 표시, 구분선을 읽어 와서 그린다.

#pragma once

#include "Settings.h"

#include <windows.h>

#include <vector>

struct MenuPlace
{
    // 화면에서의 왼쪽 위 픽셀
    POINT point = {};

    // 콤보박스처럼 단추보다 좁아지면 안 될 때의 최소 폭(픽셀)
    int width = 0;

    // 아래에 자리가 없을 때 대신 이 위로 올린다. 0 이면 화면 안으로 밀어 넣기만 한다.
    int above = 0;

    // 메뉴 줄의 다른 제목들. 마우스를 거기로 옮기면 메뉴를 닫고 rival 에 그 순서를 적는다.
    std::vector<RECT> rivals;
    int current = -1;
};

// 고른 항목의 번호를 돌려준다. 그만두면 0. 메뉴를 지우는 것은 부른 쪽이 한다.
int ShowThemeMenu(HWND owner, const Settings& settings, HMENU menu, const MenuPlace& place, int* rival = nullptr);
