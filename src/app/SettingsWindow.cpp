// 설정 창의 구현. 표준 컨트롤만 써서 단순하게 만들었다.

#include "SettingsWindow.h"

#include "ShellMenu.h"

#include <commdlg.h>
#include <windowsx.h>

#include <cwchar>

static const wchar_t CLASS_NAME[] = L"AdvancedMergeSettings";

enum ControlId
{
    ID_THEME = 100,
    ID_STYLE_NORMAL,
    ID_STYLE_RIBBON,
    ID_FONT,
    ID_SHELL,
    ID_RESET,

    // 색 단추와 입력 칸은 차이 종류마다 두 개씩 이어서 번호를 매긴다 (줄 배경, 글자 강조)
    ID_COLOR_BUTTON = 200,
    ID_COLOR_EDIT = 300
};

enum ColorPart
{
    COLOR_PART_LINE,
    COLOR_PART_WORD,
    COLOR_PART_COUNT
};

// 화면에 놓이는 색 단추의 수
static const int COLOR_BUTTON_COUNT = static_cast<int>(DIFF_COLOR_COUNT) * static_cast<int>(COLOR_PART_COUNT);

static const wchar_t* const COLOR_NAMES[DIFF_COLOR_COUNT] = { L"추가", L"삭제", L"수정", L"비중요" };

class CSettingsWindow
{
public:
    CSettingsWindow(HWND owner, Settings& settings) : m_owner(owner), m_settings(settings), m_backup(settings)
    {
    }

    bool Run();

private:
    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wp, LPARAM lp);

    int Scale(int value) const;
    HWND AddControl(const wchar_t* type, const wchar_t* text, DWORD style, int x, int y, int width, int height, int id);
    void CreateControls();
    void FillColors();
    void OnCommand(int id, int code);
    void OnDrawColor(const DRAWITEMSTRUCT& item);
    void PickColor(int index);
    void OnColorEdit(int index);
    UINT32& GetColor(int index);
    void Preview();

    HWND m_owner = nullptr;
    HWND m_window = nullptr;
    HFONT m_font = nullptr;
    Settings& m_settings;
    Settings m_backup;
    bool m_accepted = false;

    // 코드가 입력 칸을 채우는 동안에는 "사용자가 고쳤다" 는 알림을 무시한다
    bool m_filling = false;
};

// 설치된 고정폭 글꼴의 이름을 목록 상자에 넣는다
static int CALLBACK AddFontName(const LOGFONTW* font, const TEXTMETRICW*, DWORD, LPARAM param)
{
    HWND combo = reinterpret_cast<HWND>(param);
    bool isFixed = (font->lfPitchAndFamily & 3) == FIXED_PITCH;

    // @ 로 시작하는 이름은 세로쓰기용이다. 같은 글꼴이 언어마다 되풀이해 나오므로 중복도 거른다.
    if (isFixed && font->lfFaceName[0] != L'@' && ComboBox_FindStringExact(combo, -1, font->lfFaceName) == CB_ERR)
    {
        ComboBox_AddString(combo, font->lfFaceName);
    }
    return 1;
}

static void FillFonts(HWND combo, const std::wstring& current)
{
    LOGFONTW filter = {};
    HDC dc = GetDC(combo);

    filter.lfCharSet = DEFAULT_CHARSET;
    EnumFontFamiliesExW(dc, &filter, AddFontName, reinterpret_cast<LPARAM>(combo), 0);
    ReleaseDC(combo, dc);

    ComboBox_InsertString(combo, 0, L"자동");
    int index = ComboBox_FindStringExact(combo, -1, current.c_str());
    if (current.empty() || index == CB_ERR)
    {
        index = 0;
    }
    ComboBox_SetCurSel(combo, index);
}

int CSettingsWindow::Scale(int value) const
{
    return MulDiv(value, GetDpiForWindow(m_owner), 96);
}

