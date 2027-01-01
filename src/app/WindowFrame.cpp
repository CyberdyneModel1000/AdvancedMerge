// CWindowFrame 의 구현

#include "WindowFrame.h"

#include <dwmapi.h>
#include <windowsx.h>

#include <algorithm>
#include <cmath>

static const float TITLE_HEIGHT = 32.0f;
static const float FLAT_BUTTON = 46.0f;
static const float RESIZE_GRIP = 6.0f;
static const float ICON_SPACE = 28.0f;

// dwmapi.h 가 오래된 개발 도구에는 없는 값들
static const DWORD DWM_DARK_MODE = 20;
static const DWORD DWM_CORNER = 33;
static const DWORD DWM_BORDER_COLOR = 34;
static const DWORD DWM_CAPTION_COLOR = 35;
static const DWORD DWM_TEXT_COLOR = 36;
static const DWORD CORNER_DEFAULT = 0;
static const DWORD CORNER_SQUARE = 1;
static const DWORD CORNER_SMALL = 3;
static const COLORREF BORDER_NONE = 0xFFFFFFFE;
static const COLORREF COLOR_SYSTEM = 0xFFFFFFFF;

// 이름이 공개되지 않은 메시지. 그냥 두면 옛 방식의 제목 줄이 덧그려지는 경우가 있다.
static const UINT WM_NC_DRAW_CAPTION = 0x00AE;
static const UINT WM_NC_DRAW_FRAME = 0x00AF;

static UINT32 Mix(UINT32 from, UINT32 to, float ratio)
{
    UINT32 result = 0;

    for (int shift = 0; shift <= 16; shift += 8)
    {
        float a = static_cast<float>((from >> shift) & 0xFF);
        float b = static_cast<float>((to >> shift) & 0xFF);
        result |= static_cast<UINT32>(a + (b - a) * ratio + 0.5f) << shift;
    }
    return result;
}

static COLORREF ToRef(UINT32 color)
{
    return RGB((color >> 16) & 0xFF, (color >> 8) & 0xFF, color & 0xFF);
}

CWindowFrame::CWindowFrame(CCanvas& canvas, CUi& ui, const Settings& settings, bool isDialog) : m_canvas(canvas), m_ui(ui), m_settings(settings), m_isDialog(isDialog)
{
}

void CWindowFrame::Attach(HWND window)
{
    m_window = window;
}

bool CWindowFrame::IsCustom() const
{
    return m_settings.themeFrame;
}

CaptionStyle CWindowFrame::GetStyle() const
{
    return m_settings.GetTheme().captionStyle;
}

void CWindowFrame::SetClientArea(const D2D1_RECT_F& rect)
{
    m_clientArea = rect;
}

bool CWindowFrame::GetFreeArea(D2D1_RECT_F& rect) const
{
    D2D1_RECT_F button = {};
    Metrics metrics = GetMetrics();
    bool isLeft = GetStyle() == CAPTION_MAC || GetStyle() == CAPTION_AQUA;

    if (!IsCustom())
    {
        return false;
    }
    rect = GetWhole();
    rect.top += metrics.edge;
    rect.bottom = 0.0f;
    rect.right -= metrics.side + 10.0f;
    if (!isLeft && GetButtonRect(BUTTON_MINIMIZE, button))
    {
        rect.right = button.left - 10.0f;
    }
    return true;
}

// 선과 면이 흐려지지 않도록 픽셀에 딱 맞는 길이로 다듬는다
float CWindowFrame::Snap(float value) const
{
    float scale = m_canvas.GetScale();

    return std::round(value * scale) / scale;
}

CWindowFrame::Metrics CWindowFrame::GetMetrics() const
{
    Metrics metrics;

    if (!IsCustom())
    {
        return metrics;
    }
    switch (GetStyle())
    {
    case CAPTION_CLASSIC:
        metrics.side = 4.0f;
        metrics.edge = 4.0f;
        metrics.title = 27.0f;
        break;
    case CAPTION_LUNA:
        metrics.side = 4.0f;
        metrics.edge = 0.0f;
        metrics.title = TITLE_HEIGHT;
        break;
    case CAPTION_AERO:
        metrics.side = 8.0f;
        metrics.edge = 0.0f;
        metrics.title = TITLE_HEIGHT;
        break;
    default:
        metrics.title = TITLE_HEIGHT;
        break;
    }
    if (metrics.side == 0.0f && !m_hasSystemEdge)
    {
        metrics.side = 1.0f;
        metrics.edge = 1.0f;
    }

    // 최대화하면 테두리가 화면 끝에 붙으므로 그리지 않는다
    if (m_isZoomed)
    {
        metrics.side = 0.0f;
        metrics.edge = 0.0f;
    }
    metrics.side = Snap(metrics.side);
    metrics.edge = Snap(metrics.edge);
    metrics.title = Snap(metrics.title);
    return metrics;
}

