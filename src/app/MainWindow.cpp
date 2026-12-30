// 주 창의 구현

#include "MainWindow.h"

#include "SettingsWindow.h"
#include "../../res/resource.h"

#include <commctrl.h>
#include <commdlg.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <shobjidl.h>
#include <windowsx.h>

#include <algorithm>

static const wchar_t CLASS_NAME[] = L"AdvancedMergeMain";
static const wchar_t APP_NAME[] = L"AdvancedMerge";

static const float TOOL_ROW_HEIGHT = 38.0f;
static const float PATH_HEIGHT = 40.0f;
static const float STATUS_HEIGHT = 28.0f;

// 창으로 돌아온 뒤 외부 변경을 확인하라는 메시지와, 폴더 비교 결과가 더 나왔다는 메시지.
// WM_APP + 1 은 설정 창이 쓴다.
static const UINT WM_CHECK_DISK = WM_APP + 2;
static const UINT WM_FOLDER_RESULT = WM_APP + 3;

static const int ZOOM_STEP = 10;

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
    CMD_SKIP_BUILD,
    CMD_ZOOM_IN,
    CMD_ZOOM_OUT,
    CMD_ZOOM_RESET,
    CMD_TO_FOLDER,
    CMD_NEXT_FILE,
    CMD_PREVIOUS_FILE,
    CMD_FILTER_ALL,
    CMD_FILTER_DIFFERENT,
    CMD_FILTER_ONE_SIDE,
    CMD_OPEN_FILE,
    CMD_OPEN_FOLDER,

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

