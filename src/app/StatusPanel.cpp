// 상태 표시와 상태 패널의 구현

#include "StatusPanel.h"

#include "Command.h"
#include "Page.h"

#include <algorithm>
#include <cmath>

static const float PILL_WIDTH = 214.0f;
static const float PANEL_HEIGHT = 338.0f;
static const float COLUMN_GAP = 26.0f;
static const float TITLE_ROW = 28.0f;
static const float ROW = 27.0f;

// 이보다 높으면 주황, 더 높으면 빨강으로 바꾼다
static const float LEVEL_BUSY = 70.0f;
static const float LEVEL_FULL = 90.0f;

CStatusPanel::CStatusPanel(CCanvas& canvas, CUi& ui, const Settings& settings) : m_canvas(canvas), m_ui(ui), m_settings(settings)
{
}

void CStatusPanel::Update()
{
    m_monitor.Update();
}

UINT32 CStatusPanel::GetLevelColor(float value, UINT32 normal) const
{
    const Theme& theme = m_settings.GetTheme();

    if (theme.plainIcon)
    {
        return normal;
    }
    if (value >= LEVEL_FULL)
    {
        return 0xE5484D;
    }
    if (value >= LEVEL_BUSY)
    {
        return 0xE8912D;
    }
    return normal;
}

static std::wstring FormatNumber(const wchar_t* format, double value)
{
    wchar_t text[64] = {};

    swprintf(text, 64, format, value);
    return text;
}

D2D1_RECT_F CStatusPanel::DrawPill(float left, float right, float top, float bottom)
{
    m_pill = D2D1::RectF(0.0f, 0.0f, 0.0f, 0.0f);
    if (right - left < PILL_WIDTH + 160.0f)
    {
        return m_pill;
    }

    float middle = std::floor((top + bottom) / 2.0f);
    m_pill = D2D1::RectF(std::floor(right - PILL_WIDTH), middle - 11.0f, std::floor(right), middle + 11.0f);
    RedrawPill();
    std::wstring tip;
    if (!m_isOpen)
    {
        tip = L"PC 상태, 폴더 열기, 빠른 설정 (F9)";
    }
    m_ui.AddHit(m_pill, CMD_STATUS_PANEL, 0, true, tip);
    return m_pill;
}

