// 펼침 메뉴의 구현

#include "MenuWindow.h"

#include "CommandIcon.h"

#include "../view/Ui.h"

#include <dwmapi.h>
#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <cwctype>

static const wchar_t CLASS_NAME[] = L"AdvancedMergeMenu";
static const float ROW_HEIGHT = 25.0f;
static const float LINE_HEIGHT = 9.0f;
static const float GUTTER = 28.0f;
static const float EDGE = 5.0f;

class CMenuWindow
{
public:
    CMenuWindow(HWND owner, const Settings& settings, const MenuPlace& place) : m_owner(owner), m_settings(settings), m_place(place), m_ui(m_canvas, settings)
    {
    }

    int Run(HMENU menu, int* rival);

private:
    struct Item
    {
        std::wstring text;
        std::wstring key;
        int id = 0;
        bool isLine = false;
        bool isEnabled = true;
        bool isChecked = false;
        float top = 0.0f;
        float bottom = 0.0f;
    };

    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wp, LPARAM lp);
    bool Create();
    void ReadItems(HMENU menu);
    void Draw();
    void DrawBack(const D2D1_RECT_F& rect);
    UINT32 DrawSelection(const D2D1_RECT_F& rect);
    void Move(int direction);
    void SetSelected(int index);
    int FindItem(POINT screen);
    void OnMouse(UINT message);
    void OnKey(WPARAM key);
    void Close(int result);
    float GetScrollLimit() const;

    HWND m_owner = nullptr;
    HWND m_window = nullptr;
    const Settings& m_settings;
    const MenuPlace& m_place;
    CCanvas m_canvas;
    CUi m_ui;
    std::vector<Item> m_items;
    float m_height = 0.0f;
    float m_scroll = 0.0f;
    int m_selected = -1;
    int m_rival = -1;
    int m_result = 0;
    bool m_isOpen = true;

    // 메뉴를 연 단추에서 손을 떼는 것을 항목을 고른 것으로 잘못 알지 않게 한다
    bool m_isArmed = false;
    POINT m_start = {};
};

void CMenuWindow::ReadItems(HMENU menu)
{
    float y = EDGE;
    int count = GetMenuItemCount(menu);

    for (int i = 0; i < count; ++i)
    {
        wchar_t text[512] = {};
        MENUITEMINFOW info = {};
        Item item;

        info.cbSize = sizeof(info);
        info.fMask = MIIM_FTYPE | MIIM_STATE | MIIM_ID | MIIM_STRING;
        info.dwTypeData = text;
        info.cch = ARRAYSIZE(text);
        if (!GetMenuItemInfoW(menu, i, TRUE, &info))
        {
            continue;
        }
        item.id = static_cast<int>(info.wID);
        item.isLine = (info.fType & MFT_SEPARATOR) != 0;
        item.isEnabled = !item.isLine && (info.fState & MFS_GRAYED) == 0;
        item.isChecked = (info.fState & MFS_CHECKED) != 0;
        item.text = text;

        // 탭 글자 뒤에는 단축키가 적혀 있다
        size_t tab = item.text.find(L'\t');
        if (tab != std::wstring::npos)
        {
            item.key = item.text.substr(tab + 1);
            item.text.resize(tab);
        }
        item.top = y;
        y += ROW_HEIGHT;
        if (item.isLine)
        {
            y += LINE_HEIGHT - ROW_HEIGHT;
        }
        item.bottom = y;
        m_items.push_back(item);
    }
    m_height = y + EDGE;
}

