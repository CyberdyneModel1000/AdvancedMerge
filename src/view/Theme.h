// 화면에 쓰는 색과 모양의 묶음(테마).
// 새 테마를 추가하려면 Theme.cpp 의 표에 한 줄을 더하면 메뉴에 자동으로 나타난다.

#pragma once

#include "../core/Syntax.h"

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

    // 다른 곳으로 옮겨진 줄
    DIFF_COLOR_MOVED,
    DIFF_COLOR_COUNT
};

// 정하지 않은 색. 색은 0xRRGGBB 만 쓰므로 이 값과 겹치지 않는다.
const UINT32 NO_COLOR = 0xFF000000;

// 위아래로 색이 바뀌는 바탕. 옛 운영체제의 단추와 막대를 흉내 낼 때 쓴다.
// upper 와 lower 까지 정하면 가운데에서 색이 뚝 끊겨 유리처럼 보인다.
struct Shade
{
    UINT32 top = NO_COLOR;
    UINT32 upper = NO_COLOR;
    UINT32 lower = NO_COLOR;
    UINT32 bottom = NO_COLOR;

    bool IsSet() const
    {
        return top != NO_COLOR;
    }
};

struct Theme
{
    std::wstring name;

    // 사용자가 글꼴을 "자동" 으로 두었을 때 먼저 찾을 코드 글꼴. 비어 있으면 공통 순서를 따른다.
    std::wstring codeFont;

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

    // 아래 색은 정하지 않으면(NO_COLOR) FinishTheme 이 비슷한 색으로 채운다
    UINT32 control = NO_COLOR;
    UINT32 type = NO_COLOR;
    UINT32 function = NO_COLOR;
    UINT32 preprocessor = NO_COLOR;
    UINT32 macro = NO_COLOR;
    UINT32 lineNumber = NO_COLOR;

    // 도구 모음과 상태 줄
    UINT32 toolBack = NO_COLOR;
    UINT32 statusBack = NO_COLOR;
    UINT32 statusText = NO_COLOR;

    // 폴더를 비교하는 동안의 상태 줄 바탕
    UINT32 busyBack = NO_COLOR;

    // 단추. buttonBack 과 buttonEdge 는 끝까지 NO_COLOR 로 남으면 그리지 않는다.
    UINT32 buttonBack = NO_COLOR;
    UINT32 buttonEdge = NO_COLOR;
    UINT32 hoverBack = NO_COLOR;
    UINT32 checkedBack = NO_COLOR;
    UINT32 checkedEdge = NO_COLOR;
    UINT32 checkedText = NO_COLOR;

    // 테두리 없는 단추를 쓰는 테마인지
    bool flatButton = false;

    // 단추를 튀어나온 모양으로, 입력 칸을 들어간 모양으로 그리는 테마인지 (Windows 95)
    bool bevel = false;

    // 창 제목 줄. Windows 11 에서만 적용된다.
    UINT32 caption = NO_COLOR;
    UINT32 captionText = NO_COLOR;

    // 합친 줄 옆의 색 띠
    UINT32 mergeMark = NO_COLOR;

    // 정하지 않으면 단색으로 칠한다
    Shade menuShade;
    Shade toolShade;
    Shade statusShade;
    Shade tabShade;
    Shade headShade;
    Shade buttonShade;
    Shade hoverShade;
    Shade primaryShade;
    UINT32 hoverEdge = NO_COLOR;
    UINT32 primaryEdge = NO_COLOR;

    // 도구 모음만 바탕이 어두운 테마에서 쓰는 글자색. toolMuted 는 누를 수 없는 단추의 색이다.
    UINT32 toolText = NO_COLOR;
    UINT32 toolMuted = NO_COLOR;

    // 지금 탭의 바탕
    UINT32 tabBack = NO_COLOR;

    // 편집 영역에서 고른 글자와, 목록에서 고른 줄의 바탕
    UINT32 selection = NO_COLOR;
    UINT32 selectBack = NO_COLOR;

    UINT32 lineColor[DIFF_COLOR_COUNT] = { NO_COLOR, NO_COLOR, NO_COLOR, NO_COLOR, NO_COLOR };
    UINT32 wordColor[DIFF_COLOR_COUNT] = { NO_COLOR, NO_COLOR, NO_COLOR, NO_COLOR, NO_COLOR };
};

const std::vector<Theme>& GetThemes();

// 앞쪽의 현대적인 테마(IDE, macOS, Windows 11) 수와, 그 뒤에 오는 옛 운영체제 테마 수. 메뉴에서 이 자리에 구분선을 넣는다.
const int MODERN_THEME_COUNT = 6;
const int RETRO_THEME_COUNT = 5;

UINT32 GetSyntaxColor(const Theme& theme, SyntaxKind kind);
