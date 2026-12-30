// 사용자가 고른 값을 저장하고 읽는다. 위치는 %APPDATA%\AdvancedMerge\settings.ini 이다.

#pragma once

#include "../core/DiffEngine.h"
#include "../view/Theme.h"

// 확대 비율의 한도(퍼센트)
const int MIN_ZOOM = 50;
const int MAX_ZOOM = 300;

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

    // 비어 있으면 설치된 고정폭 글꼴 가운데 알맞은 것을 자동으로 고른다
    std::wstring codeFont;

    // 코드 글자의 확대 비율(퍼센트)
    int zoom = 100;

    // 폴더 비교에서 빌드 산출물과 .git 같은 관리 폴더를 뺄지
    bool skipBuildFiles = true;

    // 0 이면 아직 저장된 크기가 없다는 뜻이고, 화면 배율에 맞춰 정한다
    int windowWidth = 0;
    int windowHeight = 0;
    bool maximized = false;

    const Theme& GetTheme() const;

    // 테마의 글자 크기와 줄 높이에 확대 비율을 곱한 값
    float GetFontSize() const;
    float GetLineHeight() const;
};

void LoadSettings(Settings& settings);
void SaveSettings(const Settings& settings);