// 창 둘레의 그림자, 둥근 모서리, 테두리 색은 여전히 Windows 가 맡는다
void CWindowFrame::SetSystemColors()
{
    const Theme& theme = m_settings.GetTheme();
    BOOL dark = FALSE;
    DWORD corner = CORNER_DEFAULT;
    COLORREF border = COLOR_SYSTEM;
    COLORREF caption = ToRef(theme.caption);
    COLORREF text = ToRef(theme.captionText);

    if (theme.dark)
    {
        dark = TRUE;
    }
    if (IsCustom())
    {
        border = ToRef(theme.border);
        if (GetStyle() == CAPTION_CLASSIC)
        {
            corner = CORNER_SQUARE;
            border = BORDER_NONE;
        }
        if (GetStyle() == CAPTION_LUNA || GetStyle() == CAPTION_AERO)
        {
            corner = CORNER_SMALL;
            border = BORDER_NONE;
        }
    }

    // 어두운 제목 줄을 뺀 나머지는 Windows 11 부터 있다. 그 전 버전에서는 실패할 뿐 문제가 없다.
    DwmSetWindowAttribute(m_window, DWM_DARK_MODE, &dark, sizeof(dark));
    DwmSetWindowAttribute(m_window, DWM_CORNER, &corner, sizeof(corner));
    DwmSetWindowAttribute(m_window, DWM_CAPTION_COLOR, &caption, sizeof(caption));
    DwmSetWindowAttribute(m_window, DWM_TEXT_COLOR, &text, sizeof(text));
    m_hasSystemEdge = SUCCEEDED(DwmSetWindowAttribute(m_window, DWM_BORDER_COLOR, &border, sizeof(border)));

    // 제목 줄을 없애면 그림자도 사라진다. 한 줄이라도 창 틀로 남겨 두면 그림자가 유지된다.
    MARGINS margins = {};
    if (IsCustom())
    {
        margins.cyTopHeight = 1;
    }
    DwmExtendFrameIntoClientArea(m_window, &margins);
}

