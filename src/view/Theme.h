// 화면에 쓰는 색과 모양의 묶음(테마).
// 새 테마를 추가하려면 Theme.cpp 의 표에 한 줄을 더하면 메뉴에 자동으로 나타난다.

#pragma once

#include <windows.h>

#include <string>
#include <vector>

// 차이의 종류. 줄 배경과 글자 강조가 종류마다 하나씩 있다.
enum DiffColor
{
    DIFF_COLOR_ADDED,
    DIFF_COLOR_REMOVED,
    DIFF_COLOR_MODIFIED,
    DIFF_COLOR_MINOR,
    DIFF_COLOR_COUNT
};

struct Theme
{
    std::wstring name;

    // 어두운 테마인지. 창 제목 줄과 입력 칸의 색을 맞출 때 쓴다.
    bool dark = false;

    // 줄 배경을 칠하지 않고 왼쪽에 얇은 띠만 그리는 테마인지
    bool outline = false;

    float corner = 6.0f;
    float fontSize = 13.0f;
    float lineHeight = 20.0f;

    // 색은 모두 0xRRGGBB
    UINT32 background = 0;
    UINT32 bar = 0;
    UINT32 panel = 0;
    UINT32 text = 0;
    UINT32 muted = 0;
    UINT32 border = 0;
    UINT32 accent = 0;
    UINT32 accentText = 0;
    UINT32 gap = 0;

    UINT32 keyword = 0;
    UINT32 string = 0;
    UINT32 comment = 0;
    UINT32 number = 0;

    UINT32 lineColor[DIFF_COLOR_COUNT] = {};
    UINT32 wordColor[DIFF_COLOR_COUNT] = {};
};

const std::vector<Theme>& GetThemes();
