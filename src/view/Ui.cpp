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
    "8,11 8,3;4.5,6.5 8,3 11.5,6.5;3,13.5 13,13.5"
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

void CUi::Begin()
{
    m_shown.swap(m_hits);
    m_hits.clear();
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

static UINT32 GetDisabledColor(const Theme& theme)
{
    if (theme.dark)
    {
        return 0x6D6D6D;
    }
    return 0xA0A0A0;
}

void CUi::IconButton(const D2D1_RECT_F& rect, IconId icon, int command, int value, const std::wstring& tip, bool enabled, bool checked)
{
    const Theme& theme = GetTheme();
    float corner = std::min(theme.corner, 5.0f);
    UINT32 color = theme.text;

    if (!enabled)
    {
        color = GetDisabledColor(theme);
    }
    else if (checked)
    {
        m_canvas.FillRound(rect, corner, theme.checkedBack);
        m_canvas.FrameRound(rect, corner, theme.checkedEdge, 1.0f);
        color = theme.checkedText;
    }
    else if (IsHot(rect))
    {
        m_canvas.FillRound(rect, corner, theme.hoverBack);
    }
    Icon(icon, std::floor((rect.left + rect.right) / 2.0f - 8.0f), std::floor((rect.top + rect.bottom) / 2.0f - 8.0f), color);
    AddHit(rect, command, value, enabled, tip);
}

void CUi::ToolButton(float& x, float y, IconId icon, const std::wstring& text, int command, const std::wstring& tip, bool enabled, bool checked)
{
    const Theme& theme = GetTheme();
    float corner = std::min(theme.corner, 5.0f);
    float width = TOOL_SIZE;
    UINT32 color = theme.text;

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
        color = GetDisabledColor(theme);
    }
    else if (checked)
    {
        m_canvas.FillRound(rect, corner, theme.checkedBack);
        m_canvas.FrameRound(rect, corner, theme.checkedEdge, 1.0f);
        color = theme.checkedText;
    }
    else if (IsHot(rect))
    {
        m_canvas.FillRound(rect, corner, theme.hoverBack);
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
    m_canvas.FillRound(rect, corner, theme.panel);
    m_canvas.FrameRound(rect, corner, edge, 1.0f);
    m_canvas.DrawText(text, D2D1::RectF(rect.left + 8.0f, rect.top, rect.right - 20.0f, rect.bottom), FONT_UI, 12.5f, TEXT_LEFT, theme.text);
    Icon(ICON_CHEVRON_DOWN, rect.right - 19.0f, (rect.top + rect.bottom) / 2.0f - 8.5f, theme.muted);
    AddHit(rect, command, value, true, tip);
}

void CUi::TextButton(const D2D1_RECT_F& rect, const std::wstring& text, int command, int value, bool enabled, bool primary)
{
    const Theme& theme = GetTheme();
    float corner = std::min(theme.corner, 6.0f);
    UINT32 color = theme.text;

    if (!enabled)
    {
        color = GetDisabledColor(theme);
    }
    else if (primary)
    {
        m_canvas.FillRound(rect, corner, theme.accent);
        color = theme.accentText;
    }
    else if (IsHot(rect))
    {
        m_canvas.FillRound(rect, corner, theme.hoverBack);
    }
    if (!primary || !enabled)
    {
        m_canvas.FrameRound(rect, corner, theme.border, 1.0f);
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
    m_scroll += rowCount * GRID_ROW;
    Limit();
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
    float top = m_rect.top - m_scroll + row * GRID_ROW;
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
        for (size_t c = 0; c < columns.size(); ++c)
        {
            canvas.DrawText(columns[c].title, D2D1::RectF(lefts[c] + 8.0f, top, lefts[c + 1], top + GRID_HEADER), FONT_UI, 12.0f, TEXT_LEFT, theme.muted);
            canvas.DrawLine(lefts[c + 1] - 0.5f, top, lefts[c + 1] - 0.5f, top + GRID_HEADER, theme.border, 1.0f);
        }
        top += GRID_HEADER;
        canvas.DrawLine(rect.left, top - 0.5f, rect.right, top - 0.5f, theme.border, 1.0f);
    }

    canvas.PushClip(D2D1::RectF(rect.left, top, rect.right, rect.bottom));
    for (size_t i = static_cast<size_t>(m_scroll / GRID_ROW); i < rows.size(); ++i)
    {
        const GridRow& row = rows[i];
        float y = top + i * GRID_ROW - m_scroll;
        D2D1_RECT_F line = D2D1::RectF(rect.left, y, rect.right - GRID_BAR, y + GRID_ROW);

        if (y > rect.bottom)
        {
            break;
        }
        if (static_cast<int>(i) == selected)
        {
            canvas.FillRect(line, theme.selectBack);
        }
        else if (ui.IsHot(line))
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
            if (row.bold)
            {
                color = theme.accent;
            }
            canvas.DrawText(row.cells[c], D2D1::RectF(lefts[c] + 8.0f, y, lefts[c + 1] - 4.0f, y + GRID_ROW), font, 12.0f, TEXT_LEFT, color);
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
        float height = rect.bottom - top;
        float bar = std::max(20.0f, height * height / (height + maxScroll));
        float at = top + m_scroll / maxScroll * (height - bar);
        canvas.FillRound(D2D1::RectF(rect.right - 9.0f, at + 2.0f, rect.right - 3.0f, at + bar - 2.0f), 3.0f, theme.border);
    }
    canvas.PopClip();
}