bool CWindowFrame::Update()
{
    D2D1_RECT_F before = m_canvas.GetFrame();

    m_isZoomed = IsZoomed(m_window) != FALSE;
    SetSystemColors();

    Metrics metrics = GetMetrics();
    m_canvas.SetFrame(metrics.side, metrics.edge + metrics.title, metrics.side, metrics.side);
    if (m_wasCustom != IsCustom())
    {
        // 제목 줄이 생기거나 없어지면 Windows 에 안쪽 자리를 다시 계산하게 한다
        m_wasCustom = IsCustom();
        SetWindowPos(m_window, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    }

    D2D1_RECT_F after = m_canvas.GetFrame();
    return before.left != after.left || before.top != after.top;
}

D2D1_RECT_F CWindowFrame::GetWhole() const
{
    D2D1_RECT_F frame = m_canvas.GetFrame();
    D2D1_SIZE_F size = m_canvas.GetSize();

    return D2D1::RectF(-frame.left, -frame.top, size.width + frame.right, size.height + frame.bottom);
}

bool CWindowFrame::GetButtonRect(Button button, D2D1_RECT_F& rect) const
{
    Metrics metrics = GetMetrics();
    D2D1_RECT_F whole = GetWhole();
    float right = whole.right - metrics.side;
    float top = whole.top + metrics.edge;
    float order = static_cast<float>(BUTTON_CLOSE - button);
    float width = 0.0f;
    float height = 0.0f;
    float left = 0.0f;

    if (button == BUTTON_NONE || (m_isDialog && button != BUTTON_CLOSE))
    {
        return false;
    }
    switch (GetStyle())
    {
    case CAPTION_CLASSIC:
        width = 19.0f;
        height = 17.0f;
        top += (metrics.title - 1.0f - height) / 2.0f;
        left = right - 3.0f - width - order * width;

        // 닫기 단추만 살짝 떨어져 있다
        if (button != BUTTON_CLOSE)
        {
            left -= 2.0f;
        }
        break;
    case CAPTION_LUNA:
        width = 22.0f;
        height = 22.0f;
        top += (metrics.title - height) / 2.0f + 0.5f;
        left = right - 3.0f - width - order * (width + 2.0f);
        break;
    case CAPTION_AERO:
        height = 20.0f;
        width = 28.0f;
        left = right - 48.0f - order * width;
        if (button == BUTTON_CLOSE)
        {
            width = 48.0f;
        }
        break;
    case CAPTION_MAC:
    case CAPTION_AQUA:
        // 닫기, 최소화, 최대화 순서로 왼쪽에 놓인다
        width = 20.0f;
        height = 20.0f;
        top += (metrics.title - height) / 2.0f;
        left = whole.left + metrics.side + 9.0f;
        if (button == BUTTON_MINIMIZE)
        {
            left += width;
        }
        if (button == BUTTON_MAXIMIZE)
        {
            left += width * 2.0f;
        }
        break;
    default:
        width = FLAT_BUTTON;
        height = metrics.title;
        left = right - width - order * width;
        break;
    }
    rect = D2D1::RectF(Snap(left), Snap(top), Snap(left + width), Snap(top + height));
    return true;
}

LRESULT CWindowFrame::HitTest(POINT point) const
{
    RECT window = {};
    Metrics metrics = GetMetrics();
    float scale = m_canvas.GetScale();
    int grip = static_cast<int>(std::max(RESIZE_GRIP, metrics.side) * scale);

    GetWindowRect(m_window, &window);
    if (!m_isZoomed && !m_isDialog)
    {
        bool left = point.x < window.left + grip;
        bool right = point.x >= window.right - grip;
        bool top = point.y < window.top + grip * 2 / 3;
        bool bottom = point.y >= window.bottom - grip;

        if (top && left)
        {
            return HTTOPLEFT;
        }
        if (top && right)
        {
            return HTTOPRIGHT;
        }
        if (bottom && left)
        {
            return HTBOTTOMLEFT;
        }
        if (bottom && right)
        {
            return HTBOTTOMRIGHT;
        }
        if (left)
        {
            return HTLEFT;
        }
        if (right)
        {
            return HTRIGHT;
        }
        if (top)
        {
            return HTTOP;
        }
        if (bottom)
        {
            return HTBOTTOM;
        }
    }

    ScreenToClient(m_window, &point);
    D2D1_POINT_2F place = m_canvas.FromPixel(point.x, point.y);
    static const struct
    {
        Button button;
        LRESULT hit;
    } buttons[] =
    {
        { BUTTON_MINIMIZE, HTMINBUTTON },
        { BUTTON_MAXIMIZE, HTMAXBUTTON },
        { BUTTON_CLOSE, HTCLOSE }
    };
    for (const auto& item : buttons)
    {
        D2D1_RECT_F rect = {};
        if (GetButtonRect(item.button, rect) && place.x >= rect.left && place.x < rect.right && place.y >= rect.top && place.y < rect.bottom)
        {
            return item.hit;
        }
    }

    if (place.x >= m_clientArea.left && place.x < m_clientArea.right && place.y >= m_clientArea.top && place.y < m_clientArea.bottom)
    {
        return HTCLIENT;
    }
    if (place.y < 0.0f)
    {
        bool isMac = GetStyle() == CAPTION_MAC || GetStyle() == CAPTION_AQUA;
        if (!isMac && !m_isDialog && place.x < ICON_SPACE)
        {
            return HTSYSMENU;
        }
        return HTCAPTION;
    }
    return HTCLIENT;
}

void CWindowFrame::Redraw()
{
    InvalidateRect(m_window, nullptr, FALSE);
}

void CWindowFrame::SetHot(Button button)
{
    if (m_hot != button)
    {
        m_hot = button;
        Redraw();
    }
}

void CWindowFrame::Press(Button button)
{
    WPARAM command = SC_CLOSE;

    if (button == BUTTON_MINIMIZE)
    {
        command = SC_MINIMIZE;
    }
    if (button == BUTTON_MAXIMIZE)
    {
        command = SC_MAXIMIZE;
        if (m_isZoomed)
        {
            command = SC_RESTORE;
        }
    }
    PostMessageW(m_window, WM_SYSCOMMAND, command, 0);
}

bool CWindowFrame::OnMessage(UINT message, WPARAM wp, LPARAM lp, LRESULT& result)
{
    Button button = BUTTON_NONE;

    result = 0;
    if (!IsCustom())
    {
        return false;
    }
    if (wp == HTMINBUTTON)
    {
        button = BUTTON_MINIMIZE;
    }
    if (wp == HTMAXBUTTON)
    {
        button = BUTTON_MAXIMIZE;
    }
    if (wp == HTCLOSE)
    {
        button = BUTTON_CLOSE;
    }

    switch (message)
    {
    case WM_NCCALCSIZE:
    {
        // 창 전체를 우리가 그리는 자리로 쓴다
        if (wp == FALSE || !IsZoomed(m_window))
        {
            return true;
        }

        // 최대화한 창은 테두리만큼 화면 밖으로 나가 있다. 나간 만큼 안으로 들인다.
        RECT& rect = reinterpret_cast<NCCALCSIZE_PARAMS*>(lp)->rgrc[0];
        UINT dpi = GetDpiForWindow(m_window);
        int border = GetSystemMetricsForDpi(SM_CXSIZEFRAME, dpi) + GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi);
        MONITORINFO monitor = {};
        monitor.cbSize = sizeof(monitor);
        InflateRect(&rect, -border, -border);

        // 작업 표시줄을 자동으로 숨기는 화면을 꽉 채우면 작업 표시줄이 다시 나오지 못한다
        if (GetMonitorInfoW(MonitorFromWindow(m_window, MONITOR_DEFAULTTONEAREST), &monitor) && rect.bottom >= monitor.rcMonitor.bottom)
        {
            rect.bottom = monitor.rcMonitor.bottom - 2;
        }
        return true;
    }
    case WM_NCPAINT:
    case WM_NC_DRAW_CAPTION:
    case WM_NC_DRAW_FRAME:
        return true;
    case WM_NCACTIVATE:
        m_isActive = wp != FALSE;
        Redraw();

        // -1 을 넘기면 상태만 바꾸고 제목 줄은 그리지 않는다
        result = DefWindowProcW(m_window, message, wp, -1);
        return true;
    case WM_NCHITTEST:
    {
        POINT point = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        result = HitTest(point);
        return true;
    }
    case WM_NCMOUSEMOVE:
    {
        TRACKMOUSEEVENT track = { sizeof(track), TME_LEAVE | TME_NONCLIENT, m_window, 0 };
        TrackMouseEvent(&track);
        SetHot(button);
        return button != BUTTON_NONE;
    }
    case WM_NCMOUSELEAVE:
        m_pressed = BUTTON_NONE;
        SetHot(BUTTON_NONE);
        return false;
    case WM_NCLBUTTONDOWN:
    case WM_NCLBUTTONDBLCLK:
        // 기본 처리에 맡기면 옛 모양의 단추가 그려진다
        m_pressed = button;
        if (button == BUTTON_NONE)
        {
            return false;
        }
        Redraw();
        return true;
    case WM_NCLBUTTONUP:
    {
        Button pressed = m_pressed;
        m_pressed = BUTTON_NONE;
        if (button == BUTTON_NONE)
        {
            return false;
        }
        Redraw();
        if (pressed == button)
        {
            Press(button);
        }
        return true;
    }
    default:
        return false;
    }
}

void CWindowFrame::Draw(const std::wstring& title)
{
    if (!IsCustom())
    {
        return;
    }
    switch (GetStyle())
    {
    case CAPTION_CLASSIC:
        DrawClassic(title);
        break;
    case CAPTION_LUNA:
        DrawLuna(title);
        break;
    case CAPTION_AERO:
        DrawAero(title);
        break;
    case CAPTION_MAC:
        DrawMac(title, false);
        break;
    case CAPTION_AQUA:
        DrawMac(title, true);
        break;
    default:
        DrawFlat(title);
        break;
    }

    // Windows 10 에서는 창의 경계를 우리가 긋는다
    CaptionStyle style = GetStyle();
    bool isPlain = style == CAPTION_FLAT || style == CAPTION_MAC || style == CAPTION_AQUA;
    if (isPlain && !m_hasSystemEdge && !m_isZoomed)
    {
        UINT32 color = m_settings.GetTheme().border;
        DrawRing(GetWhole(), 0.0f, color, color);
    }
}