bool CMenuWindow::Create()
{
    static const DWORD DWM_CORNER = 33;
    static const DWORD CORNER_SQUARE = 1;
    static const DWORD CORNER_ROUND = 2;
    static const DWORD CORNER_SMALL = 3;
    HINSTANCE instance = GetModuleHandleW(nullptr);
    const Theme& theme = m_settings.GetTheme();
    WNDCLASSW wc = {};

    wc.style = CS_DROPSHADOW;
    wc.lpfnWndProc = WindowProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = CLASS_NAME;
    RegisterClassW(&wc);
    m_window = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, CLASS_NAME, L"", WS_POPUP, m_place.point.x, m_place.point.y, 10, 10, m_owner, nullptr, instance, this);
    if (m_window == nullptr || !m_canvas.Create(m_window))
    {
        return false;
    }

    float scale = m_canvas.GetScale();
    float widest = 90.0f;
    float keys = 0.0f;
    for (const Item& item : m_items)
    {
        widest = std::max(widest, m_canvas.MeasureText(item.text, FONT_UI, 12.5f));
        if (!item.key.empty())
        {
            keys = std::max(keys, m_canvas.MeasureText(item.key, FONT_UI, 12.0f) + 26.0f);
        }
    }

    // 화면 밖으로 나가지 않게 한다. 아래가 모자라면 단추 위로 올린다.
    MONITORINFO monitor = {};
    monitor.cbSize = sizeof(monitor);
    GetMonitorInfoW(MonitorFromPoint(m_place.point, MONITOR_DEFAULTTONEAREST), &monitor);
    const RECT& work = monitor.rcWork;
    int width = std::max(m_place.width, static_cast<int>((GUTTER + widest + keys + 24.0f + EDGE) * scale));
    int height = std::min(static_cast<int>(std::ceil(m_height * scale)), static_cast<int>(work.bottom - work.top));
    int x = std::clamp(static_cast<int>(m_place.point.x), static_cast<int>(work.left), std::max(static_cast<int>(work.left), static_cast<int>(work.right) - width));
    int y = m_place.point.y;
    if (y + height > work.bottom && m_place.above != 0 && m_place.above - height >= work.top)
    {
        y = m_place.above - height;
    }
    y = std::max(static_cast<int>(work.top), std::min(y, static_cast<int>(work.bottom) - height));

    DWORD corner = CORNER_SQUARE;
    if (theme.corner >= 7.0f)
    {
        corner = CORNER_ROUND;
    }
    else if (theme.corner > 0.0f)
    {
        corner = CORNER_SMALL;
    }
    if (FAILED(DwmSetWindowAttribute(m_window, DWM_CORNER, &corner, sizeof(corner))) && corner == CORNER_ROUND)
    {
        // 둥근 창을 모르는 Windows 10 에서는 창의 모양을 직접 오려 낸다
        int round = static_cast<int>(12.0f * scale);
        SetWindowRgn(m_window, CreateRoundRectRgn(0, 0, width + 1, height + 1, round, round), FALSE);
    }
    SetWindowPos(m_window, HWND_TOPMOST, x, y, width, height, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    m_canvas.Resize();
    return true;
}

float CMenuWindow::GetScrollLimit() const
{
    return std::max(0.0f, m_height - m_canvas.GetSize().height);
}

void CMenuWindow::Close(int result)
{
    m_result = result;
    m_isOpen = false;
}

void CMenuWindow::SetSelected(int index)
{
    if (index == m_selected)
    {
        return;
    }
    m_selected = index;
    if (index >= 0)
    {
        // 화면보다 긴 메뉴에서 키보드로 옮길 때 고른 줄을 따라간다
        m_scroll = std::min(m_scroll, m_items[index].top - EDGE);
        m_scroll = std::max(m_scroll, m_items[index].bottom + EDGE - m_canvas.GetSize().height);
        m_scroll = std::clamp(m_scroll, 0.0f, GetScrollLimit());
    }
    InvalidateRect(m_window, nullptr, FALSE);
}

void CMenuWindow::Move(int direction)
{
    int count = static_cast<int>(m_items.size());
    int index = m_selected;

    if (index < 0 && direction < 0)
    {
        index = count;
    }
    for (int i = 0; i < count; ++i)
    {
        index = (index + direction + count) % count;
        if (m_items[index].isEnabled)
        {
            SetSelected(index);
            return;
        }
    }
}

int CMenuWindow::FindItem(POINT screen)
{
    RECT window = {};

    GetWindowRect(m_window, &window);
    if (!PtInRect(&window, screen))
    {
        return -1;
    }
    ScreenToClient(m_window, &screen);
    float y = m_canvas.FromPixel(screen.x, screen.y).y + m_scroll;
    for (size_t i = 0; i < m_items.size(); ++i)
    {
        if (y >= m_items[i].top && y < m_items[i].bottom)
        {
            return static_cast<int>(i);
        }
    }
    return -1;
}