static bool IsFolder(const std::wstring& path)
{
    DWORD attributes = GetFileAttributesW(path.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

// 펼침 메뉴를 테마에 맞춰 어둡게 하거나 밝게 한다.
// 공개된 함수가 없어 uxtheme.dll 의 번호로만 찾을 수 있다. 찾지 못하면 메뉴가 밝게 남을 뿐이다.
static void SetDarkMenus(bool dark)
{
    typedef int (WINAPI* SetModeFunction)(int);
    typedef void (WINAPI* FlushFunction)();

    const int FORCE_DARK = 2;
    const int FORCE_LIGHT = 3;
    HMODULE module = GetModuleHandleW(L"uxtheme.dll");
    int mode = FORCE_LIGHT;

    if (module == nullptr)
    {
        return;
    }
    if (dark)
    {
        mode = FORCE_DARK;
    }

    SetModeFunction setMode = reinterpret_cast<SetModeFunction>(reinterpret_cast<void*>(GetProcAddress(module, MAKEINTRESOURCEA(135))));
    FlushFunction flush = reinterpret_cast<FlushFunction>(reinterpret_cast<void*>(GetProcAddress(module, MAKEINTRESOURCEA(136))));
    if (setMode != nullptr && flush != nullptr)
    {
        setMode(mode);
        flush();
    }
}

CMainWindow::CMainWindow() : m_view(m_canvas, m_document, m_settings), m_folderView(m_canvas, m_settings)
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
    HWND window = CreateWindowExW(WS_EX_ACCEPTFILES, CLASS_NAME, APP_NAME, WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT, 1280, 800, nullptr, nullptr, instance, this);
    if (window == nullptr)
    {
        return false;
    }

    // 처음 실행할 때는 화면 배율만큼 키운다. 그러지 않으면 150% 화면에서 창이 작게 떠 내용이 비좁다.
    int width = m_settings.windowWidth;
    int height = m_settings.windowHeight;
    if (width == 0 || height == 0)
    {
        RECT work = {};
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
        width = std::min(static_cast<int>(1280 * m_canvas.GetScale()), static_cast<int>(work.right - work.left));
        height = std::min(static_cast<int>(800 * m_canvas.GetScale()), static_cast<int>(work.bottom - work.top));
    }
    SetWindowPos(window, nullptr, 0, 0, width, height, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);

    ACCEL keys[] =
    {
        { FVIRTKEY | FCONTROL, 'S', CMD_SAVE },
        { FVIRTKEY | FCONTROL, 'W', CMD_SWAP },
        { FVIRTKEY | FCONTROL, '1', CMD_VIEW_ALL },
        { FVIRTKEY | FCONTROL, '2', CMD_VIEW_DIFF },
        { FVIRTKEY | FCONTROL, '3', CMD_VIEW_CONTEXT },
        { FVIRTKEY | FCONTROL, VK_OEM_PLUS, CMD_ZOOM_IN },
        { FVIRTKEY | FCONTROL, VK_ADD, CMD_ZOOM_IN },
        { FVIRTKEY | FCONTROL, VK_OEM_MINUS, CMD_ZOOM_OUT },
        { FVIRTKEY | FCONTROL, VK_SUBTRACT, CMD_ZOOM_OUT },
        { FVIRTKEY | FCONTROL, '0', CMD_ZOOM_RESET },
        { FVIRTKEY | FCONTROL, VK_NUMPAD0, CMD_ZOOM_RESET },
        { FVIRTKEY | FCONTROL, VK_F7, CMD_PREVIOUS_FILE },
        { FVIRTKEY | FCONTROL, VK_F8, CMD_NEXT_FILE },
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
        self->UpdatePathBoxes();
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
        reinterpret_cast<MINMAXINFO*>(lp)->ptMinTrackSize.x = static_cast<LONG>(640 * m_canvas.GetScale());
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
        SetFocus(m_window);
        OnMouseDown(x, y);
        return 0;

    case WM_LBUTTONDBLCLK:
        if (m_screen == SCREEN_FOLDER && m_folderView.IsOnRow(x, y))
        {
            OpenSelectedEntry();
            return 0;
        }

        // 화살표 단추를 빠르게 두 번 누르는 것은 두 번 복사하려는 것이다
        OnMouseDown(x, y);
        return 0;

    case WM_LBUTTONUP:
        m_view.OnMouseUp();
        m_folderView.OnMouseUp();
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
        if (m_screen == SCREEN_FOLDER)
        {
            if (m_folderView.OnMouseMove(x, y, (wp & MK_LBUTTON) != 0))
            {
                InvalidateRect(m_window, nullptr, FALSE);
            }
            return 0;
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
        if (GET_KEYSTATE_WPARAM(wp) & MK_CONTROL)
        {
            if (notches > 0.0f)
            {
                OnCommand(CMD_ZOOM_IN);
            }
            else
            {
                OnCommand(CMD_ZOOM_OUT);
            }
            return 0;
        }
        if (m_screen == SCREEN_FOLDER)
        {
            m_folderView.ScrollBy(-notches * 3.0f);
            InvalidateRect(m_window, nullptr, FALSE);
            return 0;
        }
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
            PostMessageW(m_window, WM_CHECK_DISK, 0, 0);
        }
        return 0;

    case WM_CHECK_DISK:
        CheckDiskChange();
        return 0;

    case WM_FOLDER_RESULT:
        m_folderCompare.Update();
        m_folderView.SetEntries(m_folderCompare.GetEntries());
        if (m_screen == SCREEN_FOLDER)
        {
            Layout();
            InvalidateRect(m_window, nullptr, FALSE);
        }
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
        m_folderCompare.Stop();
        DeleteObject(m_editFont);
        DeleteObject(m_editBrush);

        // 버전 관리 도구가 결과를 알 수 있도록 같으면 0, 다르면 1을 돌려준다
        PostQuitMessage(static_cast<int>(m_document.GetDiffCount() > 0));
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
    // 20 은 어두운 제목 줄, 35 와 36 은 제목 줄의 바탕색과 글자색이다.
    // 35 와 36 은 Windows 11 부터 있고, 그 전 버전에서는 실패할 뿐 문제가 없다.
    COLORREF caption = ToColorRef(theme.toolBack);
    COLORREF captionText = ToColorRef(theme.text);
    DwmSetWindowAttribute(m_window, 20, &dark, sizeof(dark));
    DwmSetWindowAttribute(m_window, 35, &caption, sizeof(caption));
    DwmSetWindowAttribute(m_window, 36, &captionText, sizeof(captionText));
    SetDarkMenus(theme.dark);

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

    std::wstring codeFont = m_settings.codeFont;
    if (codeFont.empty())
    {
        codeFont = theme.codeFont;
    }
    m_canvas.SetCodeFont(codeFont);
    m_view.ClearCache();
    Refresh();
}

void CMainWindow::UpdatePathBoxes()
{
    for (int i = SIDE_LEFT; i < SIDE_COUNT; ++i)
    {
        std::wstring path = m_document.GetFile(static_cast<Side>(i)).GetPath();
        if (m_screen == SCREEN_FOLDER)
        {
            path = m_folders[i];
        }
        SetWindowTextW(m_edits[i], path.c_str());
    }
}

void CMainWindow::SetZoom(int zoom)
{
    float before = m_settings.GetLineHeight();

    m_settings.zoom = std::clamp(zoom, MIN_ZOOM, MAX_ZOOM);
    m_view.OnZoom(m_settings.GetLineHeight() / before);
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
    if (m_screen == SCREEN_FOLDER)
    {
        title = GetFileName(m_folders[SIDE_LEFT]) + L" / " + GetFileName(m_folders[SIDE_RIGHT]);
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

// 두 화면에 모두 있는 오른쪽 단추
void CMainWindow::AddCommonButtons(std::vector<ToolButton>& buttons, float& x)
{
    AddButton(buttons, CMD_RULE, L"규칙", false, true, x);
    AddButton(buttons, CMD_THEME, L"테마", false, true, x);
    AddButton(buttons, CMD_SETTINGS, L"설정", false, true, x);
}

void CMainWindow::LayoutFileButtons(std::vector<ToolButton>& left, std::vector<ToolButton>& right, float& leftWidth, float& rightWidth)
{
    bool hasHunk = m_view.GetCurrentHunk() >= 0;
    bool hasDiff = m_document.GetDiffCount() > 0;
    bool modified = m_document.IsModified(SIDE_LEFT) || m_document.IsModified(SIDE_RIGHT);

    if (!m_folders[SIDE_LEFT].empty() && !m_folders[SIDE_RIGHT].empty())
    {
        AddButton(left, CMD_TO_FOLDER, L"폴더로", false, true, leftWidth);
        leftWidth += 10.0f;
    }
    AddButton(left, CMD_VIEW_ALL, L"전체", m_settings.viewMode == VIEW_ALL, true, leftWidth);
    AddButton(left, CMD_VIEW_DIFF, L"차이만", m_settings.viewMode == VIEW_DIFF_ONLY, true, leftWidth);
    AddButton(left, CMD_VIEW_CONTEXT, L"차이와 주변", m_settings.viewMode == VIEW_DIFF_CONTEXT, true, leftWidth);
    leftWidth += 10.0f;
    AddButton(left, CMD_PREVIOUS, L"이전", false, hasDiff, leftWidth);
    AddButton(left, CMD_NEXT, L"다음", false, hasDiff, leftWidth);
    leftWidth += 10.0f;
    AddButton(left, CMD_COPY_LEFT, L"왼쪽으로", false, hasHunk, leftWidth);
    AddButton(left, CMD_COPY_RIGHT, L"오른쪽으로", false, hasHunk, leftWidth);
    AddButton(left, CMD_UNDO, L"되돌리기", false, m_document.CanUndo(), leftWidth);

    AddButton(right, CMD_STYLE_NORMAL, L"일반", m_settings.style == STYLE_NORMAL, true, rightWidth);
    AddButton(right, CMD_STYLE_RIBBON, L"연결 띠", m_settings.style == STYLE_RIBBON, true, rightWidth);
    rightWidth += 10.0f;
    AddCommonButtons(right, rightWidth);
    AddButton(right, CMD_SAVE, L"저장", false, modified, rightWidth);
}

void CMainWindow::LayoutFolderButtons(std::vector<ToolButton>& left, std::vector<ToolButton>& right, float& leftWidth, float& rightWidth)
{
    FolderFilter filter = m_folderView.GetFilter();

    AddButton(left, CMD_FILTER_ALL, L"전체", filter == FOLDER_SHOW_ALL, true, leftWidth);
    AddButton(left, CMD_FILTER_DIFFERENT, L"다른 것만", filter == FOLDER_SHOW_DIFFERENT, true, leftWidth);
    AddButton(left, CMD_FILTER_ONE_SIDE, L"한쪽에만", filter == FOLDER_SHOW_ONE_SIDE, true, leftWidth);
    leftWidth += 10.0f;
    AddButton(left, CMD_PREVIOUS, L"이전", false, true, leftWidth);
    AddButton(left, CMD_NEXT, L"다음", false, true, leftWidth);
    AddButton(left, CMD_RELOAD, L"다시 비교", false, true, leftWidth);
    AddCommonButtons(right, rightWidth);
}

void CMainWindow::Layout()
{
    if (m_edits[SIDE_LEFT] == nullptr)
    {
        return;
    }

    D2D1_SIZE_F size = m_canvas.GetSize();
    std::vector<ToolButton> left;
    std::vector<ToolButton> right;
    float leftWidth = 12.0f;
    float rightWidth = 0.0f;

    if (m_screen == SCREEN_FOLDER)
    {
        LayoutFolderButtons(left, right, leftWidth, rightWidth);
    }
    else
    {
        LayoutFileButtons(left, right, leftWidth, rightWidth);
    }

    // 한 줄에 다 들어가지 않으면 오른쪽 묶음을 둘째 줄로 내린다
    float move = size.width - rightWidth - 6.0f;
    float down = 0.0f;
    if (leftWidth + rightWidth + 16.0f > size.width)
    {
        move = 12.0f;
        down = TOOL_ROW_HEIGHT;
    }
    for (ToolButton& button : right)
    {
        button.rect.left += move;
        button.rect.right += move;
        button.rect.top += down;
        button.rect.bottom += down;
    }
    m_toolHeight = TOOL_ROW_HEIGHT + 8.0f + down;
    m_buttons = left;
    m_buttons.insert(m_buttons.end(), right.begin(), right.end());

    // 경로 줄: 왼쪽 칸, 열기, 좌우 바꾸기, 오른쪽 칸, 열기
    float top = m_toolHeight + 6.0f;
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

    D2D1_RECT_F body = D2D1::RectF(0.0f, m_toolHeight + PATH_HEIGHT, size.width, size.height - STATUS_HEIGHT);
    m_view.SetRect(body);
    m_folderView.SetRect(body);
}

void CMainWindow::OnPaint()
{
    PAINTSTRUCT paint = {};
    BeginPaint(m_window, &paint);

    if (m_canvas.Begin())
    {
        const Theme& theme = m_settings.GetTheme();
        D2D1_SIZE_F size = m_canvas.GetSize();
        float pathBottom = m_toolHeight + PATH_HEIGHT;

        m_canvas.FillRect(D2D1::RectF(0.0f, 0.0f, size.width, m_toolHeight), theme.toolBack);
        m_canvas.FillRect(D2D1::RectF(0.0f, m_toolHeight, size.width, pathBottom), theme.panel);
        if (m_screen == SCREEN_FOLDER)
        {
            m_folderView.Draw();
        }
        else
        {
            m_view.Draw();
        }
        m_canvas.DrawLine(0.0f, m_toolHeight - 0.5f, size.width, m_toolHeight - 0.5f, theme.border, 1.0f);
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
        UINT32 back = theme.buttonBack;
        UINT32 edge = theme.buttonEdge;
        UINT32 text = theme.text;

        if (button.checked)
        {
            back = theme.checkedBack;
            edge = theme.checkedEdge;
            text = theme.checkedText;
        }
        else if (button.command == m_hoverCommand)
        {
            back = theme.hoverBack;
        }
        if (!button.enabled)
        {
            // 누를 수 없는 단추는 바탕 없이 흐린 글자만 남긴다
            back = NO_COLOR;
            text = 0xA0A0A0;
            if (theme.dark)
            {
                text = 0x6D6D6D;
            }
        }

        if (back != NO_COLOR)
        {
            m_canvas.FillRound(button.rect, theme.corner, back);
        }
        if (edge != NO_COLOR)
        {
            m_canvas.FrameRound(button.rect, theme.corner, edge, 1.0f);
        }
        m_canvas.DrawText(button.text, button.rect, FONT_UI, 13.0f, TEXT_CENTER, text);
    }
}

std::wstring CMainWindow::GetFileStatus() const
{
    if (!m_document.IsOpen(SIDE_LEFT) || !m_document.IsOpen(SIDE_RIGHT))
    {
        return L"비교할 두 파일이나 폴더를 여십시오";
    }

    int count = m_document.GetDiffCount();
    int ignored = static_cast<int>(m_document.GetHunks().size()) - count;
    std::wstring text;

    if (count > 0)
    {
        text = L"차이 " + std::to_wstring(count) + L"곳";
    }
    else
    {
        const CTextFile& a = m_document.GetFile(SIDE_LEFT);
        const CTextFile& b = m_document.GetFile(SIDE_RIGHT);

        // 글자는 같고 인코딩이나 줄바꿈만 다른 경우를 놓치지 않게 알린다
        text = L"두 파일이 같습니다";
        if (a.GetEncodingName() != b.GetEncodingName() || a.GetEndingName() != b.GetEndingName())
        {
            text = L"글자는 같고 인코딩 또는 줄바꿈 형식이 다릅니다";
        }
    }
    if (ignored > 0)
    {
        text += L"     무시한 차이 " + std::to_wstring(ignored) + L"곳";
    }
    text += L"     비교 " + std::to_wstring(m_compareTime) + L"ms";
    return text;
}

std::wstring CMainWindow::GetFileDetail() const
{
    std::wstring text;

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
        text += name;
        if (m_view.GetCurrentLine(side) >= 0)
        {
            text += std::to_wstring(m_view.GetCurrentLine(side) + 1) + L"줄  ";
        }
        text += m_document.GetFile(side).GetEncodingName() + L"  " + m_document.GetFile(side).GetEndingName();
        if (m_document.IsModified(side))
        {
            text += L"  저장 안 됨";
        }
    }
    return text;
}

void CMainWindow::DrawStatus()
{
    const Theme& theme = m_settings.GetTheme();
    D2D1_SIZE_F size = m_canvas.GetSize();
    D2D1_RECT_F bar = D2D1::RectF(0.0f, size.height - STATUS_HEIGHT, size.width, size.height);
    std::wstring left;
    std::wstring right;

    if (m_screen == SCREEN_FOLDER)
    {
        left = m_folderView.GetSummary();
        if (m_folderCompare.IsRunning())
        {
            right = L"비교하고 있습니다";
        }
    }
    else
    {
        left = GetFileStatus();
        right = GetFileDetail();
    }
    if (m_settings.zoom != 100)
    {
        right += L"     " + std::to_wstring(m_settings.zoom) + L"%";
    }

    UINT32 back = theme.statusBack;
    if (m_screen == SCREEN_FOLDER && m_folderCompare.IsRunning())
    {
        back = theme.busyBack;
    }
    m_canvas.FillRect(bar, back);
    m_canvas.DrawLine(0.0f, bar.top + 0.5f, size.width, bar.top + 0.5f, theme.border, 1.0f);

    // 왼쪽 글을 먼저 다 보여 주고, 오른쪽 글은 남은 자리만 쓴다. 자리가 모자라면 끝이 잘릴 뿐 겹치지 않는다.
    float leftEnd = bar.left + 14.0f + m_canvas.MeasureText(left, FONT_UI, 12.0f);
    float rightBegin = bar.right - 14.0f - m_canvas.MeasureText(right, FONT_UI, 12.0f);
    if (rightBegin < leftEnd + 24.0f)
    {
        rightBegin = leftEnd + 24.0f;
    }
    m_canvas.DrawText(left, D2D1::RectF(bar.left + 14.0f, bar.top, bar.right - 14.0f, bar.bottom), FONT_UI, 12.0f, TEXT_LEFT, theme.statusText);
    if (rightBegin < bar.right - 14.0f)
    {
        m_canvas.DrawText(right, D2D1::RectF(rightBegin, bar.top, bar.right - 14.0f, bar.bottom), FONT_UI, 12.0f, TEXT_LEFT, theme.statusText);
    }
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

    if (m_screen == SCREEN_FOLDER)
    {
        if (m_folderView.OnMouseDown(x, y))
        {
            SetCapture(m_window);
            InvalidateRect(m_window, nullptr, FALSE);
        }
        return;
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

    if (m_screen == SCREEN_FOLDER || !m_view.SelectAt(x, y, side))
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

    if (m_screen == SCREEN_FOLDER)
    {
        switch (key)
        {
        case VK_UP:
            m_folderView.MoveSelection(-1);
            break;
        case VK_DOWN:
            m_folderView.MoveSelection(1);
            break;
        case VK_LEFT:
            m_folderView.ToggleSelected(false);
            break;
        case VK_RIGHT:
            m_folderView.ToggleSelected(true);
            break;
        case VK_PRIOR:
            m_folderView.ScrollPage(-1);
            break;
        case VK_NEXT:
            m_folderView.ScrollPage(1);
            break;
        case VK_RETURN:
            OpenSelectedEntry();
            break;
        default:
            return;
        }
        InvalidateRect(m_window, nullptr, FALSE);
        return;
    }
    if (key == VK_BACK || key == VK_ESCAPE)
    {
        OnCommand(CMD_TO_FOLDER);
        return;
    }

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

    // 폴더 화면에서는 이전, 다음이 파일을 고르고, 파일을 고치는 명령은 듣지 않는다
    if (m_screen == SCREEN_FOLDER)
    {
        switch (command)
        {
        case CMD_PREVIOUS:
            m_folderView.SelectDifferent(-1);
            InvalidateRect(m_window, nullptr, FALSE);
            return;
        case CMD_NEXT:
            m_folderView.SelectDifferent(1);
            InvalidateRect(m_window, nullptr, FALSE);
            return;
        case CMD_RELOAD:
            StartFolderCompare();
            return;
        case CMD_SWAP:
            std::swap(m_folders[SIDE_LEFT], m_folders[SIDE_RIGHT]);
            UpdatePathBoxes();
            StartFolderCompare();
            return;
        case CMD_VIEW_ALL:
        case CMD_VIEW_DIFF:
        case CMD_VIEW_CONTEXT:
        case CMD_COPY_LEFT:
        case CMD_COPY_RIGHT:
        case CMD_UNDO:
        case CMD_REDO:
        case CMD_SAVE:
            return;
        }
    }

    switch (command)
    {
    case CMD_FILTER_ALL:
        m_folderView.SetFilter(FOLDER_SHOW_ALL);
        Refresh();
        break;
    case CMD_FILTER_DIFFERENT:
        m_folderView.SetFilter(FOLDER_SHOW_DIFFERENT);
        Refresh();
        break;
    case CMD_FILTER_ONE_SIDE:
        m_folderView.SetFilter(FOLDER_SHOW_ONE_SIDE);
        Refresh();
        break;
    case CMD_TO_FOLDER:
        if (!m_folders[SIDE_LEFT].empty() && !m_folders[SIDE_RIGHT].empty() && ConfirmDiscard())
        {
            // 파일을 고쳤을 수 있으므로 돌아갈 때 다시 비교한다
            ShowFolderScreen();
            StartFolderCompare();
        }
        break;
    case CMD_NEXT_FILE:
        OpenNextFile(1);
        break;
    case CMD_PREVIOUS_FILE:
        OpenNextFile(-1);
        break;
    case CMD_ZOOM_IN:
        SetZoom(m_settings.zoom + ZOOM_STEP);
        break;
    case CMD_ZOOM_OUT:
        SetZoom(m_settings.zoom - ZOOM_STEP);
        break;
    case CMD_ZOOM_RESET:
        SetZoom(100);
        break;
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
        ShowBrowseMenu(SIDE_LEFT);
        break;
    case CMD_BROWSE_RIGHT:
        ShowBrowseMenu(SIDE_RIGHT);
        break;
    case CMD_SWAP:
        m_document.SwapSides();
        UpdatePathBoxes();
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
        if (i == MODERN_THEME_COUNT)
        {
            AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        }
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

    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AddCheckItem(menu, CMD_SKIP_BUILD, L"폴더 비교에서 빌드 산출물과 .git 제외", m_settings.skipBuildFiles);

    int command = ShowMenuBelow(m_window, menu, button->rect, m_canvas.GetScale());
    if (command == CMD_NONE)
    {
        return;
    }
    if (command == CMD_SKIP_BUILD)
    {
        m_settings.skipBuildFiles = !m_settings.skipBuildFiles;
        SaveSettings(m_settings);
        if (m_screen == SCREEN_FOLDER)
        {
            StartFolderCompare();
        }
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
    if (path.empty())
    {
        return false;
    }

    // 경로 창에 상대 경로를 넣어도 나중에 같은 곳을 가리키도록 전체 경로로 바꿔 둔다
    std::wstring full(32768, L'\0');
    DWORD length = GetFullPathNameW(path.c_str(), static_cast<DWORD>(full.size()), &full[0], nullptr);
    full.resize(length);

    if (IsFolder(full))
    {
        if (!ConfirmDiscard())
        {
            return false;
        }
        OpenFolder(side, full);
        return true;
    }
    return OpenFile(side, full);
}

void CMainWindow::OpenFolder(Side side, const std::wstring& path)
{
    std::wstring folder = path;

    // 끝의 구분 기호를 떼되 C:\ 같은 드라이브 이름은 남겨 둔다
    while (folder.size() > 3 && (folder.back() == L'\\' || folder.back() == L'/'))
    {
        folder.pop_back();
    }
    m_folders[side] = folder;
    m_folderView.Reset();
    ShowFolderScreen();
    StartFolderCompare();
}

void CMainWindow::ShowFolderScreen()
{
    // 저장하지 않겠다고 답한 변경이 남아 있으면 창을 닫을 때 또 묻게 되므로 원래 내용으로 돌려놓는다
    if (m_document.IsModified(SIDE_LEFT) || m_document.IsModified(SIDE_RIGHT))
    {
        Reload();
    }

    m_screen = SCREEN_FOLDER;
    m_view.OnMouseLeave();
    UpdatePathBoxes();
    Refresh();
}

void CMainWindow::StartFolderCompare()
{
    if (m_folders[SIDE_LEFT].empty() || m_folders[SIDE_RIGHT].empty())
    {
        return;
    }
    m_folderCompare.Start(m_folders[SIDE_LEFT], m_folders[SIDE_RIGHT], m_settings.skipBuildFiles, m_window, WM_FOLDER_RESULT);
    InvalidateRect(m_window, nullptr, FALSE);
}

void CMainWindow::OpenSelectedEntry()
{
    const FolderEntry* selected = m_folderView.GetSelected();
    if (selected == nullptr)
    {
        return;
    }
    if (selected->isFolder)
    {
        m_folderView.FlipSelected();
        InvalidateRect(m_window, nullptr, FALSE);
        return;
    }

    // 파일을 여는 동안 목록이 새로 만들어질 수 있으므로 복사해 두고 쓴다
    FolderEntry entry = *selected;
    m_document.Close(SIDE_LEFT);
    m_document.Close(SIDE_RIGHT);
    m_screen = SCREEN_FILE;
    for (int i = SIDE_LEFT; i < SIDE_COUNT; ++i)
    {
        if (entry.exists[i])
        {
            OpenFile(static_cast<Side>(i), m_folders[i] + L"\\" + entry.path);
        }
    }
    UpdatePathBoxes();
    Refresh();
}

// 파일 비교 화면에서 폴더 목록의 다음 다른 파일로 바로 넘어간다
void CMainWindow::OpenNextFile(int direction)
{
    if (m_folders[SIDE_LEFT].empty() || m_folders[SIDE_RIGHT].empty() || !ConfirmDiscard())
    {
        return;
    }
    if (m_folderView.SelectDifferent(direction))
    {
        OpenSelectedEntry();
    }
}

bool CMainWindow::OpenFile(Side side, const std::wstring& path)
{
    std::wstring error;

    if (m_document.IsModified(side) && !ConfirmDiscard())
    {
        return false;
    }

    DWORD begin = GetTickCount();
    if (!m_document.Open(side, path, error))
    {
        ShowError(error);
        return false;
    }
    m_compareTime = static_cast<int>(GetTickCount() - begin);
    m_screen = SCREEN_FILE;
    UpdatePathBoxes();
    m_view.ResetPosition();
    Refresh();
    return true;
}

void CMainWindow::OpenFiles(const std::wstring& left, const std::wstring& right)
{
    std::wstring paths[SIDE_COUNT] = { left, right };

    // 한쪽만 폴더면 그 안에서 같은 이름의 파일을 찾는다
    if (IsFolder(left) && !right.empty() && !IsFolder(right))
    {
        paths[SIDE_LEFT] = left + L"\\" + GetFileName(right);
    }
    if (IsFolder(right) && !left.empty() && !IsFolder(left))
    {
        paths[SIDE_RIGHT] = right + L"\\" + GetFileName(left);
    }
    OpenSide(SIDE_LEFT, paths[SIDE_LEFT]);
    OpenSide(SIDE_RIGHT, paths[SIDE_RIGHT]);
}

void CMainWindow::ShowBrowseMenu(Side side)
{
    int buttonId = CMD_BROWSE_LEFT;
    if (side == SIDE_RIGHT)
    {
        buttonId = CMD_BROWSE_RIGHT;
    }

    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, CMD_OPEN_FILE, L"파일...");
    AppendMenuW(menu, MF_STRING, CMD_OPEN_FOLDER, L"폴더...");

    int command = ShowMenuBelow(m_window, menu, FindButton(buttonId)->rect, m_canvas.GetScale());
    if (command == CMD_OPEN_FILE)
    {
        BrowseFile(side);
    }
    if (command == CMD_OPEN_FOLDER)
    {
        BrowseFolder(side);
    }
}

void CMainWindow::BrowseFolder(Side side)
{
    ComRef<IFileOpenDialog> dialog;
    ComRef<IShellItem> item;
    DWORD options = 0;
    PWSTR path = nullptr;

    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(dialog.Put()))))
    {
        return;
    }
    dialog->GetOptions(&options);
    dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
    if (FAILED(dialog->Show(m_window)) || FAILED(dialog->GetResult(item.Put())))
    {
        return;
    }
    if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)))
    {
        std::wstring folder = path;
        CoTaskMemFree(path);
        OpenSide(side, folder);
    }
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