HWND CSettingsWindow::AddControl(const wchar_t* type, const wchar_t* text, DWORD style, int x, int y, int width, int height, int id)
{
    HMENU menu = reinterpret_cast<HMENU>(static_cast<INT_PTR>(id));
    HWND control = CreateWindowExW(0, type, text, WS_CHILD | WS_VISIBLE | style, Scale(x), Scale(y), Scale(width), Scale(height), m_window, menu, nullptr, nullptr);

    SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(m_font), TRUE);
    return control;
}

void CSettingsWindow::CreateControls()
{
    LOGFONTW font = {};
    font.lfHeight = -Scale(13);
    font.lfCharSet = DEFAULT_CHARSET;
    wcscpy(font.lfFaceName, L"맑은 고딕");
    m_font = CreateFontIndirectW(&font);

    AddControl(L"STATIC", L"비교 스타일", 0, 24, 26, 90, 22, -1);
    AddControl(L"BUTTON", L"일반", BS_AUTORADIOBUTTON | WS_GROUP | WS_TABSTOP, 124, 24, 80, 24, ID_STYLE_NORMAL);
    AddControl(L"BUTTON", L"연결 띠", BS_AUTORADIOBUTTON, 210, 24, 90, 24, ID_STYLE_RIBBON);

    AddControl(L"STATIC", L"테마", 0, 24, 64, 90, 22, -1);
    HWND combo = AddControl(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP | WS_GROUP, 124, 60, 220, 320, ID_THEME);
    for (const Theme& theme : m_settings.themes)
    {
        ComboBox_AddString(combo, theme.name.c_str());
    }
    ComboBox_SetCurSel(combo, m_settings.themeIndex);

    AddControl(L"STATIC", L"글꼴", 0, 24, 100, 90, 22, -1);
    HWND fonts = AddControl(L"COMBOBOX", L"", CBS_DROPDOWNLIST | CBS_SORT | WS_VSCROLL | WS_TABSTOP, 124, 96, 220, 320, ID_FONT);
    FillFonts(fonts, m_settings.codeFont);

    AddControl(L"STATIC", L"줄 배경", 0, 124, 144, 100, 20, -1);
    AddControl(L"STATIC", L"글자 강조", 0, 264, 144, 100, 20, -1);
    for (int i = 0; i < DIFF_COLOR_COUNT; ++i)
    {
        int y = 168 + i * 36;

        AddControl(L"STATIC", COLOR_NAMES[i], 0, 24, y + 4, 90, 22, -1);
        for (int part = COLOR_PART_LINE; part < COLOR_PART_COUNT; ++part)
        {
            int index = i * COLOR_PART_COUNT + part;
            int x = 124 + part * 140;

            AddControl(L"BUTTON", COLOR_NAMES[i], BS_OWNERDRAW | WS_TABSTOP, x, y, 36, 26, ID_COLOR_BUTTON + index);
            HWND edit = AddControl(L"EDIT", L"", WS_BORDER | WS_TABSTOP | ES_UPPERCASE | ES_AUTOHSCROLL, x + 42, y + 1, 72, 24, ID_COLOR_EDIT + index);
            Edit_LimitText(edit, 6);
        }
    }

    AddControl(L"BUTTON", L"이 테마의 색을 기본값으로", BS_PUSHBUTTON | WS_TABSTOP, 124, 320, 200, 28, ID_RESET);
    AddControl(L"BUTTON", L"탐색기 우클릭 메뉴에 표시", BS_AUTOCHECKBOX | WS_TABSTOP, 24, 368, 300, 24, ID_SHELL);
    AddControl(L"BUTTON", L"확인", BS_DEFPUSHBUTTON | WS_TABSTOP, 200, 412, 86, 30, IDOK);
    AddControl(L"BUTTON", L"취소", BS_PUSHBUTTON | WS_TABSTOP, 294, 412, 86, 30, IDCANCEL);

    int styleId = ID_STYLE_NORMAL;
    if (m_settings.style == STYLE_RIBBON)
    {
        styleId = ID_STYLE_RIBBON;
    }
    CheckRadioButton(m_window, ID_STYLE_NORMAL, ID_STYLE_RIBBON, styleId);
    if (IsShellMenuRegistered())
    {
        CheckDlgButton(m_window, ID_SHELL, BST_CHECKED);
    }
    FillColors();
}

