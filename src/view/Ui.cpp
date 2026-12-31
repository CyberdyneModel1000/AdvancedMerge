// CUi 와 CGrid 의 구현

#include "Ui.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

static const float TOOL_SIZE = 26.0f;
static const float GRID_HEADER = 24.0f;
static const float GRID_ROW = 22.0f;
static const float GRID_BAR = 12.0f;

// 아이콘은 16 x 16 칸 위의 꺾은선으로 적어 둔다. 점은 "x,y" 이고 세미콜론에서 선이 끊긴다.
static const char* const ICONS[ICON_COUNT] =
{
    "",
    "3.5,1.5 9.5,1.5 12.5,4.5 12.5,14.5 3.5,14.5 3.5,1.5;9.5,1.5 9.5,4.5 12.5,4.5",
    "1.5,13 1.5,3.5 5.8,3.5 7.3,5 14.5,5 14.5,13 1.5,13",
    "2.5,2.5 11.5,2.5 13.5,4.5 13.5,13.5 2.5,13.5 2.5,2.5;5,2.5 5,6 10.5,6 10.5,2.5;4.5,13.5 4.5,9 11.5,9 11.5,13.5",
    "6,3 3,6 6,9;3,6 10,6 12,6.7 13,8.5 13,10 12,12 10,13 7,13",
    "10,3 13,6 10,9;13,6 6,6 4,6.7 3,8.5 3,10 4,12 6,13 9,13",
    "8,13.5 8,3;4,7 8,3 12,7",
    "8,2.5 8,13;4,9 8,13 12,9",
    "13.5,8 3,8;7,4 3,8 7,12",
    "2.5,8 13,8;9,4 13,8 9,12",
    "3.5,7.5 12.5,7.5 12.5,14 3.5,14 3.5,7.5;5.5,7.5 5.5,4.5 6.5,2.8 8,2.2 9.5,2.8 10.5,4.5 10.5,7.5;8,10 8,11.8",
    "3.5,7.5 12.5,7.5 12.5,14 3.5,14 3.5,7.5;5.5,7.5 5.5,4 6.5,2.3 8,1.7 9.5,2.3 10.5,4;8,10 8,11.8",
    "13,3 13,6.5 9.5,6.5;13,6.5 11.5,4 9.5,2.9 7,2.8 4.6,4 3.2,6;3,13 3,9.5 6.5,9.5;3,9.5 4.5,12 6.5,13.1 9,13.2 11.4,12 12.8,10",
    "2.5,5.5 13,5.5;10,2.5 13,5.5 10,8.5;13.5,10.5 3,10.5;6,7.5 3,10.5 6,13.5",
    "10.5,6.5 9.8,9 8,10.3 5.5,10.4 3.3,9 2.5,6.5 3.3,4 5.5,2.6 8,2.7 9.8,4 10.5,6.5;9.6,9.4 14,13.8",
    "4,4 12,12;12,4 4,12",
    "4,6.5 8,10.5 12,6.5",
    "6,4 10,8 6,12",
    "8,5.6 9.7,6.3 10.4,8 9.7,9.7 8,10.4 6.3,9.7 5.6,8 6.3,6.3 8,5.6;8,1.5 8,3.6;8,12.4 8,14.5;1.5,8 3.6,8;12.4,8 14.5,8;3.4,3.4 4.9,4.9;11.1,11.1 12.6,12.6;3.4,12.6 4.9,11.1;11.1,4.9 12.6,3.4",
    "4,2 4,14;12,2 12,6 11,8.5 8,10 4,10.5",
    "4.5,5 4.5,11;11.5,5 11.5,6.5 10.5,8 4.5,9;3,2 6,2 6,5 3,5 3,2;3,11 6,11 6,14 3,14 3,11;10,2 13,2 13,5 10,5 10,2",
    "8,3 8,13;3,8 13,8",
    "3,8.5 6.5,12 13,4.5",
    "2,4 3,4;5,4 14,4;2,8 3,8;5,8 14,8;2,12 3,12;5,12 14,12",
    "8,2 8,10;4.5,6.5 8,10 11.5,6.5;3,13.5 13,13.5",
    "8,11 8,3;4.5,6.5 8,3 11.5,6.5;3,13.5 13,13.5",
    "13.5,8 2.5,8;5.5,5 2.5,8 5.5,11;8.5,3 13.5,3;8.5,13 13.5,13",
    "2.5,8 13.5,8;10.5,5 13.5,8 10.5,11;2.5,3 7.5,3;2.5,13 7.5,13"
};

