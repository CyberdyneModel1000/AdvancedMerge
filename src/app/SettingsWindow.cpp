// 설정 창의 구현. 주 창과 같은 부품(CUi)으로 그려 테마가 그대로 이어진다.

#include "SettingsWindow.h"

#include "Page.h"
#include "ShellMenu.h"
#include "MenuWindow.h"
#include "WindowFrame.h"
#include "../core/MergeLog.h"
#include "../core/Process.h"

#include <commdlg.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <windowsx.h>

#include <algorithm>

static const wchar_t CLASS_NAME[] = L"AdvancedMergeSettings";
static const float WINDOW_WIDTH = 760.0f;
static const float WINDOW_HEIGHT = 612.0f;
static const float MENU_WIDTH = 160.0f;
static const UINT_PTR TIMER_FRAME = 1;

enum SettingsPage
{
    SETTINGS_VIEW,
    SETTINGS_COLOR,
    SETTINGS_RULE,
    SETTINGS_EDIT,
    SETTINGS_LINK,
    SETTINGS_PAGE_COUNT
};

static const wchar_t* const PAGE_NAMES[SETTINGS_PAGE_COUNT] = { L"화면", L"차이 색상", L"비교 규칙", L"편집과 저장", L"연동" };
static const wchar_t* const COLOR_NAMES[DIFF_COLOR_COUNT] = { L"추가", L"삭제", L"수정", L"무시한 차이", L"이동" };

static const wchar_t* const MOTION_NAMES[] = { L"끄기", L"부드럽게", L"탄성 있게" };

// 색은 종류마다 줄 배경과 글자 강조 두 가지가 있다. 번호는 종류 * 2 + 부분이다.
static const int COLOR_PARTS = 2;

class CSettingsWindow
{
public:
    CSettingsWindow(HWND owner, Settings& settings) : m_owner(owner), m_settings(settings), m_backup(settings), m_ui(m_canvas, settings), m_frame(m_canvas, m_ui, settings, true)
    {
    }

    bool Run();

private:
    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wp, LPARAM lp);

    void Draw();
    void DrawViewPage(float x, float y);
    void DrawColorPage(float x, float y);
    void DrawRulePage(float x, float y);
    void DrawEditPage(float x, float y);
    void DrawLinkPage(float x, float y);
    void DrawStyleCard(const D2D1_RECT_F& rect, CompareStyle style, const wchar_t* name);
    void DrawThemeCard(const D2D1_RECT_F& rect, int index);
    void OnCommand(int command, int value, const D2D1_RECT_F& rect);
    void ChooseFont(const D2D1_RECT_F& rect);
    void PickColor(int index);
    void TypeColor(int index);
    void AddPattern();
    void AddRename();
    void ExportColor();
    void ImportColor();
    void RegisterGitTool();
    UINT32& GetColor(int index);
    int ShowMenu(HMENU menu, const D2D1_RECT_F& rect);
    void Preview();
    void ApplyCaption();

    HWND m_owner = nullptr;
    HWND m_window = nullptr;
    Settings& m_settings;
    Settings m_backup;
    CCanvas m_canvas;
    CUi m_ui;
    CWindowFrame m_frame;
    CGrid m_patterns;
    CGrid m_renames;
    int m_page = SETTINGS_VIEW;
    bool m_shell = false;
    bool m_accepted = false;
};

void CSettingsWindow::Preview()
{
    ApplyCaption();
    SendMessageW(m_owner, WM_SETTINGS_PREVIEW, 0, 0);
    InvalidateRect(m_window, nullptr, FALSE);
}

// 테마마다 창 틀의 두께가 다르므로 안쪽 크기가 그대로이도록 창 크기를 맞춘다
void CSettingsWindow::ApplyCaption()
{
    const Theme& theme = m_settings.GetTheme();
    float scale = m_canvas.GetScale();
    RECT window = {};

    m_canvas.SetTitleFont(theme.captionFont, theme.captionBold);
    m_frame.Update();

    const D2D1_RECT_F& frame = m_canvas.GetFrame();
    RECT size = { 0, 0, static_cast<LONG>((WINDOW_WIDTH + frame.left + frame.right) * scale), static_cast<LONG>((WINDOW_HEIGHT + frame.top + frame.bottom) * scale) };
    if (!m_settings.themeFrame)
    {
        AdjustWindowRectEx(&size, GetWindowLongW(m_window, GWL_STYLE), FALSE, 0);
    }
    GetWindowRect(m_window, &window);
    SetWindowPos(m_window, nullptr, window.left, window.top, size.right - size.left, size.bottom - size.top, SWP_NOZORDER | SWP_NOACTIVATE);
}

UINT32& CSettingsWindow::GetColor(int index)
{
    Theme& theme = m_settings.themes[m_settings.themeIndex];

    if (index % COLOR_PARTS == 0)
    {
        return theme.lineColor[index / COLOR_PARTS];
    }
    return theme.wordColor[index / COLOR_PARTS];
}

