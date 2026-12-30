// 주 창의 구현

#include "MainWindow.h"

#include "SettingsWindow.h"
#include "../../res/resource.h"

#include <commctrl.h>
#include <commdlg.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <windowsx.h>

#include <algorithm>

static const wchar_t CLASS_NAME[] = L"AdvancedMergeMain";
static const wchar_t APP_NAME[] = L"AdvancedMerge";

static const float TOOL_HEIGHT = 46.0f;
static const float PATH_HEIGHT = 40.0f;
static const float STATUS_HEIGHT = 28.0f;

enum CommandId
{
    CMD_NONE = 0,
    CMD_VIEW_ALL = 1000,
    CMD_VIEW_DIFF,
    CMD_VIEW_CONTEXT,
    CMD_PREVIOUS,
    CMD_NEXT,
    CMD_COPY_LEFT,
    CMD_COPY_RIGHT,
    CMD_UNDO,
    CMD_REDO,
    CMD_STYLE_NORMAL,
    CMD_STYLE_RIBBON,
    CMD_RULE,
    CMD_THEME,
    CMD_SETTINGS,
    CMD_SAVE,
    CMD_BROWSE_LEFT,
    CMD_BROWSE_RIGHT,
    CMD_SWAP,
    CMD_RELOAD,
    CMD_COPY_TEXT,
    CMD_IGNORE_SPACE,
    CMD_IGNORE_CASE,
    CMD_IGNORE_COMMENT,

    // 테마 메뉴는 테마 수만큼 번호를 이어서 쓴다
    CMD_THEME_FIRST = 2000
};

static COLORREF ToColorRef(UINT32 color)
{
    return RGB((color >> 16) & 0xFF, (color >> 8) & 0xFF, color & 0xFF);
}

static std::wstring GetFileName(const std::wstring& path)
{
    size_t slash = path.find_last_of(L"\\/");

    if (slash == std::wstring::npos)
    {
        return path;
    }
    return path.substr(slash + 1);
}

// 탐색기에서 "경로로 복사" 한 글자에는 따옴표가 붙어 있다. 공백과 함께 떼어낸다.
static std::wstring CleanPath(const std::wstring& text)
{
    size_t begin = text.find_first_not_of(L" \t\"");
    size_t end = text.find_last_not_of(L" \t\"");

    if (begin == std::wstring::npos)
    {
        return std::wstring();
    }
    return text.substr(begin, end - begin + 1);
}

CMainWindow::CMainWindow() : m_view(m_canvas, m_document, m_settings)
{
    LoadSettings(m_settings);
    m_document.SetOptions(m_settings.options);
}

bool CMainWindow::Create(int show)
{
    HINSTANCE instance = GetModuleHandleW(nullptr);
    WNDCLASSEXW wc = {};

    wc.cbSize = sizeof(wc);
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = WindowProc;
    wc.hInstance = instance;
    wc.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(IDI_APP));
    wc.hIconSm = wc.hIcon;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = CLASS_NAME;
    if (RegisterClassExW(&wc) == 0)
    {
        return false;
    }

    // WS_CLIPCHILDREN 이 없으면 경로 입력 칸 위에 배경이 덧그려져 깜빡인다
    HWND window = CreateWindowExW(WS_EX_ACCEPTFILES, CLASS_NAME, APP_NAME, WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT, m_settings.windowWidth, m_settings.windowHeight, nullptr, nullptr, instance, this);
    if (window == nullptr)
    {
        return false;
    }

    ACCEL keys[] =
    {
        { FVIRTKEY | FCONTROL, 'S', CMD_SAVE },
        { FVIRTKEY | FCONTROL, 'W', CMD_SWAP },
        { FVIRTKEY | FCONTROL, '1', CMD_VIEW_ALL },
        { FVIRTKEY | FCONTROL, '2', CMD_VIEW_DIFF },
        { FVIRTKEY | FCONTROL, '3', CMD_VIEW_CONTEXT },
        { FVIRTKEY, VK_F5, CMD_RELOAD },
        { FVIRTKEY, VK_F7, CMD_PREVIOUS },
        { FVIRTKEY, VK_F8, CMD_NEXT },
        { FVIRTKEY | FALT, VK_LEFT, CMD_COPY_LEFT },
        { FVIRTKEY | FALT, VK_RIGHT, CMD_COPY_RIGHT }
    };
    m_accelerators = CreateAcceleratorTableW(keys, ARRAYSIZE(keys));

    if (m_settings.maximized && show == SW_SHOWNORMAL)
    {
        show = SW_SHOWMAXIMIZED;
    }
    ShowWindow(window, show);
    return true;
}