static bool IsInside(const D2D1_RECT_F& rect, float x, float y)
{
    return x >= rect.left && x < rect.right && y >= rect.top && y < rect.bottom;
}

CUi::CUi(CCanvas& canvas, const Settings& settings) : m_canvas(canvas), m_settings(settings)
{
}

CCanvas& CUi::GetCanvas()
{
    return m_canvas;
}

const Theme& CUi::GetTheme() const
{
    return m_settings.GetTheme();
}

MotionLevel CUi::GetMotion() const
{
    return m_settings.motion;
}

void CUi::Begin()
{
    const size_t MAX_HOVERS = 64;
    double now = GetMotionTime();

    m_shown.swap(m_hits);
    m_hits.clear();
    m_elapsed = static_cast<float>(std::min(40.0, now - m_drawTime));
    m_drawTime = now;

    // 사라진 단추의 기록이 쌓이지 않게 한다
    if (m_hovers.size() > MAX_HOVERS)
    {
        m_hovers.clear();
    }
}

void CUi::SetMouse(float x, float y)
{
    m_mouseX = x;
    m_mouseY = y;
}

void CUi::ClearMouse()
{
    m_mouseX = -1.0f;
    m_mouseY = -1.0f;
}

void CUi::KeepHits()
{
    m_keptHits = m_hits.size();
}

void CUi::DropNewHits()
{
    if (m_hits.size() > m_keptHits)
    {
        m_hits.erase(m_hits.begin() + m_keptHits, m_hits.end());
    }
}

bool CUi::IsHot(const D2D1_RECT_F& rect) const
{
    return IsInside(rect, m_mouseX, m_mouseY);
}

const UiHit* CUi::Find(float x, float y) const
{
    for (size_t i = m_hits.size(); i > 0; --i)
    {
        if (IsInside(m_hits[i - 1].rect, x, y))
        {
            return &m_hits[i - 1];
        }
    }
    return nullptr;
}

const UiHit* CUi::GetHot() const
{
    return Find(m_mouseX, m_mouseY);
}

void CUi::AddHit(const D2D1_RECT_F& rect, int command, int value, bool enabled, const std::wstring& tip)
{
    UiHit hit;

    hit.rect = rect;
    hit.command = command;
    hit.value = value;
    hit.enabled = enabled;
    hit.tip = tip;
    m_hits.push_back(hit);
}

void CUi::Icon(IconId icon, float x, float y, UINT32 color, float width)
{
    const char* text = ICONS[icon];
    float previousX = 0.0f;
    float previousY = 0.0f;
    bool started = false;

    while (*text != '\0')
    {
        char* end = nullptr;
        float px = strtof(text, &end);
        float py = strtof(end + 1, &end);

        if (started)
        {
            m_canvas.DrawLine(x + previousX, y + previousY, x + px, y + py, color, width);
        }
        previousX = px;
        previousY = py;
        started = true;
        text = end;
        if (*text == ';')
        {
            started = false;
        }
        if (*text != '\0')
        {
            ++text;
        }
    }
}

static bool IsSameRect(const D2D1_RECT_F& a, const D2D1_RECT_F& b)
{
    return std::abs(a.left - b.left) < 1.0f && std::abs(a.top - b.top) < 1.0f && std::abs(a.right - b.right) < 1.0f && std::abs(a.bottom - b.bottom) < 1.0f;
}