void CSettingsWindow::Draw()
{
    if (!m_canvas.Begin())
    {
        return;
    }

    static const IconId icons[SETTINGS_PAGE_COUNT] = { ICON_EYE, ICON_PALETTE, ICON_FILTER, ICON_EDIT, ICON_LINK };
    const Theme& theme = m_settings.GetTheme();
    D2D1_SIZE_F size = m_canvas.GetSize();

    m_ui.Begin();
    m_canvas.FillRect(D2D1::RectF(0.0f, 0.0f, size.width, size.height), theme.background);
    m_canvas.FillRect(D2D1::RectF(0.0f, 0.0f, MENU_WIDTH, size.height), theme.panel);
    m_canvas.DrawLine(MENU_WIDTH + 0.5f, 0.0f, MENU_WIDTH + 0.5f, size.height, theme.border, 1.0f);
    for (int i = 0; i < SETTINGS_PAGE_COUNT; ++i)
    {
        D2D1_RECT_F row = D2D1::RectF(6.0f, 10.0f + i * 32.0f, MENU_WIDTH - 6.0f, 40.0f + i * 32.0f);
        UINT32 color = m_ui.RowFace(D2D1::RectF(row.left - 4.0f, row.top, row.right + 4.0f, row.bottom), i == m_page, m_ui.IsHot(row));
        if (color != theme.text)
        {
            m_ui.Icon(icons[i], row.left + 8.0f, row.top + 7.0f, color);
        }
        else
        {
            m_ui.ColorIcon(icons[i], row.left + 8.0f, row.top + 7.0f);
        }
        m_canvas.DrawText(PAGE_NAMES[i], D2D1::RectF(row.left + 32.0f, row.top, row.right, row.bottom), FONT_UI, 13.0f, TEXT_LEFT, color);
        m_ui.AddHit(row, CMD_SET_PAGE, i, true, std::wstring());
    }

    float x = MENU_WIDTH + 28.0f;
    switch (m_page)
    {
    case SETTINGS_VIEW:
        DrawViewPage(x, 18.0f);
        break;
    case SETTINGS_COLOR:
        DrawColorPage(x, 18.0f);
        break;
    case SETTINGS_RULE:
        DrawRulePage(x, 18.0f);
        break;
    case SETTINGS_EDIT:
        DrawEditPage(x, 18.0f);
        break;
    default:
        DrawLinkPage(x, 18.0f);
        break;
    }

    float bottom = size.height - 16.0f;
    m_ui.TextButton(D2D1::RectF(size.width - 200.0f, bottom - 30.0f, size.width - 112.0f, bottom), L"확인", CMD_SET_OK, 0, true, true);
    m_ui.TextButton(D2D1::RectF(size.width - 104.0f, bottom - 30.0f, size.width - 16.0f, bottom), L"취소", CMD_SET_CANCEL, 0);
    m_frame.Draw(L"설정");
    if (!m_canvas.End())
    {
        InvalidateRect(m_window, nullptr, FALSE);
    }
    if (m_canvas.NeedsFrame())
    {
        SetTimer(m_window, TIMER_FRAME, 10, nullptr);
    }
    else
    {
        KillTimer(m_window, TIMER_FRAME);
    }
}

void CSettingsWindow::DrawStyleCard(const D2D1_RECT_F& rect, CompareStyle style, const wchar_t* name)
{
    const Theme& theme = m_settings.GetTheme();
    float corner = std::min(theme.corner, 6.0f);
    UINT32 edge = theme.border;
    float width = 1.0f;
    float middle = (rect.left + rect.right) / 2.0f;
    float top = rect.top + 12.0f;
    UINT32 changed = theme.wordColor[DIFF_COLOR_MODIFIED];
    UINT32 added = theme.wordColor[DIFF_COLOR_ADDED];

    if (m_settings.style == style)
    {
        edge = theme.accent;
        width = 2.0f;
    }

    // 스타일의 차이가 그림만 보고도 드러나게 한다. 일반은 빈칸을 채워 높이를 맞추고, 연결 띠는 띠로 잇는다.
    m_canvas.FillRect(D2D1::RectF(rect.left + 12.0f, top, middle - 14.0f, top + 10.0f), changed);
    m_canvas.FillRect(D2D1::RectF(middle + 14.0f, top, rect.right - 12.0f, top + 10.0f), changed);
    m_canvas.FillRect(D2D1::RectF(middle + 14.0f, top + 18.0f, rect.right - 12.0f, top + 36.0f), added);
    if (style == STYLE_NORMAL)
    {
        m_canvas.FillRect(D2D1::RectF(rect.left + 12.0f, top + 18.0f, middle - 14.0f, top + 36.0f), theme.gap);
    }
    else
    {
        m_canvas.DrawRibbon(middle - 14.0f, middle + 14.0f, top, top + 10.0f, top, top + 10.0f, changed, changed);
        m_canvas.DrawRibbon(middle - 14.0f, middle + 14.0f, top + 18.0f, top + 19.0f, top + 18.0f, top + 36.0f, added, added);
    }
    m_canvas.DrawText(name, D2D1::RectF(rect.left, rect.bottom - 26.0f, rect.right, rect.bottom - 4.0f), FONT_UI, 12.5f, TEXT_CENTER, theme.text);
    m_canvas.FrameRound(rect, corner, edge, width);
    m_ui.AddHit(rect, CMD_SET_STYLE, style, true, std::wstring());
}