UINT32& CSettingsWindow::GetColor(int index)
{
    Theme& theme = m_settings.themes[m_settings.themeIndex];
    int kind = index / COLOR_PART_COUNT;

    if (index % COLOR_PART_COUNT == COLOR_PART_LINE)
    {
        return theme.lineColor[kind];
    }
    return theme.wordColor[kind];
}

void CSettingsWindow::FillColors()
{
    m_filling = true;
    for (int i = 0; i < COLOR_BUTTON_COUNT; ++i)
    {
        wchar_t text[16] = {};
        swprintf(text, 16, L"%06X", GetColor(i));
        SetDlgItemTextW(m_window, ID_COLOR_EDIT + i, text);
        InvalidateRect(GetDlgItem(m_window, ID_COLOR_BUTTON + i), nullptr, TRUE);
    }
    m_filling = false;
}

void CSettingsWindow::Preview()
{
    SendMessageW(m_owner, WM_SETTINGS_PREVIEW, 0, 0);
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
    if (!ChooseColorW(&dialog))
    {
        return;
    }

    color = (GetRValue(dialog.rgbResult) << 16) | (GetGValue(dialog.rgbResult) << 8) | GetBValue(dialog.rgbResult);
    FillColors();
    Preview();
}

// 여섯 자리가 모두 올바른 16진수일 때만 반영한다. 입력 중인 짧은 값은 그냥 기다린다.
void CSettingsWindow::OnColorEdit(int index)
{
    wchar_t text[16] = {};
    wchar_t* end = nullptr;

    GetDlgItemTextW(m_window, ID_COLOR_EDIT + index, text, 16);
    if (wcslen(text) != 6)
    {
        return;
    }

    unsigned long value = wcstoul(text, &end, 16);
    if (*end != L'\0')
    {
        return;
    }
    GetColor(index) = static_cast<UINT32>(value);
    InvalidateRect(GetDlgItem(m_window, ID_COLOR_BUTTON + index), nullptr, TRUE);
    Preview();
}

void CSettingsWindow::OnDrawColor(const DRAWITEMSTRUCT& item)
{
    UINT32 color = GetColor(static_cast<int>(item.CtlID) - ID_COLOR_BUTTON);
    HBRUSH brush = CreateSolidBrush(RGB((color >> 16) & 0xFF, (color >> 8) & 0xFF, color & 0xFF));
    RECT rect = item.rcItem;

    FillRect(item.hDC, &rect, brush);
    FrameRect(item.hDC, &rect, static_cast<HBRUSH>(GetStockObject(GRAY_BRUSH)));
    if (item.itemState & ODS_FOCUS)
    {
        InflateRect(&rect, -3, -3);
        DrawFocusRect(item.hDC, &rect);
    }
    DeleteObject(brush);
}