void CUi::SetToolBar(bool isToolBar)
{
    m_isToolBar = isToolBar;
}

bool CUi::IsDarkTool() const
{
    return m_isToolBar && GetTheme().toolMuted != NO_COLOR;
}

UINT32 CUi::GetTextColor() const
{
    if (m_isToolBar)
    {
        return GetTheme().toolText;
    }
    return GetTheme().text;
}

UINT32 CUi::GetDisabledColor() const
{
    if (IsDarkTool())
    {
        return GetTheme().toolMuted;
    }
    if (GetTheme().dark)
    {
        return 0x6D6D6D;
    }
    return 0xA0A0A0;
}

float CUi::GetHover(const D2D1_RECT_F& rect)
{
    const float FADE_TIME = 110.0f;
    bool hot = IsHot(rect);

    if (m_settings.motion == MOTION_OFF)
    {
        return static_cast<float>(hot);
    }
    for (size_t i = 0; i < m_hovers.size(); ++i)
    {
        Hover& hover = m_hovers[i];
        if (!IsSameRect(hover.rect, rect))
        {
            continue;
        }
        if (hot)
        {
            hover.value = std::min(1.0f, hover.value + m_elapsed / FADE_TIME);
        }
        else
        {
            hover.value = std::max(0.0f, hover.value - m_elapsed / FADE_TIME);
        }

        float value = hover.value;
        if (value > 0.0f && value < 1.0f)
        {
            m_canvas.RequestFrame();
        }
        if (value <= 0.0f)
        {
            m_hovers.erase(m_hovers.begin() + i);
        }
        return value;
    }
    if (hot)
    {
        Hover hover;
        hover.rect = rect;
        hover.value = 0.15f;
        m_hovers.push_back(hover);
        m_canvas.RequestFrame();
        return hover.value;
    }
    return 0.0f;
}

void CUi::Press(const UiHit& hit, float x, float y)
{
    const float RIPPLE_TIME = 560.0f;

    if (m_settings.motion != MOTION_FULL)
    {
        return;
    }
    m_ripple.rect = hit.rect;
    m_ripple.x = x;
    m_ripple.y = y;
    m_ripple.anim.Start(0.0f, 1.0f, RIPPLE_TIME, EASE_OUT);
}

// 누른 자리에서 퍼지는 물결. 넓어지면서 옅어지는 원 하나와, 조금 늦게 뒤따르는 고리로 그린다.
void CUi::DrawRipple(const D2D1_RECT_F& rect, float corner)
{
    if (!m_ripple.anim.IsRunning() || !IsSameRect(m_ripple.rect, rect))
    {
        return;
    }

    float ratio = m_ripple.anim.Get();
    float farX = std::max(m_ripple.x - rect.left, rect.right - m_ripple.x);
    float farY = std::max(m_ripple.y - rect.top, rect.bottom - m_ripple.y);
    float radius = std::sqrt(farX * farX + farY * farY) * 1.1f;
    UINT32 color = GetTheme().accent;

    if (IsDarkTool())
    {
        color = GetTheme().toolText;
    }
    m_canvas.PushRoundClip(rect, corner);
    m_canvas.FillCircle(m_ripple.x, m_ripple.y, radius * ratio, color, 0.30f * (1.0f - ratio));
    for (float delay : { 0.0f, 0.22f, 0.44f })
    {
        float ring = ratio - delay;
        if (ring > 0.0f)
        {
            m_canvas.FrameCircle(m_ripple.x, m_ripple.y, radius * ring, color, 1.6f, 0.55f * (1.0f - ratio));
        }
    }
    m_canvas.PopRoundClip();
    m_canvas.RequestFrame();
}