int CMainWindow::Run()
{
    MSG message = {};

    while (GetMessageW(&message, nullptr, 0, 0) > 0)
    {
        if (!TranslateAcceleratorW(m_window, m_accelerators, &message))
        {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
    }
    DestroyAcceleratorTable(m_accelerators);
    return static_cast<int>(message.wParam);
}

LRESULT CALLBACK CMainWindow::WindowProc(HWND window, UINT message, WPARAM wp, LPARAM lp)
{
    CMainWindow* self = reinterpret_cast<CMainWindow*>(GetWindowLongPtrW(window, GWLP_USERDATA));

    if (message == WM_NCCREATE)
    {
        self = static_cast<CMainWindow*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
        self->m_window = window;
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    if (self == nullptr)
    {
        return DefWindowProcW(window, message, wp, lp);
    }
    return self->OnMessage(message, wp, lp);
}

// 경로 칸에서 Enter 를 누르면 그 파일을 연다. 표준 입력 칸은 Enter 를 알려 주지 않아 직접 받는다.
LRESULT CALLBACK CMainWindow::EditProc(HWND window, UINT message, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR data)
{
    CMainWindow* self = reinterpret_cast<CMainWindow*>(data);
    Side side = static_cast<Side>(id);

    if (message == WM_KEYDOWN && wp == VK_RETURN)
    {
        std::wstring text(GetWindowTextLengthW(window) + 1, L'\0');
        GetWindowTextW(window, &text[0], static_cast<int>(text.size()));
        text.resize(wcslen(text.c_str()));
        if (self->OpenSide(side, CleanPath(text)))
        {
            SetFocus(self->m_window);
        }
        return 0;
    }
    if (message == WM_KEYDOWN && wp == VK_ESCAPE)
    {
        SetWindowTextW(window, self->m_document.GetFile(side).GetPath().c_str());
        SetFocus(self->m_window);
        return 0;
    }

    // Enter 와 Esc 의 글자 입력까지 막아야 경고음이 나지 않는다
    if (message == WM_CHAR && (wp == VK_RETURN || wp == VK_ESCAPE))
    {
        return 0;
    }
    return DefSubclassProc(window, message, wp, lp);
}

LRESULT CMainWindow::OnMessage(UINT message, WPARAM wp, LPARAM lp)
{
    float x = GET_X_LPARAM(lp) / m_canvas.GetScale();
    float y = GET_Y_LPARAM(lp) / m_canvas.GetScale();

    switch (message)
    {
    case WM_CREATE:
        OnCreate();
        return 0;

    case WM_SIZE:
        m_canvas.Resize();
        Layout();
        InvalidateRect(m_window, nullptr, FALSE);
        return 0;

    case WM_DPICHANGED:
    {
        const RECT* rect = reinterpret_cast<const RECT*>(lp);
        SetWindowPos(m_window, nullptr, rect->left, rect->top, rect->right - rect->left, rect->bottom - rect->top, SWP_NOZORDER | SWP_NOACTIVATE);
        m_canvas.Resize();
        m_view.ClearCache();
        ApplyTheme();
        return 0;
    }

    case WM_GETMINMAXINFO:
        reinterpret_cast<MINMAXINFO*>(lp)->ptMinTrackSize.x = static_cast<LONG>(900 * m_canvas.GetScale());
        reinterpret_cast<MINMAXINFO*>(lp)->ptMinTrackSize.y = static_cast<LONG>(400 * m_canvas.GetScale());
        return 0;

    case WM_ERASEBKGND:
        return 1;

    case WM_PAINT:
        OnPaint();
        return 0;

    case WM_CTLCOLOREDIT:
        SetTextColor(reinterpret_cast<HDC>(wp), ToColorRef(m_settings.GetTheme().text));
        SetBkColor(reinterpret_cast<HDC>(wp), ToColorRef(m_settings.GetTheme().background));
        return reinterpret_cast<LRESULT>(m_editBrush);

    case WM_COMMAND:
        // 입력 칸의 알림은 lp 에 창 핸들이 들어 있으므로 명령과 구분한다
        if (lp == 0)
        {
            OnCommand(LOWORD(wp));
        }
        return 0;

    case WM_KEYDOWN:
        OnKeyDown(wp);
        return 0;

    case WM_LBUTTONDOWN:
    case WM_LBUTTONDBLCLK:
        SetFocus(m_window);
        OnMouseDown(x, y);
        return 0;

    case WM_LBUTTONUP:
        m_view.OnMouseUp();
        ReleaseCapture();
        return 0;

    case WM_RBUTTONUP:
        OnContextMenu(x, y);
        return 0;

    case WM_MOUSEMOVE:
    {
        int hover = CMD_NONE;

        if (!m_tracking)
        {
            TRACKMOUSEEVENT track = { sizeof(track), TME_LEAVE, m_window, 0 };
            TrackMouseEvent(&track);
            m_tracking = true;
        }
        for (const ToolButton& button : m_buttons)
        {
            if (button.enabled && x >= button.rect.left && x < button.rect.right && y >= button.rect.top && y < button.rect.bottom)
            {
                hover = button.command;
            }
        }
        if (hover != m_hoverCommand)
        {
            m_hoverCommand = hover;
            InvalidateRect(m_window, nullptr, FALSE);
        }
        if (m_view.OnMouseMove(x, y, (wp & MK_LBUTTON) != 0) != VIEW_ACTION_NONE)
        {
            InvalidateRect(m_window, nullptr, FALSE);
        }
        return 0;
    }

    case WM_MOUSELEAVE:
        m_tracking = false;
        m_hoverCommand = CMD_NONE;
        m_view.OnMouseLeave();
        InvalidateRect(m_window, nullptr, FALSE);
        return 0;

    case WM_MOUSEWHEEL:
    {
        float notches = GET_WHEEL_DELTA_WPARAM(wp) / static_cast<float>(WHEEL_DELTA);
        if (GET_KEYSTATE_WPARAM(wp) & MK_SHIFT)
        {
            m_view.ScrollSide(-notches * 60.0f);
        }
        else
        {
            m_view.ScrollBy(-notches * 3.0f);
        }
        InvalidateRect(m_window, nullptr, FALSE);
        return 0;
    }

    case WM_MOUSEHWHEEL:
        m_view.ScrollSide(GET_WHEEL_DELTA_WPARAM(wp) / static_cast<float>(WHEEL_DELTA) * 60.0f);
        InvalidateRect(m_window, nullptr, FALSE);
        return 0;

    case WM_DROPFILES:
        OnDropFiles(reinterpret_cast<HDROP>(wp));
        return 0;

    case WM_SETTINGS_PREVIEW:
        ApplyTheme();
        return 0;

    case WM_ACTIVATE:
        // 활성화 처리 중에 메시지 상자를 띄우면 창 순서가 꼬이므로 잠시 뒤로 미룬다
        if (LOWORD(wp) != WA_INACTIVE)
        {
            PostMessageW(m_window, WM_APP + 2, 0, 0);
        }
        return 0;

    case WM_APP + 2:
        CheckDiskChange();
        return 0;

    case WM_CLOSE:
        if (ConfirmDiscard())
        {
            WINDOWPLACEMENT place = { sizeof(place), 0, 0, {}, {}, {} };
            GetWindowPlacement(m_window, &place);
            m_settings.maximized = place.showCmd == SW_SHOWMAXIMIZED;
            m_settings.windowWidth = place.rcNormalPosition.right - place.rcNormalPosition.left;
            m_settings.windowHeight = place.rcNormalPosition.bottom - place.rcNormalPosition.top;
            SaveSettings(m_settings);
            DestroyWindow(m_window);
        }
        return 0;

    case WM_DESTROY:
        DeleteObject(m_editFont);
        DeleteObject(m_editBrush);

        // 버전 관리 도구가 결과를 알 수 있도록 같으면 0, 다르면 1을 돌려준다
        PostQuitMessage(static_cast<int>(!m_document.GetHunks().empty()));
        return 0;
    }
    return DefWindowProcW(m_window, message, wp, lp);
}

void CMainWindow::OnCreate()
{
    if (!m_canvas.Create(m_window))
    {
        MessageBoxW(m_window, L"화면을 준비하지 못했습니다. 그래픽 드라이버를 확인해 주십시오.", APP_NAME, MB_ICONERROR);
        return;
    }

    for (int side = SIDE_LEFT; side < SIDE_COUNT; ++side)
    {
        m_edits[side] = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, 0, 0, 0, 0, m_window, nullptr, nullptr, nullptr);
        SetWindowSubclass(m_edits[side], EditProc, side, reinterpret_cast<DWORD_PTR>(this));
        SendMessageW(m_edits[side], EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(L"경로를 입력하거나 파일을 끌어 놓으십시오"));
        SendMessageW(m_edits[side], EM_LIMITTEXT, 32767, 0);
    }
    ApplyTheme();
}

// 테마나 화면 배율이 바뀐 뒤 색과 글꼴에 의존하는 것을 모두 다시 만든다
void CMainWindow::ApplyTheme()
{
    const Theme& theme = m_settings.GetTheme();
    BOOL dark = FALSE;

    if (theme.dark)
    {
        dark = TRUE;
    }
    DwmSetWindowAttribute(m_window, 20, &dark, sizeof(dark));

    HFONT oldFont = m_editFont;
    m_editFont = CreateFontW(-static_cast<int>(13.0f * m_canvas.GetScale()), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"맑은 고딕");
    for (HWND edit : m_edits)
    {
        SendMessageW(edit, WM_SETFONT, reinterpret_cast<WPARAM>(m_editFont), TRUE);
        InvalidateRect(edit, nullptr, TRUE);
    }
    DeleteObject(oldFont);
    DeleteObject(m_editBrush);
    m_editBrush = CreateSolidBrush(ToColorRef(theme.background));

    m_view.ClearCache();
    Refresh();
}

// 문서나 설정이 바뀐 뒤 화면 전체를 맞춘다
void CMainWindow::Refresh()
{
    m_view.Update();
    Layout();
    UpdateTitle();
    InvalidateRect(m_window, nullptr, FALSE);
}

void CMainWindow::UpdateTitle()
{
    std::wstring title;

    for (int i = SIDE_LEFT; i < SIDE_COUNT; ++i)
    {
        Side side = static_cast<Side>(i);
        if (!m_document.IsOpen(side))
        {
            continue;
        }
        if (!title.empty())
        {
            title += L" / ";
        }
        if (m_document.IsModified(side))
        {
            title += L"*";
        }
        title += GetFileName(m_document.GetFile(side).GetPath());
    }
    if (!title.empty())
    {
        title += L" - ";
    }
    title += APP_NAME;
    SetWindowTextW(m_window, title.c_str());
}

void CMainWindow::AddButton(std::vector<ToolButton>& buttons, int command, const wchar_t* text, bool checked, bool enabled, float& x)
{
    ToolButton button;
    float width = m_canvas.MeasureText(text, FONT_UI, 13.0f) + 22.0f;

    button.command = command;
    button.text = text;
    button.checked = checked;
    button.enabled = enabled;
    button.rect = D2D1::RectF(x, 8.0f, x + width, 38.0f);
    buttons.push_back(button);
    x += width + 6.0f;
}

void CMainWindow::Layout()
{
    if (m_edits[SIDE_LEFT] == nullptr)
    {
        return;
    }

    D2D1_SIZE_F size = m_canvas.GetSize();
    int hunk = m_view.GetCurrentHunk();
    bool hasHunk = hunk >= 0;
    bool hasDiff = !m_document.GetHunks().empty();
    bool modified = m_document.IsModified(SIDE_LEFT) || m_document.IsModified(SIDE_RIGHT);
    float x = 12.0f;

    m_buttons.clear();
    AddButton(m_buttons, CMD_VIEW_ALL, L"전체", m_settings.viewMode == VIEW_ALL, true, x);
    AddButton(m_buttons, CMD_VIEW_DIFF, L"차이만", m_settings.viewMode == VIEW_DIFF_ONLY, true, x);
    AddButton(m_buttons, CMD_VIEW_CONTEXT, L"차이와 주변", m_settings.viewMode == VIEW_DIFF_CONTEXT, true, x);
    x += 10.0f;
    AddButton(m_buttons, CMD_PREVIOUS, L"이전", false, hasDiff, x);
    AddButton(m_buttons, CMD_NEXT, L"다음", false, hasDiff, x);
    x += 10.0f;
    AddButton(m_buttons, CMD_COPY_LEFT, L"왼쪽으로", false, hasHunk, x);
    AddButton(m_buttons, CMD_COPY_RIGHT, L"오른쪽으로", false, hasHunk, x);
    AddButton(m_buttons, CMD_UNDO, L"되돌리기", false, m_document.CanUndo(), x);

    // 오른쪽에 붙는 단추는 폭을 먼저 재고 한꺼번에 옮긴다
    std::vector<ToolButton> right;
    float width = 0.0f;
    AddButton(right, CMD_STYLE_NORMAL, L"일반", m_settings.style == STYLE_NORMAL, true, width);
    AddButton(right, CMD_STYLE_RIBBON, L"연결 띠", m_settings.style == STYLE_RIBBON, true, width);
    width += 10.0f;
    AddButton(right, CMD_RULE, L"규칙", false, true, width);
    AddButton(right, CMD_THEME, L"테마", false, true, width);
    AddButton(right, CMD_SETTINGS, L"설정", false, true, width);
    AddButton(right, CMD_SAVE, L"저장", false, modified, width);
    for (ToolButton& button : right)
    {
        float move = size.width - width - 6.0f;
        button.rect.left += move;
        button.rect.right += move;
        m_buttons.push_back(button);
    }

    // 경로 줄: 왼쪽 칸, 열기, 좌우 바꾸기, 오른쪽 칸, 열기
    float top = TOOL_HEIGHT + 6.0f;
    float middle = size.width / 2.0f;
    int browse[SIDE_COUNT] = { CMD_BROWSE_LEFT, CMD_BROWSE_RIGHT };
    float begin[SIDE_COUNT] = { 12.0f, middle + 32.0f };
    float end[SIDE_COUNT] = { middle - 32.0f, size.width - 12.0f };
    for (int side = SIDE_LEFT; side < SIDE_COUNT; ++side)
    {
        ToolButton button;
        button.command = browse[side];
        button.text = L"열기";
        button.rect = D2D1::RectF(end[side] - 48.0f, top, end[side], top + 28.0f);
        m_buttons.push_back(button);
        m_editRects[side] = D2D1::RectF(begin[side], top, end[side] - 54.0f, top + 28.0f);
    }

    ToolButton swap;
    swap.command = CMD_SWAP;
    swap.text = L"\x21C4";
    swap.rect = D2D1::RectF(middle - 18.0f, top, middle + 18.0f, top + 28.0f);
    m_buttons.push_back(swap);

    float scale = m_canvas.GetScale();
    for (int side = SIDE_LEFT; side < SIDE_COUNT; ++side)
    {
        const D2D1_RECT_F& rect = m_editRects[side];
        int left = static_cast<int>((rect.left + 8.0f) * scale);
        int upper = static_cast<int>((rect.top + 5.0f) * scale);
        int wide = static_cast<int>((rect.right - rect.left - 16.0f) * scale);
        int high = static_cast<int>(19.0f * scale);
        MoveWindow(m_edits[side], left, upper, wide, high, TRUE);
    }

    m_view.SetRect(D2D1::RectF(0.0f, TOOL_HEIGHT + PATH_HEIGHT, size.width, size.height - STATUS_HEIGHT));
}

void CMainWindow::OnPaint()
{
    PAINTSTRUCT paint = {};
    BeginPaint(m_window, &paint);

    if (m_canvas.Begin())
    {
        const Theme& theme = m_settings.GetTheme();
        D2D1_SIZE_F size = m_canvas.GetSize();
        float pathBottom = TOOL_HEIGHT + PATH_HEIGHT;

        m_canvas.FillRect(D2D1::RectF(0.0f, 0.0f, size.width, TOOL_HEIGHT), theme.background);
        m_canvas.FillRect(D2D1::RectF(0.0f, TOOL_HEIGHT, size.width, pathBottom), theme.panel);
        m_view.Draw();
        m_canvas.DrawLine(0.0f, TOOL_HEIGHT - 0.5f, size.width, TOOL_HEIGHT - 0.5f, theme.border, 1.0f);
        m_canvas.DrawLine(0.0f, pathBottom - 0.5f, size.width, pathBottom - 0.5f, theme.border, 1.0f);
        for (const D2D1_RECT_F& rect : m_editRects)
        {
            m_canvas.FillRound(rect, theme.corner, theme.background);
            m_canvas.FrameRound(rect, theme.corner, theme.border, 1.0f);
        }
        DrawButtons();
        DrawStatus();
        if (!m_canvas.End())
        {
            m_view.ClearCache();
            InvalidateRect(m_window, nullptr, FALSE);
        }
    }
    EndPaint(m_window, &paint);
}

void CMainWindow::DrawButtons()
{
    const Theme& theme = m_settings.GetTheme();

    for (const ToolButton& button : m_buttons)
    {
        UINT32 text = theme.text;
        UINT32 border = theme.border;

        if (button.checked)
        {
            m_canvas.FillRound(button.rect, theme.corner, theme.lineColor[DIFF_COLOR_ADDED]);
            border = theme.accent;
        }
        else if (button.command == m_hoverCommand)
        {
            m_canvas.FillRound(button.rect, theme.corner, theme.bar);
            border = theme.accent;
        }
        if (!button.enabled)
        {
            text = theme.border;
        }
        m_canvas.FrameRound(button.rect, theme.corner, border, 1.0f);
        m_canvas.DrawText(button.text, button.rect, FONT_UI, 13.0f, TEXT_CENTER, text);
    }
}

void CMainWindow::DrawStatus()
{
    const Theme& theme = m_settings.GetTheme();
    D2D1_SIZE_F size = m_canvas.GetSize();
    D2D1_RECT_F bar = D2D1::RectF(0.0f, size.height - STATUS_HEIGHT, size.width, size.height);
    std::wstring left;
    std::wstring right;

    m_canvas.FillRect(bar, theme.bar);
    m_canvas.DrawLine(0.0f, bar.top + 0.5f, size.width, bar.top + 0.5f, theme.border, 1.0f);

    if (!m_document.IsOpen(SIDE_LEFT) || !m_document.IsOpen(SIDE_RIGHT))
    {
        left = L"비교할 두 파일을 여십시오";
    }
    else if (m_document.GetHunks().empty())
    {
        left = L"두 파일이 같습니다";

        // 글자는 같고 인코딩이나 줄바꿈만 다른 경우를 놓치지 않게 알린다
        const CTextFile& a = m_document.GetFile(SIDE_LEFT);
        const CTextFile& b = m_document.GetFile(SIDE_RIGHT);
        if (a.GetEncodingName() != b.GetEncodingName() || a.GetEndingName() != b.GetEndingName())
        {
            left = L"글자는 같고 인코딩 또는 줄바꿈 형식이 다릅니다";
        }
    }
    else
    {
        left = L"차이 " + std::to_wstring(m_document.GetHunks().size()) + L"곳";
        if (m_view.GetCurrentHunk() >= 0)
        {
            left += L" 중 " + std::to_wstring(m_view.GetCurrentHunk() + 1) + L"번째";
        }
        left += L"     비교 " + std::to_wstring(m_compareTime) + L"ms";
    }

    for (int i = SIDE_LEFT; i < SIDE_COUNT; ++i)
    {
        Side side = static_cast<Side>(i);
        std::wstring name = L"왼쪽 ";

        if (!m_document.IsOpen(side))
        {
            continue;
        }
        if (side == SIDE_RIGHT)
        {
            name = L"     오른쪽 ";
        }
        right += name;
        if (m_view.GetCurrentLine(side) >= 0)
        {
            right += std::to_wstring(m_view.GetCurrentLine(side) + 1) + L"줄  ";
        }
        right += m_document.GetFile(side).GetEncodingName() + L"  " + m_document.GetFile(side).GetEndingName();
        if (m_document.IsModified(side))
        {
            right += L"  저장 안 됨";
        }
    }

    D2D1_RECT_F inner = D2D1::RectF(bar.left + 14.0f, bar.top, bar.right - 14.0f, bar.bottom);
    m_canvas.DrawText(left, inner, FONT_UI, 12.0f, TEXT_LEFT, theme.muted);
    m_canvas.DrawText(right, inner, FONT_UI, 12.0f, TEXT_RIGHT, theme.muted);
}

const CMainWindow::ToolButton* CMainWindow::FindButton(int command) const
{
    for (const ToolButton& button : m_buttons)
    {
        if (button.command == command)
        {
            return &button;
        }
    }
    return nullptr;
}

void CMainWindow::OnMouseDown(float x, float y)
{
    for (const ToolButton& button : m_buttons)
    {
        if (x >= button.rect.left && x < button.rect.right && y >= button.rect.top && y < button.rect.bottom)
        {
            if (button.enabled)
            {
                OnCommand(button.command);
            }
            return;
        }
    }

    ViewAction action = m_view.OnMouseDown(x, y);
    if (action == VIEW_ACTION_COPY_TO_LEFT)
    {
        OnCommand(CMD_COPY_LEFT);
        return;
    }
    if (action == VIEW_ACTION_COPY_TO_RIGHT)
    {
        OnCommand(CMD_COPY_RIGHT);
        return;
    }
    if (action == VIEW_ACTION_REDRAW)
    {
        SetCapture(m_window);
        Layout();
        InvalidateRect(m_window, nullptr, FALSE);
    }
}

void CMainWindow::OnContextMenu(float x, float y)
{
    Side side = SIDE_LEFT;
    POINT point = {};
    UINT copy = MF_STRING;

    if (!m_view.SelectAt(x, y, side))
    {
        return;
    }
    Layout();
    InvalidateRect(m_window, nullptr, FALSE);
    if (m_view.GetCurrentHunk() < 0)
    {
        copy = MF_STRING | MF_GRAYED;
    }

    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, copy, CMD_COPY_RIGHT, L"이 묶음을 오른쪽으로 복사\tAlt+→");
    AppendMenuW(menu, copy, CMD_COPY_LEFT, L"이 묶음을 왼쪽으로 복사\tAlt+←");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, CMD_COPY_TEXT, L"줄 내용 복사");
    GetCursorPos(&point);
    int command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, point.x, point.y, 0, m_window, nullptr);
    DestroyMenu(menu);

    if (command != CMD_COPY_TEXT)
    {
        OnCommand(command);
        return;
    }

    std::wstring text = m_view.GetCurrentText(side);
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, (text.size() + 1) * sizeof(wchar_t));
    if (memory == nullptr)
    {
        return;
    }
    memcpy(GlobalLock(memory), text.c_str(), (text.size() + 1) * sizeof(wchar_t));
    GlobalUnlock(memory);
    if (OpenClipboard(m_window))
    {
        EmptyClipboard();
        SetClipboardData(CF_UNICODETEXT, memory);
        CloseClipboard();
    }
    else
    {
        GlobalFree(memory);
    }
}