// 1초마다 이 자리만 다시 그리므로, 바탕까지 빈틈없이 칠해야 앞 글자가 남지 않는다
void CStatusPanel::RedrawPill()
{
    const int BARS = 10;
    const Theme& theme = m_settings.GetTheme();
    const std::vector<float>& history = m_monitor.GetCpuHistory();
    D2D1_RECT_F rect = m_pill;
    float corner = std::min(theme.corner, 7.0f);
    UINT32 back = MixColor(theme.caption, theme.captionText, 0.09f);
    UINT32 edge = MixColor(theme.caption, theme.captionText, 0.20f);
    UINT32 text = theme.captionText;
    UINT32 bar = theme.accent;

    if (rect.right <= rect.left)
    {
        return;
    }
    switch (theme.captionStyle)
    {
    case CAPTION_CLASSIC:
        // 작업 표시줄 오른쪽의 시계 칸처럼 파인 모양
        m_canvas.FillRect(rect, theme.panel);
        m_ui.DrawBevel(rect, false);
        text = 0x000000;
        bar = 0x008000;
        break;
    case CAPTION_LUNA:
        m_canvas.FillShade(rect, 3.0f, 0x18B9F4, 0x0D8DDE);
        m_canvas.FrameRound(rect, 3.0f, 0x0B6FC8, 1.0f);
        text = 0xFFFFFF;
        bar = 0xC6F58E;
        break;
    case CAPTION_AERO:
        m_canvas.FillShade(rect, 4.0f, 0xEEF6FD, 0xCFE2F4);
        m_canvas.FrameRound(rect, 4.0f, 0x7F9DB9, 1.0f);
        text = 0x1E395B;
        bar = 0x2C8A3B;
        break;
    case CAPTION_AQUA:
        m_ui.Gloss(rect, 8.0f, theme.buttonShade, 0x9A9A9A);
        break;
    default:
        m_canvas.FillRound(rect, corner, back);
        m_canvas.FrameRound(rect, corner, edge, 1.0f);
        break;
    }
    if (m_isOpen || m_ui.IsHot(rect))
    {
        m_canvas.FillAlpha(rect, corner, text, 0.10f);
    }

    float x = rect.left + 9.0f;
    float bottom = rect.bottom - 5.0f;
    for (int i = 0; i < BARS; ++i)
    {
        float value = 0.0f;
        int index = static_cast<int>(history.size()) - BARS + i;
        if (index >= 0)
        {
            value = history[index];
        }
        float height = std::max(1.0f, value / 100.0f * 12.0f);
        m_canvas.FillRect(D2D1::RectF(x + i * 3.0f, bottom - height, x + i * 3.0f + 2.0f, bottom), GetLevelColor(value, bar));
    }
    m_canvas.DrawText(L"CPU " + FormatNumber(L"%.0f%%", m_monitor.GetCpu()), D2D1::RectF(rect.left + 45.0f, rect.top, rect.left + 108.0f, rect.bottom), FONT_UI, 11.5f, TEXT_LEFT, text);

    x = rect.left + 110.0f;
    m_canvas.DrawText(L"메모리 " + FormatNumber(L"%.0f%%", m_monitor.GetMemory()), D2D1::RectF(x, rect.top, rect.right - 20.0f, rect.bottom), FONT_UI, 11.5f, TEXT_LEFT, text);
    m_ui.Icon(ICON_CHEVRON_DOWN, rect.right - 20.0f, rect.top + 2.5f, text, 1.4f);
}

void CStatusPanel::Toggle()
{
    const float SLIDE_TIME = 260.0f;
    float from = 0.0f;
    float to = 1.0f;
    EaseKind ease = EASE_OUT;

    if (m_isOpen)
    {
        std::swap(from, to);
    }
    if (m_slide.IsRunning())
    {
        from = m_slide.Get();
    }
    m_isOpen = !m_isOpen;
    if (m_settings.motion == MOTION_OFF)
    {
        m_slide.Stop();
        return;
    }
    m_slide.Start(from, to, SLIDE_TIME, ease);
}

void CStatusPanel::Close()
{
    if (m_isOpen)
    {
        Toggle();
    }
}

bool CStatusPanel::IsShown() const
{
    return m_isOpen || m_slide.IsRunning();
}

bool CStatusPanel::IsOpen() const
{
    return m_isOpen;
}

bool CStatusPanel::Contains(float x, float y) const
{
    return x >= m_rect.left && x < m_rect.right && y >= m_rect.top && y < m_rect.bottom;
}

void CStatusPanel::DrawTitle(IconId icon, const wchar_t* text, float x, float y, float right)
{
    const Theme& theme = m_settings.GetTheme();

    m_ui.ColorIcon(icon, x, y + 3.0f);
    m_canvas.DrawText(text, D2D1::RectF(x + 23.0f, y, right, y + 22.0f), FONT_UI, 13.0f, TEXT_LEFT, theme.text);
}