void CUi::DrawShade(const D2D1_RECT_F& rect, float corner, const Shade& shade, float alpha)
{
    m_canvas.FillShade(rect, corner, shade.top, shade.bottom, alpha);
    if (shade.upper == NO_COLOR)
    {
        return;
    }

    // 위아래 반쪽은 네모라서 둥근 모서리 밖으로 나가지 않게 잘라 낸다
    float middle = std::floor((rect.top + rect.bottom) / 2.0f);
    m_canvas.PushRoundClip(rect, corner);
    m_canvas.FillShade(D2D1::RectF(rect.left, rect.top, rect.right, middle), 0.0f, shade.top, shade.upper, alpha);
    m_canvas.FillShade(D2D1::RectF(rect.left, middle, rect.right, rect.bottom), 0.0f, shade.lower, shade.bottom, alpha);
    m_canvas.PopRoundClip();
}

// 빛이 왼쪽 위에서 비치는 것처럼 두 겹의 선을 두른다
void CUi::DrawBevel(const D2D1_RECT_F& rect, bool raised)
{
    UINT32 outerLight = 0xFFFFFF;
    UINT32 innerLight = 0xDFDFDF;
    UINT32 outerDark = 0x000000;
    UINT32 innerDark = 0x808080;

    if (!raised)
    {
        outerLight = 0x808080;
        innerLight = 0x000000;
        outerDark = 0xFFFFFF;
        innerDark = 0xDFDFDF;
    }
    m_canvas.FillRect(D2D1::RectF(rect.left, rect.top, rect.right, rect.top + 1.0f), outerLight);
    m_canvas.FillRect(D2D1::RectF(rect.left, rect.top, rect.left + 1.0f, rect.bottom), outerLight);
    m_canvas.FillRect(D2D1::RectF(rect.left, rect.bottom - 1.0f, rect.right, rect.bottom), outerDark);
    m_canvas.FillRect(D2D1::RectF(rect.right - 1.0f, rect.top, rect.right, rect.bottom), outerDark);
    m_canvas.FillRect(D2D1::RectF(rect.left + 1.0f, rect.top + 1.0f, rect.right - 1.0f, rect.top + 2.0f), innerLight);
    m_canvas.FillRect(D2D1::RectF(rect.left + 1.0f, rect.top + 1.0f, rect.left + 2.0f, rect.bottom - 1.0f), innerLight);
    m_canvas.FillRect(D2D1::RectF(rect.left + 1.0f, rect.bottom - 2.0f, rect.right - 1.0f, rect.bottom - 1.0f), innerDark);
    m_canvas.FillRect(D2D1::RectF(rect.right - 2.0f, rect.top + 1.0f, rect.right - 1.0f, rect.bottom - 1.0f), innerDark);
}

void CUi::FillBar(const D2D1_RECT_F& rect, const Shade& shade, UINT32 color)
{
    if (!shade.IsSet())
    {
        m_canvas.FillRect(rect, color);
        return;
    }
    if (shade.upper == NO_COLOR)
    {
        m_canvas.FillShade(rect, 0.0f, shade.top, shade.bottom);
        return;
    }

    float middle = std::floor((rect.top + rect.bottom) / 2.0f);
    m_canvas.FillShade(D2D1::RectF(rect.left, rect.top, rect.right, middle), 0.0f, shade.top, shade.upper);
    m_canvas.FillShade(D2D1::RectF(rect.left, middle, rect.right, rect.bottom), 0.0f, shade.lower, shade.bottom);
}

void CUi::HoverFace(const D2D1_RECT_F& rect, float corner)
{
    const Theme& theme = GetTheme();
    float hover = GetHover(rect);

    if (hover > 0.0f)
    {
        if (IsDarkTool())
        {
            m_canvas.FillAlpha(rect, corner, theme.toolText, 0.22f * hover);
            m_canvas.FrameAlpha(rect, corner, theme.toolText, 1.0f, 0.55f * hover);
        }
        else if (theme.bevel)
        {
            DrawBevel(rect, true);
        }
        else if (theme.hoverShade.IsSet())
        {
            DrawShade(rect, corner, theme.hoverShade, hover);
            m_canvas.FrameAlpha(rect, corner, theme.hoverEdge, 1.0f, hover);
        }
        else
        {
            m_canvas.FillAlpha(rect, corner, theme.hoverBack, hover);
        }
    }
    DrawRipple(rect, corner);
}