// 창 둘레를 한 픽셀 두께로 두른다. 위와 왼쪽, 아래와 오른쪽의 색을 다르게 하면 튀어나와 보인다.
void CWindowFrame::DrawRing(const D2D1_RECT_F& whole, float inset, UINT32 upper, UINT32 lower)
{
    float line = Snap(1.0f);
    D2D1_RECT_F rect = D2D1::RectF(whole.left + inset, whole.top + inset, whole.right - inset, whole.bottom - inset);

    m_canvas.FillRect(D2D1::RectF(rect.left, rect.top, rect.right, rect.top + line), upper);
    m_canvas.FillRect(D2D1::RectF(rect.left, rect.top, rect.left + line, rect.bottom), upper);
    m_canvas.FillRect(D2D1::RectF(rect.right - line, rect.top, rect.right, rect.bottom), lower);
    m_canvas.FillRect(D2D1::RectF(rect.left, rect.bottom - line, rect.right, rect.bottom), lower);
}

void CWindowFrame::DrawIconMark(float x, float middle)
{
    const Theme& theme = m_settings.GetTheme();

    m_canvas.FillRound(D2D1::RectF(x, middle - 8.0f, x + 16.0f, middle + 8.0f), std::min(theme.corner, 3.0f), 0x2F6FD6);
    m_ui.Icon(ICON_MERGE, x, middle - 8.0f, 0xFFFFFF, 1.5f);
}

// 제목 글자가 끝나야 하는 자리. 상태 표시나 창 단추의 바로 앞이다.
float CWindowFrame::GetTitleEnd() const
{
    D2D1_RECT_F free = {};

    if (m_clientArea.right > m_clientArea.left)
    {
        return m_clientArea.left - 10.0f;
    }
    if (GetFreeArea(free))
    {
        return free.right;
    }
    return m_canvas.GetSize().width;
}

// 가는 선으로 된 단추 그림. 요즘 Windows 와 IDE 테마에 쓴다.
void CWindowFrame::DrawGlyph(Button button, const D2D1_RECT_F& rect, UINT32 color)
{
    const float HALF = 5.0f;
    float line = Snap(1.0f);
    float x = Snap((rect.left + rect.right) / 2.0f - HALF);
    float y = Snap((rect.top + rect.bottom) / 2.0f - HALF);
    float size = Snap(HALF * 2.0f);
    float half = line / 2.0f;

    if (button == BUTTON_MINIMIZE)
    {
        m_canvas.FillRect(D2D1::RectF(x, y + Snap(HALF), x + size, y + Snap(HALF) + line), color);
        return;
    }
    if (button == BUTTON_CLOSE)
    {
        m_canvas.DrawLine(x, y, x + size, y + size, color, line);
        m_canvas.DrawLine(x, y + size, x + size, y, color, line);
        return;
    }
    if (!m_isZoomed)
    {
        m_canvas.FrameRound(D2D1::RectF(x + half, y + half, x + size - half, y + size - half), 0.5f, color, line);
        return;
    }

    // 최대화한 창에서는 겹친 네모로 바꿔 "원래 크기로" 임을 알린다
    float step = Snap(2.0f);
    m_canvas.FrameRound(D2D1::RectF(x + half, y + step + half, x + size - step - half, y + size - half), 0.5f, color, line);
    m_canvas.DrawLine(x + step, y + half, x + size, y + half, color, line);
    m_canvas.DrawLine(x + size - half, y, x + size - half, y + size - step, color, line);
}

// 점을 찍어 만든 단추 그림. 옛 Windows 의 또렷한 모양은 부드러운 선으로는 나오지 않는다.
void CWindowFrame::DrawPixelGlyph(Button button, const D2D1_RECT_F& rect, UINT32 color, float size, float thick)
{
    float line = Snap(1.0f);
    float bold = Snap(thick);
    float left = Snap((rect.left + rect.right - size) / 2.0f);
    float top = Snap((rect.top + rect.bottom - size) / 2.0f);
    float full = Snap(size);

    if (button == BUTTON_MINIMIZE)
    {
        m_canvas.FillRect(D2D1::RectF(left, top + full - bold, left + Snap(size * 0.65f), top + full), color);
        return;
    }
    if (button == BUTTON_CLOSE)
    {
        for (float at = 0.0f; at + bold <= full + 0.01f; at += line)
        {
            m_canvas.FillRect(D2D1::RectF(left + at, top + at, left + at + bold, top + at + line), color);
            m_canvas.FillRect(D2D1::RectF(left + full - bold - at, top + at, left + full - at, top + at + line), color);
        }
        return;
    }

    static const float NONE = -1.0f;
    float boxes[2][3] = { { left, top, full }, { NONE, NONE, NONE } };
    if (m_isZoomed)
    {
        float small = Snap(size * 0.72f);
        boxes[0][0] = left + full - small;
        boxes[0][2] = small;
        boxes[1][0] = left;
        boxes[1][1] = top + full - small;
        boxes[1][2] = small;
    }
    for (const float* box : boxes)
    {
        if (box[2] < 0.0f)
        {
            continue;
        }
        D2D1_RECT_F area = D2D1::RectF(box[0], box[1], box[0] + box[2], box[1] + box[2]);
        m_canvas.FillRect(D2D1::RectF(area.left, area.top, area.right, area.top + bold), color);
        m_canvas.FillRect(D2D1::RectF(area.left, area.bottom - line, area.right, area.bottom), color);
        m_canvas.FillRect(D2D1::RectF(area.left, area.top, area.left + line, area.bottom), color);
        m_canvas.FillRect(D2D1::RectF(area.right - line, area.top, area.right, area.bottom), color);
    }
}

