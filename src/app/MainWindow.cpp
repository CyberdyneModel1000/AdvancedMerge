// 창 틀의 구현

#include "MainWindow.h"

#include "MenuWindow.h"

#include "CrashLog.h"
#include "Version.h"

#include "GitShare.h"
#include "Recovery.h"
#include "SettingsWindow.h"
#include "../../res/resource.h"

#include <commctrl.h>
#include <dwmapi.h>
#include <imm.h>
#include <shellapi.h>
#include <windowsx.h>

#include <algorithm>
#include <cmath>

static const wchar_t CLASS_NAME[] = L"AdvancedMergeMain";
static const int MAX_PAINT_FAILURES = 5;
static const wchar_t APP_NAME[] = L"AdvancedMerge";

static const float MENU_HEIGHT = 34.0f;
static const float TOOL_HEIGHT = 42.0f;
static const float TAB_HEIGHT = 32.0f;
static const float PATH_HEIGHT = 36.0f;
static const float DOC_HEIGHT = 27.0f;
static const float STATUS_HEIGHT = 24.0f;
static const float PANEL_TITLE = 30.0f;
static const float PANEL_TABS = 30.0f;
static const float SPLIT = 6.0f;

// 카드와 창 가장자리 사이의 틈. 카드끼리의 틈은 SPLIT 이다.
static const float GAP = 6.0f;
static const float TREE_ROW = 22.0f;
static const int ZOOM_STEP = 10;

// 이보다 좁으면 도구 모음의 글자를 빼고 아이콘만 남긴다
static const float COMPACT_WIDTH = 1180.0f;

// WM_APP + 1 은 설정 창, WM_APP + 3 은 화면의 뒤쪽 스레드가 쓴다
static const UINT WM_CHECK_DISK = WM_APP + 2;
static const UINT WM_PANEL_CLOSED = WM_APP + 20;
static const UINT WM_OPEN_REQUEST = WM_APP + 4;

enum TimerId
{
    TIMER_BLINK = 1,

    // 입력이 잠깐 멈췄는지 확인한다
    TIMER_IDLE,
    TIMER_MESSAGE,
    TIMER_TIP,
    TIMER_REST,

    // 메뉴나 질문 창이 떠 있는 동안 움직임을 이어 간다
    TIMER_FRAME,

    // 메뉴가 닫힌 뒤 바뀐 파일을 다시 확인한다
    TIMER_DISK,

    // 상태 표시의 CPU 와 메모리를 새로 읽는다
    TIMER_SYSTEM
};

static COLORREF ToColorRef(UINT32 color)
{
    return RGB((color >> 16) & 0xFF, (color >> 8) & 0xFF, color & 0xFF);
}