void CUi::CheckedFace(const D2D1_RECT_F& rect, float corner)
{
    const Theme& theme = GetTheme();

    if (theme.bevel)
    {
        m_canvas.FillRect(rect, theme.hoverBack);
        DrawBevel(rect, false);
        return;
    }
    m_canvas.FillRound(rect, corner, theme.checkedBack);
    m_canvas.FrameRound(rect, corner, theme.checkedEdge, 1.0f);
    DrawRipple(rect, corner);
}

void CUi::Field(const D2D1_RECT_F& rect, float corner, UINT32 back, UINT32 edge)
{
    m_canvas.FillRound(rect, corner, back);
    if (GetTheme().bevel)
    {
        DrawBevel(rect, false);
        return;
    }
    m_canvas.FrameRound(rect, corner, edge, 1.0f);
}

void CUi::IconButton(const D2D1_RECT_F& rect, IconId icon, int command, int value, const std::wstring& tip, bool enabled, bool checked)
{
    const Theme& theme = GetTheme();
    float corner = std::min(theme.corner, 5.0f);
    UINT32 color = GetTextColor();

    if (!enabled)
    {
        color = GetDisabledColor();
    }
    else if (checked)
    {
        CheckedFace(rect, corner);
        color = theme.checkedText;
    }
    else
    {
        HoverFace(rect, corner);
    }
    Icon(icon, std::floor((rect.left + rect.right) / 2.0f - 8.0f), std::floor((rect.top + rect.bottom) / 2.0f - 8.0f), color);
    AddHit(rect, command, value, enabled, tip);
}

void CUi::ToolButton(float& x, float y, IconId icon, const std::wstring& text, int command, const std::wstring& tip, bool enabled, bool checked)
{
    const Theme& theme = GetTheme();
    float corner = std::min(theme.corner, 5.0f);
    float width = TOOL_SIZE;
    UINT32 color = GetTextColor();

    if (!text.empty())
    {
        width = m_canvas.MeasureText(text, FONT_UI, 12.5f) + 14.0f;
        if (icon != ICON_NONE)
        {
            width += 19.0f;
        }
    }

    D2D1_RECT_F rect = D2D1::RectF(x, y, x + width, y + TOOL_SIZE);
    if (!enabled)
    {
        color = GetDisabledColor();
    }
    else if (checked)
    {
        CheckedFace(rect, corner);
        color = theme.checkedText;
    }
    else
    {
        HoverFace(rect, corner);
    }

    float left = x + 7.0f;
    if (icon != ICON_NONE)
    {
        Icon(icon, x + 5.0f, y + 5.0f, color);
        left += 17.0f;
    }
    if (!text.empty())
    {
        m_canvas.DrawText(text, D2D1::RectF(left, y, rect.right, rect.bottom), FONT_UI, 12.5f, TEXT_LEFT, color);
    }
    AddHit(rect, command, 0, enabled, tip);
    x += width + 1.0f;
}

void CUi::ToolSeparator(float& x, float y)
{
    m_canvas.DrawLine(x + 5.5f, y + 4.0f, x + 5.5f, y + TOOL_SIZE - 4.0f, GetTheme().border, 1.0f);
    x += 11.0f;
}