// 최근 1분을 왼쪽에서 오른쪽으로 보여 준다
void CStatusPanel::DrawGraph(const D2D1_RECT_F& rect, const std::vector<float>& history, UINT32 color)
{
    const int COUNT = 60;
    const Theme& theme = m_settings.GetTheme();
    float step = (rect.right - rect.left) / (COUNT - 1);
    float height = rect.bottom - rect.top - 4.0f;
    float corner = std::min(theme.corner, 6.0f);
    UINT32 back = theme.background;
    UINT32 grid = theme.border;

    if (theme.captionStyle == CAPTION_CLASSIC || theme.captionStyle == CAPTION_LUNA)
    {
        // 옛 작업 관리자의 검은 바탕과 초록 눈금
        back = 0x000000;
        grid = 0x008040;
        color = 0x00FF00;
    }
    m_canvas.FillRound(rect, corner, back);
    for (int i = 1; i < 4; ++i)
    {
        float y = std::floor(rect.top + (rect.bottom - rect.top) * i / 4.0f) + 0.5f;
        m_canvas.DrawLine(rect.left + 1.0f, y, rect.right - 1.0f, y, grid, 0.5f);
    }
    for (size_t i = 1; i < history.size(); ++i)
    {
        float x1 = rect.right - (history.size() - 1 - i) * step;
        float x0 = x1 - step;
        float y0 = rect.bottom - 2.0f - history[i - 1] / 100.0f * height;
        float y1 = rect.bottom - 2.0f - history[i] / 100.0f * height;

        if (x0 < rect.left)
        {
            continue;
        }
        m_canvas.FillAlpha(D2D1::RectF(x0, (y0 + y1) / 2.0f, x1, rect.bottom - 1.0f), 0.0f, color, 0.16f);
        m_canvas.DrawStroke(x0, y0, x1, y1, color, 1.5f, 1.0f);
    }
    if (theme.bevel)
    {
        m_ui.DrawBevel(rect, false);
        return;
    }
    m_canvas.FrameRound(rect, corner, theme.border, 1.0f);
}

void CStatusPanel::DrawSystem(float x, float y, float right, const std::wstring& drive)
{
    const float GRAPH = 58.0f;
    const Theme& theme = m_settings.GetTheme();
    ULARGE_INTEGER freeBytes = {};
    ULARGE_INTEGER totalBytes = {};
    const double GB = 1024.0 * 1024.0 * 1024.0;

    DrawTitle(ICON_CPU, L"이 PC", x, y, right);
    y += TITLE_ROW;

    m_canvas.DrawText(L"CPU", D2D1::RectF(x, y, right, y + 20.0f), FONT_UI, 12.0f, TEXT_LEFT, theme.muted);
    m_canvas.DrawText(FormatNumber(L"%.0f %%", m_monitor.GetCpu()), D2D1::RectF(x, y, right, y + 20.0f), FONT_UI, 12.0f, TEXT_RIGHT, theme.text);
    DrawGraph(D2D1::RectF(x, y + 21.0f, right, y + 21.0f + GRAPH), m_monitor.GetCpuHistory(), GetLevelColor(m_monitor.GetCpu(), theme.accent));
    y += 21.0f + GRAPH + 7.0f;

    std::wstring memory = FormatNumber(L"%.1f / ", m_monitor.GetUsedMemoryGB()) + FormatNumber(L"%.1f GB", m_monitor.GetTotalMemoryGB());
    m_canvas.DrawText(L"메모리", D2D1::RectF(x, y, right, y + 20.0f), FONT_UI, 12.0f, TEXT_LEFT, theme.muted);
    m_canvas.DrawText(memory, D2D1::RectF(x, y, right, y + 20.0f), FONT_UI, 12.0f, TEXT_RIGHT, theme.text);
    DrawGraph(D2D1::RectF(x, y + 21.0f, right, y + 21.0f + GRAPH), m_monitor.GetMemoryHistory(), GetLevelColor(m_monitor.GetMemory(), 0x2C9A4E));
    y += 21.0f + GRAPH + 9.0f;

    // 네트워크 드라이브는 응답이 늦으면 화면이 멈추므로 이 PC 의 것만 묻는다
    if (GetDriveTypeW(drive.c_str()) == DRIVE_FIXED && GetDiskFreeSpaceExW(drive.c_str(), &freeBytes, &totalBytes, nullptr) && totalBytes.QuadPart > 0)
    {
        float used = static_cast<float>(1.0 - static_cast<double>(freeBytes.QuadPart) / totalBytes.QuadPart);
        std::wstring text = drive.substr(0, 2) + FormatNumber(L" 남은 공간 %.0f GB", freeBytes.QuadPart / GB);
        m_canvas.DrawText(text, D2D1::RectF(x, y, right, y + 18.0f), FONT_UI, 12.0f, TEXT_LEFT, theme.muted);
        y += 20.0f;
        m_canvas.FillRound(D2D1::RectF(x, y, right, y + 6.0f), std::min(theme.corner, 3.0f), theme.gap);
        m_canvas.FillRound(D2D1::RectF(x, y, x + (right - x) * used, y + 6.0f), std::min(theme.corner, 3.0f), GetLevelColor(used * 100.0f, theme.accent));
        y += 11.0f;
    }
    m_canvas.DrawText(FormatNumber(L"AdvancedMerge 가 쓰는 메모리 %.0f MB", m_monitor.GetMyMemoryMB()), D2D1::RectF(x, y, right, y + 18.0f), FONT_UI, 11.5f, TEXT_LEFT, theme.muted);
}

