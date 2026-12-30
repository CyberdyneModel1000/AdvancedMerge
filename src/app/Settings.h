// 사용자가 고른 값을 저장하고 읽는다. 위치는 %APPDATA%\AdvancedMerge\settings.ini 이다.

#pragma once

#include "../core/DiffEngine.h"
#include "../view/Theme.h"

enum CompareStyle
{
    // 대응하는 줄이 같은 높이에 오도록 빈 줄을 채운다
    STYLE_NORMAL,

    // 빈 줄 없이 놓고 대응 구간을 곡선 띠로 잇는다
    STYLE_RIBBON
};

enum ViewMode
{
    VIEW_ALL,
    VIEW_DIFF_ONLY,
    VIEW_DIFF_CONTEXT
};

struct Settings
{
    CompareStyle style = STYLE_NORMAL;
    ViewMode viewMode = VIEW_ALL;
    DiffOptions options;
    int themeIndex = 0;

    // 테마마다 사용자가 바꾼 색을 따로 기억한다. 바꾸지 않은 색은 기본 테마 값과 같다.
    std::vector<Theme> themes;

    int windowWidth = 1280;
    int windowHeight = 800;
    bool maximized = false;

    const Theme& GetTheme() const;
};

void LoadSettings(Settings& settings);
void SaveSettings(const Settings& settings);