void CMenuWindow::OnMouse(UINT message)
{
    POINT point = {};
    RECT window = {};

    GetCursorPos(&point);
    GetWindowRect(m_window, &window);
    int index = FindItem(point);
    if (std::abs(point.x - m_start.x) + std::abs(point.y - m_start.y) > 4)
    {
        m_isArmed = true;
    }
    if (message == WM_MOUSEMOVE)
    {
        for (size_t i = 0; i < m_place.rivals.size(); ++i)
        {
            if (static_cast<int>(i) != m_place.current && PtInRect(&m_place.rivals[i], point) && !PtInRect(&window, point))
            {
                m_rival = static_cast<int>(i);
                Close(0);
                return;
            }
        }
        if (index >= 0 && !m_items[index].isEnabled)
        {
            index = -1;
        }
        SetSelected(index);
        return;
    }
    if (message == WM_LBUTTONDOWN || message == WM_RBUTTONDOWN)
    {
        m_isArmed = true;
        if (!PtInRect(&window, point))
        {
            Close(0);
        }
        return;
    }
    if ((message == WM_LBUTTONUP || message == WM_RBUTTONUP) && m_isArmed && index >= 0 && m_items[index].isEnabled)
    {
        Close(m_items[index].id);
    }
}

void CMenuWindow::OnKey(WPARAM key)
{
    switch (key)
    {
    case VK_ESCAPE:
    case VK_MENU:
    case VK_F10:
        Close(0);
        return;
    case VK_UP:
        Move(-1);
        return;
    case VK_DOWN:
        Move(1);
        return;
    case VK_HOME:
        m_selected = -1;
        Move(1);
        return;
    case VK_END:
        m_selected = -1;
        Move(-1);
        return;
    case VK_RETURN:
    case VK_SPACE:
        if (m_selected >= 0)
        {
            Close(m_items[m_selected].id);
        }
        return;
    case VK_LEFT:
    case VK_RIGHT:
        if (!m_place.rivals.empty())
        {
            int count = static_cast<int>(m_place.rivals.size());
            int step = 1;
            if (key == VK_LEFT)
            {
                step = count - 1;
            }
            m_rival = (m_place.current + step) % count;
            Close(0);
        }
        return;
    }
}

void CMenuWindow::DrawBack(const D2D1_RECT_F& rect)
{
    const Theme& theme = m_settings.GetTheme();
    UINT32 back = theme.panel;

    switch (theme.captionStyle)
    {
    case CAPTION_CLASSIC:
        m_canvas.FillRect(rect, theme.panel);
        m_ui.DrawBevel(rect, true);
        return;
    case CAPTION_LUNA:
        m_canvas.FillRect(rect, 0xFFFFFF);
        break;
    case CAPTION_AERO:
        // 왼쪽 그림 자리와 글자 자리를 가는 줄로 나눈다
        m_canvas.FillRect(rect, 0xF1F1F1);
        m_canvas.FillRect(D2D1::RectF(rect.left + GUTTER, rect.top + 3.0f, rect.left + GUTTER + 1.0f, rect.bottom - 3.0f), 0xE2E3E3);
        m_canvas.FillRect(D2D1::RectF(rect.left + GUTTER + 1.0f, rect.top + 3.0f, rect.left + GUTTER + 2.0f, rect.bottom - 3.0f), 0xFFFFFF);
        break;
    case CAPTION_AQUA:
        m_canvas.FillRect(rect, 0xF6F6F6);
        for (float y = rect.top + 1.0f; y < rect.bottom; y += 4.0f)
        {
            m_canvas.FillRect(D2D1::RectF(rect.left, y, rect.right, y + 2.0f), 0xFDFDFD);
        }
        break;
    default:
        if (theme.dark)
        {
            back = MixColor(theme.panel, 0xFFFFFF, 0.04f);
        }
        m_canvas.FillRect(rect, back);
        break;
    }
    m_canvas.FrameRound(D2D1::RectF(rect.left + 0.5f, rect.top + 0.5f, rect.right - 0.5f, rect.bottom - 0.5f), 0.0f, theme.border, 1.0f);
}