void CStatusPanel::DrawRow(const D2D1_RECT_F& rect, IconId icon, const std::wstring& name, const std::wstring& note, int command, int value)
{
    const Theme& theme = m_settings.GetTheme();
    UINT32 color = m_ui.RowFace(rect, false, m_ui.IsHot(rect));
    float middle = std::floor((rect.top + rect.bottom) / 2.0f);
    float width = m_canvas.MeasureText(name, FONT_UI, 12.5f);
    float x = rect.left + 30.0f;

    m_ui.ColorIcon(icon, rect.left + 8.0f, middle - 8.0f);
    m_canvas.DrawText(name, D2D1::RectF(x, rect.top, rect.right - 6.0f, rect.bottom), FONT_UI, 12.5f, TEXT_LEFT, color);
    if (x + width + 40.0f < rect.right)
    {
        m_canvas.DrawText(note, D2D1::RectF(x + width + 12.0f, rect.top, rect.right - 8.0f, rect.bottom), FONT_UI, 11.5f, TEXT_RIGHT, theme.muted);
    }
    m_ui.AddHit(rect, command, value, true, note);
}

void CStatusPanel::DrawPlaces(float x, float y, float right, const PanelContent& content)
{
    DrawTitle(ICON_REVEAL, L"폴더 열기", x, y, right);
    y += TITLE_ROW;
    for (size_t i = 0; i < content.places.size(); ++i)
    {
        const PanelPlace& place = content.places[i];
        DrawRow(D2D1::RectF(x - 8.0f, y, right + 4.0f, y + ROW), place.icon, place.name, place.path, CMD_PANEL_FOLDER, static_cast<int>(i));
        y += ROW + 1.0f;
    }
}

void CStatusPanel::DrawRecent(float x, float y, float right, const PanelContent& content)
{
    const Theme& theme = m_settings.GetTheme();
    float limit = m_rect.top + PANEL_HEIGHT - 16.0f;

    DrawTitle(ICON_CLOCK, L"최근에 연 것", x, y, right);
    y += TITLE_ROW;
    if (content.gits.empty() && m_settings.recent.empty())
    {
        m_canvas.DrawText(L"아직 없습니다", D2D1::RectF(x, y, right, y + 22.0f), FONT_UI, 12.0f, TEXT_LEFT, theme.muted);
        return;
    }
    for (size_t i = 0; i < content.gits.size() && i < 4; ++i)
    {
        DrawRow(D2D1::RectF(x - 8.0f, y, right + 4.0f, y + ROW), ICON_BRANCH, GetFileName(content.gits[i]), content.gits[i], CMD_PANEL_GIT, static_cast<int>(i));
        y += ROW + 1.0f;
    }
    for (size_t i = 0; i < m_settings.recent.size() && y + ROW <= limit; ++i)
    {
        const RecentItem& item = m_settings.recent[i];
        std::wstring name = GetFileName(item.left);
        IconId icon = ICON_COMPARE;
        if (GetFileName(item.right) != name)
        {
            name += L" / " + GetFileName(item.right);
        }
        DrawRow(D2D1::RectF(x - 8.0f, y, right + 4.0f, y + ROW), icon, name, item.left, CMD_RECENT, static_cast<int>(i));
        y += ROW + 1.0f;
    }
}