static bool IsInside(const D2D1_RECT_F& rect, float x, float y)
{
    return x >= rect.left && x < rect.right && y >= rect.top && y < rect.bottom;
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

static std::wstring GetFullPath(const std::wstring& path)
{
    std::wstring full(32768, L'\0');

    if (path.empty())
    {
        return path;
    }
    full.resize(GetFullPathNameW(path.c_str(), static_cast<DWORD>(full.size()), &full[0], nullptr));
    return full;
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

CMainWindow::CMainWindow() : m_ui(m_canvas, m_settings), m_frame(m_canvas, m_ui, m_settings, false), m_panel(m_canvas, m_ui, m_settings), m_logo(m_canvas, m_settings)
{
    LoadSettings(m_settings);
    m_diffGrid.columns = { { L"종류", 90.0f, false }, { L"왼쪽 줄", 104.0f, false }, { L"오른쪽 줄", 104.0f, false }, { L"내용", 0.0f, true } };
    m_findGrid.columns = { { L"위치", 130.0f, false }, { L"내용", 0.0f, true } };
    m_mergeGrid.columns = { { L"위치", 130.0f, false }, { L"시각", 100.0f, false }, { L"상태", 120.0f, false }, { L"가져온 곳", 170.0f, false }, { L"내용", 0.0f, true } };
    m_recentGrid.columns = { { L"", 0.0f, false } };
}

const wchar_t* CMainWindow::GetClassName()
{
    return CLASS_NAME;
}

HWND CMainWindow::GetWindow()
{
    return m_window;
}

CCanvas& CMainWindow::GetCanvas()
{
    return m_canvas;
}

CUi& CMainWindow::GetUi()
{
    return m_ui;
}

Settings& CMainWindow::GetSettings()
{
    return m_settings;
}

void CMainWindow::Redraw()
{
    m_fullPending = true;
    m_linePending = false;
    InvalidateRect(m_window, nullptr, FALSE);
}

void CMainWindow::RedrawLine()
{
    if (m_fullPending)
    {
        return;
    }
    m_linePending = true;
    InvalidateRect(m_window, nullptr, FALSE);
}

void CMainWindow::StartRest()
{
    SetTimer(m_window, TIMER_REST, 2000, nullptr);
}

void CMainWindow::SetMessage(const std::wstring& text)
{
    m_message = text;
    SetTimer(m_window, TIMER_MESSAGE, 6000, nullptr);
    Redraw();
}

void CMainWindow::ShowError(const std::wstring& text)
{
    MessageBoxW(m_window, text.c_str(), APP_NAME, MB_ICONWARNING);
}

int CMainWindow::ShowMenu(HMENU menu)
{
    MenuPlace place;

    GetCursorPos(&place.point);
    int command = ShowThemeMenu(m_window, m_settings, menu, place);
    DestroyMenu(menu);
    return command;
}

int CMainWindow::ShowMenuBelow(HMENU menu, const D2D1_RECT_F& rect)
{
    MenuPlace place;
    POINT top = m_canvas.ToPixel(rect.left, rect.top - 1.0f);

    place.point = m_canvas.ToPixel(rect.left, rect.bottom + 1.0f);
    place.width = static_cast<int>((rect.right - rect.left) * m_canvas.GetScale());
    ClientToScreen(m_window, &place.point);
    ClientToScreen(m_window, &top);
    place.above = top.y;
    int command = ShowThemeMenu(m_window, m_settings, menu, place);
    DestroyMenu(menu);
    return command;
}

// 메뉴 줄의 메뉴. 연 채로 옆 제목으로 옮기면 그 메뉴가 이어서 열린다.
int CMainWindow::ShowMenuBar(int index)
{
    int command = 0;

    while (index >= 0 && index < MENU_COUNT)
    {
        MenuPlace place;
        HMENU menu = BuildMenu(static_cast<MenuId>(index));
        int next = -1;

        for (int i = 0; i < MENU_COUNT; ++i)
        {
            float right = m_menuEnd;
            if (i + 1 < MENU_COUNT)
            {
                right = m_menuLeft[i + 1];
            }
            RECT rect = m_canvas.ToPixels(D2D1::RectF(m_menuLeft[i], 0.0f, right, MENU_HEIGHT));
            MapWindowPoints(m_window, nullptr, reinterpret_cast<POINT*>(&rect), 2);
            place.rivals.push_back(rect);
        }
        place.current = index;
        place.point = m_canvas.ToPixel(m_menuLeft[index], MENU_HEIGHT - 2.0f);
        ClientToScreen(m_window, &place.point);

        m_openMenu = index;
        Redraw();
        command = ShowThemeMenu(m_window, m_settings, menu, place, &next);
        DestroyMenu(menu);
        index = next;
    }
    m_openMenu = -1;
    Redraw();
    return command;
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

    // WS_CLIPCHILDREN 이 없으면 입력 칸 위에 배경이 덧그려져 깜빡인다
    HWND window = CreateWindowExW(WS_EX_ACCEPTFILES, CLASS_NAME, APP_NAME, WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT, 1360, 860, nullptr, nullptr, instance, this);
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
        width = std::min(static_cast<int>(1360 * m_canvas.GetScale()), static_cast<int>(work.right - work.left));
        height = std::min(static_cast<int>(860 * m_canvas.GetScale()), static_cast<int>(work.bottom - work.top));
    }
    SetWindowPos(window, nullptr, 0, 0, width, height, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);

    ACCEL keys[] =
    {
        { FVIRTKEY | FCONTROL, 'O', CMD_OPEN_FILES },
        { FVIRTKEY | FCONTROL | FSHIFT, 'O', CMD_OPEN_FOLDERS },
        { FVIRTKEY | FCONTROL, 'S', CMD_SAVE },
        { FVIRTKEY | FCONTROL | FSHIFT, 'S', CMD_SAVE_ALL },
        { FVIRTKEY | FCONTROL, 'W', CMD_CLOSE_TAB },
        { FVIRTKEY | FCONTROL, VK_F4, CMD_CLOSE_TAB },
        { FVIRTKEY | FCONTROL, VK_TAB, CMD_NEXT_TAB },
        { FVIRTKEY | FCONTROL | FSHIFT, VK_TAB, CMD_PREVIOUS_TAB },
        { FVIRTKEY | FCONTROL, 'F', CMD_FIND },
        { FVIRTKEY | FCONTROL, 'H', CMD_REPLACE },
        { FVIRTKEY | FCONTROL, 'G', CMD_GOTO_LINE },
        { FVIRTKEY, VK_F3, CMD_FIND_NEXT },
        { FVIRTKEY | FSHIFT, VK_F3, CMD_FIND_PREVIOUS },
        { FVIRTKEY | FCONTROL, 'L', CMD_LOCK },
        { FVIRTKEY | FCONTROL, 'E', CMD_REVEAL },
        { FVIRTKEY, VK_F9, CMD_STATUS_PANEL },
        { FVIRTKEY | FCONTROL, 'M', CMD_PIN_LINE },
        { FVIRTKEY | FCONTROL, '1', CMD_VIEW_ALL },
        { FVIRTKEY | FCONTROL, '2', CMD_VIEW_DIFF },
        { FVIRTKEY | FCONTROL, '3', CMD_VIEW_CONTEXT },
        { FVIRTKEY | FCONTROL, VK_OEM_PLUS, CMD_ZOOM_IN },
        { FVIRTKEY | FCONTROL, VK_ADD, CMD_ZOOM_IN },
        { FVIRTKEY | FCONTROL, VK_OEM_MINUS, CMD_ZOOM_OUT },
        { FVIRTKEY | FCONTROL, VK_SUBTRACT, CMD_ZOOM_OUT },
        { FVIRTKEY | FCONTROL, '0', CMD_ZOOM_RESET },
        { FVIRTKEY, VK_F5, CMD_RELOAD },
        { FVIRTKEY, VK_F7, CMD_PREVIOUS },
        { FVIRTKEY, VK_F8, CMD_NEXT },
        { FVIRTKEY | FCONTROL, VK_F7, CMD_PREVIOUS_FILE },
        { FVIRTKEY | FCONTROL, VK_F8, CMD_NEXT_FILE },
        { FVIRTKEY | FALT | FSHIFT, VK_LEFT, CMD_COPY_ROWS_LEFT },
        { FVIRTKEY | FALT | FSHIFT, VK_RIGHT, CMD_COPY_ROWS_RIGHT },
        { FVIRTKEY | FALT, VK_LEFT, CMD_COPY_LEFT },
        { FVIRTKEY | FALT, VK_RIGHT, CMD_COPY_RIGHT }
    };
    m_accelerators = CreateAcceleratorTableW(keys, ARRAYSIZE(keys));

    if (m_settings.maximized && show == SW_SHOWNORMAL)
    {
        show = SW_SHOWMAXIMIZED;
    }
    ShowWindow(window, show);
    SetFocus(window);
    return true;
}

// 오류로 꺼지기 직전에 불린다. 화면을 건드리지 않고 저장하지 않은 편집만 적는다.
void CMainWindow::Rescue()
{
    for (const std::unique_ptr<CPage>& page : m_pages)
    {
        page->OnRest();
    }
}

int CMainWindow::Run()
{
    MSG message = {};

    while (true)
    {
        // 움직이는 동안에는 할 일이 없을 때마다 다음 그림을 그린다. 모니터의 주기에 맞추므로 120Hz 화면에서는 그만큼 부드럽다.
        if (m_moving && !IsIconic(m_window) && !PeekMessageW(&message, nullptr, 0, 0, PM_NOREMOVE))
        {
            WaitFrame();
            Redraw();
            UpdateWindow(m_window);
            continue;
        }
        if (GetMessageW(&message, nullptr, 0, 0) <= 0)
        {
            break;
        }
        if (!TranslateAcceleratorW(m_window, m_accelerators, &message))
        {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }

        // 여기까지 돌아왔으면 메뉴도 질문 창도 모두 끝났으므로 닫은 화면을 만지는 코드가 없다
        m_closedPages.clear();
    }
    m_closedPages.clear();
    DestroyAcceleratorTable(m_accelerators);
    return static_cast<int>(message.wParam);
}

// 모니터가 다음 화면을 보여 줄 때까지 기다린다. 기다릴 수 없는 환경이면 직접 쉰다.
void CMainWindow::WaitFrame()
{
    const double SHORTEST_FRAME = 5.0;

    DwmFlush();
    if (GetMotionTime() - m_frameTime < SHORTEST_FRAME)
    {
        Sleep(8);
    }
}

LRESULT CALLBACK CMainWindow::WindowProc(HWND window, UINT message, WPARAM wp, LPARAM lp)
{
    CMainWindow* self = reinterpret_cast<CMainWindow*>(GetWindowLongPtrW(window, GWLP_USERDATA));

    if (message == WM_NCCREATE)
    {
        self = static_cast<CMainWindow*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
        self->m_window = window;
        self->m_frame.Attach(window);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    if (self == nullptr)
    {
        return DefWindowProcW(window, message, wp, lp);
    }
    return self->OnMessage(message, wp, lp);
}

// 입력 칸의 Enter 와 Esc 를 받는다. 표준 입력 칸은 이 키들을 알려 주지 않는다.
LRESULT CALLBACK CMainWindow::EditProc(HWND window, UINT message, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR data)
{
    CMainWindow* self = reinterpret_cast<CMainWindow*>(data);

    if (message == WM_KEYDOWN && wp == VK_RETURN)
    {
        self->OnEditReturn(static_cast<EditId>(id));
        return 0;
    }
    if (message == WM_KEYDOWN && wp == VK_ESCAPE)
    {
        self->UpdatePathBoxes();
        SetFocus(self->m_window);
        return 0;
    }
    if (message == WM_KEYDOWN && wp == 'A' && GetKeyState(VK_CONTROL) < 0)
    {
        SendMessageW(window, EM_SETSEL, 0, -1);
        return 0;
    }

    // Enter 와 Esc, Ctrl+A 의 글자 입력까지 막아야 경고음이 나지 않는다
    if (message == WM_CHAR && (wp == VK_RETURN || wp == VK_ESCAPE || wp == 1))
    {
        return 0;
    }
    return DefSubclassProc(window, message, wp, lp);
}

LRESULT CMainWindow::OnMessage(UINT message, WPARAM wp, LPARAM lp)
{
    D2D1_POINT_2F mouse = m_canvas.FromPixel(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
    float x = mouse.x;
    float y = mouse.y;
    CPage* page = GetPage();
    LRESULT frame = 0;

    if (m_frame.OnMessage(message, wp, lp, frame))
    {
        return frame;
    }
    switch (message)
    {
    case WM_CREATE:
        OnCreate();
        return 0;

    case WM_SIZE:
        if (wp == SIZE_MINIMIZED)
        {
            return 0;
        }
        m_canvas.Resize();
        UpdateFrame();
        Layout();
        Redraw();
        return 0;

    case WM_DPICHANGED:
    {
        const RECT* rect = reinterpret_cast<const RECT*>(lp);
        SetWindowPos(m_window, nullptr, rect->left, rect->top, rect->right - rect->left, rect->bottom - rect->top, SWP_NOZORDER | SWP_NOACTIVATE);
        m_canvas.Resize();
        ApplyTheme();
        return 0;
    }

    case WM_GETMINMAXINFO:
        reinterpret_cast<MINMAXINFO*>(lp)->ptMinTrackSize.x = static_cast<LONG>(800 * m_canvas.GetScale());
        reinterpret_cast<MINMAXINFO*>(lp)->ptMinTrackSize.y = static_cast<LONG>(560 * m_canvas.GetScale());
        return 0;

    case WM_ERASEBKGND:
        return 1;

    case WM_PAINT:
        OnPaint();
        return 0;

    // 읽기 전용 입력 칸은 STATIC 쪽으로 색을 묻는다
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLOREDIT:
        SetTextColor(reinterpret_cast<HDC>(wp), ToColorRef(m_settings.GetTheme().text));
        SetBkColor(reinterpret_cast<HDC>(wp), ToColorRef(m_settings.GetTheme().background));
        return reinterpret_cast<LRESULT>(m_editBrush);

    case WM_COMMAND:
        if (lp == 0)
        {
            // 질문 창이 떠 있는 동안 들어온 명령은 버린다. 그 창을 띄운 화면이 닫히면 돌아갈 곳이 없어진다.
            if (IsWindowEnabled(m_window))
            {
                OnCommand(LOWORD(wp), 0);
            }
        }
        else if (HIWORD(wp) == EN_CHANGE && reinterpret_cast<HWND>(lp) == m_edits[EDIT_FIND])
        {
            UpdateFind();
        }
        return 0;

    case WM_KEYDOWN:
        OnKeyDown(wp);
        return 0;

    case WM_SYSKEYDOWN:
        if (OnMenuKey(wp))
        {
            return 0;
        }
        break;

    case WM_SYSCHAR:
        // Alt 와 함께 누른 메뉴 글자의 경고음을 막는다. Alt+Space 는 창 메뉴라 남겨 둔다.
        if (wp != VK_SPACE)
        {
            return 0;
        }
        break;

    case WM_CHAR:
        // Ctrl 과 함께 누른 글자는 단축키이지 입력이 아니다
        if (page != nullptr && GetKeyState(VK_CONTROL) >= 0)
        {
            page->OnChar(static_cast<wchar_t>(wp));
            SetTimer(m_window, TIMER_IDLE, 150, nullptr);
            UpdateTitle();
        }
        return 0;

    case WM_IME_STARTCOMPOSITION:
    {
        // 한글을 조합하는 동안 보이는 글자를 커서 자리에 맞춘다
        D2D1_RECT_F caret = {};
        HIMC context = ImmGetContext(m_window);
        if (page != nullptr && context != nullptr && page->GetCaretRect(caret))
        {
            float scale = m_canvas.GetScale();
            COMPOSITIONFORM form = {};
            LOGFONTW font = {};

            form.dwStyle = CFS_POINT;
            form.ptCurrentPos = m_canvas.ToPixel(caret.left, caret.top + 1.0f);
            font.lfHeight = -static_cast<LONG>(m_settings.GetFontSize() * scale);
            font.lfCharSet = HANGUL_CHARSET;
            wcscpy(font.lfFaceName, L"맑은 고딕");
            ImmSetCompositionWindow(context, &form);
            ImmSetCompositionFontW(context, &font);
        }
        if (context != nullptr)
        {
            ImmReleaseContext(m_window, context);
        }
        break;
    }

    case WM_PANEL_CLOSED:
        Refresh();
        return 0;

    case WM_SETFOCUS:
    case WM_KILLFOCUS:
        if (page != nullptr)
        {
            page->OnFocus(message == WM_SETFOCUS);
        }
        Redraw();
        return 0;

    case WM_TIMER:
        if (wp == TIMER_BLINK && page != nullptr && GetFocus() == m_window && page->OnBlink())
        {
            RedrawLine();
        }
        if (wp == TIMER_BLINK && page != nullptr && page->OnTick())
        {
            Redraw();
        }
        if (wp == TIMER_IDLE)
        {
            KillTimer(m_window, TIMER_IDLE);
            if (page != nullptr)
            {
                page->OnIdle();
            }
        }
        if (wp == TIMER_MESSAGE)
        {
            KillTimer(m_window, TIMER_MESSAGE);
            m_message.clear();
            Redraw();
        }
        if (wp == TIMER_REST)
        {
            // 그 사이에 다른 탭으로 옮겼을 수도 있으므로 모두 부른다. 바뀐 것이 없는 탭은 아무 일도 하지 않는다.
            KillTimer(m_window, TIMER_REST);
            for (const std::unique_ptr<CPage>& item : m_pages)
            {
                item->OnRest();
            }
        }
        if (wp == TIMER_FRAME)
        {
            const double LATE_FRAME = 30.0;
            if (!m_moving)
            {
                KillTimer(m_window, TIMER_FRAME);
            }
            else if (GetMotionTime() - m_frameTime > LATE_FRAME)
            {
                Redraw();
            }
        }
        if (wp == TIMER_DISK)
        {
            KillTimer(m_window, TIMER_DISK);
            PostMessageW(m_window, WM_CHECK_DISK, 0, 0);
        }
        if (wp == TIMER_SYSTEM && !IsIconic(m_window))
        {
            m_panel.Update();
            if (m_panel.IsShown() || (GetPage() == nullptr && m_logo.Wake()))
            {
                Redraw();
            }
            else
            {
                m_pillPending = true;
                InvalidateRect(m_window, nullptr, FALSE);
            }
        }
        if (wp == TIMER_TIP)
        {
            KillTimer(m_window, TIMER_TIP);
            m_showTip = true;
            Redraw();
        }
        return 0;

    case WM_LBUTTONDOWN:
    case WM_LBUTTONDBLCLK:
    {
        int clicks = 1;
        if (message == WM_LBUTTONDBLCLK)
        {
            clicks = 2;
        }
        // 화면의 단추와 목록은 마지막으로 그린 것을 기준으로 찾는다. 바뀐 내용이 아직 그려지지 않았으면 먼저 그린다.
        AddCrashNote(NOTE_MOUSE, clicks);
        UpdateWindow(m_window);
        OnMouseDown(x, y, clicks, (wp & MK_SHIFT) != 0);
        return 0;
    }

    case WM_MBUTTONDOWN:
    {
        UpdateWindow(m_window);
        // 탭을 휠 단추로 누르면 닫는다
        const UiHit* hit = m_ui.Find(x, y);
        if (hit != nullptr && (hit->command == CMD_TAB || hit->command == CMD_TAB_CLOSE))
        {
            ClosePage(hit->value);
        }
        return 0;
    }

    case WM_LBUTTONUP:
        OnMouseUp();
        return 0;

    case WM_RBUTTONUP:
        AddCrashNote(NOTE_MOUSE, 3);
        UpdateWindow(m_window);
        SetFocus(m_window);
        if (page != nullptr && IsInside(m_pageRect, x, y))
        {
            page->OnContextMenu(x, y);
            Refresh();
        }
        return 0;

    case WM_MOUSEMOVE:
        OnMouseMove(x, y, (wp & MK_LBUTTON) != 0);
        return 0;

    case WM_MOUSELEAVE:
        m_tracking = false;
        m_showTip = false;
        m_ui.ClearMouse();
        if (page != nullptr)
        {
            page->OnMouseMove(-1.0f, -1.0f, false);
        }
        Redraw();
        return 0;

    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT && reinterpret_cast<HWND>(wp) == m_window)
        {
            LPCWSTR cursor = IDC_ARROW;
            if (m_drag == DRAG_SIDE_SPLIT || (m_settings.showSide && std::abs(m_mouseX - m_sideRect.right - SPLIT / 2.0f) < SPLIT && IsInside(D2D1::RectF(0.0f, m_sideRect.top, 5000.0f, m_sideRect.bottom), m_mouseX, m_mouseY)))
            {
                cursor = IDC_SIZEWE;
            }
            else if (m_drag == DRAG_BOTTOM_SPLIT || (m_settings.showBottom && std::abs(m_mouseY - m_bottomRect.top + SPLIT / 2.0f) < SPLIT))
            {
                cursor = IDC_SIZENS;
            }
            else if (GetPage() != nullptr && IsInside(m_pageRect, m_mouseX, m_mouseY))
            {
                cursor = GetPage()->GetCursorShape(m_mouseX, m_mouseY);
            }
            SetCursor(LoadCursorW(nullptr, cursor));
            return TRUE;
        }
        break;

    case WM_MOUSEWHEEL:
    case WM_MOUSEHWHEEL:
    {
        POINT point = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        float notches = GET_WHEEL_DELTA_WPARAM(wp) / static_cast<float>(WHEEL_DELTA);
        bool sideways = (GET_KEYSTATE_WPARAM(wp) & MK_SHIFT) != 0;
        if (message == WM_MOUSEHWHEEL)
        {
            // 가로 휠은 오른쪽이 양수라 세로 휠과 방향이 반대이다
            sideways = true;
            notches = -notches;
        }
        ScreenToClient(m_window, &point);
        mouse = m_canvas.FromPixel(point.x, point.y);
        OnWheel(mouse.x, mouse.y, notches, sideways, (GET_KEYSTATE_WPARAM(wp) & MK_CONTROL) != 0);
        return 0;
    }

    case WM_DROPFILES:
        OnDropFiles(reinterpret_cast<HDROP>(wp));
        return 0;

    case WM_SETTINGS_PREVIEW:
        ApplyTheme();
        return 0;

    case WM_ACTIVATE:
        // 활성화 처리 중에 질문 창을 띄우면 창 순서가 꼬이므로 잠시 뒤로 미룬다
        if (LOWORD(wp) != WA_INACTIVE)
        {
            PostMessageW(m_window, WM_CHECK_DISK, 0, 0);
        }
        break;

    case WM_CHECK_DISK:
    {
        // 메뉴를 고르거나 마우스로 끄는 동안 내용이 바뀌면 고르던 줄이 달라진다. 끝난 뒤에 확인한다.
        GUITHREADINFO info = {};
        info.cbSize = sizeof(info);
        if (GetGUIThreadInfo(GetCurrentThreadId(), &info) && ((info.flags & (GUI_INMENUMODE | GUI_POPUPMENUMODE)) != 0 || info.hwndCapture == m_window))
        {
            SetTimer(m_window, TIMER_DISK, 300, nullptr);
            return 0;
        }
        if (page != nullptr && IsWindowEnabled(m_window))
        {
            page->OnActivate();
        }
        return 0;
    }

    case WM_PAGE_RESULT:
        // 결과를 받은 화면이 오류 창을 띄우는 동안 탭이 늘거나 줄 수 있다. 목록을 돌면서 부르지 않고 찾은 뒤에 부른다.
        AddCrashNote(NOTE_RESULT, static_cast<int>(wp));
        page = nullptr;
        for (const std::unique_ptr<CPage>& item : m_pages)
        {
            if (item->id == static_cast<int>(wp))
            {
                page = item.get();
            }
        }
        if (page != nullptr)
        {
            page->OnResult();
        }
        return 0;

    case WM_COPYDATA:
    {
        // 다른 실행에서 넘긴 경로. 널 글자로 나뉘어 있다. 보낸 쪽을 붙잡지 않도록 여는 일은 뒤로 미룬다.
        // 우리 프로그램이 아닌 곳에서도 올 수 있으므로 표시와 크기를 확인한다.
        const COPYDATASTRUCT* data = reinterpret_cast<const COPYDATASTRUCT*>(lp);
        if (data == nullptr || data->dwData != OPEN_MARK || data->lpData == nullptr)
        {
            return FALSE;
        }
        std::wstring text(static_cast<const wchar_t*>(data->lpData), data->cbData / sizeof(wchar_t));
        size_t split = text.find(L'\0');
        if (split == std::wstring::npos)
        {
            return FALSE;
        }
        OpenRequest request;
        request.left = text.substr(0, split);
        request.right = text.substr(split + 1);
        request.right.resize(wcslen(request.right.c_str()));
        m_requests.push_back(request);
        PostMessageW(m_window, WM_OPEN_REQUEST, 0, 0);
        return TRUE;
    }

    case WM_ENABLE:
        // 질문 창이 닫혔다. 그동안 미뤄 둔 것을 연다.
        if (wp != FALSE && !m_requests.empty())
        {
            PostMessageW(m_window, WM_OPEN_REQUEST, 0, 0);
        }
        break;

    case WM_OPEN_REQUEST:
        // 질문 창이 떠 있는 동안 탭이 바뀌면 그 창을 띄운 쪽이 엉뚱한 탭을 만지게 된다. 창이 닫힐 때까지 미룬다.
        if (m_requests.empty() || !IsWindowEnabled(m_window))
        {
            return 0;
        }
        if (IsIconic(m_window))
        {
            ShowWindow(m_window, SW_RESTORE);
        }
        SetForegroundWindow(m_window);
        {
            OpenRequest request = m_requests.front();
            m_requests.erase(m_requests.begin());
            Open(request);
        }
        if (!m_requests.empty())
        {
            PostMessageW(m_window, WM_OPEN_REQUEST, 0, 0);
        }
        return 0;

    case WM_CLOSE:
        // 질문 창이 떠 있는데 작업 표시줄에서 닫으면 창을 띄운 화면이 그 창보다 먼저 사라진다
        if (!IsWindowEnabled(m_window))
        {
            return 0;
        }
        OnClose();
        return 0;

    case WM_DESTROY:
        m_watch.Stop();
        DeleteObject(m_editFont);
        DeleteObject(m_editBrush);
        PostQuitMessage(m_exitCode);
        return 0;
    }
    return DefWindowProcW(m_window, message, wp, lp);
}

void CMainWindow::OnCreate()
{
    static const wchar_t* const hints[EDIT_COUNT] = { L"왼쪽 파일이나 폴더", L"오른쪽 파일이나 폴더", L"찾기 (Ctrl+F)", L"바꿀 글자" };

    if (!m_canvas.Create(m_window))
    {
        MessageBoxW(m_window, L"화면을 준비하지 못했습니다. 그래픽 드라이버를 확인해 주십시오.", APP_NAME, MB_ICONERROR);
        return;
    }
    for (int i = 0; i < EDIT_COUNT; ++i)
    {
        m_edits[i] = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL, 0, 0, 0, 0, m_window, nullptr, nullptr, nullptr);
        SetWindowSubclass(m_edits[i], EditProc, i, reinterpret_cast<DWORD_PTR>(this));
        SendMessageW(m_edits[i], EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(hints[i]));
        SendMessageW(m_edits[i], EM_LIMITTEXT, 32767, 0);
    }
    SetTimer(m_window, TIMER_BLINK, 530, nullptr);
    SetTimer(m_window, TIMER_SYSTEM, 1000, nullptr);
    m_panel.Update();
    m_watch.Start(m_window, WM_CHECK_DISK);

    // 확인하지 않고 잊은 기록이 끝없이 남지 않게 한다
    const int KEEP_DAYS = 30;
    UpdateMergeFolder(m_settings);
    CMergeLog::Clean(KEEP_DAYS);
    ApplyTheme();
}

// 테마나 화면 배율이 바뀐 뒤 색과 글꼴에 의존하는 것을 모두 다시 만든다
void CMainWindow::ApplyTheme()
{
    UpdateMergeFolder(m_settings);
    const Theme& theme = m_settings.GetTheme();

    SetDarkMenus(theme.dark);

    HFONT oldFont = m_editFont;
    m_editFont = CreateFontW(-static_cast<int>(12.5f * m_canvas.GetScale()), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"맑은 고딕");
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
    m_canvas.SetTitleFont(theme.captionFont, theme.captionBold);
    for (const std::unique_ptr<CPage>& page : m_pages)
    {
        page->OnSettings();
    }

    // 배율이나 창 틀이 바뀌었을 수 있으므로 입력 칸의 자리를 처음부터 다시 잡는다
    m_frame.Update();
    ResetEdits();
    m_gridRevision = -1;
    Refresh();
}

void CMainWindow::ResetEdits()
{
    for (D2D1_RECT_F& rect : m_editRects)
    {
        rect = D2D1::RectF(0.0f, 0.0f, 0.0f, 0.0f);
    }
}

// 최대화하면 창 틀의 두께가 달라진다. 입력 칸은 창의 픽셀 자리로 놓이므로 함께 옮겨야 한다.
void CMainWindow::UpdateFrame()
{
    if (!m_frame.Update())
    {
        return;
    }
    ResetEdits();
    for (const std::unique_ptr<CPage>& page : m_pages)
    {
        page->OnSettings();
    }
}

float CMainWindow::GetSearchLeft() const
{
    const float WIDEST = 290.0f;

    // 창이 좁으면 메뉴 글자를 가리지 않는 데까지만 넓힌다
    return std::max(m_menuEnd + 12.0f, m_menuRect.right - WIDEST);
}

// 지금 보는 비교의 두 파일을 지켜보게 한다
void CMainWindow::UpdateWatch()
{
    CFilePage* file = GetFilePage();
    std::wstring paths[SIDE_COUNT];

    for (int i = SIDE_LEFT; i < SIDE_COUNT && file != nullptr; ++i)
    {
        const CTextFile& text = file->GetDocument().GetFile(static_cast<Side>(i));
        if (!text.IsMemory())
        {
            paths[i] = text.GetPath();
        }
    }
    if (paths[SIDE_LEFT] != m_watched[SIDE_LEFT] || paths[SIDE_RIGHT] != m_watched[SIDE_RIGHT])
    {
        m_watched[SIDE_LEFT] = paths[SIDE_LEFT];
        m_watched[SIDE_RIGHT] = paths[SIDE_RIGHT];
        m_watch.SetPaths(paths[SIDE_LEFT], paths[SIDE_RIGHT]);
    }
}

void CMainWindow::Refresh()
{
    UpdateWatch();
    Layout();
    UpdateTitle();
    Redraw();
}

CPage* CMainWindow::GetPage() const
{
    if (m_active < 0 || m_active >= static_cast<int>(m_pages.size()))
    {
        return nullptr;
    }
    return m_pages[m_active].get();
}

CFilePage* CMainWindow::GetFilePage() const
{
    return dynamic_cast<CFilePage*>(GetPage());
}

CFolderPage* CMainWindow::GetFolderPage() const
{
    CFolderPage* found = nullptr;

    for (const std::unique_ptr<CPage>& page : m_pages)
    {
        CFolderPage* folder = dynamic_cast<CFolderPage*>(page.get());
        if (folder != nullptr && (found == nullptr || folder->id == m_lastFolderId))
        {
            found = folder;
        }
    }
    return found;
}

int CMainWindow::AddPage(std::unique_ptr<CPage> page)
{
    if (page->id == 0)
    {
        page->id = m_nextId++;
    }
    m_pages.push_back(std::move(page));
    SelectPage(static_cast<int>(m_pages.size()) - 1);
    return m_active;
}

void CMainWindow::SelectPage(int index)
{
    CPage* old = GetPage();

    if (old != nullptr && index != m_active)
    {
        old->OnDeactivate();
    }
    m_active = std::clamp(index, -1, static_cast<int>(m_pages.size()) - 1);
    AddCrashNote(NOTE_PAGE, m_active);
    if (GetPage() != nullptr && dynamic_cast<CFolderPage*>(GetPage()) != nullptr)
    {
        m_lastFolderId = GetPage()->id;
        m_treeScroll = 0.0f;
    }
    m_gridRevision = -1;
    UpdatePathBoxes();
    if (GetFilePage() != nullptr)
    {
        GetFilePage()->SetFind(GetEditText(EDIT_FIND), m_findOptions);
    }

    const wchar_t* hint = L"찾기 (Ctrl+F)";
    if (dynamic_cast<CFolderPage*>(GetPage()) != nullptr)
    {
        hint = L"이름 거르기 (*.cpp;-*.h)";
    }
    SendMessageW(m_edits[EDIT_FIND], EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(hint));
    Refresh();
    SetFocus(m_window);
    PostMessageW(m_window, WM_CHECK_DISK, 0, 0);
}

int CMainWindow::FindPage(const CPage* page) const
{
    for (size_t i = 0; i < m_pages.size(); ++i)
    {
        if (m_pages[i].get() == page)
        {
            return static_cast<int>(i);
        }
    }
    return -1;
}

// 목록에서 빼되 바로 지우지는 않는다. 그 화면이 띄운 메뉴나 질문 창에서 아직 돌아오지 않았을 수 있고,
// 그때 지우면 돌아온 코드가 없어진 화면을 만지다가 프로그램이 꺼진다. 실제로 지우는 곳은 Run 이다.
void CMainWindow::BuryPage(int index)
{
    m_pages[index]->OnDeactivate();
    m_closedPages.push_back(std::move(m_pages[index]));
    m_pages.erase(m_pages.begin() + index);
}

bool CMainWindow::ClosePage(int index)
{
    if (index < 0 || index >= static_cast<int>(m_pages.size()))
    {
        return true;
    }
    if (index != m_active)
    {
        // 무엇을 저장할지 묻기 전에 그 화면을 보여 준다. 고친 것이 없으면 그냥 닫는다.
        if (m_pages[index]->IsModified())
        {
            SelectPage(index);
        }
    }

    CPage* page = m_pages[index].get();
    if (!page->CanClose())
    {
        return false;
    }

    // 저장할지 묻는 동안 탭이 늘거나 줄었을 수 있으므로 번호를 다시 찾는다
    index = FindPage(page);
    if (index < 0)
    {
        return true;
    }

    // 버전 관리 도구가 결과를 알 수 있도록 마지막으로 닫은 화면의 결과를 종료 코드로 남긴다
    CFilePage* file = dynamic_cast<CFilePage*>(m_pages[index].get());
    CMergePage* merge = dynamic_cast<CMergePage*>(m_pages[index].get());
    m_exitCode = 0;
    if ((file != nullptr && file->GetDocument().GetDiffCount() > 0) || (merge != nullptr && !merge->IsResolved()))
    {
        m_exitCode = 1;
    }

    int next = m_active;
    if (index < m_active || m_active == static_cast<int>(m_pages.size()) - 1)
    {
        --next;
    }
    BuryPage(index);
    m_active = -1;
    if (m_endWithTab && m_pages.empty())
    {
        PostMessageW(m_window, WM_CLOSE, 0, 0);
    }
    if (next < 0 && !m_pages.empty())
    {
        next = 0;
    }
    SelectPage(next);
    return true;
}

void CMainWindow::OnClose()
{
    for (int i = 0; i < static_cast<int>(m_pages.size()); ++i)
    {
        CPage* page = m_pages[i].get();
        if (page->IsModified())
        {
            SelectPage(i);
        }
        if (!page->CanClose())
        {
            return;
        }
    }

    WINDOWPLACEMENT place = {};
    place.length = sizeof(place);
    GetWindowPlacement(m_window, &place);
    m_settings.maximized = place.showCmd == SW_SHOWMAXIMIZED;
    m_settings.windowWidth = place.rcNormalPosition.right - place.rcNormalPosition.left;
    m_settings.windowHeight = place.rcNormalPosition.bottom - place.rcNormalPosition.top;
    SaveSettings(m_settings);

    CFilePage* file = GetFilePage();
    CMergePage* merge = dynamic_cast<CMergePage*>(GetPage());
    if (file != nullptr)
    {
        m_exitCode = static_cast<int>(file->GetDocument().GetDiffCount() > 0);
    }
    if (merge != nullptr)
    {
        m_exitCode = static_cast<int>(!merge->IsResolved());
    }
    m_active = -1;
    while (!m_pages.empty())
    {
        BuryPage(static_cast<int>(m_pages.size()) - 1);
    }
    DestroyWindow(m_window);
}

// 지난번에 비정상으로 끝나 저장하지 못한 내용이 있으면 되살릴지 묻는다
void CMainWindow::Recover()
{
    std::vector<RecoveryItem> items = FindRecovery();
    std::wstring text = L"지난번에 저장하지 못한 편집이 있습니다. 되살리겠습니까?\n";

    if (items.empty())
    {
        return;
    }
    for (const RecoveryItem& item : items)
    {
        text += L"\n" + item.path[item.side];
    }

    bool restore = MessageBoxW(m_window, text.c_str(), APP_NAME, MB_YESNO | MB_ICONQUESTION) == IDYES;
    for (const RecoveryItem& item : items)
    {
        if (restore)
        {
            OpenPair(item.path[SIDE_LEFT], item.path[SIDE_RIGHT]);
            if (GetFilePage() == nullptr || !GetFilePage()->Restore(item.side, item.text))
            {
                // 되살리지 못한 것은 지우지 않고 남겨 둔다
                continue;
            }
        }
        DeleteFileW(item.file.c_str());
    }
    Refresh();
}

void CMainWindow::Open(const OpenRequest& request)
{
    std::wstring left = GetFullPath(request.left);
    std::wstring right = GetFullPath(request.right);

    m_endWithTab = request.endWithTab;

    if (!request.git.empty())
    {
        OpenGit(GetFullPath(request.git));
        return;
    }
    if (!request.base.empty())
    {
        OpenMerge(left, GetFullPath(request.base), right, GetFullPath(request.output));
        return;
    }
    if (left.empty() && right.empty())
    {
        return;
    }
    OpenPair(left, right);
    if (GetFilePage() != nullptr)
    {
        GetFilePage()->SetNames(request.leftName, request.rightName);
        if (request.line > 0)
        {
            GetFilePage()->GoToLine(request.line);
        }
        UpdatePathBoxes();
    }
}

void CMainWindow::OpenPair(const std::wstring& left, const std::wstring& right)
{
    std::wstring paths[SIDE_COUNT] = { left, right };

    // 한쪽만 폴더면 그 안에서 같은 이름의 파일을 찾는다
    if (IsFolderPath(left) && !right.empty() && !IsFolderPath(right))
    {
        paths[SIDE_LEFT] = left + L"\\" + GetFileName(right);
    }
    if (IsFolderPath(right) && !left.empty() && !IsFolderPath(left))
    {
        paths[SIDE_RIGHT] = right + L"\\" + GetFileName(left);
    }

    // 이미 열려 있으면 그 탭으로 간다
    for (size_t i = 0; i < m_pages.size(); ++i)
    {
        std::wstring openLeft;
        std::wstring openRight;
        if (m_pages[i]->GetPaths(openLeft, openRight) && _wcsicmp(openLeft.c_str(), paths[SIDE_LEFT].c_str()) == 0 && _wcsicmp(openRight.c_str(), paths[SIDE_RIGHT].c_str()) == 0)
        {
            SelectPage(static_cast<int>(i));
            return;
        }
    }

    if (IsFolderPath(paths[SIDE_LEFT]) || IsFolderPath(paths[SIDE_RIGHT]))
    {
        std::unique_ptr<CFolderPage> page(new CFolderPage(*this));
        page->id = m_nextId++;
        for (int side = SIDE_LEFT; side < SIDE_COUNT; ++side)
        {
            if (!paths[side].empty())
            {
                page->OpenSide(static_cast<Side>(side), paths[side]);
            }
        }
        m_sideTab = SIDE_TAB_FOLDER;
        AddPage(std::move(page));
    }
    else
    {
        std::unique_ptr<CFilePage> page(new CFilePage(*this));
        page->OpenPair(paths[SIDE_LEFT], paths[SIDE_RIGHT]);
        if (!page->GetDocument().IsOpen(SIDE_LEFT) && !page->GetDocument().IsOpen(SIDE_RIGHT))
        {
            return;
        }
        AddPage(std::move(page));
    }
    if (!paths[SIDE_LEFT].empty() && !paths[SIDE_RIGHT].empty())
    {
        AddRecent(m_settings, paths[SIDE_LEFT], paths[SIDE_RIGHT]);
    }
}

void CMainWindow::OpenMemoryPair(const std::wstring& name, const std::string& left, const std::string& right, const std::wstring& leftName, const std::wstring& rightName)
{
    std::unique_ptr<CFilePage> page(new CFilePage(*this));

    page->OpenMemory(name, left, right);
    page->SetNames(leftName, rightName);
    AddPage(std::move(page));
}

void CMainWindow::OpenMerge(const std::wstring& left, const std::wstring& base, const std::wstring& right, const std::wstring& output)
{
    std::unique_ptr<CMergePage> page(new CMergePage(*this));

    if (page->Open(left, base, right, output))
    {
        AddPage(std::move(page));
    }
}

void CMainWindow::OpenGit(const std::wstring& folder)
{
    std::wstring root = PrepareRepository(*this, folder);

    if (!root.empty())
    {
        ShowGit(root);
    }
}

// 확인을 마친 저장소를 탭으로 연다. 이미 열려 있으면 그 탭으로 가서 새로 읽는다.
void CMainWindow::ShowGit(const std::wstring& root)
{
    AddRecentGit(m_settings, root);
    SaveSettings(m_settings);
    for (size_t i = 0; i < m_pages.size(); ++i)
    {
        CGitPage* opened = dynamic_cast<CGitPage*>(m_pages[i].get());
        if (opened != nullptr && lstrcmpiW(opened->GetRoot().c_str(), root.c_str()) == 0)
        {
            SelectPage(static_cast<int>(i));
            opened->OnCommand(CMD_GIT_REFRESH, 0);
            return;
        }
    }

    std::unique_ptr<CGitPage> page(new CGitPage(*this));
    page->id = m_nextId++;
    page->Open(root);
    AddPage(std::move(page));
}

// 클립보드의 글을 왼쪽에 놓는다. 오른쪽은 경로 칸에서 고르거나 붙여 넣으면 된다.
void CMainWindow::OpenClipboard()
{
    std::wstring text;

    if (!::OpenClipboard(m_window))
    {
        return;
    }
    HANDLE data = GetClipboardData(CF_UNICODETEXT);
    if (data != nullptr)
    {
        text = static_cast<const wchar_t*>(GlobalLock(data));
        GlobalUnlock(data);
    }
    CloseClipboard();

    int length = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
    std::string bytes(length, '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), &bytes[0], length, nullptr, nullptr);
    OpenMemoryPair(L"클립보드.txt", bytes, std::string(), std::wstring(), std::wstring());
}

// 경로 칸이나 끌어 놓기로 한쪽을 연다
void CMainWindow::OpenPath(Side side, const std::wstring& path)
{
    std::wstring full = GetFullPath(path);
    CFilePage* file = GetFilePage();
    CFolderPage* folder = dynamic_cast<CFolderPage*>(GetPage());
    std::wstring others[SIDE_COUNT] = { GetFullPath(CleanPath(GetEditText(EDIT_LEFT))), GetFullPath(CleanPath(GetEditText(EDIT_RIGHT))) };

    if (full.empty())
    {
        return;
    }
    if (IsFolderPath(full))
    {
        if (folder != nullptr)
        {
            folder->OpenSide(side, full);
            Refresh();
        }
        else
        {
            // 반대쪽 칸에 적힌 것도 폴더일 때만 함께 연다
            others[side] = full;
            for (std::wstring& other : others)
            {
                if (!IsFolderPath(other))
                {
                    other.clear();
                }
            }
            OpenPair(others[SIDE_LEFT], others[SIDE_RIGHT]);
        }
    }
    else if (file != nullptr)
    {
        if (file->GetDocument().IsModified(side) && !file->CanClose())
        {
            return;
        }
        file->OpenSide(side, full);
        m_gridRevision = -1;
    }
    else
    {
        std::wstring pair[SIDE_COUNT];
        pair[side] = full;
        OpenPair(pair[SIDE_LEFT], pair[SIDE_RIGHT]);
    }

    std::wstring left;
    std::wstring right;
    if (GetPage() != nullptr && GetPage()->GetPaths(left, right) && !left.empty() && !right.empty())
    {
        AddRecent(m_settings, left, right);
    }
    UpdatePathBoxes();
    Refresh();
}

void CMainWindow::OnDropFiles(HDROP drop)
{
    UINT count = DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0);
    std::vector<std::wstring> paths;
    POINT point = {};

    DragQueryPoint(drop, &point);
    for (UINT i = 0; i < count && i < 3; ++i)
    {
        std::wstring path(DragQueryFileW(drop, i, nullptr, 0) + 1, L'\0');
        DragQueryFileW(drop, i, &path[0], static_cast<UINT>(path.size()));
        path.resize(wcslen(path.c_str()));
        paths.push_back(path);
    }
    DragFinish(drop);

    if (paths.size() == 2)
    {
        OpenPair(paths[0], paths[1]);
    }
    if (paths.size() == 1)
    {
        // 놓은 쪽에 연다
        Side side = SIDE_LEFT;
        if (m_canvas.FromPixel(point.x, point.y).x > (m_pageRect.left + m_pageRect.right) / 2.0f)
        {
            side = SIDE_RIGHT;
        }
        OpenPath(side, paths[0]);
    }
    if (paths.size() == 3)
    {
        SetMessage(L"세 파일을 합치려면 파일 메뉴의 3-way 병합을 쓰십시오");
    }
}

void CMainWindow::UpdateTitle()
{
    std::wstring title;

    if (GetPage() != nullptr)
    {
        if (GetPage()->IsModified())
        {
            title = L"*";
        }
        title += GetPage()->GetTitle() + L" - ";
    }
    title += APP_NAME;
    if (title != m_title)
    {
        m_title = title;
        SetWindowTextW(m_window, title.c_str());
    }
}

void CMainWindow::UpdatePathBoxes()
{
    std::wstring left;
    std::wstring right;

    if (GetPage() != nullptr)
    {
        GetPage()->GetPaths(left, right);
    }
    SetWindowTextW(m_edits[EDIT_LEFT], left.c_str());
    SetWindowTextW(m_edits[EDIT_RIGHT], right.c_str());
}

std::wstring CMainWindow::GetEditText(EditId id) const
{
    std::wstring text(GetWindowTextLengthW(m_edits[id]) + 1, L'\0');

    GetWindowTextW(m_edits[id], &text[0], static_cast<int>(text.size()));
    text.resize(wcslen(text.c_str()));
    return text;
}

void CMainWindow::OnEditReturn(EditId id)
{
    switch (id)
    {
    case EDIT_LEFT:
        OpenPath(SIDE_LEFT, CleanPath(GetEditText(EDIT_LEFT)));
        SetFocus(m_window);
        break;
    case EDIT_RIGHT:
        OpenPath(SIDE_RIGHT, CleanPath(GetEditText(EDIT_RIGHT)));
        SetFocus(m_window);
        break;
    case EDIT_FIND:
        // 계속 Enter 를 눌러 훑을 수 있도록 입력 칸을 떠나지 않는다
        if (GetKeyState(VK_SHIFT) < 0)
        {
            OnCommand(CMD_FIND_PREVIOUS, 0);
        }
        else
        {
            OnCommand(CMD_FIND_NEXT, 0);
        }
        break;
    case EDIT_REPLACE:
        OnCommand(CMD_REPLACE_ONE, 0);
        break;
    default:
        break;
    }
}

void CMainWindow::StartFind(bool replace)
{
    CFilePage* file = GetFilePage();

    if (file == nullptr)
    {
        return;
    }

    // 고른 글자가 한 줄 안에 있으면 그것을 찾는다
    TextPos begin;
    TextPos end;
    file->GetView().GetSelection(begin, end);
    if (file->GetView().HasSelection() && begin.line == end.line)
    {
        SetWindowTextW(m_edits[EDIT_FIND], file->GetDocument().GetText(file->GetView().GetFocusSide(), begin, end).c_str());
    }
    m_bottomTab = BOTTOM_FIND;
    m_settings.showBottom = true;
    Refresh();
    UpdateFind();

    EditId target = EDIT_FIND;
    if (replace && !GetEditText(EDIT_FIND).empty())
    {
        target = EDIT_REPLACE;
    }
    SetFocus(m_edits[target]);
    SendMessageW(m_edits[target], EM_SETSEL, 0, -1);
}

void CMainWindow::UpdateFind()
{
    // 폴더 비교에서는 찾기 칸이 이름 거르기로 쓰인다
    CFolderPage* folder = dynamic_cast<CFolderPage*>(GetPage());
    if (folder != nullptr)
    {
        folder->SetNameFilter(GetEditText(EDIT_FIND));
        return;
    }
    if (GetFilePage() == nullptr)
    {
        return;
    }
    GetFilePage()->SetFind(GetEditText(EDIT_FIND), m_findOptions);
    m_gridRevision = -1;
    if (!GetEditText(EDIT_FIND).empty() && m_bottomTab != BOTTOM_FIND)
    {
        m_bottomTab = BOTTOM_FIND;
        Layout();
    }
    Redraw();
}

void CMainWindow::FillDiffGrid()
{
    static const wchar_t* const names[] = { L"", L"수정", L"추가", L"삭제", L"무시" };
    static const DiffColor colors[] = { DIFF_COLOR_MINOR, DIFF_COLOR_MODIFIED, DIFF_COLOR_ADDED, DIFF_COLOR_REMOVED, DIFF_COLOR_MINOR };

    CFilePage* file = GetFilePage();
    const Theme& theme = m_settings.GetTheme();

    m_diffGrid.rows.clear();
    if (file == nullptr)
    {
        return;
    }

    const CDocument& document = file->GetDocument();
    for (const Hunk& hunk : document.GetHunks())
    {
        GridRow row;
        const DiffRow& first = document.GetRows()[hunk.rowBegin];
        RowKind shown = m_settings.GetShownKind(hunk.kind);
        std::wstring kind = names[shown];
        std::wstring numbers[SIDE_COUNT];
        std::wstring text;

        for (int side = SIDE_LEFT; side < SIDE_COUNT; ++side)
        {
            int count = hunk.lineEnd[side] - hunk.lineBegin[side];
            if (count > 0)
            {
                numbers[side] = std::to_wstring(hunk.lineBegin[side] + 1);
                text = document.GetFile(static_cast<Side>(side)).lines[hunk.lineBegin[side]].text;
            }
            if (count > 1)
            {
                numbers[side] += L"-" + std::to_wstring(hunk.lineEnd[side]);
            }
        }
        row.mark = theme.wordColor[colors[shown]];
        if (first.moved >= 0)
        {
            kind = L"이동";
            row.mark = theme.wordColor[DIFF_COLOR_MOVED];
        }

        size_t begin = text.find_first_not_of(L" \t");
        if (begin != std::wstring::npos)
        {
            text = text.substr(begin, 200);
        }
        row.cells = { kind, numbers[SIDE_LEFT], numbers[SIDE_RIGHT], text };
        m_diffGrid.rows.push_back(row);
    }
}

void CMainWindow::FillFindGrid()
{
    const size_t MAX_ROWS = 5000;
    CFilePage* file = GetFilePage();

    m_findGrid.rows.clear();
    m_findGrid.selected = -1;
    if (file == nullptr)
    {
        return;
    }
    for (const FindHit& hit : file->GetHits())
    {
        GridRow row;
        std::wstring place = L"왼쪽 ";
        const std::wstring& text = file->GetDocument().GetFile(hit.side).lines[hit.line].text;

        if (hit.side == SIDE_RIGHT)
        {
            place = L"오른쪽 ";
        }
        row.cells = { place + std::to_wstring(hit.line + 1) + L"줄", text.substr(0, 300) };
        m_findGrid.rows.push_back(row);
        if (m_findGrid.rows.size() >= MAX_ROWS)
        {
            break;
        }
    }
}

// 입력 칸은 Windows 의 창이라 자리가 바뀔 때만 옮긴다. 매번 옮기면 깜빡인다.
// 합친 것을 새 것부터 보여 준다
void CMainWindow::FillMergeGrid()
{
    static const wchar_t* const states[] = { L"그대로", L"넣은 뒤 고침", L"지금은 없음" };
    CFilePage* file = GetFilePage();

    m_mergeGrid.rows.clear();
    m_mergeGrid.selected = -1;
    m_mergeItems.clear();
    if (file == nullptr || !m_settings.mergeLog)
    {
        return;
    }
    m_mergeItems = file->GetDocument().GetMergeItems();
    std::reverse(m_mergeItems.begin(), m_mergeItems.end());
    for (const MergeItem& item : m_mergeItems)
    {
        GridRow row;
        std::wstring place = L"왼쪽";
        std::wstring text;

        if (item.side == SIDE_RIGHT)
        {
            place = L"오른쪽";
        }
        if (item.begin >= 0)
        {
            place += L"  " + std::to_wstring(item.begin + 1);
            if (item.end > item.begin + 1)
            {
                place += L"-" + std::to_wstring(item.end);
            }
        }

        // 빈 줄이나 괄호보다 뜻이 있는 첫 줄을 보여 준다
        for (const std::wstring& line : item.record.after)
        {
            size_t first = line.find_first_not_of(L" \t{}");
            if (first != std::wstring::npos)
            {
                text = line.substr(line.find_first_not_of(L" \t"));
                break;
            }
        }
        if (item.record.after.empty())
        {
            text = L"(" + std::to_wstring(item.record.before.size()) + L"줄 지움)";
            for (const TextLine& line : item.record.before)
            {
                size_t first = line.text.find_first_not_of(L" \t");
                if (first != std::wstring::npos)
                {
                    text += L"  " + line.text.substr(first);
                    break;
                }
            }
        }
        row.cells = { place, item.record.time, states[item.state], GetFileName(item.record.from), text };
        row.mark = m_settings.GetTheme().mergeMark;
        m_mergeGrid.rows.push_back(row);
    }
}

void CMainWindow::GoToMerge(int row)
{
    if (row < 0 || row >= static_cast<int>(m_mergeItems.size()))
    {
        return;
    }
    m_mergeGrid.selected = row;

    const MergeItem& item = m_mergeItems[row];
    if (item.begin < 0)
    {
        SetMessage(L"지금 파일에서는 이 내용을 찾을 수 없습니다");
        return;
    }
    TextPos position;
    position.line = item.begin;
    GetFilePage()->GetView().SetCaret(item.side, position, false);
}

void CMainWindow::PlaceEdit(EditId id, const D2D1_RECT_F& rect, bool visible)
{
    m_editWanted[id] = visible;
    visible = visible && !m_panel.IsShown();
    if (visible != m_editShown[id])
    {
        m_editShown[id] = visible;
        if (visible)
        {
            ShowWindow(m_edits[id], SW_SHOWNA);
            InvalidateRect(m_edits[id], nullptr, TRUE);
        }
        else
        {
            ShowWindow(m_edits[id], SW_HIDE);
        }
    }
    if (!visible || memcmp(&rect, &m_editRects[id], sizeof(rect)) == 0)
    {
        return;
    }

    RECT place = m_canvas.ToPixels(rect);
    m_editRects[id] = rect;
    MoveWindow(m_edits[id], place.left, place.top, place.right - place.left, place.bottom - place.top, TRUE);
}

void CMainWindow::Layout()
{
    if (m_edits[EDIT_LEFT] == nullptr)
    {
        return;
    }

    D2D1_SIZE_F size = m_canvas.GetSize();
    float top = MENU_HEIGHT + TOOL_HEIGHT;
    float bottom = size.height - STATUS_HEIGHT - GAP;
    float left = GAP;
    float right = size.width - GAP;
    std::wstring pathLeft;
    std::wstring pathRight;
    bool hasPaths = GetPage() == nullptr || GetPage()->GetPaths(pathLeft, pathRight);

    // 아래 창에 보여 줄 것이 있는 화면은 파일 비교뿐이다
    bool showBottom = m_settings.showBottom && GetFilePage() != nullptr;

    m_menuRect = D2D1::RectF(0.0f, 0.0f, size.width, MENU_HEIGHT);
    m_toolRect = D2D1::RectF(0.0f, MENU_HEIGHT, size.width, top);
    m_statusRect = D2D1::RectF(0.0f, size.height - STATUS_HEIGHT, size.width, size.height);
    m_bottomRect = D2D1::RectF(GAP, bottom, right, bottom);
    if (showBottom)
    {
        m_settings.bottomHeight = std::clamp(m_settings.bottomHeight, 90.0f, std::max(90.0f, bottom - top - 200.0f));
        // 창이 낮아도 비교 화면이 먼저 보이도록 그릴 때만 줄인다
        m_bottomRect.top = bottom - std::min(m_settings.bottomHeight, (bottom - top) * 0.4f);
        bottom = m_bottomRect.top - SPLIT;
    }

    m_sideRect = D2D1::RectF(GAP, top + GAP, GAP, bottom);
    if (m_settings.showSide)
    {
        m_settings.sideWidth = std::clamp(m_settings.sideWidth, 140.0f, std::max(140.0f, size.width - 500.0f));
        m_sideRect.right = GAP + m_settings.sideWidth;
        left = m_sideRect.right + SPLIT;
    }

    // 탭은 바닥에 놓이고, 그 아래의 경로 칸부터 상태 표시까지가 카드 한 장이다.
    // 카드의 테두리를 덮지 않게 안쪽 것들은 한 칸씩 들여 놓는다.
    m_tabRect = D2D1::RectF(left, top, right, top + TAB_HEIGHT);
    m_cardRect = D2D1::RectF(left, m_tabRect.bottom, right, bottom);
    left += 1.0f;
    right -= 1.0f;
    m_pathRect = D2D1::RectF(left, m_cardRect.top + 1.0f, right, m_cardRect.top + 1.0f);
    if (hasPaths)
    {
        m_pathRect.bottom += PATH_HEIGHT;
    }
    m_docRect = D2D1::RectF(left, bottom - 1.0f - DOC_HEIGHT, right, bottom - 1.0f);
    m_pageRect = D2D1::RectF(left, m_pathRect.bottom, right, std::max(m_pathRect.bottom, m_docRect.top));

    // 경로 칸: 아이콘 + 입력 + 폴더 열기 + 펼침 단추. 가운데에 좌우 바꾸기 단추가 들어간다.
    float middle = (left + right) / 2.0f;
    float line = m_pathRect.top + 10.0f;
    PlaceEdit(EDIT_LEFT, D2D1::RectF(left + 36.0f, line, middle - 68.0f, line + 17.0f), hasPaths);
    PlaceEdit(EDIT_RIGHT, D2D1::RectF(middle + 46.0f, line, right - 58.0f, line + 17.0f), hasPaths);

    float search = GetSearchLeft();
    float searchEnd = size.width - GAP - 2.0f;
    PlaceEdit(EDIT_FIND, D2D1::RectF(search + 28.0f, 9.0f, searchEnd - 8.0f, 26.0f), searchEnd - search > 60.0f);
    PlaceEdit(EDIT_REPLACE, D2D1::RectF(GAP + 384.0f, m_bottomRect.top + 9.0f, GAP + 564.0f, m_bottomRect.top + 26.0f), showBottom && m_bottomTab == BOTTOM_FIND);

    if (GetPage() != nullptr)
    {
        GetPage()->SetRect(m_pageRect);
    }
}

// 커서가 있는 줄과 아래쪽 상태만 그린다. 나머지는 앞서 그린 화면이 그대로 남아 있다.
void CMainWindow::PaintLine()
{
    GetPage()->DrawLine();
    m_ui.KeepHits();
    DrawDocumentStatus();
    DrawCardEdge(m_cardRect);
    m_ui.DropNewHits();
}

void CMainWindow::PaintAll()
{
    const Theme& theme = m_settings.GetTheme();
    D2D1_SIZE_F size = m_canvas.GetSize();

    // 화면 내용이 바뀌었으면 아래 목록도 맞춘다
    CFilePage* file = GetFilePage();
    if (file != nullptr && (m_gridPage != file->id || m_gridRevision != file->GetRevision()) && !file->GetDocument().NeedsCompare())
    {
        m_gridPage = file->id;
        m_gridRevision = file->GetRevision();
        FillDiffGrid();
        FillFindGrid();
        FillMergeGrid();
    }

    // 패널에 가려진 부품은 마우스를 올려도 반응하지 않아야 한다
    bool isCovered = m_panel.IsShown();
    if (isCovered)
    {
        m_ui.ClearMouse();
    }

    m_ui.Begin();
    m_canvas.FillRect(D2D1::RectF(0.0f, 0.0f, size.width, size.height), theme.desk);
    if (m_settings.showSide)
    {
        DrawCardShadow(m_sideRect);
    }
    DrawCardShadow(m_cardRect);
    if (m_bottomRect.bottom > m_bottomRect.top)
    {
        DrawCardShadow(m_bottomRect);
    }
    if (GetPage() != nullptr)
    {
        m_canvas.PushClip(m_pageRect);
        GetPage()->Draw();
        m_canvas.PopClip();
    }
    else
    {
        DrawEmpty();
    }
    DrawMenuBar();
    m_ui.SetToolBar(true);
    DrawToolBar();
    m_ui.SetToolBar(false);
    if (m_settings.showSide)
    {
        DrawSide();
    }
    DrawPathBar();
    DrawDocumentStatus();
    DrawCardEdge(m_cardRect);

    // 이어 붙는 탭은 카드의 위쪽 테두리를 덮어야 하므로 카드를 다 그린 뒤에 그린다
    DrawTabs();
    if (m_bottomRect.bottom > m_bottomRect.top)
    {
        DrawBottom();
    }
    DrawStatus();
    if (isCovered)
    {
        DrawCoveredEdits();
        m_ui.SetMouse(m_mouseX, m_mouseY);
        m_panel.Draw(size, GetPanelContent());
        if (!m_panel.IsShown())
        {
            // 닫히는 움직임이 막 끝났다. 숨겨 둔 입력 칸을 되돌린다.
            PostMessageW(m_window, WM_PANEL_CLOSED, 0, 0);
        }
    }
    DrawPill();
    if (m_showTip)
    {
        m_ui.Tooltip();
    }
}

void CMainWindow::OnPaint()
{
    PAINTSTRUCT paint = {};
    bool isStill = !m_fullPending && !m_showTip && !m_moving && !m_panel.IsShown();
    bool lineOnly = m_linePending && isStill && GetPage() != nullptr;
    bool pillOnly = m_pillPending && !m_linePending && isStill;

    BeginPaint(m_window, &paint);
    m_linePending = false;
    m_fullPending = false;
    m_pillPending = false;

    if (m_canvas.Begin())
    {
        if (lineOnly && m_paintedDevice == m_canvas.GetDeviceNumber())
        {
            PaintLine();
        }
        else if (pillOnly && m_paintedDevice == m_canvas.GetDeviceNumber())
        {
            m_panel.RedrawPill();
        }
        else
        {
            PaintAll();
        }
        if (m_canvas.End())
        {
            m_paintFailures = 0;
            m_paintedDevice = m_canvas.GetDeviceNumber();

            // 메뉴가 떠 있으면 Run 의 반복문이 멈추므로 타이머도 함께 돌린다
            m_frameTime = GetMotionTime();
            if (m_canvas.NeedsFrame() && !m_moving)
            {
                SetTimer(m_window, TIMER_FRAME, 15, nullptr);
            }
            m_moving = m_canvas.NeedsFrame();
        }
        else if (m_paintFailures < MAX_PAINT_FAILURES)
        {
            // 계속 실패하면 쉬지 않고 다시 그리느라 컴퓨터가 느려진다. 몇 번만 바로 다시 하고 그 뒤에는 다음 갱신을 기다린다.
            ++m_paintFailures;
            Redraw();
        }
    }
    EndPaint(m_window, &paint);
}

// 상태 표시는 제목 줄 오른쪽에 둔다. Windows 의 제목 줄을 쓸 때는 메뉴 줄의 검색 칸 왼쪽에 놓는다.
void CMainWindow::DrawPill()
{
    D2D1_RECT_F area = {};

    if (m_frame.GetFreeArea(area))
    {
        m_frame.SetClientArea(m_panel.DrawPill(area.left, area.right, area.top, area.bottom));
        m_frame.Draw(m_title);

        // 창 틀이 제목 줄을 칠했으므로 그 위에 다시 그린다
        m_panel.RedrawPill();
        return;
    }
    m_frame.SetClientArea(D2D1::RectF(0.0f, 0.0f, 0.0f, 0.0f));
    m_frame.Draw(m_title);
    m_panel.DrawPill(m_menuEnd - 150.0f, GetSearchLeft() - 10.0f, m_menuRect.top, m_menuRect.bottom);
}

// 입력 칸은 진짜 창이라 패널 위로 올라온다. 패널이 있는 동안 숨기고, 적힌 글만 같은 자리에 그린다.
void CMainWindow::DrawCoveredEdits()
{
    const Theme& theme = m_settings.GetTheme();

    for (int i = 0; i < EDIT_COUNT; ++i)
    {
        const D2D1_RECT_F& rect = m_editRects[i];
        if (rect.right > rect.left && m_editWanted[i])
        {
            m_canvas.PushClip(rect);
            m_canvas.DrawText(GetEditText(static_cast<EditId>(i)), D2D1::RectF(rect.left, rect.top, rect.left + 2000.0f, rect.bottom), FONT_UI, 12.5f, TEXT_LEFT, theme.text);
            m_canvas.PopClip();
        }
    }
}

PanelContent CMainWindow::GetPanelContent() const
{
    PanelContent content;
    std::wstring left;
    std::wstring right;
    const CPage* page = GetPage();

    if (page != nullptr && page->GetPaths(left, right))
    {
        if (!left.empty())
        {
            content.places.push_back(PanelPlace{ L"왼쪽 위치", left, ICON_REVEAL });
        }
        if (!right.empty())
        {
            content.places.push_back(PanelPlace{ L"오른쪽 위치", right, ICON_REVEAL });
        }
    }
    else if (page != nullptr && !page->GetFolder().empty())
    {
        left = page->GetFolder();
        content.places.push_back(PanelPlace{ L"지금 화면의 폴더", left, ICON_REVEAL });
    }
    for (const std::unique_ptr<CPage>& item : m_pages)
    {
        const CGitPage* git = dynamic_cast<const CGitPage*>(item.get());
        if (git != nullptr && git != page && content.places.size() < 5)
        {
            content.places.push_back(PanelPlace{ L"저장소 " + GetFileName(git->GetRoot()), git->GetRoot(), ICON_BRANCH });
        }
    }
    content.places.push_back(PanelPlace{ L"저장 전 백업", GetDataFolder() + L"\\backup", ICON_SAVE });
    if (m_settings.mergeLog)
    {
        content.places.push_back(PanelPlace{ L"merge 기록", GetDataFolder() + L"\\merges", ICON_MERGE });
    }
    content.places.push_back(PanelPlace{ L"설정 파일", GetDataFolder(), ICON_GEAR });
    content.places.push_back(PanelPlace{ L"오류 기록", GetCrashFolder(), ICON_WARNING });

    // 켜고 끄는 것이 아니라 누를 때마다 방향이 바뀐다
    IconId mergeIcon = ICON_LEFT;
    if (m_settings.newLeft)
    {
        mergeIcon = ICON_RIGHT;
    }

    std::wstring motion = L"움직임 끔";
    if (m_settings.motion == MOTION_SIMPLE)
    {
        motion = L"움직임 간단히";
    }
    if (m_settings.motion == MOTION_FULL)
    {
        motion = L"탄성 있는 움직임";
    }
    content.switches.push_back(PanelSwitch{ L"편집 잠금", ICON_LOCK, CMD_LOCK, m_settings.editLock });
    content.switches.push_back(PanelSwitch{ std::wstring(L"merge ") + GetMergeWay(m_settings.newLeft), mergeIcon, CMD_TOGGLE_NEW_LEFT, false });
    content.switches.push_back(PanelSwitch{ L"바뀐 파일 바로 읽기", ICON_REFRESH, CMD_TOGGLE_AUTO_RELOAD, m_settings.autoReload });
    content.switches.push_back(PanelSwitch{ L"merge 기록", ICON_MERGE, CMD_TOGGLE_MERGE_LOG, m_settings.mergeLog });
    content.switches.push_back(PanelSwitch{ L"저장 전 백업", ICON_SAVE, CMD_TOGGLE_BACKUP, m_settings.makeBackup });
    content.switches.push_back(PanelSwitch{ L"코드 축소 보기", ICON_MAP, CMD_CODE_MAP, m_settings.codeMap });
    content.switches.push_back(PanelSwitch{ L"왼쪽 목록 창", ICON_PANEL_LEFT, CMD_SHOW_SIDE, m_settings.showSide });
    content.switches.push_back(PanelSwitch{ L"아래 창", ICON_PANEL_BOTTOM, CMD_SHOW_BOTTOM, m_settings.showBottom });
    content.switches.push_back(PanelSwitch{ L"연결 띠", ICON_RIBBON, CMD_TOGGLE_RIBBON, m_settings.style == STYLE_RIBBON });
    content.switches.push_back(PanelSwitch{ motion, ICON_BOLT, CMD_TOGGLE_MOTION, m_settings.motion != MOTION_OFF });

    content.gits = m_settings.recentGits;
    content.drive = L"C:\\";
    if (left.size() > 2 && left[1] == L':')
    {
        content.drive = left.substr(0, 2) + L"\\";
    }
    return content;
}

bool CMainWindow::IsCovered() const
{
    return m_panel.IsShown();
}

// 카드가 바닥에서 조금 떠 보이게 하는 옅은 그림자
void CMainWindow::DrawCardShadow(const D2D1_RECT_F& rect)
{
    const Theme& theme = m_settings.GetTheme();
    float corner = theme.cardCorner;
    float alpha = 0.035f;

    if (corner <= 0.0f)
    {
        return;
    }
    if (theme.dark)
    {
        alpha = 0.10f;
    }
    for (float spread = 3.0f; spread >= 1.0f; spread -= 1.0f)
    {
        m_canvas.FillAlpha(D2D1::RectF(rect.left - spread, rect.top - spread + 1.0f, rect.right + spread, rect.bottom + spread + 1.0f), corner + spread, 0x000000, alpha);
    }
}

// 내용을 다 그린 카드의 모서리를 다듬고 테두리를 두른다
void CMainWindow::DrawCardEdge(const D2D1_RECT_F& rect)
{
    const Theme& theme = m_settings.GetTheme();

    m_canvas.CoverCorners(rect, theme.cardCorner, theme.desk);
    if (theme.bevel)
    {
        m_ui.DrawBevel(D2D1::RectF(rect.left - 1.0f, rect.top - 1.0f, rect.right + 1.0f, rect.bottom + 1.0f), false);
        return;
    }
    m_canvas.FrameRound(rect, theme.cardCorner, theme.border, 1.0f);
}

void CMainWindow::DrawMenuBar()
{
    static const IconId icons[MENU_COUNT] = { ICON_FILE, ICON_EDIT, ICON_COMPARE, ICON_EYE, ICON_BRANCH, ICON_GEAR, ICON_WINDOW };
    static const wchar_t* const names[MENU_COUNT] = { L"파일(F)", L"편집(E)", L"비교(C)", L"보기(V)", L"저장소(G)", L"도구(T)", L"창(W)" };

    const Theme& theme = m_settings.GetTheme();
    // 좁은 창에서는 글자만 남긴다
    bool hasIcons = m_menuRect.right >= 900.0f;
    float x = 6.0f;
    float right = m_menuRect.right;

    m_ui.FillBar(m_menuRect, theme.menuShade, theme.toolBack);

    for (int i = 0; i < MENU_COUNT; ++i)
    {
        float width = m_canvas.MeasureText(names[i], FONT_UI, 12.5f) + 14.0f;
        float textLeft = x + 7.0f;
        if (hasIcons)
        {
            width += 20.0f;
            textLeft += 20.0f;
        }

        D2D1_RECT_F rect = D2D1::RectF(x, 4.0f, x + width, MENU_HEIGHT - 4.0f);
        UINT32 color = theme.text;
        if (i == m_openMenu)
        {
            // 펼쳐 둔 메뉴의 제목은 고른 채로 보인다
            color = m_ui.RowFace(D2D1::RectF(rect.left - 4.0f, rect.top, rect.right + 4.0f, rect.bottom), true, false);
        }
        else
        {
            m_ui.HoverFace(rect, std::min(theme.corner, 5.0f));
        }
        if (hasIcons && color != theme.text)
        {
            m_ui.Icon(icons[i], x + 6.0f, 9.0f, color);
        }
        else if (hasIcons)
        {
            m_ui.ColorIcon(icons[i], x + 6.0f, 9.0f);
        }
        m_canvas.DrawText(names[i], D2D1::RectF(textLeft, rect.top, rect.right, rect.bottom), FONT_UI, 12.5f, TEXT_LEFT, color);
        m_ui.AddHit(rect, CMD_MENU, i, true, std::wstring());
        m_menuLeft[i] = x;
        x += width + 1.0f;
    }
    if (std::abs(m_menuEnd - x) > 0.5f)
    {
        // 검색 칸의 자리가 여기에 달려 있으므로 한 번 더 배치한다
        m_menuEnd = x;
        Layout();
    }

    // 지금 연 비교의 이름. 시안의 장비 이름 자리에 해당한다.
    float search = GetSearchLeft();
    D2D1_RECT_F caption = {};
    if (GetPage() != nullptr && m_frame.GetFreeArea(caption))
    {
        std::wstring title = GetPage()->GetTitle();
        float width = std::min(280.0f, m_canvas.MeasureText(title, FONT_UI, 12.5f) + 22.0f);
        if (x + 12.0f + width < search - 8.0f)
        {
            D2D1_RECT_F rect = D2D1::RectF(x + 12.0f, 4.0f, x + 12.0f + width, MENU_HEIGHT - 4.0f);
            m_canvas.FillRound(rect, std::min(theme.corner, 4.0f), theme.bar);
            m_canvas.FrameRound(rect, std::min(theme.corner, 4.0f), theme.border, 1.0f);
            m_canvas.DrawText(title, rect, FONT_UI, 12.5f, TEXT_CENTER, theme.text);
        }
    }

    UINT32 edge = theme.border;
    if (GetFocus() == m_edits[EDIT_FIND])
    {
        edge = theme.checkedEdge;
    }
    D2D1_RECT_F box = D2D1::RectF(search, 5.0f, right - GAP - 2.0f, MENU_HEIGHT - 4.0f);
    if (box.right - box.left <= 60.0f)
    {
        return;
    }
    m_ui.Field(box, std::min(theme.corner, 6.0f), theme.background, edge);
    m_ui.ColorIcon(ICON_SEARCH, search + 7.0f, 9.0f);
}

static std::wstring GetViewName(ViewMode mode)
{
    switch (mode)
    {
    case VIEW_DIFF_ONLY:
        return L"diff 코드만 보기";
    case VIEW_DIFF_CONTEXT:
        return L"diff근처 코드 보기";
    default:
        return L"전체 코드 보기";
    }
}

void CMainWindow::DrawToolBar()
{
    const Theme& theme = m_settings.GetTheme();
    bool compact = m_toolRect.right < COMPACT_WIDTH;
    float x = 10.0f;
    float y = m_toolRect.top + 7.0f;
    std::wstring empty;

    m_ui.FillBar(m_toolRect, theme.toolShade, theme.toolBack);
    if (theme.desk != theme.toolBack || theme.toolShade.IsSet())
    {
        m_canvas.DrawLine(0.0f, m_toolRect.bottom - 0.5f, m_toolRect.right, m_toolRect.bottom - 0.5f, theme.border, 1.0f);
    }

    m_ui.ToolStart(x, y);
    m_ui.ToolButton(x, y, ICON_FILE, empty, CMD_OPEN_FILES, L"파일 비교 열기 (Ctrl+O)");
    m_ui.ToolButton(x, y, ICON_FOLDER, empty, CMD_OPEN_FOLDERS, L"폴더 비교 열기 (Ctrl+Shift+O)");
    m_ui.ToolButton(x, y, ICON_SAVE, empty, CMD_SAVE, L"저장 (Ctrl+S)", IsEnabled(CMD_SAVE));
    if (GetPage() == nullptr)
    {
        m_ui.ToolEnd(x, y);
        return;
    }
    m_ui.ToolButton(x, y, ICON_REVEAL, empty, CMD_REVEAL, L"지금 보는 폴더를 탐색기로 열기 (Ctrl+E)", IsEnabled(CMD_REVEAL));
    m_ui.ToolSeparator(x, y);

    CFilePage* file = GetFilePage();
    if (file != nullptr)
    {
        m_ui.ToolButton(x, y, ICON_UNDO, empty, CMD_UNDO, L"되돌리기 (Ctrl+Z)", IsEnabled(CMD_UNDO));
        m_ui.ToolButton(x, y, ICON_REDO, empty, CMD_REDO, L"다시 하기 (Ctrl+Y)", IsEnabled(CMD_REDO));
        m_ui.ToolSeparator(x, y);
    }

    std::wstring labels[] = { L"이전", L"다음", L"왼쪽으로", L"오른쪽으로", L"한 줄" };
    if (compact)
    {
        for (std::wstring& label : labels)
        {
            label.clear();
        }
    }
    if (dynamic_cast<CGitPage*>(GetPage()) == nullptr)
    {
        m_ui.ToolButton(x, y, ICON_UP, labels[0], CMD_PREVIOUS, L"이전 차이 (F7)", IsEnabled(CMD_PREVIOUS));
        m_ui.ToolButton(x, y, ICON_DOWN, labels[1], CMD_NEXT, L"다음 차이 (F8)", IsEnabled(CMD_NEXT));
        m_ui.ToolSeparator(x, y);
        m_ui.ToolButton(x, y, ICON_LEFT, labels[2], CMD_COPY_LEFT, L"왼쪽으로 복사 (Alt+←)", IsEnabled(CMD_COPY_LEFT));
        m_ui.ToolButton(x, y, ICON_RIGHT, labels[3], CMD_COPY_RIGHT, L"오른쪽으로 복사 (Alt+→)", IsEnabled(CMD_COPY_RIGHT));
        if (file != nullptr)
        {
            m_ui.ToolSeparator(x, y);
            m_ui.ToolButton(x, y, ICON_LINE_LEFT, empty, CMD_COPY_ROWS_LEFT, L"이 줄만 왼쪽으로 복사 (Alt+Shift+←)", IsEnabled(CMD_COPY_ROWS_LEFT));
            m_ui.ToolButton(x, y, ICON_LINE_RIGHT, labels[4], CMD_COPY_ROWS_RIGHT, L"이 줄만 오른쪽으로 복사 (Alt+Shift+→)", IsEnabled(CMD_COPY_ROWS_RIGHT));
        }
    }
    if (file != nullptr)
    {
        IconId lock = ICON_UNLOCK;
        std::wstring text = L"편집 가능";
        if (m_settings.editLock)
        {
            lock = ICON_LOCK;
            text = L"편집 잠금";
        }
        if (compact)
        {
            text.clear();
        }
        m_ui.ToolSeparator(x, y);
        m_ui.ToolButton(x, y, lock, text, CMD_LOCK, L"키보드 입력 막기 (Ctrl+L)", true, m_settings.editLock);
        m_ui.ToolSeparator(x, y);
        m_ui.Combo(D2D1::RectF(x, y + 2.0f, x + 158.0f, y + 26.0f), GetViewName(m_settings.viewMode), CMD_VIEW_MENU, 0, L"보여 줄 범위 (Ctrl+1, 2, 3)");
        x += 164.0f;
    }
    if (file != nullptr || GetFolderPage() == GetPage())
    {
        m_ui.Combo(D2D1::RectF(x, y + 2.0f, x + 72.0f, y + 26.0f), L"규칙", CMD_RULE_MENU, 0, L"차이로 치지 않을 것");
        x += 74.0f;
    }
    GetPage()->DrawTools(x, y);
    m_ui.ToolEnd(x, y);

    // 테마는 오른쪽 끝에 둔다. 왼쪽 단추들과 겹치면 숨긴다. 메뉴에서도 바꿀 수 있다.
    float right = m_toolRect.right - 10.0f;
    if (x + 200.0f < right)
    {
        m_ui.Combo(D2D1::RectF(right - 146.0f, y + 2.0f, right, y + 26.0f), theme.name, CMD_THEME_MENU, 0, L"테마");
        m_ui.ColorIcon(ICON_PALETTE, right - 170.0f, y + 6.0f);
    }
}

void CMainWindow::DrawPanelTab(float& x, float top, const std::wstring& text, int command, int value, bool active)
{
    const Theme& theme = m_settings.GetTheme();
    float width = m_canvas.MeasureText(text, FONT_UI, 12.0f) + 22.0f;
    D2D1_RECT_F rect = D2D1::RectF(x, top, x + width, top + PANEL_TABS);
    D2D1_RECT_F pill = D2D1::RectF(rect.left + 1.0f, rect.top + 4.0f, rect.right - 1.0f, rect.bottom - 4.0f);
    float corner = std::min(theme.corner, 6.0f);
    UINT32 color = theme.muted;

    if (active)
    {
        color = theme.text;
        if (theme.captionStyle == CAPTION_MAC)
        {
            m_canvas.FillAlpha(D2D1::RectF(pill.left, pill.top + 1.0f, pill.right, pill.bottom + 1.0f), corner, 0x000000, 0.12f);
            m_canvas.FillRound(pill, corner, theme.checkedBack);
        }
        else if (theme.captionStyle == CAPTION_AQUA)
        {
            m_ui.Gloss(pill, corner, theme.primaryShade, theme.primaryEdge);
        }
        else if (theme.bevel)
        {
            m_canvas.FillRect(pill, theme.hoverBack);
            m_ui.DrawBevel(pill, false);
        }
        else
        {
            m_canvas.FillRound(pill, corner, theme.hoverBack);
            m_canvas.FillRound(D2D1::RectF(pill.left + 8.0f, pill.bottom - 2.0f, pill.right - 8.0f, pill.bottom), 1.0f, theme.checkedEdge);
        }
    }
    else if (m_ui.IsHot(rect))
    {
        m_canvas.FillAlpha(pill, corner, theme.hoverBack, 0.7f);
        color = theme.text;
    }
    m_canvas.DrawText(text, rect, FONT_UI, 12.0f, TEXT_CENTER, color);
    m_ui.AddHit(rect, command, value, true, std::wstring());
    x += width;
}

// 카드 위쪽의 제목. 옛 테마에서는 작은 창 제목처럼 보인다.
void CMainWindow::DrawPanelTitle(const D2D1_RECT_F& rect, IconId icon, const std::wstring& text, int closeCommand)
{
    const Theme& theme = m_settings.GetTheme();
    UINT32 color = theme.text;
    D2D1_RECT_F bar = rect;

    if (theme.captionStyle == CAPTION_CLASSIC)
    {
        bar = D2D1::RectF(rect.left + 2.0f, rect.top + 2.0f, rect.right - 2.0f, rect.bottom - 5.0f);
        m_canvas.FillRect(rect, theme.panel);
        m_canvas.FillRect(bar, theme.caption);
        color = theme.captionText;
    }
    else if (theme.captionStyle == CAPTION_LUNA)
    {
        m_canvas.FillShade(rect, 0.0f, 0xFFFFFF, 0xC6D3F7);
        color = 0x215DC6;
    }
    else if (theme.captionStyle == CAPTION_AERO)
    {
        m_ui.FillBar(rect, theme.headShade, theme.panel);
        color = 0x1E395B;
    }
    else if (theme.captionStyle == CAPTION_AQUA)
    {
        m_ui.FillBar(rect, theme.headShade, theme.panel);
    }
    if (theme.captionStyle != CAPTION_CLASSIC)
    {
        m_canvas.DrawLine(rect.left, rect.bottom - 0.5f, rect.right, rect.bottom - 0.5f, theme.border, 1.0f);
    }

    float middle = std::floor((bar.top + bar.bottom) / 2.0f);
    if (theme.bevel)
    {
        m_ui.Icon(icon, rect.left + 9.0f, middle - 8.0f, color);
    }
    else
    {
        m_ui.ColorIcon(icon, rect.left + 9.0f, middle - 8.0f);
    }
    m_canvas.DrawText(text, D2D1::RectF(rect.left + 31.0f, bar.top, rect.right - 30.0f, bar.bottom), FONT_UI, 12.5f, TEXT_LEFT, color);

    D2D1_RECT_F close = D2D1::RectF(bar.right - 26.0f, middle - 10.0f, bar.right - 6.0f, middle + 10.0f);
    m_ui.HoverFace(close, std::min(theme.corner, 5.0f));
    if (theme.bevel)
    {
        close = D2D1::RectF(bar.right - 19.0f, middle - 8.0f, bar.right - 3.0f, middle + 7.0f);
        m_canvas.FillRect(close, theme.panel);
        m_ui.DrawBevel(close, true);
        color = 0x000000;
    }
    m_ui.Icon(ICON_CLOSE, (close.left + close.right) / 2.0f - 8.0f, (close.top + close.bottom) / 2.0f - 8.0f, color);
    m_ui.AddHit(close, closeCommand, 0, true, L"닫기");
}

void CMainWindow::DrawSide()
{
    static const wchar_t* const names[SIDE_TAB_COUNT] = { L"폴더", L"최근 비교" };

    const Theme& theme = m_settings.GetTheme();
    D2D1_RECT_F body = D2D1::RectF(m_sideRect.left, m_sideRect.top + PANEL_TITLE, m_sideRect.right, m_sideRect.bottom - PANEL_TABS);
    static const IconId icons[SIDE_TAB_COUNT] = { ICON_FOLDER, ICON_CLOCK };
    float x = m_sideRect.left + 5.0f;

    m_canvas.PushClip(m_sideRect);
    m_canvas.FillRect(m_sideRect, theme.side);
    DrawPanelTitle(D2D1::RectF(m_sideRect.left, m_sideRect.top, m_sideRect.right, body.top), icons[m_sideTab], names[m_sideTab], CMD_SHOW_SIDE);
    if (m_sideTab == SIDE_TAB_RECENT)
    {
        m_recentGrid.rows.clear();
        for (const RecentItem& item : m_settings.recent)
        {
            GridRow row;
            std::wstring left = GetFileName(item.left);
            std::wstring right = GetFileName(item.right);
            if (left != right)
            {
                left += L" / " + right;
            }
            row.cells.push_back(left);
            row.icon = ICON_COMPARE;
            m_recentGrid.rows.push_back(row);
        }
        m_recentGrid.selected = -1;
        m_recentGrid.Draw(m_ui, body, CMD_RECENT);
    }
    else
    {
        DrawFolderTree(body);
    }

    m_canvas.DrawLine(m_sideRect.left, body.bottom + 0.5f, m_sideRect.right, body.bottom + 0.5f, theme.border, 1.0f);
    for (int i = 0; i < SIDE_TAB_COUNT; ++i)
    {
        DrawPanelTab(x, body.bottom, names[i], CMD_SIDE_TAB, i, i == m_sideTab);
    }
    m_canvas.PopClip();
    DrawCardEdge(m_sideRect);
}

// 폴더 비교에서 다른 파일만 추려 트리로 보여 준다. 파일을 여러 개 고칠 때 목록으로 돌아가지 않아도 된다.
void CMainWindow::DrawFolderTree(const D2D1_RECT_F& rect)
{
    const Theme& theme = m_settings.GetTheme();
    CFolderPage* folder = GetFolderPage();

    if (folder == nullptr)
    {
        m_canvas.DrawText(L"폴더 비교를 열면 다른 파일이 여기에 나옵니다", D2D1::RectF(rect.left + 10.0f, rect.top + 6.0f, rect.right - 6.0f, rect.top + 30.0f), FONT_UI, 12.0f, TEXT_LEFT, theme.muted);
        return;
    }

    const std::vector<FolderEntry>& entries = folder->GetEntries();
    std::vector<bool> visible(entries.size(), false);
    std::vector<bool> hidden(entries.size(), false);
    std::wstring openLeft;
    std::wstring openRight;
    std::wstring left;
    std::wstring right;
    float scroll = m_treeMotion.Step(m_treeScroll, rect.bottom - rect.top, m_settings.motion);
    float y = rect.top - scroll;

    if (m_treeMotion.IsMoving())
    {
        m_canvas.RequestFrame();
    }

    folder->GetPaths(left, right);
    if (GetPage() != nullptr)
    {
        GetPage()->GetPaths(openLeft, openRight);
    }
    for (size_t i = entries.size(); i > 0; --i)
    {
        const FolderEntry& entry = entries[i - 1];
        if (!entry.isFolder && entry.state != FOLDER_SAME && entry.state != FOLDER_PENDING)
        {
            visible[i - 1] = true;
        }
        if (visible[i - 1] && entry.parent >= 0)
        {
            visible[entry.parent] = true;
        }
    }

    m_canvas.PushClip(rect);
    for (size_t i = 0; i < entries.size(); ++i)
    {
        const FolderEntry& entry = entries[i];
        if (entry.parent >= 0)
        {
            hidden[i] = hidden[entry.parent] || m_closedFolders.count(entries[entry.parent].path) > 0;
        }
        if (!visible[i] || hidden[i])
        {
            continue;
        }

        D2D1_RECT_F row = D2D1::RectF(rect.left, y, rect.right - 1.0f, y + TREE_ROW);
        y += TREE_ROW;
        if (row.bottom < rect.top || row.top > rect.bottom)
        {
            continue;
        }

        float x = rect.left + 7.0f + entry.depth * 14.0f;
        std::wstring mark;
        UINT32 markColor = theme.muted;
        IconId icon = ICON_FILE;
        bool isOpen = !entry.isFolder && (openLeft == left + L"\\" + entry.path || openRight == right + L"\\" + entry.path);

        UINT32 color = m_ui.RowFace(row, isOpen, m_ui.IsHot(row));
        if (entry.isFolder)
        {
            IconId chevron = ICON_CHEVRON_DOWN;
            if (m_closedFolders.count(entry.path) > 0)
            {
                chevron = ICON_CHEVRON_RIGHT;
            }
            icon = ICON_FOLDER;
            m_ui.Icon(chevron, x, row.top + 3.0f, theme.muted);
        }
        else
        {
            // 상태를 글자 하나로 줄여 오른쪽 끝에 적는다
            mark = L"M";
            markColor = 0xC39A2B;
            FolderState oldOnly = FOLDER_LEFT_ONLY;
            FolderState newOnly = FOLDER_RIGHT_ONLY;
            if (m_settings.newLeft)
            {
                std::swap(oldOnly, newOnly);
            }
            if (entry.state == oldOnly)
            {
                mark = L"-";
                markColor = 0xD16D4A;
            }
            if (entry.state == newOnly)
            {
                mark = L"+";
                markColor = theme.accent;
            }
            if (entry.state == FOLDER_ERROR)
            {
                mark = L"!";
            }
        }
        if (color != theme.text)
        {
            markColor = color;
        }
        m_ui.ColorIcon(icon, x + 17.0f, row.top + 3.0f);
        m_canvas.DrawText(entry.name, D2D1::RectF(x + 37.0f, row.top, row.right - 24.0f, row.bottom), FONT_UI, 12.5f, TEXT_LEFT, color);
        m_canvas.DrawText(mark, D2D1::RectF(row.right - 24.0f, row.top, row.right - 8.0f, row.bottom), FONT_UI, 12.0f, TEXT_CENTER, markColor);

        row.top = std::max(row.top, rect.top);
        row.bottom = std::min(row.bottom, rect.bottom);
        m_ui.AddHit(row, CMD_SIDE_ITEM, static_cast<int>(i), true, std::wstring());
    }
    m_canvas.PopClip();
    m_treeHeight = y + scroll - rect.top;
}

// 탭 한 장의 바탕. 자리는 모든 테마가 같고 생김새만 다르다. 그 위에 쓸 글자색을 돌려준다.
UINT32 CMainWindow::DrawTabFace(const D2D1_RECT_F& rect, bool active, bool hot)
{
    const Theme& theme = m_settings.GetTheme();
    D2D1_RECT_F face = D2D1::RectF(rect.left + 1.0f, rect.top + 4.0f, rect.right - 1.0f, rect.bottom);
    float corner = std::min(theme.corner, 8.0f);

    switch (theme.captionStyle)
    {
    case CAPTION_MAC:
        face = D2D1::RectF(rect.left + 2.0f, rect.top + 4.0f, rect.right - 2.0f, rect.bottom - 6.0f);
        if (active)
        {
            m_canvas.FillAlpha(D2D1::RectF(face.left, face.top + 1.0f, face.right, face.bottom + 1.5f), 6.0f, 0x000000, 0.13f);
            m_canvas.FillRound(face, 6.0f, theme.checkedBack);
            return theme.text;
        }
        if (hot)
        {
            m_canvas.FillAlpha(face, 6.0f, theme.hoverBack, 0.6f);
        }
        return theme.muted;

    case CAPTION_AQUA:
        face = D2D1::RectF(rect.left, rect.top + 3.0f, rect.right, rect.bottom - 5.0f);
        if (active)
        {
            m_ui.Gloss(face, 5.0f, theme.primaryShade, theme.primaryEdge);
        }
        else if (hot)
        {
            m_ui.Gloss(face, 5.0f, theme.hoverShade, theme.buttonEdge);
        }
        else
        {
            m_ui.Gloss(face, 5.0f, theme.buttonShade, theme.buttonEdge);
        }
        return theme.text;

    case CAPTION_CLASSIC:
        // 고른 탭이 두 칸 크고 앞으로 나와 있다
        if (active)
        {
            face = D2D1::RectF(rect.left - 1.0f, rect.top + 3.0f, rect.right + 1.0f, rect.bottom + 1.0f);
        }
        else
        {
            face.top += 2.0f;
        }
        m_canvas.FillRect(D2D1::RectF(face.left + 1.0f, face.top + 1.0f, face.right, face.bottom), theme.panel);
        m_canvas.FillRect(D2D1::RectF(face.left, face.top + 2.0f, face.left + 1.0f, face.bottom), 0xFFFFFF);
        m_canvas.FillRect(D2D1::RectF(face.left + 1.0f, face.top + 1.0f, face.left + 2.0f, face.top + 2.0f), 0xFFFFFF);
        m_canvas.FillRect(D2D1::RectF(face.left + 2.0f, face.top, face.right - 2.0f, face.top + 1.0f), 0xFFFFFF);
        m_canvas.FillRect(D2D1::RectF(face.right - 2.0f, face.top + 2.0f, face.right - 1.0f, face.bottom), 0x808080);
        m_canvas.FillRect(D2D1::RectF(face.right - 1.0f, face.top + 2.0f, face.right, face.bottom), 0x000000);
        return theme.text;

    case CAPTION_LUNA:
        if (!active)
        {
            face.top += 2.0f;
        }
        m_canvas.PushClip(D2D1::RectF(face.left, face.top, face.right, rect.bottom));
        if (active)
        {
            m_canvas.FillRound(D2D1::RectF(face.left, face.top, face.right, face.bottom + 6.0f), 3.0f, theme.panel);
        }
        else
        {
            m_canvas.FillShade(D2D1::RectF(face.left, face.top, face.right, face.bottom + 6.0f), 3.0f, 0xFFFFFF, 0xE9E7DC);
        }
        m_canvas.FrameRound(D2D1::RectF(face.left, face.top, face.right, face.bottom + 6.0f), 3.0f, 0x919B9C, 1.0f);
        if (active || hot)
        {
            // XP 탭의 주황색 머리
            m_canvas.FillRound(D2D1::RectF(face.left, face.top, face.right, face.top + 3.0f), 1.5f, 0xFFC73C);
            m_canvas.FillRect(D2D1::RectF(face.left + 1.0f, face.top, face.right - 1.0f, face.top + 1.0f), 0xE68B2C);
        }
        m_canvas.PopClip();
        return theme.text;

    case CAPTION_AERO:
        if (!active)
        {
            face.top += 2.0f;
        }
        m_canvas.PushClip(D2D1::RectF(face.left, face.top, face.right, rect.bottom));
        if (active)
        {
            m_canvas.FillRound(D2D1::RectF(face.left, face.top, face.right, face.bottom + 6.0f), 3.0f, theme.panel);
        }
        else if (hot)
        {
            m_ui.Gloss(D2D1::RectF(face.left, face.top, face.right, face.bottom + 6.0f), 3.0f, theme.hoverShade, theme.hoverEdge);
        }
        else
        {
            m_ui.Gloss(D2D1::RectF(face.left, face.top, face.right, face.bottom + 6.0f), 3.0f, theme.buttonShade, 0x898C95);
        }
        m_canvas.FrameRound(D2D1::RectF(face.left, face.top, face.right, face.bottom + 6.0f), 3.0f, 0x898C95, 1.0f);
        m_canvas.PopClip();
        return theme.text;

    default:
        if (active)
        {
            m_canvas.PushClip(D2D1::RectF(face.left, face.top, face.right, rect.bottom));
            m_canvas.FillRound(D2D1::RectF(face.left, face.top, face.right, face.bottom + 12.0f), corner, theme.panel);
            m_canvas.FrameRound(D2D1::RectF(face.left, face.top, face.right, face.bottom + 12.0f), corner, theme.border, 1.0f);
            if (corner <= 2.0f)
            {
                m_canvas.FillRect(D2D1::RectF(face.left, face.top, face.right, face.top + 2.0f), theme.checkedEdge);
            }
            else
            {
                m_canvas.FillRound(D2D1::RectF(face.left + 10.0f, face.top, face.right - 10.0f, face.top + 2.5f), 1.2f, theme.accent);
            }
            m_canvas.PopClip();
            return theme.text;
        }
        if (hot)
        {
            face.bottom -= 4.0f;
            m_canvas.FillAlpha(face, corner, theme.hoverBack, 0.8f);
        }
        return theme.muted;
    }
}

void CMainWindow::DrawTabs()
{
    const float INSET = 8.0f;
    const Theme& theme = m_settings.GetTheme();
    float limit = m_tabRect.right - 30.0f;
    std::vector<float> widths;
    float total = 0.0f;

    for (const std::unique_ptr<CPage>& page : m_pages)
    {
        widths.push_back(std::min(240.0f, m_canvas.MeasureText(page->GetTitle(), FONT_UI, 12.5f) + 60.0f));
        total += widths.back();
    }

    float x = m_tabRect.left + INSET - m_tabScroll;
    float activeLeft = 0.0f;
    float activeRight = 0.0f;
    float seam = m_tabRect.bottom + 1.0f;

    m_canvas.PushClip(D2D1::RectF(m_tabRect.left, m_tabRect.top, limit, seam));
    if (theme.captionStyle == CAPTION_MAC && !m_pages.empty())
    {
        // 탭들이 놓이는 홈
        UINT32 groove = MixColor(theme.desk, 0x000000, 0.07f);
        if (theme.dark)
        {
            groove = MixColor(theme.desk, 0x000000, 0.35f);
        }
        m_canvas.FillRound(D2D1::RectF(x - 1.0f, m_tabRect.top + 2.0f, x + total + 1.0f, m_tabRect.bottom - 4.0f), 7.5f, groove);
    }

    // 고른 탭이 옆 탭을 덮도록 마지막에 그린다
    for (int pass = 0; pass < 2; ++pass)
    {
        x = m_tabRect.left + INSET - m_tabScroll;
        for (size_t i = 0; i < m_pages.size(); ++i)
        {
            const CPage& page = *m_pages[i];
            bool active = static_cast<int>(i) == m_active;
            float width = widths[i];
            D2D1_RECT_F rect = D2D1::RectF(x, m_tabRect.top, x + width, m_tabRect.bottom);

            x += width;
            if (active != (pass == 1))
            {
                continue;
            }
            if (active)
            {
                activeLeft = rect.left + m_tabScroll - INSET;
                activeRight = rect.right + m_tabScroll + INSET;
                rect.bottom = seam;
            }

            bool hot = m_ui.IsHot(rect);
            UINT32 color = DrawTabFace(rect, active, hot);
            float top = m_tabRect.top + 9.0f;
            if (theme.captionStyle == CAPTION_MAC || theme.captionStyle == CAPTION_AQUA)
            {
                top = m_tabRect.top + 7.0f;
            }
            m_ui.ColorIcon(page.GetIcon(), rect.left + 9.0f, top);
            m_canvas.DrawText(page.GetTitle(), D2D1::RectF(rect.left + 30.0f, top - 4.0f, rect.right - 26.0f, top + 20.0f), FONT_UI, 12.5f, TEXT_LEFT, color);
            m_ui.AddHit(rect, CMD_TAB, static_cast<int>(i), true, std::wstring());

            // 저장하지 않은 탭은 닫기 단추 자리에 점을 보여 준다. 마우스를 올리면 닫기 단추로 바뀐다.
            D2D1_RECT_F close = D2D1::RectF(rect.right - 25.0f, top - 1.0f, rect.right - 7.0f, top + 17.0f);
            if (page.IsModified() && !hot)
            {
                m_canvas.FillRound(D2D1::RectF(close.left + 6.0f, close.top + 6.0f, close.left + 13.0f, close.top + 13.0f), 3.5f, color);
            }
            else if (active || hot)
            {
                m_ui.HoverFace(close, std::min(theme.corner, 5.0f));
                m_ui.Icon(ICON_CLOSE, close.left + 1.0f, close.top + 1.0f, color);
                m_ui.AddHit(close, CMD_TAB_CLOSE, static_cast<int>(i), true, L"닫기 (Ctrl+W)");
            }
        }
    }
    m_canvas.PopClip();
    m_ui.IconButton(D2D1::RectF(limit + 4.0f, m_tabRect.top + 5.0f, limit + 28.0f, m_tabRect.top + 27.0f), ICON_CHEVRON_DOWN, CMD_TAB_LIST, 0, L"열린 탭");

    // 지금 탭이 가려져 있으면 다음 그림에서 보이도록 민다
    float shown = limit - m_tabRect.left;
    float wanted = m_tabScroll;
    if (activeRight - m_tabRect.left > wanted + shown)
    {
        wanted = activeRight - m_tabRect.left - shown;
    }
    if (activeLeft - m_tabRect.left < wanted)
    {
        wanted = std::max(0.0f, activeLeft - m_tabRect.left);
    }
    if (std::abs(wanted - m_tabScroll) > 0.5f)
    {
        m_tabScroll = wanted;
        Redraw();
    }
}

void CMainWindow::DrawPathBar()
{
    const Theme& theme = m_settings.GetTheme();
    float corner = std::min(theme.corner, 6.0f);

    if (m_pathRect.bottom <= m_pathRect.top)
    {
        return;
    }
    m_canvas.FillRect(m_pathRect, theme.panel);
    m_canvas.DrawLine(m_pathRect.left, m_pathRect.bottom - 0.5f, m_pathRect.right, m_pathRect.bottom - 0.5f, theme.border, 1.0f);
    for (int side = SIDE_LEFT; side < SIDE_COUNT; ++side)
    {
        const D2D1_RECT_F& edit = m_editRects[side];
        D2D1_RECT_F box = D2D1::RectF(edit.left - 30.0f, m_pathRect.top + 5.0f, edit.right + 52.0f, m_pathRect.bottom - 5.0f);
        IconId icon = ICON_FILE;
        UINT32 edge = theme.border;

        if (GetPage() != nullptr && GetPage()->GetIcon() == ICON_FOLDER)
        {
            icon = ICON_FOLDER;
        }
        if (GetFocus() == m_edits[side])
        {
            edge = theme.checkedEdge;
        }
        m_ui.Field(box, corner, theme.background, edge);
        m_ui.ColorIcon(icon, box.left + 7.0f, box.top + 5.0f);
        m_ui.IconButton(D2D1::RectF(box.right - 48.0f, box.top + 2.0f, box.right - 25.0f, box.bottom - 2.0f), ICON_REVEAL, CMD_REVEAL_LEFT + side, 0, L"이 파일이 있는 폴더를 탐색기로 열기", IsEnabled(CMD_REVEAL_LEFT + side));
        m_ui.IconButton(D2D1::RectF(box.right - 24.0f, box.top + 2.0f, box.right - 2.0f, box.bottom - 2.0f), ICON_CHEVRON_DOWN, CMD_BROWSE, side, L"다른 파일이나 폴더 고르기");
    }

    float middle = (m_pathRect.left + m_pathRect.right) / 2.0f;
    m_ui.IconButton(D2D1::RectF(middle - 13.0f, m_pathRect.top + 5.0f, middle + 13.0f, m_pathRect.bottom - 5.0f), ICON_SWAP, CMD_SWAP, 0, L"좌우 바꾸기", IsEnabled(CMD_SWAP));
}

void CMainWindow::DrawDocumentStatus()
{
    const Theme& theme = m_settings.GetTheme();
    CFilePage* file = GetFilePage();
    float right = m_docRect.right - 10.0f;

    m_canvas.FillRect(m_docRect, theme.panel);
    m_canvas.DrawLine(m_docRect.left, m_docRect.top + 0.5f, m_docRect.right, m_docRect.top + 0.5f, theme.border, 1.0f);
    if (GetPage() == nullptr)
    {
        return;
    }
    m_ui.Combo(D2D1::RectF(m_docRect.left + 8.0f, m_docRect.top + 3.0f, m_docRect.left + 78.0f, m_docRect.bottom - 3.0f), std::to_wstring(m_settings.zoom) + L" %", CMD_ZOOM_MENU, 0, L"확대 (Ctrl+휠)");
    m_canvas.DrawText(GetPage()->GetIssueText(), D2D1::RectF(m_docRect.left + 92.0f, m_docRect.top, (m_docRect.left + m_docRect.right) / 2.0f, m_docRect.bottom), FONT_UI, 12.0f, TEXT_LEFT, theme.text);

    // 인코딩은 눌러서 바꿀 수 있게 따로 놓는다
    if (file != nullptr)
    {
        for (int side = SIDE_RIGHT; side >= SIDE_LEFT; --side)
        {
            const CTextFile& text = file->GetDocument().GetFile(static_cast<Side>(side));
            std::wstring name = L"왼쪽 ";
            if (!file->GetDocument().IsOpen(static_cast<Side>(side)))
            {
                continue;
            }
            if (side == SIDE_RIGHT)
            {
                name = L"오른쪽 ";
            }
            name += text.GetEncodingName() + L" " + text.GetEndingName();

            float width = m_canvas.MeasureText(name, FONT_UI, 12.0f) + 14.0f;
            D2D1_RECT_F rect = D2D1::RectF(right - width, m_docRect.top + 2.0f, right, m_docRect.bottom - 2.0f);
            m_ui.HoverFace(rect, std::min(theme.corner, 4.0f));
            m_canvas.DrawText(name, rect, FONT_UI, 12.0f, TEXT_CENTER, theme.text);
            m_ui.AddHit(rect, CMD_ENCODING, side, true, L"인코딩 바꾸기");
            right -= width + 4.0f;
        }
    }

    // 자리가 모자라면 위치 글은 그리지 않는다
    std::wstring position = GetPage()->GetPositionText();
    float width = m_canvas.MeasureText(position, FONT_UI, 12.0f);
    if (right - width - 10.0f > (m_docRect.left + m_docRect.right) / 2.0f)
    {
        m_canvas.DrawText(position, D2D1::RectF(right - width - 10.0f, m_docRect.top, right, m_docRect.bottom), FONT_UI, 12.0f, TEXT_LEFT, theme.muted);
    }
}

void CMainWindow::DrawBottom()
{
    static const IconId icons[BOTTOM_COUNT] = { ICON_LIST, ICON_SEARCH, ICON_MERGE };
    static const wchar_t* const names[BOTTOM_COUNT] = { L"차이 목록", L"찾기 결과", L"합친 내용" };

    const Theme& theme = m_settings.GetTheme();
    CFilePage* file = GetFilePage();
    float top = m_bottomRect.top;
    float x = m_bottomRect.left + 5.0f;
    D2D1_RECT_F body = D2D1::RectF(m_bottomRect.left + 1.0f, top + PANEL_TITLE, m_bottomRect.right, m_bottomRect.bottom - PANEL_TABS);

    if (file == nullptr)
    {
        return;
    }

    int tabs = BOTTOM_COUNT;
    if (!m_settings.mergeLog)
    {
        --tabs;
        m_bottomTab = std::min(m_bottomTab, static_cast<int>(BOTTOM_FIND));
    }
    m_canvas.FillRect(m_bottomRect, theme.panel);
    DrawPanelTitle(D2D1::RectF(m_bottomRect.left, top, m_bottomRect.right, body.top), icons[m_bottomTab], names[m_bottomTab], CMD_SHOW_BOTTOM);

    if (m_bottomTab == BOTTOM_DIFF)
    {
        int current = file->GetView().GetCurrentHunk();
        if (current != m_diffGrid.selected)
        {
            m_diffGrid.selected = current;
            m_diffGrid.ShowSelected();
        }
        m_diffGrid.Draw(m_ui, body, CMD_BOTTOM_ITEM);
    }
    else if (m_bottomTab == BOTTOM_MERGE)
    {
        float tool = m_bottomRect.left + 100.0f;
        float y = top + 1.0f;
        bool picked = m_mergeGrid.selected >= 0 && m_mergeGrid.selected < static_cast<int>(m_mergeItems.size());
        bool kept = picked && m_mergeItems[m_mergeGrid.selected].state == MERGE_STATE_KEPT;
        m_ui.ToolButton(tool, y, ICON_UNDO, L"이것만 되돌리기", CMD_LOG_REVERT, L"고른 것만 합치기 전으로 돌리기", kept);
        m_ui.ToolButton(tool, y, ICON_CHECK, L"확인함", CMD_LOG_CONFIRM, L"고른 것의 표시와 기록 지우기", picked);
        m_ui.ToolSeparator(tool, y);
        m_ui.ToolButton(tool, y, ICON_NONE, L"모두 확인함", CMD_LOG_CONFIRM_ALL, L"두 파일의 표시와 기록을 모두 지우기", !m_mergeItems.empty());
        m_ui.ToolButton(tool, y, ICON_NONE, L"왼쪽 merge 전과 비교", CMD_LOG_COMPARE, L"왼쪽 파일을 합치기 전과 나란히 보기", file->GetDocument().IsOpen(SIDE_LEFT));
        m_ui.ToolButton(tool, y, ICON_NONE, L"오른쪽 merge 전과 비교", CMD_LOG_COMPARE + 10000, L"오른쪽 파일을 합치기 전과 나란히 보기", file->GetDocument().IsOpen(SIDE_RIGHT));
        m_mergeGrid.Draw(m_ui, body, CMD_BOTTOM_ITEM);
    }
    else
    {
        // 찾기 조건과 바꾸기를 한 줄에 놓는다
        float tool = m_bottomRect.left + 100.0f;
        float y = top + 1.0f;
        m_ui.ToolButton(tool, y, ICON_NONE, L"대소문자", CMD_FIND_OPTION, L"대소문자를 구분해 찾기", true, m_findOptions.matchCase);
        m_ui.ToolButton(tool, y, ICON_NONE, L"단어", CMD_FIND_OPTION + 10000, L"단어 전체가 같은 것만 찾기", true, m_findOptions.wholeWord);
        m_ui.ToolButton(tool, y, ICON_NONE, L"정규식", CMD_FIND_OPTION + 20000, L"정규식으로 찾기", true, m_findOptions.useRegex);

        const D2D1_RECT_F& edit = m_editRects[EDIT_REPLACE];
        D2D1_RECT_F box = D2D1::RectF(edit.left - 8.0f, top + 4.0f, edit.right + 6.0f, top + 28.0f);
        m_ui.Label(L"바꿀 글자", box.left - 58.0f, top + 5.0f, theme.muted, 12.0f);
        m_ui.Field(box, std::min(theme.corner, 4.0f), theme.background, theme.border);
        tool = box.right + 6.0f;
        m_ui.ToolButton(tool, y, ICON_NONE, L"바꾸기", CMD_REPLACE_ONE, L"하나 바꾸고 다음으로", IsEnabled(CMD_REPLACE_ONE));
        m_ui.ToolButton(tool, y, ICON_NONE, L"모두 바꾸기", CMD_REPLACE_ALL, L"커서가 있는 쪽 파일에서 모두 바꾸기", IsEnabled(CMD_REPLACE_ALL));
        m_ui.Label(std::to_wstring(file->GetHits().size()) + L"곳", tool + 10.0f, top + 5.0f, theme.muted, 12.0f);
        m_findGrid.Draw(m_ui, body, CMD_BOTTOM_ITEM);
    }

    m_canvas.DrawLine(0.0f, body.bottom + 0.5f, m_bottomRect.right, body.bottom + 0.5f, theme.border, 1.0f);
    for (int i = 0; i < tabs; ++i)
    {
        DrawPanelTab(x, body.bottom, names[i], CMD_BOTTOM_TAB, i, i == m_bottomTab);
    }
    DrawCardEdge(m_bottomRect);
}

void CMainWindow::DrawStatus()
{
    const Theme& theme = m_settings.GetTheme();
    UINT32 back = theme.statusBack;
    std::wstring left = m_message;
    std::wstring right;

    if (GetPage() != nullptr)
    {
        if (GetPage()->IsBusy())
        {
            back = theme.busyBack;
            if (left.empty())
            {
                left = L"작업 중";
            }
        }
        if (GetPage()->IsModified())
        {
            right = L"저장 안 됨";
        }
    }
    if (left.empty())
    {
        left = L"준비";
    }
    if (back == theme.statusBack)
    {
        m_ui.FillBar(m_statusRect, theme.statusShade, back);
    }
    else
    {
        m_canvas.FillRect(m_statusRect, back);
    }
    if (GetPage() != nullptr && GetPage()->IsBusy() && m_settings.motion == MOTION_FULL)
    {
        DrawBusyWave();
    }
    if (back != theme.desk)
    {
        m_canvas.DrawLine(0.0f, m_statusRect.top + 0.5f, m_statusRect.right, m_statusRect.top + 0.5f, theme.border, 1.0f);
    }
    m_canvas.DrawText(left, D2D1::RectF(10.0f, m_statusRect.top, m_statusRect.right - 120.0f, m_statusRect.bottom), FONT_UI, 12.0f, TEXT_LEFT, theme.statusText);
    m_canvas.DrawText(right, D2D1::RectF(m_statusRect.right - 110.0f, m_statusRect.top, m_statusRect.right - 12.0f, m_statusRect.bottom), FONT_UI, 12.0f, TEXT_RIGHT, theme.statusText);
}

// 폴더를 비교하거나 git 이 일하는 동안 상태 줄을 따라 빛이 흐른다
void CMainWindow::DrawBusyWave()
{
    const double PASS_TIME = 1700.0;
    const float WIDTH = 260.0f;
    const float SLICE = 8.0f;
    float ratio = static_cast<float>(std::fmod(GetMotionTime(), PASS_TIME) / PASS_TIME);
    float left = m_statusRect.left - WIDTH + (m_statusRect.right - m_statusRect.left + WIDTH) * ratio;

    // 가운데가 가장 밝고 양쪽으로 옅어지는 띠를 좁은 조각으로 나누어 그린다
    for (float x = 0.0f; x < WIDTH; x += SLICE)
    {
        float light = std::sin(x / WIDTH * 3.14159f);
        m_canvas.FillAlpha(D2D1::RectF(left + x, m_statusRect.top + 1.0f, left + x + SLICE, m_statusRect.bottom), 0.0f, m_settings.GetTheme().statusText, 0.28f * light * light);
    }
    m_canvas.RequestFrame();
}

// 열린 탭이 없을 때의 화면
void CMainWindow::DrawEmpty()
{
    // 하는 일은 크게 둘이다. 코드 비교와 저장소 관리를 묶음으로 나눠 보여 준다.
    static const struct
    {
        const wchar_t* name;
        int command;
        int group;
    } items[] =
    {
        { L"파일 비교", CMD_OPEN_FILES, 0 },
        { L"폴더 비교", CMD_OPEN_FOLDERS, 0 },
        { L"3-way 병합", CMD_OPEN_MERGE, 0 },
        { L"저장소 열기", CMD_OPEN_GIT, 1 },
        { L"저장소 복제", CMD_GIT_CLONE, 1 }
    };
    static const wchar_t* const titles[] = { L"비교", L"저장소 (Git)" };
    static const wchar_t* const notes[] = { L"파일이나 폴더 두 개를 창에 끌어 놓아도 됩니다", L"공유폴더와 GitHub 같은 서버를 모두 쓸 수 있습니다" };
    static const float counts[] = { 3.0f, 2.0f };
    const float BUTTON = 112.0f;
    const float STEP = 120.0f;
    const float GAP = 48.0f;

    const Theme& theme = m_settings.GetTheme();
    float height = m_pageRect.bottom - m_pageRect.top;
    // 장면은 위쪽에 두고 단추는 아래에 늘 보이게 둔다. 창이 낮으면 장면이 먼저 줄어든다.
    float top = std::max(m_pageRect.top + 20.0f, m_pageRect.bottom - 128.0f - height * 0.03f);
    float width = STEP * 5.0f - (STEP - BUTTON) * 2.0f + GAP;
    float left = std::floor((m_pageRect.left + m_pageRect.right - width) / 2.0f);

    m_canvas.FillRect(m_pageRect, theme.desk);
    m_logo.Draw(D2D1::RectF(m_pageRect.left, m_pageRect.top + 8.0f, m_pageRect.right, top - 12.0f), GetForegroundWindow() == m_window && !m_panel.IsShown());
    for (int group = 0; group < 2; ++group)
    {
        float right = left + counts[group] * STEP - (STEP - BUTTON);
        float x = left;

        m_canvas.DrawText(titles[group], D2D1::RectF(left, top + 4.0f, right, top + 28.0f), FONT_UI, 14.0f, TEXT_LEFT, theme.text);
        for (const auto& item : items)
        {
            if (item.group == group)
            {
                m_ui.TextButton(D2D1::RectF(x, top + 34.0f, x + BUTTON, top + 66.0f), item.name, item.command, 0);
                x += STEP;
            }
        }
        m_canvas.DrawText(notes[group], D2D1::RectF(left, top + 72.0f, right + 70.0f, top + 94.0f), FONT_UI, 12.0f, TEXT_LEFT, theme.muted);
        left = right + GAP;
    }
}

void CMainWindow::OnMouseDown(float x, float y, int clicks, bool shift)
{
    CPage* page = GetPage();

    SetFocus(m_window);
    SetCapture(m_window);
    m_showTip = false;
    m_drag = DRAG_NONE;

    // 상태 패널이 화면을 덮고 있는 동안에는 패널의 부품만 누를 수 있다
    if (m_panel.IsShown())
    {
        ReleaseCapture();
        OnPanelClick(x, y);
        return;
    }

    // 창 사이의 경계를 잡아 크기를 바꾼다
    if (m_settings.showSide && std::abs(x - m_sideRect.right - SPLIT / 2.0f) < SPLIT && y > m_sideRect.top && y < m_sideRect.bottom)
    {
        m_drag = DRAG_SIDE_SPLIT;
        return;
    }
    if (m_bottomRect.bottom > m_bottomRect.top && std::abs(y - m_bottomRect.top + SPLIT / 2.0f) < SPLIT)
    {
        m_drag = DRAG_BOTTOM_SPLIT;
        return;
    }
    if (m_diffGrid.OnMouseDown(x, y) && m_bottomTab == BOTTOM_DIFF && IsInside(m_bottomRect, x, y))
    {
        m_drag = DRAG_GRID;
        Redraw();
        return;
    }
    if (m_mergeGrid.OnMouseDown(x, y) && m_bottomTab == BOTTOM_MERGE && IsInside(m_bottomRect, x, y))
    {
        m_drag = DRAG_GRID;
        Redraw();
        return;
    }
    if (m_findGrid.OnMouseDown(x, y) && m_bottomTab == BOTTOM_FIND && IsInside(m_bottomRect, x, y))
    {
        m_drag = DRAG_GRID;
        Redraw();
        return;
    }

    // 저장소와 병합 화면은 화면 안의 부품을 스스로 처리하기도 하므로 먼저 물어본다
    const UiHit* found = m_ui.Find(x, y);
    bool isRow = found != nullptr && (found->command == CMD_GIT_BRANCH_ROW || found->command == CMD_GIT_COMMIT_ROW || found->command == CMD_GIT_FILE_ROW);
    if (found != nullptr && !isRow)
    {
        if (found->enabled)
        {
            // 명령을 처리하는 동안 다시 그려지면 목록이 바뀌므로 복사해 두고 쓴다
            UiHit hit = *found;
            ReleaseCapture();
            m_ui.Press(hit, x, y);
            Redraw();
            OnHit(hit);
            Refresh();
        }
        return;
    }
    if (page != nullptr && IsInside(m_pageRect, x, y) && page->OnMouseDown(x, y, clicks, shift))
    {
        // 두 번 눌러 다른 탭이 열렸으면 끌기를 이어가지 않는다
        if (page == GetPage())
        {
            m_drag = DRAG_PAGE;
        }
        Refresh();
    }
}

void CMainWindow::OnPanelClick(float x, float y)
{
    const UiHit* found = m_ui.Find(x, y);

    if (found == nullptr || !m_panel.IsOpen())
    {
        return;
    }

    UiHit hit = *found;
    if (hit.command == CMD_PANEL_BACK)
    {
        // 패널 안의 빈 곳은 눌러도 그대로 둔다
        if (!m_panel.Contains(x, y))
        {
            m_panel.Close();
            Refresh();
        }
        return;
    }
    m_ui.Press(hit, x, y);
    if (hit.command == CMD_RECENT || hit.command == CMD_PANEL_FOLDER || hit.command == CMD_PANEL_GIT)
    {
        m_panel.Close();
    }
    Redraw();
    OnHit(hit);
    Refresh();
}

void CMainWindow::OnMouseMove(float x, float y, bool pressed)
{
    CPage* page = GetPage();
    const UiHit* before = m_ui.GetHot();
    D2D1_RECT_F oldRect = {};
    D2D1_RECT_F newRect = {};

    m_mouseX = x;
    m_mouseY = y;
    if (!m_tracking)
    {
        TRACKMOUSEEVENT track = { sizeof(track), TME_LEAVE, m_window, 0 };
        TrackMouseEvent(&track);
        m_tracking = true;
    }

    if (pressed)
    {
        switch (m_drag)
        {
        case DRAG_SIDE_SPLIT:
            m_settings.sideWidth = x - GAP - SPLIT / 2.0f;
            Refresh();
            return;
        case DRAG_BOTTOM_SPLIT:
            m_settings.bottomHeight = m_statusRect.top - GAP - SPLIT / 2.0f - y;
            Refresh();
            return;
        case DRAG_GRID:
            m_diffGrid.OnMouseMove(y, true);
            m_findGrid.OnMouseMove(y, true);
            m_mergeGrid.OnMouseMove(y, true);
            Redraw();
            return;
        case DRAG_PAGE:
            if (page != nullptr && page->OnMouseMove(x, y, true))
            {
                Redraw();
            }
            return;
        default:
            break;
        }
    }

    if (before != nullptr)
    {
        oldRect = before->rect;
    }
    m_ui.SetMouse(x, y);
    const UiHit* after = m_ui.GetHot();
    if (after != nullptr)
    {
        newRect = after->rect;
    }
    if (memcmp(&oldRect, &newRect, sizeof(oldRect)) != 0)
    {
        // 다른 부품으로 옮겨 갔다. 설명은 잠깐 머물러야 뜬다.
        m_showTip = false;
        KillTimer(m_window, TIMER_TIP);
        if (after != nullptr && !after->tip.empty())
        {
            SetTimer(m_window, TIMER_TIP, 600, nullptr);
        }
        Redraw();
    }
    if (m_panel.IsShown())
    {
        return;
    }
    if (page != nullptr && page->OnMouseMove(x, y, false))
    {
        Redraw();
    }
}

void CMainWindow::OnMouseUp()
{
    ReleaseCapture();
    m_drag = DRAG_NONE;
    m_diffGrid.OnMouseUp();
    m_findGrid.OnMouseUp();
    m_mergeGrid.OnMouseUp();
    if (GetPage() != nullptr)
    {
        GetPage()->OnMouseUp();
    }
}

void CMainWindow::OnWheel(float x, float y, float notches, bool sideways, bool control)
{
    if (m_panel.IsShown())
    {
        return;
    }
    if (control)
    {
        int step = ZOOM_STEP;
        if (notches < 0.0f)
        {
            step = -ZOOM_STEP;
        }
        SetZoom(m_settings.zoom + step);
        return;
    }
    if (IsInside(m_bottomRect, x, y))
    {
        if (m_bottomTab == BOTTOM_DIFF)
        {
            m_diffGrid.Scroll(-notches * 3.0f);
        }
        else if (m_bottomTab == BOTTOM_MERGE)
        {
            m_mergeGrid.Scroll(-notches * 3.0f);
        }
        else
        {
            m_findGrid.Scroll(-notches * 3.0f);
        }
    }
    else if (IsInside(m_sideRect, x, y))
    {
        if (m_sideTab == SIDE_TAB_RECENT)
        {
            m_recentGrid.Scroll(-notches * 3.0f);
        }
        else
        {
            float shown = m_sideRect.bottom - m_sideRect.top - PANEL_TITLE - PANEL_TABS;
            float wanted = m_treeScroll - notches * TREE_ROW * 3.0f;
            float limit = std::max(0.0f, m_treeHeight - shown);
            m_treeScroll = std::clamp(wanted, 0.0f, limit);
            if (limit > 0.0f)
            {
                m_treeMotion.Kick(wanted - m_treeScroll);
            }
        }
    }
    else if (GetPage() != nullptr)
    {
        GetPage()->OnWheel(notches, sideways);
    }
    Redraw();
}

void CMainWindow::OnKeyDown(WPARAM key)
{
    if (m_panel.IsOpen())
    {
        m_panel.Close();
        Refresh();
        if (key == VK_ESCAPE)
        {
            return;
        }
    }
    // 누른 글자가 기록에 남지 않도록 방향키 같은 특수키만 적는다
    if (key < '0')
    {
        AddCrashNote(NOTE_KEY, static_cast<int>(key));
    }

    CPage* page = GetPage();
    bool control = GetKeyState(VK_CONTROL) < 0;
    bool shift = GetKeyState(VK_SHIFT) < 0;

    // 아래 키들은 입력 칸에서도 쓰이므로 전체 단축키로 두지 않고 화면에 있을 때만 받는다
    if (control)
    {
        static const struct
        {
            WPARAM key;
            int command;
        } keys[] = { { 'Z', CMD_UNDO }, { 'Y', CMD_REDO }, { 'X', CMD_CUT }, { 'C', CMD_COPY }, { 'V', CMD_PASTE }, { 'A', CMD_SELECT_ALL } };
        for (const auto& item : keys)
        {
            if (item.key == key)
            {
                OnCommand(item.command, 0);
                return;
            }
        }
    }
    if (page != nullptr && page->OnKey(key, control, shift))
    {
        SetTimer(m_window, TIMER_IDLE, 150, nullptr);
        if (m_linePending)
        {
            // 한 줄만 바뀌었으므로 배치는 그대로다
            UpdateTitle();
        }
        else
        {
            Refresh();
        }
    }
}

// Alt+글자로 메뉴를 연다
bool CMainWindow::OnMenuKey(WPARAM key)
{
    static const wchar_t letters[MENU_COUNT + 1] = L"FECVGTW";

    for (int i = 0; i < MENU_COUNT; ++i)
    {
        if (key == static_cast<WPARAM>(letters[i]))
        {
            OnCommand(ShowMenuBar(i), 0);
            return true;
        }
    }
    return false;
}

void CMainWindow::AddMenuItem(HMENU menu, int command, const wchar_t* text) const
{
    UINT flags = MF_STRING;

    if (command == CMD_NONE)
    {
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        return;
    }
    if (!IsEnabled(command))
    {
        flags |= MF_GRAYED;
    }
    if (IsChecked(command))
    {
        flags |= MF_CHECKED;
    }
    AppendMenuW(menu, flags, command, text);
}

HMENU CMainWindow::BuildMenu(MenuId id) const
{
    HMENU menu = CreatePopupMenu();

    switch (id)
    {
    case MENU_FILE:
        AddMenuItem(menu, CMD_OPEN_FILES, L"파일 비교 열기...\tCtrl+O");
        AddMenuItem(menu, CMD_OPEN_FOLDERS, L"폴더 비교 열기...\tCtrl+Shift+O");
        AddMenuItem(menu, CMD_OPEN_MERGE, L"3-way 병합 열기...");
        AddMenuItem(menu, CMD_OPEN_CLIPBOARD, L"클립보드와 비교");
        AddMenuItem(menu, CMD_NONE, nullptr);
        AddMenuItem(menu, CMD_SAVE, L"저장\tCtrl+S");
        AddMenuItem(menu, CMD_SAVE_ALL, L"모두 저장\tCtrl+Shift+S");
        AddMenuItem(menu, CMD_SAVE_AS_LEFT, L"왼쪽을 다른 이름으로 저장...");
        AddMenuItem(menu, CMD_SAVE_AS_RIGHT, L"오른쪽을 다른 이름으로 저장...");
        AddMenuItem(menu, CMD_NONE, nullptr);
        AddMenuItem(menu, CMD_REVEAL, L"지금 폴더를 탐색기로 열기\tCtrl+E");
        AddMenuItem(menu, CMD_REVEAL_LEFT, L"왼쪽 파일 위치 열기");
        AddMenuItem(menu, CMD_REVEAL_RIGHT, L"오른쪽 파일 위치 열기");
        AddMenuItem(menu, CMD_NONE, nullptr);
        AddMenuItem(menu, CMD_REPORT, L"HTML 보고서 저장...");
        if (!m_settings.recent.empty())
        {
            AddMenuItem(menu, CMD_NONE, nullptr);
            for (size_t i = 0; i < m_settings.recent.size() && i < 8; ++i)
            {
                std::wstring text = GetFileName(m_settings.recent[i].left) + L" / " + GetFileName(m_settings.recent[i].right);
                AppendMenuW(menu, MF_STRING, CMD_RECENT_FIRST + i, text.c_str());
            }
        }
        AddMenuItem(menu, CMD_NONE, nullptr);
        AddMenuItem(menu, CMD_CLOSE_TAB, L"탭 닫기\tCtrl+W");
        AddMenuItem(menu, CMD_EXIT, L"끝내기\tAlt+F4");
        break;
    case MENU_EDIT:
        AddMenuItem(menu, CMD_UNDO, L"되돌리기\tCtrl+Z");
        AddMenuItem(menu, CMD_REDO, L"다시 하기\tCtrl+Y");
        AddMenuItem(menu, CMD_NONE, nullptr);
        AddMenuItem(menu, CMD_CUT, L"잘라내기\tCtrl+X");
        AddMenuItem(menu, CMD_COPY, L"복사\tCtrl+C");
        AddMenuItem(menu, CMD_PASTE, L"붙여넣기\tCtrl+V");
        AddMenuItem(menu, CMD_SELECT_ALL, L"모두 고르기\tCtrl+A");
        AddMenuItem(menu, CMD_NONE, nullptr);
        AddMenuItem(menu, CMD_FIND, L"찾기\tCtrl+F");
        AddMenuItem(menu, CMD_REPLACE, L"바꾸기\tCtrl+H");
        AddMenuItem(menu, CMD_FIND_NEXT, L"다음 찾기\tF3");
        AddMenuItem(menu, CMD_FIND_PREVIOUS, L"이전 찾기\tShift+F3");
        AddMenuItem(menu, CMD_GOTO_LINE, L"줄로 이동...\tCtrl+G");
        AddMenuItem(menu, CMD_NONE, nullptr);
        AddMenuItem(menu, CMD_LOCK, L"편집 잠금\tCtrl+L");
        break;
    case MENU_COMPARE:
        AddMenuItem(menu, CMD_NEXT, L"다음 차이\tF8");
        AddMenuItem(menu, CMD_PREVIOUS, L"이전 차이\tF7");
        AddMenuItem(menu, CMD_NEXT_FILE, L"다음 다른 파일\tCtrl+F8");
        AddMenuItem(menu, CMD_PREVIOUS_FILE, L"이전 다른 파일\tCtrl+F7");
        AddMenuItem(menu, CMD_NONE, nullptr);
        AddMenuItem(menu, CMD_COPY_RIGHT, L"오른쪽으로 복사\tAlt+→");
        AddMenuItem(menu, CMD_COPY_LEFT, L"왼쪽으로 복사\tAlt+←");
        AddMenuItem(menu, CMD_COPY_ROWS_RIGHT, L"이 줄(고른 줄)만 오른쪽으로 복사\tAlt+Shift+→");
        AddMenuItem(menu, CMD_COPY_ROWS_LEFT, L"이 줄(고른 줄)만 왼쪽으로 복사\tAlt+Shift+←");
        AddMenuItem(menu, CMD_COPY_ALL_RIGHT, L"모든 차이를 오른쪽으로 복사...");
        AddMenuItem(menu, CMD_COPY_ALL_LEFT, L"모든 차이를 왼쪽으로 복사...");
        AddMenuItem(menu, CMD_COPY_MINOR_RIGHT, L"무시한 차이만 오른쪽으로 복사");
        AddMenuItem(menu, CMD_COPY_MINOR_LEFT, L"무시한 차이만 왼쪽으로 복사");
        AddMenuItem(menu, CMD_NONE, nullptr);
        AddMenuItem(menu, CMD_PIN_LINE, L"줄 직접 맞추기\tCtrl+M");
        AddMenuItem(menu, CMD_CLEAR_PINS, L"줄 맞춤 모두 풀기");
        AddMenuItem(menu, CMD_SWAP, L"좌우 바꾸기");
        AddMenuItem(menu, CMD_RELOAD, L"다시 읽고 비교\tF5");
        break;
    case MENU_VIEW:
        AddMenuItem(menu, CMD_VIEW_ALL, L"전체 코드 보기\tCtrl+1");
        AddMenuItem(menu, CMD_VIEW_DIFF, L"diff 코드만 보기\tCtrl+2");
        AddMenuItem(menu, CMD_VIEW_CONTEXT, L"diff근처 코드 보기\tCtrl+3");
        AddMenuItem(menu, CMD_NONE, nullptr);
        AddMenuItem(menu, CMD_STYLE_NORMAL, L"일반 스타일");
        AddMenuItem(menu, CMD_STYLE_RIBBON, L"연결 띠 스타일");
        AddMenuItem(menu, CMD_NONE, nullptr);
        AddMenuItem(menu, CMD_SHOW_SIDE, L"왼쪽 목록 창");
        AddMenuItem(menu, CMD_SHOW_BOTTOM, L"아래 창");
        AddMenuItem(menu, CMD_CODE_MAP, L"코드 축소 보기");
        AddMenuItem(menu, CMD_NONE, nullptr);
        AddMenuItem(menu, CMD_ZOOM_IN, L"확대\tCtrl++");
        AddMenuItem(menu, CMD_ZOOM_OUT, L"축소\tCtrl+-");
        AddMenuItem(menu, CMD_ZOOM_RESET, L"원래 크기\tCtrl+0");
        break;
    case MENU_GIT:
        AddMenuItem(menu, CMD_OPEN_GIT, L"저장소 열기 또는 만들기...");
        AddMenuItem(menu, CMD_GIT_CLONE, L"저장소 복제...");
        AddMenuItem(menu, CMD_NONE, nullptr);
        AddMenuItem(menu, CMD_GIT_REMOTE_ADD, L"원격 저장소 연결...");
        AddMenuItem(menu, CMD_GIT_SHARE, L"공유폴더에 원본 저장소 만들기...");
        AddMenuItem(menu, CMD_GIT_IGNORE, L"Visual Studio용 .gitignore 만들기");
        AddMenuItem(menu, CMD_NONE, nullptr);
        AddMenuItem(menu, CMD_GIT_FETCH, L"가져오기");
        AddMenuItem(menu, CMD_GIT_PULL, L"받기");
        AddMenuItem(menu, CMD_GIT_PUSH, L"올리기");
        AddMenuItem(menu, CMD_NONE, nullptr);
        AddMenuItem(menu, CMD_GIT_NEW_BRANCH, L"새 브랜치...");
        AddMenuItem(menu, CMD_GIT_SWITCH, L"고른 브랜치로 옮겨 가기");
        AddMenuItem(menu, CMD_GIT_MERGE, L"고른 브랜치 합치기...");
        AddMenuItem(menu, CMD_GIT_STASH, L"고친 내용 치워 두기...");
        break;
    case MENU_TOOL:
        AddMenuItem(menu, CMD_SETTINGS, L"설정...");
        AddMenuItem(menu, CMD_STATUS_PANEL, L"상태 패널\tF9");
        AddMenuItem(menu, CMD_NONE, nullptr);
        AddMenuItem(menu, CMD_CRASH_FOLDER, L"오류 기록 폴더 열기");
        AddMenuItem(menu, CMD_ABOUT, L"AdvancedMerge 정보");
        break;
    default:
        AddMenuItem(menu, CMD_NEXT_TAB, L"다음 탭\tCtrl+Tab");
        AddMenuItem(menu, CMD_PREVIOUS_TAB, L"이전 탭\tCtrl+Shift+Tab");
        AddMenuItem(menu, CMD_CLOSE_OTHERS, L"다른 탭 모두 닫기");
        break;
    }
    return menu;
}

void CMainWindow::ShowViewMenu(const D2D1_RECT_F& rect)
{
    HMENU menu = CreatePopupMenu();

    AddMenuItem(menu, CMD_VIEW_ALL, L"전체 코드 보기\tCtrl+1");
    AddMenuItem(menu, CMD_VIEW_DIFF, L"diff 코드만 보기\tCtrl+2");
    AddMenuItem(menu, CMD_VIEW_CONTEXT, L"diff근처 코드 보기\tCtrl+3");
    OnCommand(ShowMenuBelow(menu, rect), 0);
}

void CMainWindow::ShowRuleMenu(const D2D1_RECT_F& rect)
{
    HMENU menu = CreatePopupMenu();

    AddMenuItem(menu, CMD_IGNORE_SPACE, L"공백 차이 무시");
    AddMenuItem(menu, CMD_IGNORE_CASE, L"대소문자 차이 무시");
    AddMenuItem(menu, CMD_IGNORE_COMMENT, L"주석 차이 무시");
    AddMenuItem(menu, CMD_FIND_MOVES, L"옮겨진 줄 찾기");
    AddMenuItem(menu, CMD_NONE, nullptr);
    AddMenuItem(menu, CMD_SKIP_BUILD, L"폴더 비교에서 빌드 산출물과 .git 빼기");
    OnCommand(ShowMenuBelow(menu, rect), 0);
}

void CMainWindow::ShowThemeList(const D2D1_RECT_F& rect)
{
    HMENU menu = CreatePopupMenu();
    int count = static_cast<int>(m_settings.themes.size());

    for (int i = 0; i < count; ++i)
    {
        if (i == MODERN_THEME_COUNT || i == MODERN_THEME_COUNT + RETRO_THEME_COUNT)
        {
            AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        }
        AppendMenuW(menu, MF_STRING, CMD_THEME_FIRST + i, m_settings.themes[i].name.c_str());
    }
    CheckMenuRadioItem(menu, CMD_THEME_FIRST, CMD_THEME_FIRST + count - 1, CMD_THEME_FIRST + m_settings.themeIndex, MF_BYCOMMAND);
    OnCommand(ShowMenuBelow(menu, rect), 0);
}

void CMainWindow::ShowZoomMenu(const D2D1_RECT_F& rect)
{
    HMENU menu = CreatePopupMenu();

    for (int zoom : { 80, 90, 100, 110, 125, 150, 175, 200 })
    {
        AppendMenuW(menu, MF_STRING, zoom, (std::to_wstring(zoom) + L" %").c_str());
    }
    int choice = ShowMenuBelow(menu, rect);
    if (choice > 0)
    {
        SetZoom(choice);
    }
}

void CMainWindow::ShowBrowseMenu(int side, const D2D1_RECT_F& rect)
{
    const int RECENT = 10;
    HMENU menu = CreatePopupMenu();
    std::vector<std::wstring> recent;

    AppendMenuW(menu, MF_STRING, 1, L"파일...");
    AppendMenuW(menu, MF_STRING, 2, L"폴더...");
    for (const RecentItem& item : m_settings.recent)
    {
        std::wstring path = item.left;
        if (side == SIDE_RIGHT)
        {
            path = item.right;
        }
        if (std::find(recent.begin(), recent.end(), path) == recent.end())
        {
            recent.push_back(path);
        }
    }
    if (!recent.empty())
    {
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    }
    for (size_t i = 0; i < recent.size(); ++i)
    {
        AppendMenuW(menu, MF_STRING, RECENT + i, recent[i].c_str());
    }

    int choice = ShowMenuBelow(menu, rect);
    std::wstring path;
    if (choice == 1)
    {
        path = AskOpenFile(m_window, L"비교할 파일");
    }
    if (choice == 2)
    {
        path = AskFolder(m_window, L"비교할 폴더");
    }
    if (choice >= RECENT)
    {
        path = recent[choice - RECENT];
    }
    OpenPath(static_cast<Side>(side), path);
}

void CMainWindow::ShowTabList(const D2D1_RECT_F& rect)
{
    HMENU menu = CreatePopupMenu();

    for (size_t i = 0; i < m_pages.size(); ++i)
    {
        UINT flags = MF_STRING;
        if (static_cast<int>(i) == m_active)
        {
            flags |= MF_CHECKED;
        }
        AppendMenuW(menu, flags, i + 1, m_pages[i]->GetTitle().c_str());
    }
    int choice = ShowMenuBelow(menu, rect);
    if (choice > 0)
    {
        SelectPage(choice - 1);
    }
}

void CMainWindow::SetZoom(int zoom)
{
    float before = m_settings.GetLineHeight();

    m_settings.zoom = std::clamp(zoom, MIN_ZOOM, MAX_ZOOM);
    for (const std::unique_ptr<CPage>& page : m_pages)
    {
        CFilePage* file = dynamic_cast<CFilePage*>(page.get());
        if (file != nullptr)
        {
            file->GetView().OnZoom(m_settings.GetLineHeight() / before);
        }
    }
    Refresh();
}

void CMainWindow::ToggleRule(int command)
{
    DiffOptions& options = m_settings.options;

    switch (command)
    {
    case CMD_IGNORE_SPACE:
        options.ignoreSpace = !options.ignoreSpace;
        break;
    case CMD_IGNORE_CASE:
        options.ignoreCase = !options.ignoreCase;
        break;
    case CMD_IGNORE_COMMENT:
        options.ignoreComment = !options.ignoreComment;
        break;
    case CMD_FIND_MOVES:
        options.findMoves = !options.findMoves;
        break;
    default:
        m_settings.skipBuildFiles = !m_settings.skipBuildFiles;
        break;
    }
    SaveSettings(m_settings);
    for (const std::unique_ptr<CPage>& page : m_pages)
    {
        page->OnSettings();
    }
    m_gridRevision = -1;
    Refresh();
}

void CMainWindow::OpenNextFile(int direction)
{
    CFolderPage* folder = GetFolderPage();

    if (folder == nullptr)
    {
        SetMessage(L"폴더 비교를 열었을 때 쓸 수 있습니다");
        return;
    }
    folder->OpenNext(direction);
}

bool CMainWindow::IsEnabled(int command) const
{
    if (GetPage() != nullptr && GetPage()->IsEnabled(command))
    {
        return true;
    }
    switch (command)
    {
    case CMD_OPEN_FILES:
    case CMD_OPEN_FOLDERS:
    case CMD_OPEN_MERGE:
    case CMD_OPEN_GIT:
    case CMD_OPEN_CLIPBOARD:
    case CMD_GIT_CLONE:
    case CMD_GIT_SHARE:
    case CMD_EXIT:
    case CMD_REVEAL:
    {
        std::wstring left;
        std::wstring right;
        return GetPage() != nullptr && (!GetPage()->GetFolder().empty() || (GetPage()->GetPaths(left, right) && !(left.empty() && right.empty())));
    }
    case CMD_REVEAL_LEFT:
    case CMD_REVEAL_RIGHT:
    {
        std::wstring paths[SIDE_COUNT];
        return GetPage() != nullptr && GetPage()->GetPaths(paths[SIDE_LEFT], paths[SIDE_RIGHT]) && !paths[command - CMD_REVEAL_LEFT].empty();
    }
    case CMD_STATUS_PANEL:
    case CMD_LOCK:
    case CMD_SETTINGS:
    case CMD_CRASH_FOLDER:
    case CMD_ABOUT:
    case CMD_VIEW_ALL:
    case CMD_VIEW_DIFF:
    case CMD_VIEW_CONTEXT:
    case CMD_STYLE_NORMAL:
    case CMD_STYLE_RIBBON:
    case CMD_ZOOM_IN:
    case CMD_ZOOM_OUT:
    case CMD_ZOOM_RESET:
    case CMD_SHOW_SIDE:
    case CMD_SHOW_BOTTOM:
    case CMD_CODE_MAP:
    case CMD_IGNORE_SPACE:
    case CMD_IGNORE_CASE:
    case CMD_IGNORE_COMMENT:
    case CMD_FIND_MOVES:
    case CMD_SKIP_BUILD:
        return true;
    case CMD_SAVE_ALL:
        for (const std::unique_ptr<CPage>& page : m_pages)
        {
            if (page->IsModified())
            {
                return true;
            }
        }
        return false;
    case CMD_FIND:
    case CMD_REPLACE:
        return GetFilePage() != nullptr;
    case CMD_NEXT_FILE:
    case CMD_PREVIOUS_FILE:
        return GetFolderPage() != nullptr;
    case CMD_CLOSE_TAB:
        return GetPage() != nullptr;
    case CMD_NEXT_TAB:
    case CMD_PREVIOUS_TAB:
    case CMD_CLOSE_OTHERS:
        return m_pages.size() > 1;
    default:
        return false;
    }
}

bool CMainWindow::IsChecked(int command) const
{
    const DiffOptions& options = m_settings.options;

    switch (command)
    {
    case CMD_LOCK:
        return m_settings.editLock;
    case CMD_VIEW_ALL:
        return m_settings.viewMode == VIEW_ALL;
    case CMD_VIEW_DIFF:
        return m_settings.viewMode == VIEW_DIFF_ONLY;
    case CMD_VIEW_CONTEXT:
        return m_settings.viewMode == VIEW_DIFF_CONTEXT;
    case CMD_STYLE_NORMAL:
        return m_settings.style == STYLE_NORMAL;
    case CMD_STYLE_RIBBON:
        return m_settings.style == STYLE_RIBBON;
    case CMD_SHOW_SIDE:
        return m_settings.showSide;
    case CMD_SHOW_BOTTOM:
        return m_settings.showBottom;
    case CMD_CODE_MAP:
        return m_settings.codeMap;
    case CMD_IGNORE_SPACE:
        return options.ignoreSpace;
    case CMD_IGNORE_CASE:
        return options.ignoreCase;
    case CMD_IGNORE_COMMENT:
        return options.ignoreComment;
    case CMD_FIND_MOVES:
        return options.findMoves;
    case CMD_SKIP_BUILD:
        return m_settings.skipBuildFiles;
    default:
        return false;
    }
}

// 자리를 알아야 하는 부품(메뉴가 펼쳐지는 것)을 처리하고 나머지는 명령으로 넘긴다
void CMainWindow::OnHit(const UiHit& hit)
{
    switch (hit.command)
    {
    case CMD_MENU:
        OnCommand(ShowMenuBar(hit.value), 0);
        return;
    case CMD_VIEW_MENU:
        ShowViewMenu(hit.rect);
        return;
    case CMD_RULE_MENU:
        ShowRuleMenu(hit.rect);
        return;
    case CMD_THEME_MENU:
        ShowThemeList(hit.rect);
        return;
    case CMD_ZOOM_MENU:
        ShowZoomMenu(hit.rect);
        return;
    case CMD_BROWSE:
        ShowBrowseMenu(hit.value, hit.rect);
        return;
    case CMD_TAB_LIST:
        ShowTabList(hit.rect);
        return;
    case CMD_TAB:
        SelectPage(hit.value);
        return;
    case CMD_TAB_CLOSE:
        ClosePage(hit.value);
        return;
    case CMD_SIDE_TAB:
        m_sideTab = hit.value;
        return;
    case CMD_BOTTOM_TAB:
        m_bottomTab = hit.value;
        return;
    case CMD_RECENT:
        OnCommand(CMD_RECENT_FIRST + hit.value, 0);
        return;
    case CMD_FIND_OPTION:
        m_findOptions.matchCase = !m_findOptions.matchCase;
        UpdateFind();
        return;
    case CMD_FIND_OPTION + 10000:
        m_findOptions.wholeWord = !m_findOptions.wholeWord;
        UpdateFind();
        return;
    case CMD_FIND_OPTION + 20000:
        m_findOptions.useRegex = !m_findOptions.useRegex;
        UpdateFind();
        return;
    case CMD_LOG_REVERT:
    case CMD_LOG_CONFIRM:
        if (m_mergeGrid.selected >= 0 && m_mergeGrid.selected < static_cast<int>(m_mergeItems.size()))
        {
            OnCommand(hit.command, m_mergeItems[m_mergeGrid.selected].record.id);
        }
        return;
    case CMD_LOG_COMPARE:
        OnCommand(CMD_LOG_COMPARE, SIDE_LEFT);
        return;
    case CMD_LOG_COMPARE + 10000:
        OnCommand(CMD_LOG_COMPARE, SIDE_RIGHT);
        return;
    case CMD_SIDE_ITEM:
    {
        CFolderPage* folder = GetFolderPage();
        if (folder == nullptr || hit.value < 0 || hit.value >= static_cast<int>(folder->GetEntries().size()))
        {
            return;
        }
        const FolderEntry entry = folder->GetEntries()[hit.value];
        if (!entry.isFolder)
        {
            folder->OpenEntry(entry.path);
        }
        else if (m_closedFolders.erase(entry.path) == 0)
        {
            m_closedFolders.insert(entry.path);
        }
        return;
    }
    case CMD_BOTTOM_ITEM:
        if (GetFilePage() == nullptr)
        {
            return;
        }
        if (m_bottomTab == BOTTOM_DIFF)
        {
            GetFilePage()->GetView().GoToHunk(hit.value);
        }
        else if (m_bottomTab == BOTTOM_MERGE)
        {
            GoToMerge(hit.value);
        }
        else
        {
            m_findGrid.selected = hit.value;
            GetFilePage()->GoToHit(hit.value);
        }
        return;
    default:
        OnCommand(hit.command, hit.value);
        return;
    }
}

void CMainWindow::OnCommand(int command, int value)
{
    if (command == CMD_NONE)
    {
        return;
    }
    AddCrashNote(NOTE_COMMAND, command);
    if (command >= CMD_RECENT_FIRST && command < CMD_RECENT_FIRST + static_cast<int>(m_settings.recent.size()))
    {
        RecentItem item = m_settings.recent[command - CMD_RECENT_FIRST];
        OpenPair(item.left, item.right);
        return;
    }
    if (command >= CMD_THEME_FIRST && command < CMD_THEME_FIRST + static_cast<int>(m_settings.themes.size()))
    {
        m_settings.themeIndex = command - CMD_THEME_FIRST;
        SaveSettings(m_settings);
        ApplyTheme();
        return;
    }

    switch (command)
    {
    case CMD_OPEN_FILES:
    {
        std::wstring left = AskOpenFile(m_window, L"왼쪽 파일");
        if (!left.empty())
        {
            std::wstring right = AskOpenFile(m_window, L"오른쪽 파일");
            if (!right.empty())
            {
                OpenPair(left, right);
            }
        }
        return;
    }
    case CMD_OPEN_FOLDERS:
    {
        std::wstring left = AskFolder(m_window, L"왼쪽 폴더");
        if (!left.empty())
        {
            std::wstring right = AskFolder(m_window, L"오른쪽 폴더");
            if (!right.empty())
            {
                OpenPair(left, right);
            }
        }
        return;
    }
    case CMD_OPEN_MERGE:
    {
        std::wstring base = AskOpenFile(m_window, L"갈라지기 전의 원본 파일");
        std::wstring left;
        std::wstring right;
        if (!base.empty())
        {
            left = AskOpenFile(m_window, L"왼쪽 파일 (내가 고친 것)");
        }
        if (!left.empty())
        {
            right = AskOpenFile(m_window, L"오른쪽 파일 (상대가 고친 것)");
        }
        if (!right.empty())
        {
            OpenMerge(left, base, right, std::wstring());
        }
        return;
    }
    case CMD_OPEN_GIT:
    {
        std::wstring folder = AskFolder(m_window, L"저장소 폴더");
        if (!folder.empty())
        {
            OpenGit(folder);
        }
        return;
    }
    case CMD_GIT_CLONE:
    {
        std::wstring folder = CloneRepository(*this, std::wstring());
        if (!folder.empty())
        {
            OpenGit(folder);
        }
        return;
    }
    case CMD_GIT_SHARE:
    {
        // 저장소 탭을 보고 있으면 그 저장소를, 아니면 폴더를 물어 공유한다
        CGitPage* git = dynamic_cast<CGitPage*>(GetPage());
        std::wstring folder;
        if (git != nullptr)
        {
            folder = git->GetRoot();
        }
        folder = ShareRepository(*this, folder);
        if (!folder.empty())
        {
            ShowGit(folder);
        }
        return;
    }
    case CMD_OPEN_CLIPBOARD:
        OpenClipboard();
        return;
    case CMD_SAVE_ALL:
    {
        int active = m_active;
        for (int i = 0; i < static_cast<int>(m_pages.size()); ++i)
        {
            CPage* page = m_pages[i].get();
            if (page->IsModified())
            {
                SelectPage(i);
                page->OnCommand(CMD_SAVE, 0);
            }
        }
        SelectPage(active);
        return;
    }
    case CMD_CLOSE_TAB:
        ClosePage(m_active);
        return;
    case CMD_CLOSE_OTHERS:
    {
        CPage* keep = GetPage();
        for (int i = static_cast<int>(m_pages.size()) - 1; i >= 0; --i)
        {
            if (m_pages[i].get() != keep && !ClosePage(i))
            {
                break;
            }
        }
        for (size_t i = 0; i < m_pages.size(); ++i)
        {
            if (m_pages[i].get() == keep)
            {
                SelectPage(static_cast<int>(i));
            }
        }
        return;
    }
    case CMD_NEXT_TAB:
    case CMD_PREVIOUS_TAB:
        if (!m_pages.empty())
        {
            int count = static_cast<int>(m_pages.size());
            int step = 1;
            if (command == CMD_PREVIOUS_TAB)
            {
                step = count - 1;
            }
            SelectPage((m_active + step) % count);
        }
        return;
    case CMD_EXIT:
        PostMessageW(m_window, WM_CLOSE, 0, 0);
        return;
    case CMD_LOCK:
        m_settings.editLock = !m_settings.editLock;
        SaveSettings(m_settings);
        m_message.clear();
        break;
    case CMD_FIND:
        StartFind(false);
        return;
    case CMD_REPLACE:
        StartFind(true);
        return;
    case CMD_REPLACE_ONE:
        if (GetFilePage() != nullptr)
        {
            GetFilePage()->ReplaceOne(GetEditText(EDIT_REPLACE));
        }
        break;
    case CMD_REPLACE_ALL:
        if (GetFilePage() != nullptr)
        {
            int count = GetFilePage()->ReplaceAll(GetEditText(EDIT_REPLACE));
            SetMessage(std::to_wstring(count) + L"곳을 바꿨습니다");
        }
        break;
    case CMD_PREVIOUS_FILE:
        OpenNextFile(-1);
        return;
    case CMD_NEXT_FILE:
        OpenNextFile(1);
        return;
    case CMD_VIEW_ALL:
        m_settings.viewMode = VIEW_ALL;
        ApplyTheme();
        return;
    case CMD_VIEW_DIFF:
        m_settings.viewMode = VIEW_DIFF_ONLY;
        ApplyTheme();
        return;
    case CMD_VIEW_CONTEXT:
        m_settings.viewMode = VIEW_DIFF_CONTEXT;
        ApplyTheme();
        return;
    case CMD_STYLE_NORMAL:
        m_settings.style = STYLE_NORMAL;
        ApplyTheme();
        return;
    case CMD_STYLE_RIBBON:
        m_settings.style = STYLE_RIBBON;
        ApplyTheme();
        return;
    case CMD_ZOOM_IN:
        SetZoom(m_settings.zoom + ZOOM_STEP);
        return;
    case CMD_ZOOM_OUT:
        SetZoom(m_settings.zoom - ZOOM_STEP);
        return;
    case CMD_ZOOM_RESET:
        SetZoom(100);
        return;
    case CMD_SHOW_SIDE:
        m_settings.showSide = !m_settings.showSide;
        break;
    case CMD_SHOW_BOTTOM:
        m_settings.showBottom = !m_settings.showBottom;
        break;
    case CMD_CODE_MAP:
        m_settings.codeMap = !m_settings.codeMap;
        break;
    case CMD_IGNORE_SPACE:
    case CMD_IGNORE_CASE:
    case CMD_IGNORE_COMMENT:
    case CMD_FIND_MOVES:
    case CMD_SKIP_BUILD:
        ToggleRule(command);
        return;
    case CMD_SETTINGS:
        if (ShowSettingsWindow(m_window, m_settings))
        {
            SaveSettings(m_settings);
        }
        return;
    case CMD_STATUS_PANEL:
        KillTimer(m_window, TIMER_TIP);
        m_showTip = false;
        SetFocus(m_window);
        m_panel.Toggle();
        break;
    case CMD_PANEL_FOLDER:
    {
        PanelContent content = GetPanelContent();
        if (value >= 0 && value < static_cast<int>(content.places.size()))
        {
            const std::wstring& path = content.places[value].path;
            if (path.compare(0, GetDataFolder().size(), GetDataFolder()) == 0)
            {
                // 아직 쓴 적이 없는 기록 폴더도 열 수 있게 한다
                CreateDirectoryW(path.c_str(), nullptr);
            }
            RevealPath(m_window, path);
        }
        return;
    }
    case CMD_PANEL_GIT:
        if (value >= 0 && value < static_cast<int>(m_settings.recentGits.size()))
        {
            std::wstring root = m_settings.recentGits[value];
            OpenGit(root);
        }
        return;
    case CMD_TOGGLE_NEW_LEFT:
        m_settings.newLeft = !m_settings.newLeft;
        SaveSettings(m_settings);
        ApplyTheme();
        return;
    case CMD_TOGGLE_AUTO_RELOAD:
        m_settings.autoReload = !m_settings.autoReload;
        SaveSettings(m_settings);
        break;
    case CMD_TOGGLE_MERGE_LOG:
        m_settings.mergeLog = !m_settings.mergeLog;
        SaveSettings(m_settings);
        ApplyTheme();
        return;
    case CMD_TOGGLE_BACKUP:
        m_settings.makeBackup = !m_settings.makeBackup;
        SaveSettings(m_settings);
        break;
    case CMD_TOGGLE_MOTION:
        m_settings.motion = static_cast<MotionLevel>((m_settings.motion + 1) % (MOTION_FULL + 1));
        SaveSettings(m_settings);
        break;
    case CMD_TOGGLE_RIBBON:
        if (m_settings.style == STYLE_RIBBON)
        {
            OnCommand(CMD_STYLE_NORMAL, 0);
        }
        else
        {
            OnCommand(CMD_STYLE_RIBBON, 0);
        }
        return;
    case CMD_REVEAL:
    {
        std::wstring left;
        std::wstring right;
        std::wstring path;
        if (GetPage() != nullptr)
        {
            path = GetPage()->GetFolder();
        }
        if (path.empty() && GetPage() != nullptr && GetPage()->GetPaths(left, right))
        {
            path = left;
            if (path.empty())
            {
                path = right;
            }
        }
        RevealPath(m_window, path);
        return;
    }
    case CMD_REVEAL_LEFT:
    case CMD_REVEAL_RIGHT:
    {
        std::wstring paths[SIDE_COUNT];
        if (GetPage() != nullptr && GetPage()->GetPaths(paths[SIDE_LEFT], paths[SIDE_RIGHT]))
        {
            RevealPath(m_window, paths[command - CMD_REVEAL_LEFT]);
        }
        return;
    }
    case CMD_CRASH_FOLDER:
        CreateDirectoryW(GetCrashFolder().c_str(), nullptr);
        ShellExecuteW(m_window, L"open", GetCrashFolder().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        return;
    case CMD_ABOUT:
        MessageBoxW(m_window, L"AdvancedMerge " APP_VERSION_TEXT L"\n코드 비교와 병합 프로그램", APP_NAME, MB_ICONINFORMATION);
        return;
    default:
        if (GetPage() != nullptr)
        {
            GetPage()->OnCommand(command, value);
        }
        if (command == CMD_LOG_CONFIRM || command == CMD_LOG_CONFIRM_ALL || command == CMD_SAVE)
        {
            // 내용은 그대로이고 기록만 바뀌었으므로 목록을 새로 채우게 한다
            m_gridRevision = -1;
        }
        if (command == CMD_SWAP || command == CMD_SAVE || command == CMD_SAVE_AS_LEFT || command == CMD_SAVE_AS_RIGHT)
        {
            UpdatePathBoxes();
        }
        break;
    }
    Refresh();
}