void CMainWindow::OnKeyDown(WPARAM key)
{
    bool control = GetKeyState(VK_CONTROL) < 0;

    // 되돌리기는 경로 입력 칸에서도 쓰이는 키라서 전체 단축키가 아니라 여기서 받는다
    if (control && key == 'Z')
    {
        OnCommand(CMD_UNDO);
        return;
    }
    if (control && key == 'Y')
    {
        OnCommand(CMD_REDO);
        return;
    }

    switch (key)
    {
    case VK_UP:
        m_view.MoveCurrentRow(-1);
        break;
    case VK_DOWN:
        m_view.MoveCurrentRow(1);
        break;
    case VK_LEFT:
        m_view.ScrollSide(-40.0f);
        break;
    case VK_RIGHT:
        m_view.ScrollSide(40.0f);
        break;
    case VK_PRIOR:
        m_view.ScrollPage(-1);
        break;
    case VK_NEXT:
        m_view.ScrollPage(1);
        break;
    case VK_HOME:
        m_view.ScrollToEnd(false);
        break;
    case VK_END:
        m_view.ScrollToEnd(true);
        break;
    default:
        return;
    }
    Layout();
    InvalidateRect(m_window, nullptr, FALSE);
}

void CMainWindow::OnCommand(int command)
{
    if (command >= CMD_THEME_FIRST && command < CMD_THEME_FIRST + static_cast<int>(m_settings.themes.size()))
    {
        m_settings.themeIndex = command - CMD_THEME_FIRST;
        ApplyTheme();
        SaveSettings(m_settings);
        return;
    }

    switch (command)
    {
    case CMD_VIEW_ALL:
        m_settings.viewMode = VIEW_ALL;
        Refresh();
        break;
    case CMD_VIEW_DIFF:
        m_settings.viewMode = VIEW_DIFF_ONLY;
        Refresh();
        break;
    case CMD_VIEW_CONTEXT:
        m_settings.viewMode = VIEW_DIFF_CONTEXT;
        Refresh();
        break;
    case CMD_PREVIOUS:
        m_view.GoToPrevious();
        Refresh();
        break;
    case CMD_NEXT:
        m_view.GoToNext();
        Refresh();
        break;
    case CMD_COPY_LEFT:
        m_document.CopyHunk(m_view.GetCurrentHunk(), SIDE_RIGHT);
        Refresh();
        break;
    case CMD_COPY_RIGHT:
        m_document.CopyHunk(m_view.GetCurrentHunk(), SIDE_LEFT);
        Refresh();
        break;
    case CMD_UNDO:
        m_document.Undo();
        Refresh();
        break;
    case CMD_REDO:
        m_document.Redo();
        Refresh();
        break;
    case CMD_STYLE_NORMAL:
        m_settings.style = STYLE_NORMAL;
        Refresh();
        break;
    case CMD_STYLE_RIBBON:
        m_settings.style = STYLE_RIBBON;
        Refresh();
        break;
    case CMD_RULE:
        ShowRuleMenu();
        break;
    case CMD_THEME:
        ShowThemeMenu();
        break;
    case CMD_SETTINGS:
        if (ShowSettingsWindow(m_window, m_settings))
        {
            SaveSettings(m_settings);
        }
        Refresh();
        break;
    case CMD_SAVE:
        SaveAll();
        break;
    case CMD_BROWSE_LEFT:
        BrowseFile(SIDE_LEFT);
        break;
    case CMD_BROWSE_RIGHT:
        BrowseFile(SIDE_RIGHT);
        break;
    case CMD_SWAP:
        m_document.SwapSides();
        for (int i = SIDE_LEFT; i < SIDE_COUNT; ++i)
        {
            SetWindowTextW(m_edits[i], m_document.GetFile(static_cast<Side>(i)).GetPath().c_str());
        }
        Refresh();
        break;
    case CMD_RELOAD:
        if (ConfirmDiscard())
        {
            Reload();
        }
        break;
    }
}