void CSettingsWindow::DrawThemeCard(const D2D1_RECT_F& rect, int index)
{
    const Theme& theme = m_settings.GetTheme();
    const Theme& shown = m_settings.themes[index];
    UINT32 edge = theme.border;
    float width = 1.0f;

    if (index == m_settings.themeIndex)
    {
        edge = theme.accent;
        width = 2.0f;
    }
    m_canvas.FillRect(rect, shown.background);

    // 그 테마의 제목 줄과 창 단추를 작게 보여 준다
    m_canvas.FillRect(D2D1::RectF(rect.left, rect.top, rect.right, rect.top + 9.0f), shown.caption);
    if (shown.captionStyle == CAPTION_MAC || shown.captionStyle == CAPTION_AQUA)
    {
        m_canvas.FillCircle(rect.left + 7.0f, rect.top + 4.5f, 2.2f, 0xFF5F57, 1.0f);
        m_canvas.FillCircle(rect.left + 14.0f, rect.top + 4.5f, 2.2f, 0xFEBC2E, 1.0f);
        m_canvas.FillCircle(rect.left + 21.0f, rect.top + 4.5f, 2.2f, 0x28C840, 1.0f);
    }
    else
    {
        UINT32 close = shown.captionText;
        if (shown.captionStyle == CAPTION_LUNA || shown.captionStyle == CAPTION_AERO)
        {
            close = 0xD9482B;
        }
        m_canvas.FillRect(D2D1::RectF(rect.right - 8.0f, rect.top + 2.5f, rect.right - 4.0f, rect.top + 6.5f), close);
        m_canvas.FillRect(D2D1::RectF(rect.right - 15.0f, rect.top + 2.5f, rect.right - 11.0f, rect.top + 6.5f), shown.captionText);
        m_canvas.FillRect(D2D1::RectF(rect.right - 22.0f, rect.top + 5.5f, rect.right - 18.0f, rect.top + 6.5f), shown.captionText);
    }
    m_canvas.FillRect(D2D1::RectF(rect.left, rect.bottom - 5.0f, rect.right, rect.bottom), shown.statusBack);
    m_canvas.FillRect(D2D1::RectF(rect.left, rect.top + 13.0f, rect.right, rect.top + 20.0f), shown.lineColor[DIFF_COLOR_ADDED]);
    m_canvas.FillRect(D2D1::RectF(rect.left + 8.0f, rect.top + 15.0f, rect.left + 34.0f, rect.top + 18.0f), shown.keyword);
    m_canvas.FillRect(D2D1::RectF(rect.left + 38.0f, rect.top + 15.0f, rect.left + 70.0f, rect.top + 18.0f), shown.string);
    m_canvas.DrawText(shown.name, D2D1::RectF(rect.left + 8.0f, rect.top + 21.0f, rect.right - 2.0f, rect.bottom - 5.0f), FONT_UI, 11.5f, TEXT_LEFT, shown.text);
    m_canvas.FrameRound(rect, 0.0f, edge, width);
    m_ui.AddHit(rect, CMD_SET_THEME, index, true, std::wstring());
}

void CSettingsWindow::DrawViewPage(float x, float y)
{
    const Theme& theme = m_settings.GetTheme();
    std::wstring font = m_settings.codeFont;

    m_ui.Label(L"비교 스타일", x, y, theme.text, 14.0f);
    DrawStyleCard(D2D1::RectF(x, y + 30.0f, x + 170.0f, y + 116.0f), STYLE_NORMAL, L"일반");
    DrawStyleCard(D2D1::RectF(x + 182.0f, y + 30.0f, x + 352.0f, y + 116.0f), STYLE_RIBBON, L"연결 띠");
    m_ui.CheckBox(x + 376.0f, y + 34.0f, L"코드 축소 보기", m_settings.codeMap, CMD_SET_CODE_MAP, 0);
    m_ui.CheckBox(x + 376.0f, y + 60.0f, L"테마에 맞는 창 틀", m_settings.themeFrame, CMD_SET_FRAME, 0);
    m_ui.Label(L"merge 방향", x + 376.0f, y + 91.0f, theme.text, 13.0f);
    m_ui.Combo(D2D1::RectF(x + 446.0f, y + 90.0f, x + 562.0f, y + 114.0f), GetMergeWay(m_settings.newLeft), CMD_SET_NEW_LEFT, 0, std::wstring());

    m_ui.Label(L"테마", x, y + 136.0f, theme.text, 14.0f);
    for (int i = 0; i < static_cast<int>(m_settings.themes.size()); ++i)
    {
        float left = x + (i % 4) * 134.0f;
        float top = y + 164.0f + (i / 4) * 46.0f;
        DrawThemeCard(D2D1::RectF(left, top, left + 126.0f, top + 40.0f), i);
    }

    if (font.empty())
    {
        font = L"자동";
    }
    m_ui.Label(L"코드 글꼴", x, y + 500.0f, theme.text, 13.0f);
    m_ui.Combo(D2D1::RectF(x + 64.0f, y + 500.0f, x + 244.0f, y + 524.0f), font, CMD_SET_FONT, 0, std::wstring());
    m_ui.Label(L"확대", x + 262.0f, y + 500.0f, theme.text, 13.0f);
    m_ui.Combo(D2D1::RectF(x + 294.0f, y + 500.0f, x + 368.0f, y + 524.0f), std::to_wstring(m_settings.zoom) + L"%", CMD_SET_ZOOM, 0, std::wstring());
    m_ui.Label(L"움직임", x + 386.0f, y + 500.0f, theme.text, 13.0f);
    m_ui.Combo(D2D1::RectF(x + 432.0f, y + 500.0f, x + 528.0f, y + 524.0f), MOTION_NAMES[m_settings.motion], CMD_SET_MOTION, 0, std::wstring());
}