void CStatusPanel::DrawSwitches(float x, float y, float right, const PanelContent& content)
{
    const float TILE = 33.0f;
    const float SPACE = 6.0f;
    const float DOT = 17.0f;
    const Theme& theme = m_settings.GetTheme();
    float width = std::floor((right - x - SPACE) / 2.0f);
    float corner = std::min(theme.corner, 8.0f);

    DrawTitle(ICON_GEAR, L"빠른 설정", x, y, right);
    y += TITLE_ROW;
    for (size_t i = 0; i < content.switches.size(); ++i)
    {
        const PanelSwitch& item = content.switches[i];
        float left = x + (i % 2) * (width + SPACE);
        float top = y + (i / 2) * (TILE + SPACE);
        D2D1_RECT_F tile = D2D1::RectF(left, top, left + width, top + TILE);
        UINT32 color = theme.text;
        bool isFilled = false;

        if (theme.bevel)
        {
            m_canvas.FillRect(tile, theme.panel);
            if (item.isOn)
            {
                m_canvas.FillRect(tile, theme.hoverBack);
            }
            m_ui.DrawBevel(tile, !item.isOn);
        }
        else if (theme.primaryShade.IsSet())
        {
            if (item.isOn)
            {
                m_ui.Gloss(tile, corner, theme.primaryShade, theme.primaryEdge);
            }
            else
            {
                m_ui.Gloss(tile, corner, theme.buttonShade, theme.border);
            }
        }
        else if (item.isOn)
        {
            m_canvas.FillRound(tile, corner, theme.accent);
            color = theme.accentText;
            isFilled = true;
        }
        else
        {
            m_canvas.FillRound(tile, corner, theme.bar);
            m_canvas.FrameRound(tile, corner, theme.border, 1.0f);
        }
        if (m_ui.IsHot(tile))
        {
            m_canvas.FillAlpha(tile, corner, color, 0.08f);
        }
        if (isFilled)
        {
            m_ui.Icon(item.icon, tile.left + 9.0f, tile.top + 8.0f, color);
        }
        else
        {
            m_ui.ColorIcon(item.icon, tile.left + 9.0f, tile.top + 8.0f);
        }
        m_canvas.DrawText(item.name, D2D1::RectF(tile.left + 31.0f, tile.top, tile.right - 4.0f, tile.bottom), FONT_UI, 12.0f, TEXT_LEFT, color);
        m_ui.AddHit(tile, item.command, 0, true, std::wstring());
    }
    y += (content.switches.size() + 1) / 2 * (TILE + SPACE) + 5.0f;

    // 테마를 색 점으로 늘어놓는다. 바깥은 바탕색, 안쪽은 강조색이다.
    int perRow = std::max(1, static_cast<int>((right - x + 5.0f) / (DOT + 5.0f)));
    for (size_t i = 0; i < m_settings.themes.size(); ++i)
    {
        const Theme& item = m_settings.themes[i];
        float left = x + (i % perRow) * (DOT + 5.0f);
        float top = y + (i / perRow) * (DOT + 5.0f);
        D2D1_RECT_F dot = D2D1::RectF(left, top, left + DOT, top + DOT);

        m_canvas.FillRound(dot, DOT / 2.0f, item.toolBack);
        m_canvas.FillRound(D2D1::RectF(left + 5.0f, top + 5.0f, left + DOT - 5.0f, top + DOT - 5.0f), DOT / 2.0f - 5.0f, item.accent);
        if (static_cast<int>(i) == m_settings.themeIndex || m_ui.IsHot(dot))
        {
            m_canvas.FrameRound(D2D1::RectF(left - 1.0f, top - 1.0f, left + DOT + 1.0f, top + DOT + 1.0f), DOT / 2.0f + 1.0f, theme.accent, 2.0f);
        }
        else
        {
            m_canvas.FrameRound(dot, DOT / 2.0f, theme.border, 1.0f);
        }
        m_ui.AddHit(dot, CMD_THEME_FIRST + static_cast<int>(i), 0, true, item.name);
    }
}