// 도구 단추 바로 아래에 메뉴를 띄우고 고른 번호를 돌려준다
static int ShowMenuBelow(HWND window, HMENU menu, const D2D1_RECT_F& rect, float scale)
{
    POINT point = { static_cast<LONG>(rect.left * scale), static_cast<LONG>((rect.bottom + 2.0f) * scale) };

    ClientToScreen(window, &point);
    int command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_LEFTALIGN, point.x, point.y, 0, window, nullptr);
    DestroyMenu(menu);
    return command;
}

void CMainWindow::ShowThemeMenu()
{
    const ToolButton* button = FindButton(CMD_THEME);
    HMENU menu = CreatePopupMenu();
    int count = static_cast<int>(m_settings.themes.size());

    for (int i = 0; i < count; ++i)
    {
        AppendMenuW(menu, MF_STRING, CMD_THEME_FIRST + i, m_settings.themes[i].name.c_str());
    }
    CheckMenuRadioItem(menu, CMD_THEME_FIRST, CMD_THEME_FIRST + count - 1, CMD_THEME_FIRST + m_settings.themeIndex, MF_BYCOMMAND);
    OnCommand(ShowMenuBelow(m_window, menu, button->rect, m_canvas.GetScale()));
}

static void AddCheckItem(HMENU menu, int command, const wchar_t* text, bool checked)
{
    UINT flags = MF_STRING;

    if (checked)
    {
        flags |= MF_CHECKED;
    }
    AppendMenuW(menu, flags, command, text);
}