void CSettingsWindow::DrawColorPage(float x, float y)
{
    const Theme& theme = m_settings.GetTheme();

    m_ui.Label(theme.name + L" 테마의 차이 색상", x, y, theme.text, 14.0f);
    m_ui.Label(L"줄 배경", x + 110.0f, y + 36.0f, theme.muted, 12.0f);
    m_ui.Label(L"글자 강조", x + 270.0f, y + 36.0f, theme.muted, 12.0f);
    for (int i = 0; i < DIFF_COLOR_COUNT; ++i)
    {
        float top = y + 64.0f + i * 40.0f;
        m_ui.Label(COLOR_NAMES[i], x, top + 3.0f, theme.text, 13.0f);
        for (int part = 0; part < COLOR_PARTS; ++part)
        {
            int index = i * COLOR_PARTS + part;
            float left = x + 110.0f + part * 160.0f;
            wchar_t hex[16] = {};

            swprintf(hex, 16, L"#%06X", GetColor(index));
            D2D1_RECT_F swatch = D2D1::RectF(left, top, left + 44.0f, top + 28.0f);
            m_canvas.FillRound(swatch, std::min(theme.corner, 4.0f), GetColor(index));
            m_canvas.FrameRound(swatch, std::min(theme.corner, 4.0f), theme.border, 1.0f);
            m_ui.AddHit(swatch, CMD_SET_COLOR, index, true, L"색상판에서 고르기");
            m_ui.TextButton(D2D1::RectF(left + 50.0f, top, left + 134.0f, top + 28.0f), hex, CMD_SET_HEX, index);
        }
    }
    m_ui.TextButton(D2D1::RectF(x, y + 278.0f, x + 150.0f, y + 308.0f), L"기본 색으로 되돌리기", CMD_SET_COLOR_RESET, 0);
    m_ui.TextButton(D2D1::RectF(x + 160.0f, y + 278.0f, x + 250.0f, y + 308.0f), L"내보내기", CMD_SET_COLOR_EXPORT, 0);
    m_ui.TextButton(D2D1::RectF(x + 260.0f, y + 278.0f, x + 350.0f, y + 308.0f), L"가져오기", CMD_SET_COLOR_IMPORT, 0);
}

void CSettingsWindow::DrawRulePage(float x, float y)
{
    const Theme& theme = m_settings.GetTheme();
    const DiffOptions& options = m_settings.options;

    m_ui.Label(L"차이로 치지 않을 것", x, y, theme.text, 14.0f);
    m_ui.CheckBox(x, y + 32.0f, L"공백", options.ignoreSpace, CMD_SET_SPACE, 0);
    m_ui.CheckBox(x + 90.0f, y + 32.0f, L"대소문자", options.ignoreCase, CMD_SET_CASE, 0);
    m_ui.CheckBox(x + 200.0f, y + 32.0f, L"주석", options.ignoreComment, CMD_SET_COMMENT, 0);

    m_ui.Label(L"무시할 글자의 정규식", x, y + 76.0f, theme.text, 13.0f);
    m_patterns.columns = { { L"", 0.0f, true } };
    m_patterns.rows.clear();
    for (const std::wstring& pattern : options.ignorePatterns)
    {
        GridRow row;
        row.cells.push_back(pattern);
        m_patterns.rows.push_back(row);
    }
    D2D1_RECT_F list = D2D1::RectF(x, y + 104.0f, x + 430.0f, y + 204.0f);
    m_patterns.Draw(m_ui, list, CMD_SET_PATTERN);
    m_canvas.FrameRound(list, 0.0f, theme.border, 1.0f);
    m_ui.TextButton(D2D1::RectF(x + 440.0f, y + 104.0f, x + 520.0f, y + 132.0f), L"추가", CMD_SET_PATTERN_ADD, 0);
    m_ui.TextButton(D2D1::RectF(x + 440.0f, y + 138.0f, x + 520.0f, y + 166.0f), L"빼기", CMD_SET_PATTERN_REMOVE, 0, m_patterns.selected >= 0 && m_patterns.selected < static_cast<int>(m_patterns.rows.size()));

    m_ui.Label(L"같은 것으로 볼 이름", x, y + 222.0f, theme.text, 13.0f);
    m_renames.columns = { { L"", 0.0f, true } };
    m_renames.rows.clear();
    for (const RenamePair& rename : options.renames)
    {
        GridRow row;
        row.cells.push_back(rename.from + L"  =  " + rename.to);
        m_renames.rows.push_back(row);
    }
    list = D2D1::RectF(x, y + 250.0f, x + 430.0f, y + 350.0f);
    m_renames.Draw(m_ui, list, CMD_SET_RENAME);
    m_canvas.FrameRound(list, 0.0f, theme.border, 1.0f);
    m_ui.TextButton(D2D1::RectF(x + 440.0f, y + 250.0f, x + 520.0f, y + 278.0f), L"추가", CMD_SET_RENAME_ADD, 0);
    m_ui.TextButton(D2D1::RectF(x + 440.0f, y + 284.0f, x + 520.0f, y + 312.0f), L"빼기", CMD_SET_RENAME_REMOVE, 0, m_renames.selected >= 0 && m_renames.selected < static_cast<int>(m_renames.rows.size()));

    m_ui.CheckBox(x, y + 370.0f, L"다른 곳으로 옮겨진 줄 찾기", options.findMoves, CMD_SET_MOVES, 0);
    m_ui.CheckBox(x, y + 402.0f, L"폴더 비교에서 빌드 산출물과 .git 빼기", m_settings.skipBuildFiles, CMD_SET_SKIP, 0);
}

