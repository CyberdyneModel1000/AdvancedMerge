// 사용자가 고른 값을 저장하고 읽는다. 위치는 %APPDATA%\AdvancedMerge\settings.ini 이다.

#pragma once

#include "../core/DiffEngine.h"
#include "../view/Motion.h"
#include "../view/Theme.h"

#include <string>
#include <vector>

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

// 최근에 연 비교
struct RecentItem
{
    std::wstring left;
    std::wstring right;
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

    // 켜면 키보드로 글자를 고칠 수 없다. 차이 복사와 저장은 그대로 된다.
    bool editLock = true;

    // 저장할 때 덮어쓰기 전의 파일을 %APPDATA%\AdvancedMerge\backup 에 남길지
    bool makeBackup = true;

    // merge 방향. 켜져 있으면 왼쪽 것을 오른쪽으로 합친다고 본다. 비교 결과는 그대로 두고 추가와 삭제의 기호, 이름, 색만 서로 바꿔 보여 준다.
    bool newLeft = false;

    // 무엇을 합쳤는지 기록할지. 끄면 표시도 하지 않고 파일도 만들지 않는다.
    bool mergeLog = false;

    // 움직임의 정도. 처음 값은 "탄성 있게" 이고 Windows 설정과는 상관없다.
    MotionLevel motion = MOTION_FULL;

    // 창 제목 줄을 테마에 맞춰 직접 그릴지. 끄면 Windows 의 것을 쓴다.
    bool themeFrame = true;

    // 다른 프로그램이 파일을 바꾸면 묻지 않고 다시 읽을지. 저장하지 않은 편집이 있으면 켜져 있어도 묻는다.
    bool autoReload = false;

    // 위치 막대에 코드 모양을 함께 그릴지
    bool codeMap = false;

    bool showSide = true;
    bool showBottom = true;
    float sideWidth = 250.0f;
    float bottomHeight = 180.0f;

    std::vector<RecentItem> recent;

    // 최근에 연 저장소의 폴더
    std::vector<std::wstring> recentGits;

    // 폴더 비교에서 빌드 산출물과 .git 같은 관리 폴더를 뺄지
    bool skipBuildFiles = true;

    // 0 이면 아직 저장된 크기가 없다는 뜻이고, 화면 배율에 맞춰 정한다
    int windowWidth = 0;
    int windowHeight = 0;
    bool maximized = false;

    const Theme& GetTheme() const;

    // 비교 엔진은 언제나 왼쪽을 옛것으로 보고 추가와 삭제를 정한다. 화면에 보일 때는 이 함수를 거친다.
    RowKind GetShownKind(RowKind kind) const;

    // 테마의 글자 크기와 줄 높이에 확대 비율을 곱한 값
    float GetFontSize() const;
    float GetLineHeight() const;
};

void LoadSettings(Settings& settings);

// 화면에 보일 merge 방향의 이름. L"왼쪽 → 오른쪽"
const wchar_t* GetMergeWay(bool newLeft);
// 최근 목록의 맨 앞에 넣는다. 이미 있으면 앞으로 옮긴다.
void AddRecent(Settings& settings, const std::wstring& left, const std::wstring& right);
void AddRecentGit(Settings& settings, const std::wstring& folder);

// 설정과 백업을 두는 폴더
std::wstring GetDataFolder();

// 합친 기록을 둘 폴더를 정한다. 꺼져 있으면 읽지도 쓰지도 않게 한다.
void UpdateMergeFolder(const Settings& settings);

void SaveSettings(const Settings& settings);

// 차이 색상을 파일로 주고받는다
bool ExportColors(const std::wstring& path, const Theme& theme);
bool ImportColors(const std::wstring& path, Theme& theme);