void CUi::Combo(const D2D1_RECT_F& rect, const std::wstring& text, int command, int value, const std::wstring& tip)
{
    const Theme& theme = GetTheme();
    float corner = std::min(theme.corner, 4.0f);
    UINT32 edge = theme.border;

    if (IsHot(rect))
    {
        edge = theme.accent;
    }

    UINT32 back = theme.panel;
    if (theme.bevel)
    {
        back = theme.background;
    }
    Field(rect, corner, back, edge);
    DrawRipple(rect, corner);
    m_canvas.DrawText(text, D2D1::RectF(rect.left + 8.0f, rect.top, rect.right - 20.0f, rect.bottom), FONT_UI, 12.5f, TEXT_LEFT, theme.text);
    Icon(ICON_CHEVRON_DOWN, rect.right - 19.0f, (rect.top + rect.bottom) / 2.0f - 8.5f, theme.muted);
    AddHit(rect, command, value, true, tip);
}

void CUi::TextButton(const D2D1_RECT_F& rect, const std::wstring& text, int command, int value, bool enabled, bool primary)
{
    const Theme& theme = GetTheme();
    float corner = std::min(theme.corner, 6.0f);
    UINT32 color = theme.text;
    UINT32 edge = theme.border;

    if (!enabled)
    {
        color = GetDisabledColor();
    }
    if (theme.bevel)
    {
        m_canvas.FillRect(rect, theme.panel);
        DrawBevel(rect, true);
        DrawRipple(rect, 0.0f);
    }
    else if (theme.buttonShade.IsSet())
    {
        const Shade* shade = &theme.buttonShade;
        edge = theme.buttonEdge;
        if (primary && enabled)
        {
            shade = &theme.primaryShade;
            edge = theme.primaryEdge;
        }
        if (!enabled)
        {
            edge = theme.border;
        }
        DrawShade(rect, corner, *shade, 1.0f);
        m_canvas.FrameRound(rect, corner, edge, 1.0f);
        if (enabled)
        {
            HoverFace(rect, corner);
        }
    }
    else if (primary && enabled)
    {
        m_canvas.FillRound(rect, corner, theme.accent);
        m_canvas.FillAlpha(rect, corner, theme.accentText, 0.14f * GetHover(rect));
        DrawRipple(rect, corner);
        color = theme.accentText;
    }
    else
    {
        if (enabled)
        {
            HoverFace(rect, corner);
        }
        m_canvas.FrameRound(rect, corner, edge, 1.0f);
    }
    m_canvas.DrawText(text, rect, FONT_UI, 12.5f, TEXT_CENTER, color);
    AddHit(rect, command, value, enabled, std::wstring());
}

void CUi::CheckBox(float x, float y, const std::wstring& text, bool checked, int command, int value)
{
    const Theme& theme = GetTheme();
    D2D1_RECT_F box = D2D1::RectF(x, y + 3.0f, x + 16.0f, y + 19.0f);
    D2D1_RECT_F area = D2D1::RectF(x, y, x + 26.0f + m_canvas.MeasureText(text, FONT_UI, 13.0f), y + 22.0f);
    float corner = std::min(theme.corner, 3.0f);
    UINT32 edge = theme.muted;

    if (IsHot(area))
    {
        edge = theme.accent;
    }
    if (checked)
    {
        m_canvas.FillRound(box, corner, theme.accent);
        Icon(ICON_CHECK, x, y + 3.0f, theme.accentText, 1.8f);
    }
    else
    {
        m_canvas.FrameRound(box, corner, edge, 1.0f);
    }
    m_canvas.DrawText(text, D2D1::RectF(x + 24.0f, y, area.right + 20.0f, area.bottom), FONT_UI, 13.0f, TEXT_LEFT, theme.text);
    AddHit(area, command, value, true, std::wstring());
}

void CUi::Label(const std::wstring& text, float x, float y, UINT32 color, float size)
{
    m_canvas.DrawText(text, D2D1::RectF(x, y, x + 2000.0f, y + 22.0f), FONT_UI, size, TEXT_LEFT, color);
}