void CMainWindow::ShowRuleMenu()
{
    const ToolButton* button = FindButton(CMD_RULE);
    HMENU menu = CreatePopupMenu();
    DiffOptions options = m_settings.options;

    AddCheckItem(menu, CMD_IGNORE_SPACE, L"공백 차이 무시", options.ignoreSpace);
    AddCheckItem(menu, CMD_IGNORE_CASE, L"대소문자 차이 무시", options.ignoreCase);
    AddCheckItem(menu, CMD_IGNORE_COMMENT, L"주석 차이 무시", options.ignoreComment);

    int command = ShowMenuBelow(m_window, menu, button->rect, m_canvas.GetScale());
    if (command == CMD_NONE)
    {
        return;
    }
    if (command == CMD_IGNORE_SPACE)
    {
        options.ignoreSpace = !options.ignoreSpace;
    }
    if (command == CMD_IGNORE_CASE)
    {
        options.ignoreCase = !options.ignoreCase;
    }
    if (command == CMD_IGNORE_COMMENT)
    {
        options.ignoreComment = !options.ignoreComment;
    }

    m_settings.options = options;
    m_document.SetOptions(options);
    SaveSettings(m_settings);
    Refresh();
}

void CMainWindow::ShowError(const std::wstring& text)
{
    MessageBoxW(m_window, text.c_str(), APP_NAME, MB_ICONWARNING);
}