void CStatusPanel::Draw(const D2D1_SIZE_F& size, const PanelContent& content)
{
    const float SIDE = 22.0f;
    const Theme& theme = m_settings.GetTheme();
    float ratio = 1.0f;

    if (m_slide.IsRunning())
    {
        ratio = m_slide.Get();
        m_canvas.RequestFrame();
    }
    else if (!m_isOpen)
    {
        return;
    }

    // 뒤의 화면은 어둡게 하고, 아무 데나 누르면 닫히게 한다
    m_canvas.FillAlpha(D2D1::RectF(0.0f, 0.0f, size.width, size.height), 0.0f, 0x000000, 0.30f * ratio);
    m_ui.AddHit(D2D1::RectF(0.0f, 0.0f, size.width, size.height), CMD_PANEL_BACK, 0, true, std::wstring());

    float corner = std::max(theme.cardCorner, 0.0f);
    m_rect = D2D1::RectF(0.0f, 0.0f, size.width, std::min(PANEL_HEIGHT, size.height));
    m_canvas.PushClip(D2D1::RectF(0.0f, 0.0f, size.width, size.height));
    m_canvas.PushMove(0.0f, -m_rect.bottom * (1.0f - ratio), 1.0f, 1.0f, 0.0f, 0.0f);

    D2D1_RECT_F body = D2D1::RectF(m_rect.left, m_rect.top - 20.0f, m_rect.right, m_rect.bottom);
    m_canvas.FillAlpha(D2D1::RectF(body.left, body.top, body.right, body.bottom + 4.0f), corner + 4.0f, 0x000000, 0.12f);
    m_canvas.FillRound(body, corner, theme.panel);
    if (theme.bevel)
    {
        m_ui.DrawBevel(body, true);
    }
    else
    {
        m_canvas.FrameRound(body, corner, theme.border, 1.0f);
    }

    // 창이 좁으면 최근 목록을 뺀다. 왼쪽 목록에도 같은 것이 있다.
    float weights[] = { 0.22f, 0.25f, 0.25f, 0.28f };
    if (size.width < 1000.0f)
    {
        weights[0] = 0.28f;
        weights[1] = 0.32f;
        weights[2] = 0.0f;
        weights[3] = 0.40f;
    }

    float room = size.width - SIDE * 2.0f;
    float x = SIDE;
    float y = m_rect.top + 14.0f;
    for (int i = 0; i < 4; ++i)
    {
        float right = x + room * weights[i] - COLUMN_GAP;
        if (i == 3)
        {
            right = size.width - SIDE;
        }
        if (weights[i] <= 0.0f)
        {
            continue;
        }
        if (i > 0)
        {
            m_canvas.DrawLine(std::floor(x - COLUMN_GAP / 2.0f) + 0.5f, y, std::floor(x - COLUMN_GAP / 2.0f) + 0.5f, m_rect.bottom - 16.0f, theme.border, 1.0f);
        }
        if (i == 0)
        {
            DrawSystem(x, y, right, content.drive);
        }
        else if (i == 1)
        {
            DrawPlaces(x, y, right, content);
        }
        else if (i == 2)
        {
            DrawRecent(x, y, right, content);
        }
        else
        {
            DrawSwitches(x, y, right, content);
        }
        x += room * weights[i];
    }
    m_canvas.PopMove();
    m_canvas.PopClip();
}