void CSettingsWindow::DrawEditPage(float x, float y)
{
    m_ui.Label(L"편집", x, y, m_settings.GetTheme().text, 14.0f);
    m_ui.CheckBox(x, y + 32.0f, L"편집 잠금", m_settings.editLock, CMD_SET_LOCK, 0);
    m_ui.CheckBox(x, y + 64.0f, L"다른 프로그램이 파일을 바꾸면 묻지 않고 다시 읽기", m_settings.autoReload, CMD_SET_AUTO_RELOAD, 0);
    m_ui.Label(L"저장", x, y + 112.0f, m_settings.GetTheme().text, 14.0f);
    m_ui.CheckBox(x, y + 144.0f, L"덮어쓰기 전의 파일을 백업", m_settings.makeBackup, CMD_SET_BACKUP, 0);
    m_ui.TextButton(D2D1::RectF(x, y + 178.0f, x + 130.0f, y + 208.0f), L"백업 폴더 열기", CMD_SET_BACKUP_FOLDER, 0);
    m_ui.Label(L"merge 기록", x, y + 236.0f, m_settings.GetTheme().text, 14.0f);
    m_ui.CheckBox(x, y + 268.0f, L"무엇을 합쳤는지 기록하고 표시", m_settings.mergeLog, CMD_SET_MERGE_LOG, 0);
    m_ui.TextButton(D2D1::RectF(x, y + 302.0f, x + 130.0f, y + 332.0f), L"기록 모두 지우기", CMD_SET_MERGE_LOG_CLEAR, 0);
}

void CSettingsWindow::DrawLinkPage(float x, float y)
{
    m_ui.Label(L"탐색기", x, y, m_settings.GetTheme().text, 14.0f);
    if (IsShellPackageInstalled())
    {
        m_ui.Label(L"설치 프로그램이 우클릭 메뉴에 등록했습니다", x, y + 32.0f, m_settings.GetTheme().muted, 13.0f);
    }
    else
    {
        m_ui.CheckBox(x, y + 32.0f, L"파일과 폴더의 우클릭 메뉴에 표시", m_shell, CMD_SET_SHELL, 0);
    }
    m_ui.Label(L"Git", x, y + 80.0f, m_settings.GetTheme().text, 14.0f);
    m_ui.TextButton(D2D1::RectF(x, y + 112.0f, x + 230.0f, y + 142.0f), L"비교와 병합 도구로 등록", CMD_SET_GIT_TOOL, 0);
}

int CSettingsWindow::ShowMenu(HMENU menu, const D2D1_RECT_F& rect)
{
    MenuPlace place;
    POINT top = m_canvas.ToPixel(rect.left, rect.top - 2.0f);

    place.point = m_canvas.ToPixel(rect.left, rect.bottom + 2.0f);
    place.width = static_cast<int>((rect.right - rect.left) * m_canvas.GetScale());
    ClientToScreen(m_window, &place.point);
    ClientToScreen(m_window, &top);
    place.above = top.y;
    int choice = ShowThemeMenu(m_window, m_settings, menu, place);
    DestroyMenu(menu);
    return choice;
}

static int CALLBACK AddFontName(const LOGFONTW* font, const TEXTMETRICW*, DWORD, LPARAM param)
{
    std::vector<std::wstring>* names = reinterpret_cast<std::vector<std::wstring>*>(param);
    bool isFixed = (font->lfPitchAndFamily & 3) == FIXED_PITCH;

    // @ 로 시작하는 이름은 세로쓰기용이다. 같은 글꼴이 언어마다 되풀이해 나오므로 중복도 거른다.
    if (isFixed && font->lfFaceName[0] != L'@' && std::find(names->begin(), names->end(), font->lfFaceName) == names->end())
    {
        names->push_back(font->lfFaceName);
    }
    return 1;
}

void CSettingsWindow::ChooseFont(const D2D1_RECT_F& rect)
{
    std::vector<std::wstring> names;
    LOGFONTW filter = {};
    HDC dc = GetDC(m_window);
    HMENU menu = CreatePopupMenu();

    filter.lfCharSet = DEFAULT_CHARSET;
    EnumFontFamiliesExW(dc, &filter, AddFontName, reinterpret_cast<LPARAM>(&names), 0);
    ReleaseDC(m_window, dc);
    std::sort(names.begin(), names.end());

    AppendMenuW(menu, MF_STRING, 1, L"자동");
    for (size_t i = 0; i < names.size(); ++i)
    {
        AppendMenuW(menu, MF_STRING, i + 2, names[i].c_str());
    }

    int choice = ShowMenu(menu, rect);
    if (choice == 1)
    {
        m_settings.codeFont.clear();
        Preview();
    }
    if (choice > 1)
    {
        m_settings.codeFont = names[choice - 2];
        Preview();
    }
}

void CSettingsWindow::PickColor(int index)
{
    static COLORREF custom[16] = {};
    UINT32& color = GetColor(index);
    CHOOSECOLORW dialog = {};

    // Windows 의 색 순서는 BGR 이라 빨강과 파랑을 바꿔 준다
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = m_window;
    dialog.rgbResult = RGB((color >> 16) & 0xFF, (color >> 8) & 0xFF, color & 0xFF);
    dialog.lpCustColors = custom;
    dialog.Flags = CC_FULLOPEN | CC_RGBINIT;
    if (ChooseColorW(&dialog))
    {
        color = (GetRValue(dialog.rgbResult) << 16) | (GetGValue(dialog.rgbResult) << 8) | GetBValue(dialog.rgbResult);
        Preview();
    }
}