bool CMainWindow::OpenSide(Side side, const std::wstring& path)
{
    std::wstring error;

    if (path.empty())
    {
        return false;
    }
    if (m_document.IsModified(side) && !ConfirmDiscard())
    {
        return false;
    }

    DWORD attributes = GetFileAttributesW(path.c_str());
    if (attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0)
    {
        ShowError(L"폴더 비교는 아직 준비 중입니다. 파일을 골라 주십시오.");
        return false;
    }

    // 경로 창에 상대 경로를 넣어도 나중에 같은 파일을 가리키도록 전체 경로로 바꿔 둔다
    std::wstring full(32768, L'\0');
    DWORD length = GetFullPathNameW(path.c_str(), static_cast<DWORD>(full.size()), &full[0], nullptr);
    full.resize(length);

    DWORD begin = GetTickCount();
    if (!m_document.Open(side, full, error))
    {
        ShowError(error);
        return false;
    }
    m_compareTime = static_cast<int>(GetTickCount() - begin);
    SetWindowTextW(m_edits[side], full.c_str());
    m_view.ResetPosition();
    Refresh();
    return true;
}

void CMainWindow::OpenFiles(const std::wstring& left, const std::wstring& right)
{
    OpenSide(SIDE_LEFT, left);
    OpenSide(SIDE_RIGHT, right);
}