void CUi::Tooltip()
{
    const Theme& theme = GetTheme();
    const UiHit* hot = GetHot();

    if (hot == nullptr || hot->tip.empty())
    {
        return;
    }

    float width = m_canvas.MeasureText(hot->tip, FONT_UI, 12.0f) + 16.0f;
    float left = std::min(hot->rect.left, m_canvas.GetSize().width - width - 4.0f);
    float top = hot->rect.bottom + 4.0f;
    if (top + 24.0f > m_canvas.GetSize().height)
    {
        top = hot->rect.top - 28.0f;
    }

    D2D1_RECT_F rect = D2D1::RectF(left, top, left + width, top + 24.0f);
    m_canvas.FillRound(rect, std::min(theme.corner, 4.0f), theme.bar);
    m_canvas.FrameRound(rect, std::min(theme.corner, 4.0f), theme.border, 1.0f);
    m_canvas.DrawText(hot->tip, rect, FONT_UI, 12.0f, TEXT_CENTER, theme.text);
}

float CGrid::GetMaxScroll() const
{
    float shown = m_rect.bottom - m_rect.top;
    if (m_hasHeader)
    {
        shown -= GRID_HEADER;
    }
    return std::max(0.0f, rows.size() * GRID_ROW - shown);
}

void CGrid::Limit()
{
    m_scroll = std::clamp(m_scroll, 0.0f, GetMaxScroll());
}

void CGrid::Scroll(float rowCount)
{
    float wanted = m_scroll + rowCount * GRID_ROW;

    m_scroll = wanted;
    Limit();
    if (GetMaxScroll() > 0.0f)
    {
        m_motion.Kick(wanted - m_scroll);
    }
}

void CGrid::ShowSelected()
{
    if (selected < 0)
    {
        return;
    }

    float shown = m_rect.bottom - m_rect.top - GRID_HEADER;
    m_scroll = std::min(m_scroll, selected * GRID_ROW);
    m_scroll = std::max(m_scroll, (selected + 1) * GRID_ROW - shown);
    Limit();
}

float CGrid::GetRowTop(int row) const
{
    float top = m_rect.top - m_shownScroll + row * GRID_ROW;
    if (m_hasHeader)
    {
        top += GRID_HEADER;
    }
    return top;
}

float CGrid::GetRowHeight()
{
    return GRID_ROW;
}

bool CGrid::Contains(float x, float y) const
{
    return IsInside(m_rect, x, y);
}

bool CGrid::OnMouseDown(float x, float y)
{
    if (!Contains(x, y) || x < m_rect.right - GRID_BAR || GetMaxScroll() <= 0.0f)
    {
        return false;
    }
    m_drag = true;
    return OnMouseMove(y, true);
}

bool CGrid::OnMouseMove(float y, bool pressed)
{
    if (!m_drag || !pressed)
    {
        return false;
    }
    m_scroll = (y - m_rect.top - GRID_HEADER) / (m_rect.bottom - m_rect.top - GRID_HEADER) * GetMaxScroll();
    m_motion.Follow();
    Limit();
    return true;
}

void CGrid::OnMouseUp()
{
    m_drag = false;
}