void CSettingsWindow::TypeColor(int index)
{
    wchar_t hex[16] = {};
    swprintf(hex, 16, L"%06X", GetColor(index));

    std::wstring text = hex;
    if (!AskText(m_window, L"색상 입력", L"RRGGBB 여섯 자리", text))
    {
        return;
    }
    if (!text.empty() && text[0] == L'#')
    {
        text.erase(0, 1);
    }

    wchar_t* end = nullptr;
    unsigned long value = wcstoul(text.c_str(), &end, 16);
    if (text.size() != 6 || *end != L'\0')
    {
        MessageBoxW(m_window, L"0에서 9, A에서 F까지의 글자 여섯 개로 적어 주십시오. 예: E1EFFC", L"AdvancedMerge", MB_ICONWARNING);
        return;
    }
    GetColor(index) = static_cast<UINT32>(value);
    Preview();
}

void CSettingsWindow::AddPattern()
{
    std::wstring pattern;

    if (!AskText(m_window, L"무시할 글자", L"정규식 (예: \\d{4}-\\d{2}-\\d{2})", pattern) || pattern.empty())
    {
        return;
    }
    if (!CDiffEngine::IsValidPattern(pattern))
    {
        MessageBoxW(m_window, L"올바른 정규식이 아닙니다.", L"AdvancedMerge", MB_ICONWARNING);
        return;
    }
    m_settings.options.ignorePatterns.push_back(pattern);
    Preview();
}

void CSettingsWindow::AddRename()
{
    std::wstring text;

    if (!AskText(m_window, L"같은 것으로 볼 이름", L"옛 이름=새 이름", text) || text.empty())
    {
        return;
    }

    size_t equal = text.find(L'=');
    RenamePair rename;
    if (equal != std::wstring::npos)
    {
        rename.from = text.substr(0, equal);
        rename.to = text.substr(equal + 1);
        rename.from.erase(rename.from.find_last_not_of(L' ') + 1);
        rename.to.erase(0, rename.to.find_first_not_of(L' '));
    }
    if (rename.from.empty() || rename.to.empty())
    {
        MessageBoxW(m_window, L"옛 이름=새 이름 모양으로 적어 주십시오.", L"AdvancedMerge", MB_ICONWARNING);
        return;
    }
    m_settings.options.renames.push_back(rename);
    Preview();
}

void CSettingsWindow::ExportColor()
{
    std::wstring path = AskSaveFile(m_window, m_settings.GetTheme().name + L".ini", L"색상 파일 (*.ini)\0*.ini\0");

    if (!path.empty() && !ExportColors(path, m_settings.GetTheme()))
    {
        MessageBoxW(m_window, L"저장하지 못했습니다.", L"AdvancedMerge", MB_ICONWARNING);
    }
}

void CSettingsWindow::ImportColor()
{
    std::wstring path = AskOpenFile(m_window, L"색상 파일");

    if (path.empty())
    {
        return;
    }
    if (!ImportColors(path, m_settings.themes[m_settings.themeIndex]))
    {
        MessageBoxW(m_window, L"색상 파일이 아닙니다.", L"AdvancedMerge", MB_ICONWARNING);
        return;
    }
    Preview();
}

// git difftool 과 git mergetool 이 이 프로그램을 띄우도록 사용자 설정에 적는다
void CSettingsWindow::RegisterGitTool()
{
    std::wstring exe(32768, L'\0');
    exe.resize(GetModuleFileNameW(nullptr, &exe[0], static_cast<DWORD>(exe.size())));
    std::replace(exe.begin(), exe.end(), L'\\', L'/');

    // Git 은 옛것과 새것의 순서로 넘겨준다. 왼쪽을 최신본으로 쓰면 순서를 바꿔 등록한다.
    std::wstring files = L"\"$LOCAL\" \"$REMOTE\"";
    if (m_settings.newLeft)
    {
        files = L"\"$REMOTE\" \"$LOCAL\"";
    }

    const std::wstring entries[][2] =
    {
        { L"diff.tool", L"advancedmerge" },
        { L"difftool.prompt", L"false" },
        { L"difftool.advancedmerge.cmd", L"\"" + exe + L"\" --wait " + files },
        { L"merge.tool", L"advancedmerge" },
        { L"mergetool.advancedmerge.cmd", L"\"" + exe + L"\" --merge \"$LOCAL\" \"$BASE\" \"$REMOTE\" --output \"$MERGED\"" },
        { L"mergetool.advancedmerge.trustExitCode", L"true" }
    };

    if (MessageBoxW(m_window, L"내 Git 설정의 비교 도구와 병합 도구를 AdvancedMerge로 바꿉니다.", L"AdvancedMerge", MB_OKCANCEL | MB_ICONQUESTION) != IDOK)
    {
        return;
    }
    for (const std::wstring (&entry)[2] : entries)
    {
        if (RunProcess(L"git", { L"config", L"--global", entry[0], entry[1] }, std::wstring()).exitCode != 0)
        {
            MessageBoxW(m_window, L"등록하지 못했습니다. Git for Windows가 설치되어 있는지 확인해 주십시오.", L"AdvancedMerge", MB_ICONWARNING);
            return;
        }
    }
    MessageBoxW(m_window, L"등록했습니다. git difftool 과 git mergetool 로 쓸 수 있습니다.", L"AdvancedMerge", MB_ICONINFORMATION);
}