// 고른 줄의 바탕을 그리고 그 위에 쓸 글자색을 돌려준다
UINT32 CMenuWindow::DrawSelection(const D2D1_RECT_F& rect)
{
    const Theme& theme = m_settings.GetTheme();
    D2D1_RECT_F row = D2D1::RectF(rect.left + 4.0f, rect.top, rect.right - 4.0f, rect.bottom);

    switch (theme.captionStyle)
    {
    case CAPTION_CLASSIC:
    case CAPTION_LUNA:
        m_canvas.FillRect(D2D1::RectF(rect.left + 3.0f, rect.top, rect.right - 3.0f, rect.bottom), theme.accent);
        return theme.accentText;
    case CAPTION_AERO:
        m_canvas.FillShade(row, 3.0f, 0xF2F8FE, 0xD5E8FC);
        m_canvas.FrameRound(D2D1::RectF(row.left + 0.5f, row.top + 0.5f, row.right - 0.5f, row.bottom - 0.5f), 3.0f, 0xAECFF7, 1.0f);
        return theme.text;
    case CAPTION_AQUA:
        m_canvas.FillShade(D2D1::RectF(rect.left, rect.top, rect.right, rect.bottom), 0.0f, 0x5C93F0, 0x2563DC);
        return 0xFFFFFF;
    case CAPTION_MAC:
        m_canvas.FillRound(row, 5.0f, theme.accent);
        return theme.accentText;
    default:
        m_canvas.FillRound(row, std::min(theme.corner, 5.0f), theme.hoverBack);
        if (theme.hoverBack == theme.panel || theme.outline)
        {
            m_canvas.FrameRound(row, std::min(theme.corner, 5.0f), theme.accent, 1.0f);
        }
        return theme.text;
    }
}

void CMenuWindow::Draw()
{
    const Theme& theme = m_settings.GetTheme();

    if (!m_canvas.Begin())
    {
        return;
    }

    D2D1_SIZE_F size = m_canvas.GetSize();
    m_ui.Begin();
    DrawBack(D2D1::RectF(0.0f, 0.0f, size.width, size.height));
    m_canvas.PushClip(D2D1::RectF(0.0f, 1.0f, size.width, size.height - 1.0f));
    for (size_t i = 0; i < m_items.size(); ++i)
    {
        const Item& item = m_items[i];
        D2D1_RECT_F row = D2D1::RectF(0.0f, item.top - m_scroll, size.width, item.bottom - m_scroll);
        UINT32 color = theme.text;
        UINT32 keyColor = theme.muted;

        if (row.bottom < 0.0f || row.top > size.height)
        {
            continue;
        }
        if (item.isLine)
        {
            float y = std::floor((row.top + row.bottom) / 2.0f);
            float left = 10.0f;
            if (theme.captionStyle == CAPTION_AERO)
            {
                left = GUTTER + 2.0f;
            }
            m_canvas.FillRect(D2D1::RectF(left, y, size.width - 10.0f, y + 1.0f), theme.border);
            if (theme.bevel)
            {
                m_canvas.FillRect(D2D1::RectF(left, y + 1.0f, size.width - 10.0f, y + 2.0f), 0xFFFFFF);
            }
            continue;
        }
        if (static_cast<int>(i) == m_selected)
        {
            color = DrawSelection(row);
            if (color != theme.text)
            {
                keyColor = color;
            }
        }
        if (!item.isEnabled)
        {
            color = MixColor(theme.panel, theme.muted, 0.55f);
            keyColor = color;
        }
        if (item.isChecked)
        {
            UINT32 mark = theme.accent;
            if (static_cast<int>(i) == m_selected && color != theme.text)
            {
                mark = color;
            }
            m_ui.Icon(ICON_CHECK, 8.0f, std::floor((row.top + row.bottom) / 2.0f - 8.0f), mark, 1.7f);
        }
        else if (GetCommandIcon(item.id) != ICON_NONE)
        {
            float iconY = std::floor((row.top + row.bottom) / 2.0f - 8.0f);
            if (static_cast<int>(i) == m_selected && color != theme.text && theme.iconStyle == ICON_STYLE_MAC)
            {
                m_ui.Icon(GetCommandIcon(item.id), 8.0f, iconY, color);
            }
            else
            {
                m_ui.ColorIcon(GetCommandIcon(item.id), 8.0f, iconY, item.isEnabled);
            }
        }
        m_canvas.DrawText(item.text, D2D1::RectF(GUTTER + 2.0f, row.top, size.width - 10.0f, row.bottom), FONT_UI, 12.5f, TEXT_LEFT, color);
        m_canvas.DrawText(item.key, D2D1::RectF(GUTTER, row.top, size.width - 16.0f, row.bottom), FONT_UI, 12.0f, TEXT_RIGHT, keyColor);
    }
    m_canvas.PopClip();
    if (!m_canvas.End())
    {
        InvalidateRect(m_window, nullptr, FALSE);
    }
}