void CGrid::Draw(CUi& ui, const D2D1_RECT_F& rect, int command)
{
    CCanvas& canvas = ui.GetCanvas();
    const Theme& theme = ui.GetTheme();
    std::vector<float> lefts;
    float fixed = 0.0f;
    float x = rect.left;
    float top = rect.top;

    m_rect = rect;
    m_hasHeader = false;
    for (const GridColumn& column : columns)
    {
        fixed += column.width;
        if (!column.title.empty())
        {
            m_hasHeader = true;
        }
    }
    Limit();
    m_shownScroll = m_motion.Step(m_scroll, rect.bottom - rect.top, ui.GetMotion());
    if (m_motion.IsMoving())
    {
        canvas.RequestFrame();
    }

    float rest = std::max(60.0f, rect.right - rect.left - GRID_BAR - fixed);
    for (const GridColumn& column : columns)
    {
        lefts.push_back(x);
        if (column.width > 0.0f)
        {
            x += column.width;
        }
        else
        {
            x += rest;
        }
    }
    lefts.push_back(x);

    canvas.PushClip(rect);
    canvas.FillRect(rect, theme.background);
    if (m_hasHeader)
    {
        if (theme.headShade.IsSet())
        {
            ui.FillBar(D2D1::RectF(rect.left, top, rect.right, top + GRID_HEADER), theme.headShade, theme.background);
        }
        for (size_t c = 0; c < columns.size(); ++c)
        {
            canvas.DrawText(columns[c].title, D2D1::RectF(lefts[c] + 8.0f, top, lefts[c + 1], top + GRID_HEADER), FONT_UI, 12.0f, TEXT_LEFT, theme.muted);
            canvas.DrawLine(lefts[c + 1] - 0.5f, top, lefts[c + 1] - 0.5f, top + GRID_HEADER, theme.border, 1.0f);
        }
        top += GRID_HEADER;
        canvas.DrawLine(rect.left, top - 0.5f, rect.right, top - 0.5f, theme.border, 1.0f);
    }

    canvas.PushClip(D2D1::RectF(rect.left, top, rect.right, rect.bottom));
    for (size_t i = static_cast<size_t>(std::max(0.0f, m_shownScroll) / GRID_ROW); i < rows.size(); ++i)
    {
        const GridRow& row = rows[i];
        float y = top + i * GRID_ROW - m_shownScroll;
        D2D1_RECT_F line = D2D1::RectF(rect.left, y, rect.right - GRID_BAR, y + GRID_ROW);

        if (y > rect.bottom)
        {
            break;
        }
        if (static_cast<int>(i) == selected)
        {
            canvas.FillRect(line, theme.selectBack);
        }
        else if (ui.IsHot(line) && !row.isTitle)
        {
            canvas.FillRect(line, theme.bar);
        }
        if (row.mark != NO_COLOR)
        {
            canvas.FillRect(D2D1::RectF(rect.left + 2.0f, y + 4.0f, rect.left + 5.0f, y + GRID_ROW - 4.0f), row.mark);
        }
        for (size_t c = 0; c < columns.size() && c < row.cells.size(); ++c)
        {
            FontKind font = FONT_UI;
            if (columns[c].isCode)
            {
                font = FONT_CODE;
            }

            UINT32 color = theme.text;
            if (c > 0 && !columns[c].isCode)
            {
                color = theme.muted;
            }
            if (row.isTitle)
            {
                color = theme.muted;
            }
            if (row.bold)
            {
                color = theme.accent;
            }

            // 뒤 칸이 모두 비었으면 그 자리까지 쓴다
            size_t end = c + 1;
            while (end < columns.size() && end < row.cells.size() && row.cells[end].empty())
            {
                ++end;
            }
            canvas.DrawText(row.cells[c], D2D1::RectF(lefts[c] + 8.0f, y, lefts[end] - 4.0f, y + GRID_ROW), font, 12.0f, TEXT_LEFT, color);
        }

        if (row.isTitle)
        {
            continue;
        }

        // 위쪽이 머리글에 가려진 줄은 보이는 부분만 누를 수 있어야 한다
        line.top = std::max(line.top, top);
        line.bottom = std::min(line.bottom, rect.bottom);
        ui.AddHit(line, command, static_cast<int>(i), true, std::wstring());
    }
    canvas.PopClip();

    float maxScroll = GetMaxScroll();
    if (maxScroll > 0.0f)
    {
        float shown = std::clamp(m_shownScroll, 0.0f, maxScroll);
        float height = rect.bottom - top;
        float bar = std::max(20.0f, height * height / (height + maxScroll));
        float at = top + shown / maxScroll * (height - bar);
        canvas.FillRound(D2D1::RectF(rect.right - 9.0f, at + 2.0f, rect.right - 3.0f, at + bar - 2.0f), 3.0f, theme.border);
    }
    canvas.PopClip();
}