void CSettingsWindow::OnCommand(int command, int value, const D2D1_RECT_F& rect)
{
    DiffOptions& options = m_settings.options;

    switch (command)
    {
    case CMD_SET_PAGE:
        m_page = value;
        break;
    case CMD_SET_STYLE:
        m_settings.style = static_cast<CompareStyle>(value);
        Preview();
        break;
    case CMD_SET_THEME:
        m_settings.themeIndex = value;
        Preview();
        break;
    case CMD_SET_FONT:
        ChooseFont(rect);
        break;
    case CMD_SET_ZOOM:
    {
        HMENU menu = CreatePopupMenu();
        for (int zoom : { 80, 90, 100, 110, 125, 150, 175, 200 })
        {
            AppendMenuW(menu, MF_STRING, zoom, (std::to_wstring(zoom) + L"%").c_str());
        }
        int choice = ShowMenu(menu, rect);
        if (choice > 0)
        {
            m_settings.zoom = choice;
            Preview();
        }
        break;
    }
    case CMD_SET_COLOR:
        PickColor(value);
        break;
    case CMD_SET_HEX:
        TypeColor(value);
        break;
    case CMD_SET_COLOR_RESET:
        for (int i = 0; i < DIFF_COLOR_COUNT; ++i)
        {
            const Theme& standard = GetThemes()[m_settings.themeIndex];
            m_settings.themes[m_settings.themeIndex].lineColor[i] = standard.lineColor[i];
            m_settings.themes[m_settings.themeIndex].wordColor[i] = standard.wordColor[i];
        }
        Preview();
        break;
    case CMD_SET_SPACE:
        options.ignoreSpace = !options.ignoreSpace;
        Preview();
        break;
    case CMD_SET_CASE:
        options.ignoreCase = !options.ignoreCase;
        Preview();
        break;
    case CMD_SET_COMMENT:
        options.ignoreComment = !options.ignoreComment;
        Preview();
        break;
    case CMD_SET_MOVES:
        options.findMoves = !options.findMoves;
        Preview();
        break;
    case CMD_SET_SKIP:
        m_settings.skipBuildFiles = !m_settings.skipBuildFiles;
        break;
    case CMD_SET_PATTERN:
        m_patterns.selected = value;
        break;
    case CMD_SET_PATTERN_ADD:
        AddPattern();
        break;
    case CMD_SET_PATTERN_REMOVE:
        options.ignorePatterns.erase(options.ignorePatterns.begin() + m_patterns.selected);
        m_patterns.selected = -1;
        Preview();
        break;
    case CMD_SET_RENAME:
        m_renames.selected = value;
        break;
    case CMD_SET_RENAME_ADD:
        AddRename();
        break;
    case CMD_SET_RENAME_REMOVE:
        options.renames.erase(options.renames.begin() + m_renames.selected);
        m_renames.selected = -1;
        Preview();
        break;
    case CMD_SET_CODE_MAP:
        m_settings.codeMap = !m_settings.codeMap;
        Preview();
        break;
    case CMD_SET_FRAME:
        m_settings.themeFrame = !m_settings.themeFrame;
        Preview();
        break;
    case CMD_SET_NEW_LEFT:
    {
        HMENU menu = CreatePopupMenu();
        AppendMenuW(menu, MF_STRING, 1, GetMergeWay(true));
        AppendMenuW(menu, MF_STRING, 2, GetMergeWay(false));
        CheckMenuItem(menu, 2 - static_cast<int>(m_settings.newLeft), MF_BYCOMMAND | MF_CHECKED);
        int way = ShowMenu(menu, rect);
        if (way != 0)
        {
            m_settings.newLeft = way == 1;
            Preview();
        }
        break;
    }
    case CMD_SET_MOTION:
    {
        HMENU menu = CreatePopupMenu();
        for (int i = MOTION_OFF; i <= MOTION_FULL; ++i)
        {
            AppendMenuW(menu, MF_STRING, i + 1, MOTION_NAMES[i]);
        }
        int choice = ShowMenu(menu, rect);
        if (choice > 0)
        {
            m_settings.motion = static_cast<MotionLevel>(choice - 1);
            Preview();
        }
        break;
    }
    case CMD_SET_AUTO_RELOAD:
        m_settings.autoReload = !m_settings.autoReload;
        break;
    case CMD_SET_MERGE_LOG:
        m_settings.mergeLog = !m_settings.mergeLog;
        Preview();
        break;
    case CMD_SET_MERGE_LOG_CLEAR:
        if (MessageBoxW(m_window, L"모든 파일의 merge 기록을 지웁니다. 소스 파일은 바뀌지 않습니다.", L"AdvancedMerge", MB_OKCANCEL | MB_ICONQUESTION) == IDOK)
        {
            Settings on = m_settings;
            on.mergeLog = true;
            UpdateMergeFolder(on);
            CMergeLog::Clean(0);
            UpdateMergeFolder(m_settings);
        }
        break;
    case CMD_SET_COLOR_EXPORT:
        ExportColor();
        break;
    case CMD_SET_COLOR_IMPORT:
        ImportColor();
        break;
    case CMD_SET_LOCK:
        m_settings.editLock = !m_settings.editLock;
        Preview();
        break;
    case CMD_SET_BACKUP:
        m_settings.makeBackup = !m_settings.makeBackup;
        break;
    case CMD_SET_BACKUP_FOLDER:
    {
        std::wstring folder = GetDataFolder() + L"\\backup";
        CreateDirectoryW(folder.c_str(), nullptr);
        ShellExecuteW(m_window, L"open", folder.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        break;
    }
    case CMD_SET_SHELL:
        m_shell = !m_shell;
        break;
    case CMD_SET_GIT_TOOL:
        RegisterGitTool();
        break;
    case CMD_SET_OK:
        // 우클릭 메뉴는 레지스트리를 바꾸는 일이라 미리 보기에 넣지 않고 확인을 눌렀을 때만 적용한다
        if (m_shell && !RegisterShellMenu())
        {
            MessageBoxW(m_window, L"우클릭 메뉴를 등록하지 못했습니다.", L"AdvancedMerge", MB_ICONWARNING);
            return;
        }
        if (!m_shell && IsShellMenuRegistered())
        {
            UnregisterShellMenu();
        }
        m_accepted = true;
        DestroyWindow(m_window);
        return;
    case CMD_SET_CANCEL:
        DestroyWindow(m_window);
        return;
    }
    InvalidateRect(m_window, nullptr, FALSE);
}

LRESULT CALLBACK CSettingsWindow::WindowProc(HWND window, UINT message, WPARAM wp, LPARAM lp)
{
    CSettingsWindow* self = reinterpret_cast<CSettingsWindow*>(GetWindowLongPtrW(window, GWLP_USERDATA));

    if (message == WM_NCCREATE)
    {
        self = static_cast<CSettingsWindow*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
        self->m_window = window;
        self->m_frame.Attach(window);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    if (self == nullptr)
    {
        return DefWindowProcW(window, message, wp, lp);
    }

    D2D1_POINT_2F mouse = self->m_canvas.FromPixel(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
    float x = mouse.x;
    float y = mouse.y;
    LRESULT frame = 0;
    if (self->m_frame.OnMessage(message, wp, lp, frame))
    {
        return frame;
    }
    switch (message)
    {
    case WM_CREATE:
        self->m_canvas.Create(window);
        self->ApplyCaption();
        return 0;

    case WM_SIZE:
        self->m_canvas.Resize();
        return 0;

    case WM_ERASEBKGND:
        return 1;

    case WM_PAINT:
    {
        PAINTSTRUCT paint = {};
        BeginPaint(window, &paint);
        self->Draw();
        EndPaint(window, &paint);
        return 0;
    }

    case WM_TIMER:
        InvalidateRect(window, nullptr, FALSE);
        return 0;

    case WM_MOUSEMOVE:
        self->m_ui.SetMouse(x, y);
        InvalidateRect(window, nullptr, FALSE);
        return 0;

    case WM_LBUTTONDOWN:
    case WM_LBUTTONDBLCLK:
    {
        const UiHit* found = self->m_ui.Find(x, y);
        if (found != nullptr && found->enabled)
        {
            // 명령을 처리하는 동안 다시 그려지면 목록이 바뀌므로 복사해 두고 쓴다
            UiHit hit = *found;
            self->m_ui.Press(hit, x, y);
            InvalidateRect(window, nullptr, FALSE);
            self->OnCommand(hit.command, hit.value, hit.rect);
        }
        return 0;
    }

    case WM_KEYDOWN:
        if (wp == VK_ESCAPE)
        {
            self->OnCommand(CMD_SET_CANCEL, 0, D2D1::RectF(0.0f, 0.0f, 0.0f, 0.0f));
        }
        if (wp == VK_RETURN)
        {
            self->OnCommand(CMD_SET_OK, 0, D2D1::RectF(0.0f, 0.0f, 0.0f, 0.0f));
        }
        return 0;

    case WM_CLOSE:
        DestroyWindow(window);
        return 0;

    case WM_DESTROY:
        // 주 창을 먼저 살려 두지 않으면 다른 프로그램이 앞으로 튀어나온다
        EnableWindow(self->m_owner, TRUE);
        self->m_window = nullptr;
        return 0;
    }
    return DefWindowProcW(window, message, wp, lp);
}

bool CSettingsWindow::Run()
{
    WNDCLASSW wc = {};
    wc.lpfnWndProc = WindowProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = CLASS_NAME;
    RegisterClassW(&wc);

    float scale = GetDpiForWindow(m_owner) / 96.0f;
    DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
    RECT size = { 0, 0, static_cast<LONG>(WINDOW_WIDTH * scale), static_cast<LONG>(WINDOW_HEIGHT * scale) };
    RECT owner = {};
    AdjustWindowRectEx(&size, style, FALSE, 0);
    GetWindowRect(m_owner, &owner);

    int width = size.right - size.left;
    int height = size.bottom - size.top;
    m_shell = IsShellMenuRegistered();
    EnableWindow(m_owner, FALSE);
    CreateWindowExW(0, CLASS_NAME, L"설정", style | WS_VISIBLE, (owner.left + owner.right - width) / 2, (owner.top + owner.bottom - height) / 2, width, height, m_owner, nullptr, wc.hInstance, this);

    MSG message = {};
    while (m_window != nullptr && GetMessageW(&message, nullptr, 0, 0) > 0)
    {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }

    // 설정 창이 떠 있는 동안 프로그램 종료가 요청되면 바깥 반복문에도 알려야 한다
    if (message.message == WM_QUIT)
    {
        PostQuitMessage(static_cast<int>(message.wParam));
    }
    SetForegroundWindow(m_owner);
    if (!m_accepted)
    {
        m_settings = m_backup;
    }
    SendMessageW(m_owner, WM_SETTINGS_PREVIEW, 0, 0);
    return m_accepted;
}

bool ShowSettingsWindow(HWND owner, Settings& settings)
{
    CSettingsWindow window(owner, settings);
    return window.Run();
}