void CMainWindow::BrowseFile(Side side)
{
    std::wstring path(32768, L'\0');
    OPENFILENAMEW dialog = {};

    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = m_window;
    dialog.lpstrFilter = L"모든 파일\0*.*\0C/C++ 파일\0*.c;*.cpp;*.h;*.hpp;*.inl;*.rc\0";
    dialog.lpstrFile = &path[0];
    dialog.nMaxFile = static_cast<DWORD>(path.size());
    dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR;
    if (GetOpenFileNameW(&dialog))
    {
        path.resize(wcslen(path.c_str()));
        OpenSide(side, path);
    }
}

// 파일 하나를 놓으면 놓은 쪽에, 둘을 놓으면 왼쪽과 오른쪽에 차례로 연다
void CMainWindow::OnDropFiles(HDROP drop)
{
    UINT count = DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0);
    std::vector<std::wstring> paths;
    POINT point = {};

    DragQueryPoint(drop, &point);
    for (UINT i = 0; i < count && i < 2; ++i)
    {
        std::wstring path(DragQueryFileW(drop, i, nullptr, 0) + 1, L'\0');
        DragQueryFileW(drop, i, &path[0], static_cast<UINT>(path.size()));
        path.resize(wcslen(path.c_str()));
        paths.push_back(path);
    }
    DragFinish(drop);

    if (paths.size() == 2)
    {
        OpenFiles(paths[0], paths[1]);
        return;
    }
    if (paths.size() == 1)
    {
        Side side = SIDE_LEFT;
        if (point.x / m_canvas.GetScale() > m_canvas.GetSize().width / 2.0f)
        {
            side = SIDE_RIGHT;
        }
        OpenSide(side, paths[0]);
    }
}