void CWindowFrame::DrawFlat(const std::wstring& title)
{
    const Theme& theme = m_settings.GetTheme();
    D2D1_RECT_F whole = GetWhole();
    Metrics metrics = GetMetrics();
    UINT32 text = theme.captionText;

    if (!m_isActive)
    {
        text = theme.muted;
    }
    D2D1_RECT_F bar = D2D1::RectF(whole.left, whole.top, whole.right, 0.0f);
    float x = 12.0f;
    if (theme.menuShade.IsSet())
    {
        m_ui.FillBar(bar, theme.menuShade, theme.caption);
    }
    else
    {
        m_canvas.FillRect(bar, theme.caption);
    }
    if (!m_isDialog)
    {
        DrawIconMark(x, bar.top + (bar.bottom - bar.top) / 2.0f);
        x += 24.0f;
    }
    m_canvas.DrawText(title, D2D1::RectF(x, -metrics.title, GetTitleEnd(), 0.0f), FONT_UI, 12.5f, TEXT_LEFT, text);
    for (Button button : { BUTTON_MINIMIZE, BUTTON_MAXIMIZE, BUTTON_CLOSE })
    {
        D2D1_RECT_F rect = {};
        UINT32 color = text;
        if (!GetButtonRect(button, rect))
        {
            continue;
        }
        if (m_hot == button)
        {
            float strength = 0.10f;
            if (m_pressed == button)
            {
                strength = 0.18f;
            }
            if (button == BUTTON_CLOSE)
            {
                m_canvas.FillRect(rect, Mix(0xC42B1C, 0xFFFFFF, strength - 0.10f));
                color = 0xFFFFFF;
            }
            else
            {
                m_canvas.FillAlpha(rect, 0.0f, theme.text, strength);
            }
        }
        DrawGlyph(button, rect, color);
    }
}

void CWindowFrame::DrawMac(const std::wstring& title, bool isAqua)
{
    static const struct
    {
        Button button;
        UINT32 fill;
        UINT32 edge;
        UINT32 mark;
    } lights[] =
    {
        { BUTTON_CLOSE, 0xFF5F57, 0xE0443E, 0x7E0508 },
        { BUTTON_MINIMIZE, 0xFEBC2E, 0xDEA123, 0x985712 },
        { BUTTON_MAXIMIZE, 0x28C840, 0x1AAB29, 0x0B650D }
    };
    const Theme& theme = m_settings.GetTheme();
    D2D1_RECT_F whole = GetWhole();
    Metrics metrics = GetMetrics();
    D2D1_RECT_F bar = D2D1::RectF(whole.left, whole.top, whole.right, 0.0f);
    UINT32 text = theme.captionText;
    float line = Snap(1.0f);

    if (isAqua)
    {
        // 가로로 가는 줄무늬가 비치는 은빛 막대
        m_canvas.FillShade(bar, 0.0f, 0xFAFAFA, 0xDCDCDC);
        for (float y = bar.top + line; y < bar.bottom; y += line * 4.0f)
        {
            m_canvas.FillAlpha(D2D1::RectF(bar.left, y, bar.right, y + line * 2.0f), 0.0f, 0xFFFFFF, 0.55f);
        }
    }
    else if (theme.dark)
    {
        m_canvas.FillShade(bar, 0.0f, Mix(theme.caption, 0xFFFFFF, 0.05f), theme.caption);
    }
    else
    {
        m_canvas.FillShade(bar, 0.0f, Mix(theme.caption, 0xFFFFFF, 0.55f), theme.caption);
    }
    if (!m_isActive)
    {
        text = theme.muted;
    }
    // 가운데에 두되 오른쪽의 상태 표시와 겹치면 왼쪽으로 민다
    float width = m_canvas.MeasureText(title, FONT_TITLE, 13.0f);
    float start = std::max(82.0f, std::min((bar.left + bar.right - width) / 2.0f, GetTitleEnd() - width));
    m_canvas.DrawText(title, D2D1::RectF(start, -metrics.title, GetTitleEnd(), 0.0f), FONT_TITLE, 13.0f, TEXT_LEFT, text);

    for (const auto& light : lights)
    {
        UINT32 fill = light.fill;
        UINT32 edge = light.edge;
        D2D1_RECT_F rect = {};
        bool isUsable = GetButtonRect(light.button, rect);

        if (!isUsable)
        {
            // 설정 창은 닫기만 되지만 나머지 자리도 비워 두지 않는다
            GetButtonRect(BUTTON_CLOSE, rect);
            float move = 20.0f;
            if (light.button == BUTTON_MAXIMIZE)
            {
                move = 40.0f;
            }
            rect.left += move;
            rect.right += move;
        }
        if (!isUsable || (!m_isActive && m_hot == BUTTON_NONE))
        {
            fill = Mix(theme.caption, theme.text, 0.18f);
            edge = Mix(theme.caption, theme.text, 0.26f);
        }
        if (m_pressed == light.button)
        {
            fill = Mix(fill, 0x000000, 0.18f);
        }

        float x = (rect.left + rect.right) / 2.0f;
        float y = (rect.top + rect.bottom) / 2.0f;
        float radius = 6.0f;
        m_canvas.FillCircle(x, y, radius, edge, 1.0f);
        m_canvas.FillCircle(x, y, radius - 0.75f, fill, 1.0f);
        if (isAqua)
        {
            // 젤리처럼 위쪽에 흰빛이, 아래쪽에 옅은 빛이 맺힌다
            m_canvas.FillShade(D2D1::RectF(x - 3.6f, y - 5.2f, x + 3.6f, y - 0.4f), 2.6f, 0xFFFFFF, Mix(fill, 0xFFFFFF, 0.35f), 0.85f);
            m_canvas.FillAlpha(D2D1::RectF(x - 3.4f, y + 2.0f, x + 3.4f, y + 4.8f), 1.6f, 0xFFFFFF, 0.35f);
        }

        // 마우스를 셋 가운데 하나에만 올려도 모두 그림이 나타난다
        if (m_hot == BUTTON_NONE || !isUsable)
        {
            continue;
        }
        float a = 2.6f;
        if (light.button == BUTTON_CLOSE)
        {
            m_canvas.DrawLine(x - a, y - a, x + a, y + a, light.mark, 1.2f);
            m_canvas.DrawLine(x - a, y + a, x + a, y - a, light.mark, 1.2f);
        }
        if (light.button == BUTTON_MINIMIZE)
        {
            m_canvas.DrawLine(x - a - 0.6f, y, x + a + 0.6f, y, light.mark, 1.4f);
        }
        if (light.button == BUTTON_MAXIMIZE)
        {
            m_canvas.DrawLine(x - a - 0.6f, y, x + a + 0.6f, y, light.mark, 1.4f);
            m_canvas.DrawLine(x, y - a - 0.6f, x, y + a + 0.6f, light.mark, 1.4f);
        }
    }
}