void CSettingsWindow::OnCommand(int id, int code)
{
    if (id >= ID_COLOR_BUTTON && id < ID_COLOR_BUTTON + COLOR_BUTTON_COUNT && code == BN_CLICKED)
    {
        PickColor(id - ID_COLOR_BUTTON);
        return;
    }
    if (id >= ID_COLOR_EDIT && id < ID_COLOR_EDIT + COLOR_BUTTON_COUNT && code == EN_CHANGE && !m_filling)
    {
        OnColorEdit(id - ID_COLOR_EDIT);
        return;
    }

    switch (id)
    {
    case ID_THEME:
        if (code == CBN_SELCHANGE)
        {
            m_settings.themeIndex = ComboBox_GetCurSel(GetDlgItem(m_window, ID_THEME));
            FillColors();
            Preview();
        }
        break;

    case ID_FONT:
        if (code == CBN_SELCHANGE)
        {
            HWND combo = GetDlgItem(m_window, ID_FONT);
            int index = ComboBox_GetCurSel(combo);
            wchar_t name[LF_FACESIZE] = {};

            // 맨 위의 "자동" 은 이름을 비워 저장한다
            if (index > 0 && ComboBox_GetLBTextLen(combo, index) < LF_FACESIZE)
            {
                ComboBox_GetLBText(combo, index, name);
            }
            m_settings.codeFont = name;
            Preview();
        }
        break;

    case ID_STYLE_NORMAL:
        m_settings.style = STYLE_NORMAL;
        Preview();
        break;

    case ID_STYLE_RIBBON:
        m_settings.style = STYLE_RIBBON;
        Preview();
        break;

    case ID_RESET:
        for (int i = 0; i < DIFF_COLOR_COUNT; ++i)
        {
            const Theme& standard = GetThemes()[m_settings.themeIndex];
            m_settings.themes[m_settings.themeIndex].lineColor[i] = standard.lineColor[i];
            m_settings.themes[m_settings.themeIndex].wordColor[i] = standard.wordColor[i];
        }
        FillColors();
        Preview();
        break;

    case IDOK:
        // 우클릭 메뉴는 레지스트리를 바꾸는 일이라 미리 보기에 넣지 않고 확인을 눌렀을 때만 적용한다
        if (IsDlgButtonChecked(m_window, ID_SHELL) == BST_CHECKED)
        {
            if (!RegisterShellMenu())
            {
                MessageBoxW(m_window, L"우클릭 메뉴를 등록하지 못했습니다.", L"AdvancedMerge", MB_ICONWARNING);
                return;
            }
        }
        else if (IsShellMenuRegistered())
        {
            UnregisterShellMenu();
        }
        m_accepted = true;
        DestroyWindow(m_window);
        break;

    case IDCANCEL:
        DestroyWindow(m_window);
        break;
    }
}

LRESULT CALLBACK CSettingsWindow::WindowProc(HWND window, UINT message, WPARAM wp, LPARAM lp)
{
    CSettingsWindow* self = reinterpret_cast<CSettingsWindow*>(GetWindowLongPtrW(window, GWLP_USERDATA));

    if (message == WM_NCCREATE)
    {
        self = static_cast<CSettingsWindow*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
        self->m_window = window;
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    if (self == nullptr)
    {
        return DefWindowProcW(window, message, wp, lp);
    }

    switch (message)
    {
    case WM_CREATE:
        self->CreateControls();
        return 0;

    case WM_COMMAND:
        self->OnCommand(LOWORD(wp), HIWORD(wp));
        return 0;

    case WM_DRAWITEM:
        self->OnDrawColor(*reinterpret_cast<DRAWITEMSTRUCT*>(lp));
        return TRUE;

    case WM_CTLCOLORSTATIC:
        SetBkMode(reinterpret_cast<HDC>(wp), TRANSPARENT);
        return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_WINDOW));

    case WM_CLOSE:
        DestroyWindow(window);
        return 0;

    case WM_DESTROY:
        // 주 창을 먼저 살려 두지 않으면 다른 프로그램이 앞으로 튀어나온다
        EnableWindow(self->m_owner, TRUE);
        DeleteObject(self->m_font);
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
    wc.hbrBackground = GetSysColorBrush(COLOR_WINDOW);
    wc.lpszClassName = CLASS_NAME;
    RegisterClassW(&wc);

    DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
    RECT size = { 0, 0, Scale(404), Scale(462) };
    RECT owner = {};
    AdjustWindowRectEx(&size, style, FALSE, 0);
    GetWindowRect(m_owner, &owner);

    // 바뀌는 색을 보면서 고를 수 있도록 가운데가 아니라 오른쪽 위에 띄운다
    int width = size.right - size.left;
    int x = owner.right - width - Scale(24);
    int y = owner.top + Scale(100);

    EnableWindow(m_owner, FALSE);
    CreateWindowExW(0, CLASS_NAME, L"설정", style | WS_VISIBLE, x, y, width, size.bottom - size.top, m_owner, nullptr, wc.hInstance, this);

    MSG message = {};
    while (m_window != nullptr && GetMessageW(&message, nullptr, 0, 0) > 0)
    {
        if (!IsDialogMessageW(m_window, &message))
        {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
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
        Preview();
    }
    return m_accepted;
}

bool ShowSettingsWindow(HWND owner, Settings& settings)
{
    CSettingsWindow window(owner, settings);
    return window.Run();
}