void CMainWindow::Reload()
{
    std::wstring error;

    if (!m_document.Reload(error))
    {
        ShowError(error);
    }
    Refresh();
}

bool CMainWindow::SaveAll()
{
    for (int i = SIDE_LEFT; i < SIDE_COUNT; ++i)
    {
        Side side = static_cast<Side>(i);
        const std::wstring& path = m_document.GetFile(side).GetPath();
        int badLine = 0;

        if (!m_document.IsModified(side))
        {
            continue;
        }
        if (m_document.GetFile(side).IsChangedOnDisk())
        {
            std::wstring text = L"다른 프로그램이 이 파일을 바꿨습니다. 덮어쓰시겠습니까?\n" + path;
            if (MessageBoxW(m_window, text.c_str(), APP_NAME, MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES)
            {
                return false;
            }
        }

        SaveResult result = m_document.Save(side, badLine);
        if (result == SAVE_CANNOT_ENCODE)
        {
            ShowError(std::to_wstring(badLine + 1) + L"번째 줄에 " + m_document.GetFile(side).GetEncodingName() + L"로 저장할 수 없는 글자가 있습니다.\n파일은 바뀌지 않았습니다.\n" + path);
            return false;
        }
        if (result == SAVE_WRITE_FAILED)
        {
            ShowError(L"저장하지 못했습니다. 읽기 전용이거나 다른 프로그램이 쓰고 있는지 확인해 주십시오.\n" + path);
            return false;
        }
    }
    Refresh();
    return true;
}

// 저장하지 않은 변경이 있으면 물어본다. 계속 진행해도 되면 true
bool CMainWindow::ConfirmDiscard()
{
    if (!m_document.IsModified(SIDE_LEFT) && !m_document.IsModified(SIDE_RIGHT))
    {
        return true;
    }

    int answer = MessageBoxW(m_window, L"저장하지 않은 변경이 있습니다. 저장하시겠습니까?", APP_NAME, MB_YESNOCANCEL | MB_ICONQUESTION);
    if (answer == IDYES)
    {
        return SaveAll();
    }
    return answer == IDNO;
}

// 창으로 돌아왔을 때 다른 프로그램이 파일을 바꿨는지 확인한다
void CMainWindow::CheckDiskChange()
{
    bool changed = false;

    // 메시지 상자를 닫으면 창이 다시 활성화되어 이 함수가 또 불리므로 겹치지 않게 막는다
    if (m_checkingDisk || !IsWindowEnabled(m_window))
    {
        return;
    }
    for (int i = SIDE_LEFT; i < SIDE_COUNT; ++i)
    {
        Side side = static_cast<Side>(i);
        if (m_document.IsOpen(side) && m_document.GetFile(side).IsChangedOnDisk())
        {
            changed = true;
        }
    }
    if (!changed)
    {
        return;
    }

    m_checkingDisk = true;
    std::wstring text = L"다른 프로그램이 파일을 바꿨습니다. 다시 읽을까요?";
    if (m_document.IsModified(SIDE_LEFT) || m_document.IsModified(SIDE_RIGHT))
    {
        text += L"\n저장하지 않은 변경은 사라집니다.";
    }
    if (MessageBoxW(m_window, text.c_str(), APP_NAME, MB_YESNO | MB_ICONQUESTION) == IDYES)
    {
        Reload();
    }
    else
    {
        m_document.GetFile(SIDE_LEFT).RememberDiskTime();
        m_document.GetFile(SIDE_RIGHT).RememberDiskTime();
    }
    m_checkingDisk = false;
}