// Windows 95. 회색 판을 깎아 만든 듯한 테두리와 남색 제목 줄
void CWindowFrame::DrawClassic(const std::wstring& title)
{
    const UINT32 FACE = 0xC0C0C0;
    const Theme& theme = m_settings.GetTheme();
    D2D1_RECT_F whole = GetWhole();
    Metrics metrics = GetMetrics();
    UINT32 back = theme.caption;
    UINT32 text = theme.captionText;
    float line = Snap(1.0f);
    D2D1_RECT_F bar = D2D1::RectF(whole.left + metrics.side, whole.top + metrics.edge, whole.right - metrics.side, -line);

    if (!m_isActive)
    {
        back = 0x808080;
        text = FACE;
    }
    m_canvas.FillRect(D2D1::RectF(whole.left, whole.top, whole.right, 0.0f), FACE);
    m_canvas.FillRect(D2D1::RectF(whole.left, 0.0f, 0.0f, whole.bottom), FACE);
    m_canvas.FillRect(D2D1::RectF(whole.right - metrics.side, 0.0f, whole.right, whole.bottom), FACE);
    m_canvas.FillRect(D2D1::RectF(whole.left, whole.bottom - metrics.side, whole.right, whole.bottom), FACE);
    if (!m_isZoomed)
    {
        DrawRing(whole, 0.0f, 0xDFDFDF, 0x000000);
        DrawRing(whole, line, 0xFFFFFF, 0x808080);
    }

    m_canvas.FillRect(bar, back);
    float middle = (bar.top + bar.bottom) / 2.0f;
    float x = bar.left + 4.0f;
    if (!m_isDialog)
    {
        DrawIconMark(x, middle);
        x += 21.0f;
    }
    m_canvas.DrawText(title, D2D1::RectF(x, bar.top, GetTitleEnd(), bar.bottom), FONT_TITLE, 12.5f, TEXT_LEFT, text);

    for (Button button : { BUTTON_MINIMIZE, BUTTON_MAXIMIZE, BUTTON_CLOSE })
    {
        D2D1_RECT_F rect = {};
        if (!GetButtonRect(button, rect))
        {
            continue;
        }
        bool isDown = m_pressed == button && m_hot == button;
        UINT32 light = 0xFFFFFF;
        UINT32 dark = 0x808080;
        UINT32 edge = 0x000000;
        if (isDown)
        {
            light = 0x000000;
            dark = 0xDFDFDF;
            edge = 0xFFFFFF;
        }
        m_canvas.FillRect(rect, FACE);
        m_canvas.FillRect(D2D1::RectF(rect.left, rect.top, rect.right, rect.top + line), light);
        m_canvas.FillRect(D2D1::RectF(rect.left, rect.top, rect.left + line, rect.bottom), light);
        m_canvas.FillRect(D2D1::RectF(rect.left + line, rect.bottom - line * 2.0f, rect.right - line, rect.bottom - line), dark);
        m_canvas.FillRect(D2D1::RectF(rect.right - line * 2.0f, rect.top + line, rect.right - line, rect.bottom - line), dark);
        m_canvas.FillRect(D2D1::RectF(rect.left, rect.bottom - line, rect.right, rect.bottom), edge);
        m_canvas.FillRect(D2D1::RectF(rect.right - line, rect.top, rect.right, rect.bottom), edge);
        if (isDown)
        {
            rect.left += line * 2.0f;
            rect.top += line * 2.0f;
        }
        rect.right -= line;
        rect.bottom -= line;
        DrawPixelGlyph(button, rect, 0x000000, 8.0f, 2.0f);
    }
}