LRESULT CALLBACK CMenuWindow::WindowProc(HWND window, UINT message, WPARAM wp, LPARAM lp)
{
    CMenuWindow* self = reinterpret_cast<CMenuWindow*>(GetWindowLongPtrW(window, GWLP_USERDATA));

    if (message == WM_NCCREATE)
    {
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams));
    }
    if (self == nullptr)
    {
        return DefWindowProcW(window, message, wp, lp);
    }
    switch (message)
    {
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
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_MOUSEMOVE:
    case WM_LBUTTONDOWN:
    case WM_LBUTTONUP:
    case WM_RBUTTONDOWN:
    case WM_RBUTTONUP:
        self->OnMouse(message);
        return 0;
    case WM_MOUSEWHEEL:
        self->m_scroll = std::clamp(self->m_scroll - GET_WHEEL_DELTA_WPARAM(wp) / static_cast<float>(WHEEL_DELTA) * ROW_HEIGHT * 3.0f, 0.0f, self->GetScrollLimit());
        InvalidateRect(window, nullptr, FALSE);
        return 0;
    case WM_CAPTURECHANGED:
        if (reinterpret_cast<HWND>(lp) != window)
        {
            self->Close(self->m_result);
        }
        return 0;
    case WM_CLOSE:
        self->Close(0);
        return 0;
    }
    return DefWindowProcW(window, message, wp, lp);
}

int CMenuWindow::Run(HMENU menu, int* rival)
{
    MSG message = {};

    ReadItems(menu);
    if (m_items.empty() || !Create())
    {
        if (m_window != nullptr)
        {
            DestroyWindow(m_window);
        }
        return 0;
    }
    GetCursorPos(&m_start);
    SetCapture(m_window);

    // 마우스는 붙잡아 두었으므로 이 창으로 온다. 키보드는 원래 창에 머물러 있어 여기서 가로챈다.
    HWND front = GetForegroundWindow();
    while (m_isOpen)
    {
        BOOL got = GetMessageW(&message, nullptr, 0, 0);
        if (got <= 0)
        {
            PostQuitMessage(static_cast<int>(message.wParam));
            break;
        }
        if (message.message == WM_KEYDOWN || message.message == WM_SYSKEYDOWN)
        {
            OnKey(message.wParam);
            continue;
        }
        if (message.message == WM_KEYUP || message.message == WM_CHAR || message.message == WM_SYSCHAR || message.message == WM_SYSKEYUP)
        {
            continue;
        }
        if (message.message == WM_MOUSEWHEEL)
        {
            message.hwnd = m_window;
        }
        DispatchMessageW(&message);

        // 다른 프로그램으로 넘어가면 닫는다
        if (GetForegroundWindow() != front || !IsWindow(m_owner))
        {
            Close(0);
        }
    }
    if (GetCapture() == m_window)
    {
        ReleaseCapture();
    }
    DestroyWindow(m_window);
    if (rival != nullptr)
    {
        *rival = m_rival;
    }
    return m_result;
}

int ShowThemeMenu(HWND owner, const Settings& settings, HMENU menu, const MenuPlace& place, int* rival)
{
    CMenuWindow window(owner, settings, place);

    return window.Run(menu, rival);
}