// Windows XP 루나. 위쪽이 밝게 빛나는 파란 막대와 둥근 네모 단추
void CWindowFrame::DrawLuna(const std::wstring& title)
{
    static const struct
    {
        float at;
        UINT32 color;
    } stops[] =
    {
        { 0.00f, 0x0997FF },
        { 0.08f, 0x0053EE },
        { 0.40f, 0x0050EE },
        { 0.88f, 0x0066FF },
        { 0.93f, 0x0066FF },
        { 0.95f, 0x005BFF },
        { 1.00f, 0x003DD7 }
    };
    static const UINT32 sides[] = { 0x1E3087, 0x08268E, 0x14349B, 0x1C3EA0 };
    D2D1_RECT_F whole = GetWhole();
    Metrics metrics = GetMetrics();
    float line = Snap(1.0f);
    float height = -whole.top;
    float faded = 0.0f;
    UINT32 text = 0xFFFFFF;
    UINT32 shadow = 0x0A1883;

    if (!m_isActive)
    {
        faded = 0.55f;
        text = 0xD8E4F8;
        shadow = 0x5C76C4;
    }
    for (float at = 0.0f; at < metrics.side - 0.01f; at += line)
    {
        int step = std::min(3, static_cast<int>(at / metrics.side * 4.0f));
        UINT32 color = Mix(sides[step], 0x9DB3E8, faded);
        DrawRing(whole, at, color, color);
    }
    for (size_t i = 0; i + 1 < ARRAYSIZE(stops); ++i)
    {
        float top = Snap(whole.top + height * stops[i].at);
        float bottom = Snap(whole.top + height * stops[i + 1].at);
        if (bottom > top)
        {
            m_canvas.FillShade(D2D1::RectF(whole.left, top, whole.right, bottom), 0.0f, Mix(stops[i].color, 0x9DB3E8, faded), Mix(stops[i + 1].color, 0x9DB3E8, faded));
        }
    }

    float x = 5.0f;
    float middle = whole.top / 2.0f;
    if (!m_isDialog)
    {
        DrawIconMark(x, middle);
        x += 22.0f;
    }
    float right = GetTitleEnd();
    m_canvas.DrawText(title, D2D1::RectF(x + 1.0f, whole.top + 1.0f, right + 1.0f, 1.0f), FONT_TITLE, 13.5f, TEXT_LEFT, shadow);
    m_canvas.DrawText(title, D2D1::RectF(x, whole.top, right, 0.0f), FONT_TITLE, 13.5f, TEXT_LEFT, text);

    for (Button button : { BUTTON_MINIMIZE, BUTTON_MAXIMIZE, BUTTON_CLOSE })
    {
        D2D1_RECT_F rect = {};
        UINT32 top = 0x6398FF;
        UINT32 mid = 0x2463EC;
        UINT32 bottom = 0x1F52DE;
        if (!GetButtonRect(button, rect))
        {
            continue;
        }
        if (button == BUTTON_CLOSE)
        {
            top = 0xEC8C6E;
            mid = 0xD64D2A;
            bottom = 0xC4371A;
        }
        if (m_hot == button && m_pressed != button)
        {
            top = Mix(top, 0xFFFFFF, 0.30f);
            mid = Mix(mid, 0xFFFFFF, 0.22f);
            bottom = Mix(bottom, 0xFFFFFF, 0.15f);
        }
        if (m_pressed == button)
        {
            std::swap(top, bottom);
            mid = Mix(mid, 0x000000, 0.10f);
        }
        if (!m_isActive)
        {
            top = Mix(top, 0xB9CAF0, 0.45f);
            mid = Mix(mid, 0xB9CAF0, 0.45f);
            bottom = Mix(bottom, 0xB9CAF0, 0.45f);
        }
        float half = Snap((rect.top + rect.bottom) / 2.0f);
        m_canvas.PushRoundClip(rect, 3.5f);
        m_canvas.FillShade(D2D1::RectF(rect.left, rect.top, rect.right, half), 0.0f, top, mid);
        m_canvas.FillShade(D2D1::RectF(rect.left, half, rect.right, rect.bottom), 0.0f, mid, bottom);
        m_canvas.PopRoundClip();
        m_canvas.FrameAlpha(D2D1::RectF(rect.left + line / 2.0f, rect.top + line / 2.0f, rect.right - line / 2.0f, rect.bottom - line / 2.0f), 3.0f, 0xFFFFFF, line, 0.92f);
        DrawPixelGlyph(button, rect, 0xFFFFFF, 11.0f, 2.0f);
    }
}

// Windows Vista 와 7. 유리 테두리와 위에 매달린 단추 셋
void CWindowFrame::DrawAero(const std::wstring& title)
{
    const Theme& theme = m_settings.GetTheme();
    D2D1_RECT_F whole = GetWhole();
    Metrics metrics = GetMetrics();
    UINT32 glass = theme.toolBack;
    UINT32 bright = Mix(glass, 0xFFFFFF, 0.28f);
    float line = Snap(1.0f);
    float middle = Snap(whole.top * 0.6f);

    if (!m_isActive)
    {
        glass = Mix(glass, 0xF2F6FB, 0.45f);
        bright = Mix(bright, 0xF2F6FB, 0.45f);
    }
    m_canvas.FillRect(D2D1::RectF(whole.left, 0.0f, 0.0f, whole.bottom), glass);
    m_canvas.FillRect(D2D1::RectF(whole.right - metrics.side, 0.0f, whole.right, whole.bottom), glass);
    m_canvas.FillRect(D2D1::RectF(whole.left, whole.bottom - metrics.side, whole.right, whole.bottom), glass);
    m_canvas.FillShade(D2D1::RectF(whole.left, whole.top, whole.right, middle), 0.0f, bright, Mix(bright, glass, 0.6f));
    m_canvas.FillShade(D2D1::RectF(whole.left, middle, whole.right, 0.0f), 0.0f, Mix(glass, 0x5E86B4, 0.10f), glass);

    // 유리에 비스듬히 비친 빛
    m_canvas.PushClip(D2D1::RectF(whole.left, whole.top, whole.right, 0.0f));
    for (float x : { 0.16f, 0.21f, 0.62f })
    {
        float left = whole.left + (whole.right - whole.left) * x;
        m_canvas.DrawStroke(left + 40.0f, whole.top - 20.0f, left - 30.0f, 20.0f, 0xFFFFFF, 34.0f, 0.10f);
    }
    m_canvas.PopClip();
    if (!m_isZoomed)
    {
        DrawRing(whole, 0.0f, 0x46586A, 0x46586A);
        DrawRing(whole, line, Mix(glass, 0xFFFFFF, 0.65f), Mix(glass, 0xFFFFFF, 0.45f));
        m_canvas.FrameRound(D2D1::RectF(-line / 2.0f, -line / 2.0f, whole.right - metrics.side + line / 2.0f, whole.bottom - metrics.side + line / 2.0f), 0.0f, Mix(glass, 0x33475C, 0.45f), line);
    }

    // 글자 뒤에 뿌연 빛을 깔아 유리 위에서도 읽히게 한다
    float x = 2.0f;
    float center = whole.top / 2.0f + 1.0f;
    if (!m_isDialog)
    {
        DrawIconMark(x, center);
        x += 23.0f;
    }
    float right = GetTitleEnd();
    float width = std::min(m_canvas.MeasureText(title, FONT_TITLE, 12.5f), std::max(0.0f, right - x));
    for (int i = 0; i < 6; ++i)
    {
        float grow = 1.5f * i;
        m_canvas.FillAlpha(D2D1::RectF(x - 5.0f - grow, center - 4.0f - grow, x + width + 5.0f + grow, center + 4.0f + grow), 4.0f + grow, 0xFFFFFF, 0.11f);
    }
    m_canvas.DrawText(title, D2D1::RectF(x, center - 14.0f, right, center + 14.0f), FONT_TITLE, 12.5f, TEXT_LEFT, 0x101820);

    // 셋이 한 덩어리로 이어져 있고 아래 모서리만 둥글다. 위로 넉넉히 넓힌 뒤 잘라 내면 그렇게 된다.
    D2D1_RECT_F first = {};
    D2D1_RECT_F last = {};
    if (!GetButtonRect(BUTTON_MINIMIZE, first))
    {
        GetButtonRect(BUTTON_CLOSE, first);
    }
    GetButtonRect(BUTTON_CLOSE, last);
    D2D1_RECT_F group = D2D1::RectF(first.left, first.top - 12.0f, last.right, last.bottom);
    m_canvas.PushClip(D2D1::RectF(first.left - 2.0f, first.top, last.right + 2.0f, last.bottom + 2.0f));
    m_canvas.PushRoundClip(group, 4.0f);
    for (Button button : { BUTTON_MINIMIZE, BUTTON_MAXIMIZE, BUTTON_CLOSE })
    {
        D2D1_RECT_F rect = {};
        UINT32 colors[4] = { 0xDCE8F5, 0xC3D5E8, 0xA3BCD6, 0xC2D6EA };
        bool isHot = m_hot == button;
        if (!GetButtonRect(button, rect))
        {
            continue;
        }
        if (isHot)
        {
            colors[0] = 0xCDEBFB;
            colors[1] = 0x8CCDF0;
            colors[2] = 0x2F9BD8;
            colors[3] = 0x7FE0FF;
        }
        if (button == BUTTON_CLOSE && (m_isActive || isHot))
        {
            colors[0] = 0xE9B0A2;
            colors[1] = 0xD27B68;
            colors[2] = 0xB8301A;
            colors[3] = 0xDC7A55;
            if (isHot)
            {
                colors[0] = 0xFBC5B5;
                colors[1] = 0xF08B73;
                colors[2] = 0xDB2A0C;
                colors[3] = 0xFFB45A;
            }
        }
        for (UINT32& color : colors)
        {
            if (m_pressed == button)
            {
                color = Mix(color, 0x0A1A2A, 0.30f);
            }
        }
        float half = Snap(rect.top + (rect.bottom - rect.top) * 0.46f);
        m_canvas.FillShade(D2D1::RectF(rect.left, rect.top, rect.right, half), 0.0f, colors[0], colors[1], 0.92f);
        m_canvas.FillShade(D2D1::RectF(rect.left, half, rect.right, rect.bottom), 0.0f, colors[2], colors[3], 0.92f);
        m_canvas.FrameAlpha(D2D1::RectF(rect.left + line * 1.5f, rect.top - 8.0f, rect.right - line * 0.5f, rect.bottom - line * 1.5f), 2.5f, 0xFFFFFF, line, 0.50f);
        if (button != BUTTON_MINIMIZE && !m_isDialog)
        {
            m_canvas.FillAlpha(D2D1::RectF(rect.left, rect.top, rect.left + line, rect.bottom), 0.0f, 0x2A3C50, 0.65f);
        }
    }
    m_canvas.PopRoundClip();
    m_canvas.FrameAlpha(D2D1::RectF(group.left + line / 2.0f, group.top, group.right - line / 2.0f, group.bottom - line / 2.0f), 4.0f, 0x2A3C50, line, 0.80f);
    m_canvas.PopClip();
    for (Button button : { BUTTON_MINIMIZE, BUTTON_MAXIMIZE, BUTTON_CLOSE })
    {
        D2D1_RECT_F rect = {};
        if (GetButtonRect(button, rect))
        {
            // 흰 그림에 짙은 테두리를 두른 것처럼 보이도록 한 픽셀씩 밀어 먼저 그린다
            for (float move : { -line, line })
            {
                DrawPixelGlyph(button, D2D1::RectF(rect.left + move, rect.top, rect.right + move, rect.bottom), 0x4A5A6C, 9.0f, 2.0f);
                DrawPixelGlyph(button, D2D1::RectF(rect.left, rect.top + move, rect.right, rect.bottom + move), 0x4A5A6C, 9.0f, 2.0f);
            }
            DrawPixelGlyph(button, rect, 0xFFFFFF, 9.0f, 2.0f);
        }
    }
}
