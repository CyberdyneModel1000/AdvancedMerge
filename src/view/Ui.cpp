// CUi 와 CGrid 의 구현

#include "Ui.h"

#include "PixelIcons.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

static const float TOOL_SIZE = 28.0f;
static const float GRID_HEADER = 24.0f;
static const float GRID_ROW = 22.0f;
static const float GRID_BAR = 12.0f;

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

const CUi::IconPath& CUi::GetIconPath(IconId icon)
{
    IconPath& path = m_icons[icon];

    if (!path.isReady)
    {
        const IconShape& shape = GetIconShape(icon);
        path.isReady = true;
        if (shape.face[0] != '\0')
        {
            path.face = m_canvas.CreateIconPath(shape.face);
        }
        if (shape.line[0] != '\0')
        {
            path.line = m_canvas.CreateIconPath(shape.line);
        }
    }
    return path;
}

void CUi::Icon(IconId icon, float x, float y, UINT32 color, float width)
{
    const IconPath& path = GetIconPath(icon);

    if (path.line.Get() != nullptr)
    {
        m_canvas.StrokeIcon(path.line.Get(), x, y, color, width);
    }
}

void CUi::SolidIcon(IconId icon, float x, float y, UINT32 color)
{
    const IconPath& path = GetIconPath(icon);

    if (path.face.Get() != nullptr)
    {
        m_canvas.FillIcon(path.face.Get(), x, y, color, 1.0f);
    }
}

UINT32 CUi::GetTone(IconTone tone) const
{
    static const UINT32 bright[TONE_COUNT] = { 0x5F6B7A, 0x1F78D8, 0xC98A12, 0x2C9A4E, 0xD0402F, 0x7A4FD0, 0x12899A, 0xD8701C };
    static const UINT32 dim[TONE_COUNT] = { 0xA9B2BD, 0x62B0FF, 0xF0BE5A, 0x6CCF8A, 0xFF8375, 0xB99CFF, 0x55D0DC, 0xFFA866 };
    const Theme& theme = GetTheme();

    if (theme.plainIcon)
    {
        return GetTextColor();
    }
    if (tone == TONE_NEUTRAL)
    {
        return theme.muted;
    }
    if (theme.dark || IsDarkTool())
    {
        return dim[tone];
    }
    return bright[tone];
}

// 점 그림은 화면 배율에 맞는 크기로 한 번 만들어 두고 쓴다
bool CUi::DrawPixelIcon(IconId icon, float x, float y)
{
    float scale = m_canvas.GetScale();

    if (m_pixelDevice != m_canvas.GetDeviceNumber())
    {
        m_pixelIcons.clear();
        m_pixelDevice = m_canvas.GetDeviceNumber();
    }

    std::map<int, ComRef<ID2D1Bitmap>>::iterator found = m_pixelIcons.find(icon);
    if (found == m_pixelIcons.end())
    {
        std::vector<UINT32> pixels;
        int size = static_cast<int>(std::lround(PIXEL_ICON_SIZE * scale));
        if (!GetPixelIcon(icon, size, pixels))
        {
            return false;
        }
        found = m_pixelIcons.insert(std::make_pair(static_cast<int>(icon), m_canvas.CreatePicture(pixels, size, size))).first;
    }
    m_canvas.DrawPicture(found->second.Get(), std::floor(x * scale) / scale, std::floor(y * scale) / scale);
    return true;
}

// 둥근 구슬 안에 흰 화살표
void CUi::DrawOrb(IconId icon, float x, float y, UINT32 top, UINT32 bottom, UINT32 edge)
{
    D2D1_RECT_F ball = D2D1::RectF(x + 0.5f, y + 0.5f, x + 15.5f, y + 15.5f);
    float turnX = 0.0f;
    float turnY = 0.0f;

    m_canvas.FillShade(ball, 7.5f, top, bottom);
    if (IsDarkTool())
    {
        // 어두운 도구 모음에서는 구슬의 윤곽이 묻히지 않게 밝은 테를 두른다
        edge = 0xDCEBF5;
    }
    m_canvas.FrameRound(ball, 7.5f, edge, 1.0f);
    if (GetTheme().iconStyle != ICON_STYLE_LUNA)
    {
        // 유리에 비친 빛
        m_canvas.FillAlpha(D2D1::RectF(x + 3.0f, y + 1.5f, x + 13.0f, y + 7.5f), 4.0f, 0xFFFFFF, 0.42f);
    }

    if (icon == ICON_LEFT)
    {
        turnX = -1.0f;
    }
    else if (icon == ICON_RIGHT)
    {
        turnX = 1.0f;
    }
    else if (icon == ICON_UP)
    {
        turnY = -1.0f;
    }
    else
    {
        turnY = 1.0f;
    }

    float centerX = x + 8.0f;
    float centerY = y + 8.0f;
    float tipX = centerX + turnX * 4.0f;
    float tipY = centerY + turnY * 4.0f;
    m_canvas.DrawStroke(centerX - turnX * 4.0f, centerY - turnY * 4.0f, tipX, tipY, 0xFFFFFF, 2.0f, 1.0f);
    m_canvas.DrawStroke(tipX, tipY, tipX - turnX * 3.4f - turnY * 3.4f, tipY - turnY * 3.4f - turnX * 3.4f, 0xFFFFFF, 2.0f, 1.0f);
    m_canvas.DrawStroke(tipX, tipY, tipX - turnX * 3.4f + turnY * 3.4f, tipY - turnY * 3.4f + turnX * 3.4f, 0xFFFFFF, 2.0f, 1.0f);
}

// 화살표는 테마마다 생김새가 많이 다르므로 따로 그린다. 해당하지 않으면 false
bool CUi::DrawArrowIcon(IconId icon, float x, float y)
{
    static const UINT32 START_BRIGHT = 0x388A34;
    static const UINT32 START_DIM = 0x89D185;
    const Theme& theme = GetTheme();
    UINT32 green = START_BRIGHT;

    if (icon != ICON_LEFT && icon != ICON_RIGHT && icon != ICON_UP && icon != ICON_DOWN && icon != ICON_LINE_LEFT && icon != ICON_LINE_RIGHT)
    {
        return false;
    }
    if (theme.dark)
    {
        green = START_DIM;
    }

    bool isLine = icon == ICON_LINE_LEFT || icon == ICON_LINE_RIGHT;
    switch (theme.iconStyle)
    {
    case ICON_STYLE_STUDIO:
        switch (icon)
        {
        case ICON_LEFT:
            SolidIcon(ICON_PLAY_LEFT, x, y, green);
            return true;
        case ICON_RIGHT:
            SolidIcon(ICON_PLAY_RIGHT, x, y, green);
            return true;
        case ICON_UP:
            SolidIcon(ICON_PLAY_UP, x, y, green);
            return true;
        case ICON_DOWN:
            SolidIcon(ICON_PLAY_DOWN, x, y, green);
            return true;
        case ICON_LINE_LEFT:
            SolidIcon(ICON_PLAY_LINE_LEFT, x, y, green);
            Icon(ICON_PLAY_LINE_LEFT, x, y, GetTextColor(), 1.3f);
            return true;
        default:
            SolidIcon(ICON_PLAY_LINE_RIGHT, x, y, green);
            Icon(ICON_PLAY_LINE_RIGHT, x, y, GetTextColor(), 1.3f);
            return true;
        }
    case ICON_STYLE_LUNA:
        if (isLine)
        {
            return false;
        }
        if (icon == ICON_LEFT || icon == ICON_RIGHT)
        {
            DrawOrb(icon, x, y, 0x9BE37C, 0x2C9A1B, 0x1C7010);
        }
        else
        {
            DrawOrb(icon, x, y, 0x8FC1FF, 0x2360D8, 0x173F94);
        }
        return true;
    case ICON_STYLE_GLASS:
    case ICON_STYLE_AQUA:
        if (isLine)
        {
            return false;
        }
        if (icon == ICON_LEFT || icon == ICON_RIGHT)
        {
            DrawOrb(icon, x, y, 0x1E6FC4, 0x3FB4F5, 0x1A4E86);
        }
        else
        {
            DrawOrb(icon, x, y, 0x5E7C99, 0x9CC2DE, 0x3E566E);
        }
        return true;
    default:
        return false;
    }
}

void CUi::ColorIcon(IconId icon, float x, float y, bool enabled)
{
    const Theme& theme = GetTheme();
    const IconPath& path = GetIconPath(icon);
    UINT32 tone = GetTone(GetIconShape(icon).tone);
    UINT32 line = tone;
    float faceAlpha = 0.22f;
    float width = 1.2f;

    if (!enabled)
    {
        // 95 의 누를 수 없는 그림은 바탕에 새긴 것처럼 흰 그림자가 진다
        if (theme.bevel)
        {
            Icon(icon, x + 1.0f, y + 1.0f, 0xFFFFFF, 1.2f);
            Icon(icon, x, y, 0x808080, 1.2f);
            return;
        }
        Icon(icon, x, y, GetDisabledColor(), 1.2f);
        return;
    }
    if (!theme.plainIcon && DrawArrowIcon(icon, x, y))
    {
        return;
    }
    if (IsDarkTool())
    {
        line = theme.toolText;
        faceAlpha = 0.55f;
    }

    switch (theme.iconStyle)
    {
    case ICON_STYLE_PIXEL:
        if (DrawPixelIcon(icon, x, y))
        {
            return;
        }
        line = 0x000000;
        faceAlpha = 1.0f;
        break;
    case ICON_STYLE_STUDIO:
        faceAlpha = 0.45f;
        break;
    case ICON_STYLE_MAC:
        faceAlpha = 0.16f;
        width = 1.35f;
        break;
    case ICON_STYLE_FLUENT:
        line = MixColor(theme.text, theme.background, 0.15f);
        faceAlpha = 0.42f;
        if (path.face.Get() == nullptr)
        {
            line = tone;
        }
        break;
    case ICON_STYLE_LUNA:
    case ICON_STYLE_GLASS:
    case ICON_STYLE_AQUA:
        if (path.face.Get() != nullptr)
        {
            m_canvas.ShadeIcon(path.face.Get(), x, y, MixColor(tone, 0xFFFFFF, 0.82f), MixColor(tone, 0xFFFFFF, 0.18f));
        }
        else
        {
            width = 1.7f;
        }
        if (!IsDarkTool())
        {
            line = MixColor(tone, 0x000000, 0.28f);
        }
        Icon(icon, x, y, line, width);
        return;
    default:
        break;
    }
    if (path.face.Get() != nullptr)
    {
        m_canvas.FillIcon(path.face.Get(), x, y, tone, faceAlpha);
    }
    Icon(icon, x, y, line, width);
}

UINT32 CUi::RowFace(const D2D1_RECT_F& rect, bool selected, bool hot)
{
    const Theme& theme = GetTheme();
    D2D1_RECT_F inner = D2D1::RectF(rect.left + 4.0f, rect.top + 0.5f, rect.right - 4.0f, rect.bottom - 0.5f);
    float corner = std::min(theme.corner, 6.0f);

    if (!selected && !hot)
    {
        return theme.text;
    }
    switch (theme.captionStyle)
    {
    case CAPTION_CLASSIC:
    case CAPTION_LUNA:
        // 옛 목록은 마우스를 올려도 바뀌지 않았지만, 누를 자리를 알 수 있게 옅게만 칠한다
        if (!selected)
        {
            m_canvas.FillAlpha(rect, 0.0f, theme.accent, 0.10f);
            return theme.text;
        }
        m_canvas.FillRect(rect, theme.selectBack);
        return theme.selectText;
    case CAPTION_AERO:
        if (selected)
        {
            m_canvas.FillShade(inner, 3.0f, 0xEAF4FE, 0xC4E0FC);
            m_canvas.FrameRound(inner, 3.0f, 0x84ACDD, 1.0f);
            return theme.text;
        }
        m_canvas.FillShade(inner, 3.0f, 0xFAFCFF, 0xEBF4FD);
        m_canvas.FrameRound(inner, 3.0f, 0xB8D6FB, 1.0f);
        return theme.text;
    case CAPTION_AQUA:
        if (selected)
        {
            m_canvas.FillShade(rect, 0.0f, 0x5C93E4, 0x2F68CB);
            return theme.selectText;
        }
        m_canvas.FillAlpha(rect, 0.0f, theme.accent, 0.10f);
        return theme.text;
    default:
        if (selected)
        {
            m_canvas.FillRound(inner, corner, theme.selectBack);
            if (theme.iconStyle == ICON_STYLE_FLUENT)
            {
                // Windows 11 은 고른 줄 왼쪽에 짧은 강조 막대가 붙는다
                float middle = (rect.top + rect.bottom) / 2.0f;
                m_canvas.FillRound(D2D1::RectF(inner.left, middle - 6.0f, inner.left + 3.0f, middle + 6.0f), 1.5f, theme.accent);
            }
            return theme.selectText;
        }
        m_canvas.FillAlpha(inner, corner, theme.hoverBack, 0.75f);
        return theme.text;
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

void CUi::Gloss(const D2D1_RECT_F& rect, float corner, const Shade& shade, UINT32 edge)
{
    DrawShade(rect, corner, shade, 1.0f);
    m_canvas.FrameRound(rect, corner, edge, 1.0f);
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
    float x = std::floor((rect.left + rect.right) / 2.0f - 8.0f);
    float y = std::floor((rect.top + rect.bottom) / 2.0f - 8.0f);

    if (enabled && checked)
    {
        CheckedFace(rect, corner);
        Icon(icon, x, y, theme.checkedText);
    }
    else
    {
        if (enabled)
        {
            HoverFace(rect, corner);
        }
        ColorIcon(icon, x, y, enabled);
    }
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
            width += 20.0f;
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
        if (enabled && checked && theme.checkedText != theme.text)
        {
            Icon(icon, x + 6.0f, y + 6.0f, color);
        }
        else
        {
            ColorIcon(icon, x + 6.0f, y + 6.0f, enabled);
        }
        left += 19.0f;
    }
    if (!text.empty())
    {
        m_canvas.DrawText(text, D2D1::RectF(left, y, rect.right, rect.bottom), FONT_UI, 12.5f, TEXT_LEFT, color);
    }
    AddHit(rect, command, 0, enabled, tip);
    x += width + 1.0f;
    ++m_openGroup.buttons;
}

void CUi::ToolSeparator(float& x, float y)
{
    const Theme& theme = GetTheme();

    if (m_group >= 0 && HasToolBack())
    {
        EndGroup(x);
        x += 13.0f;
        ++m_group;
        m_openGroup.left = x;
        DrawToolBack(x, y);
        return;
    }
    m_canvas.DrawLine(x + 6.5f, y + 4.0f, x + 6.5f, y + TOOL_SIZE - 4.0f, theme.border, 1.0f);
    if (theme.bevel || theme.captionStyle == CAPTION_LUNA)
    {
        // 바탕을 파낸 것처럼 밝은 선을 하나 더 긋는다
        m_canvas.DrawLine(x + 7.5f, y + 4.0f, x + 7.5f, y + TOOL_SIZE - 4.0f, 0xFFFFFF, 1.0f);
    }
    x += 13.0f;
}

// 단추 묶음을 둥근 바탕 위에 올리는 테마인지
bool CUi::HasToolBack() const
{
    const Theme& theme = GetTheme();

    return theme.captionStyle == CAPTION_MAC || theme.captionStyle == CAPTION_AQUA || (theme.captionStyle == CAPTION_FLAT && theme.corner >= 8.0f);
}

void CUi::ToolStart(float x, float y)
{
    const Theme& theme = GetTheme();

    m_group = 0;
    m_openGroup = ToolGroup();
    m_openGroup.left = x;
    if (HasToolBack())
    {
        DrawToolBack(x, y);
        return;
    }
    if (theme.bevel || theme.captionStyle == CAPTION_LUNA)
    {
        // 옛 도구 모음 왼쪽 끝의 손잡이
        for (float top = y + 4.0f; top < y + TOOL_SIZE - 6.0f; top += 4.0f)
        {
            m_canvas.FillRect(D2D1::RectF(x - 5.0f, top + 1.0f, x - 3.0f, top + 3.0f), 0xFFFFFF);
            m_canvas.FillRect(D2D1::RectF(x - 6.0f, top, x - 4.0f, top + 2.0f), theme.border);
        }
    }
}

void CUi::DrawToolBack(float x, float y)
{
    const Theme& theme = GetTheme();

    if (m_group >= static_cast<int>(m_groups.size()))
    {
        return;
    }

    const ToolGroup& group = m_groups[m_group];
    if (group.buttons == 0 || std::abs(group.left - x) > 0.5f)
    {
        return;
    }

    D2D1_RECT_F rect = D2D1::RectF(group.left - 2.5f, y - 1.5f, group.right + 1.5f, y + TOOL_SIZE + 1.5f);
    if (theme.captionStyle == CAPTION_AQUA)
    {
        DrawShade(rect, 8.0f, theme.buttonShade, 1.0f);
        m_canvas.FrameRound(rect, 8.0f, theme.buttonEdge, 1.0f);
        return;
    }

    UINT32 back = 0xFFFFFF;
    float shadow = 0.07f;
    if (theme.dark)
    {
        back = MixColor(theme.toolBack, 0xFFFFFF, 0.07f);
        shadow = 0.25f;
    }
    else if (theme.captionStyle != CAPTION_MAC)
    {
        back = MixColor(theme.background, 0xFFFFFF, 0.5f);
    }
    m_canvas.FillAlpha(D2D1::RectF(rect.left, rect.top + 1.5f, rect.right, rect.bottom + 1.5f), 8.0f, 0x000000, shadow);
    m_canvas.FillRound(rect, 8.0f, back);
    m_canvas.FrameRound(rect, 8.0f, theme.border, 1.0f);
}

void CUi::EndGroup(float x)
{
    m_openGroup.right = x;
    if (m_group >= static_cast<int>(m_groups.size()))
    {
        m_groups.resize(m_group + 1);
    }

    ToolGroup& known = m_groups[m_group];
    if (std::abs(known.left - m_openGroup.left) > 0.5f || std::abs(known.right - x) > 0.5f || (known.buttons == 0) != (m_openGroup.buttons == 0))
    {
        // 묶음의 폭이 달라졌으니 바탕을 맞춰 한 번 더 그린다
        m_canvas.RequestFrame();
    }
    known = m_openGroup;
    m_openGroup = ToolGroup();
}

void CUi::ToolEnd(float x, float)
{
    if (HasToolBack())
    {
        EndGroup(x);
    }
    m_group = -1;
}

// 콤보 오른쪽 끝의 펼침 단추. 테마마다 가장 달라 보이는 부분이다.
void CUi::DrawComboButton(const D2D1_RECT_F& rect, float corner, UINT32 edge)
{
    const Theme& theme = GetTheme();
    float middle = (rect.top + rect.bottom) / 2.0f;
    D2D1_RECT_F button = D2D1::RectF(rect.right - 18.0f, rect.top + 2.0f, rect.right - 2.0f, rect.bottom - 2.0f);

    switch (theme.captionStyle)
    {
    case CAPTION_CLASSIC:
        m_canvas.FillRect(button, theme.panel);
        DrawBevel(button, true);
        SolidIcon(ICON_TRIANGLE, button.left, middle - 8.0f, 0x000000);
        return;
    case CAPTION_LUNA:
        button = D2D1::RectF(rect.right - 18.0f, rect.top + 1.5f, rect.right - 1.5f, rect.bottom - 1.5f);
        m_canvas.FillShade(button, 2.0f, 0xE6EEFC, 0xAEC8F7);
        m_canvas.FrameRound(button, 2.0f, 0xB4C8EE, 1.0f);
        Icon(ICON_CHEVRON_DOWN, button.left + 0.5f, middle - 8.5f, 0x4D6185, 2.0f);
        return;
    case CAPTION_AERO:
        SolidIcon(ICON_TRIANGLE, rect.right - 19.0f, middle - 8.0f, 0x333333);
        return;
    case CAPTION_AQUA:
        m_canvas.PushClip(D2D1::RectF(rect.right - 20.0f, rect.top, rect.right, rect.bottom));
        DrawShade(rect, corner, theme.primaryShade, 1.0f);
        m_canvas.PopClip();
        m_canvas.FillRect(D2D1::RectF(rect.right - 20.0f, rect.top + 1.0f, rect.right - 19.0f, rect.bottom - 1.0f), theme.primaryEdge);
        m_canvas.FrameRound(rect, corner, edge, 1.0f);
        Icon(ICON_CHEVRON_BOTH, rect.right - 18.5f, middle - 8.0f, 0x10304F, 1.7f);
        return;
    case CAPTION_MAC:
        button = D2D1::RectF(rect.right - 20.0f, rect.top + 3.0f, rect.right - 3.0f, rect.bottom - 3.0f);
        m_canvas.FillRound(button, 4.5f, theme.accent);
        Icon(ICON_CHEVRON_BOTH, button.left + 0.5f, middle - 8.0f, 0xFFFFFF, 1.6f);
        return;
    default:
        Icon(ICON_CHEVRON_DOWN, rect.right - 19.0f, middle - 8.5f, theme.muted);
        return;
    }
}

void CUi::Combo(const D2D1_RECT_F& rect, const std::wstring& text, int command, int value, const std::wstring& tip)
{
    const Theme& theme = GetTheme();
    float corner = std::min(theme.corner, 6.0f);
    UINT32 edge = theme.border;
    UINT32 back = theme.panel;

    if (theme.captionStyle == CAPTION_LUNA)
    {
        edge = 0x7F9DB9;
        back = 0xFFFFFF;
        corner = 0.0f;
    }
    if (theme.captionStyle == CAPTION_AERO)
    {
        edge = 0x8E9BAA;
    }
    if (IsHot(rect))
    {
        edge = theme.accent;
    }
    if (theme.bevel)
    {
        back = theme.background;
    }
    if (theme.captionStyle == CAPTION_AERO || theme.captionStyle == CAPTION_AQUA)
    {
        DrawShade(rect, corner, theme.buttonShade, 1.0f);
        if (theme.captionStyle == CAPTION_AERO && IsHot(rect))
        {
            DrawShade(rect, corner, theme.hoverShade, 1.0f);
        }
        m_canvas.FrameRound(rect, corner, edge, 1.0f);
    }
    else
    {
        if (theme.captionStyle == CAPTION_MAC)
        {
            back = 0xFFFFFF;
            if (theme.dark)
            {
                back = 0x4A4A4D;
            }
            edge = theme.border;
            m_canvas.FillAlpha(D2D1::RectF(rect.left, rect.top + 1.0f, rect.right, rect.bottom + 1.0f), corner, 0x000000, 0.10f);
        }
        Field(rect, corner, back, edge);
    }
    DrawComboButton(rect, corner, edge);
    DrawRipple(rect, corner);
    m_canvas.DrawText(text, D2D1::RectF(rect.left + 9.0f, rect.top, rect.right - 21.0f, rect.bottom), FONT_UI, 12.5f, TEXT_LEFT, theme.text);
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
        if (theme.captionStyle == CAPTION_MAC)
        {
            UINT32 back = 0xFFFFFF;
            if (theme.dark)
            {
                back = 0x4A4A4D;
            }
            m_canvas.FillAlpha(D2D1::RectF(rect.left, rect.top + 1.0f, rect.right, rect.bottom + 1.0f), corner, 0x000000, 0.10f);
            m_canvas.FillRound(rect, corner, back);
        }
        else if (theme.buttonBack != NO_COLOR)
        {
            m_canvas.FillRound(rect, corner, theme.buttonBack);
        }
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
    if (theme.bevel || theme.captionStyle == CAPTION_LUNA || theme.captionStyle == CAPTION_AERO)
    {
        // 옛 Windows 의 체크칸은 켜져도 바탕이 희고 표시만 생긴다
        UINT32 mark = 0x000000;
        box = D2D1::RectF(x + 1.0f, y + 4.0f, x + 15.0f, y + 18.0f);
        if (theme.captionStyle == CAPTION_LUNA)
        {
            mark = 0x21A121;
            edge = 0x1C5180;
        }
        if (theme.captionStyle == CAPTION_AERO)
        {
            mark = 0x4A5F97;
        }
        Field(box, 0.0f, 0xFFFFFF, edge);
        if (checked)
        {
            Icon(ICON_CHECK, x, y + 3.0f, mark, 2.2f);
        }
    }
    else if (theme.captionStyle == CAPTION_AQUA)
    {
        const Shade* shade = &theme.buttonShade;
        if (checked)
        {
            shade = &theme.primaryShade;
        }
        DrawShade(box, corner, *shade, 1.0f);
        m_canvas.FrameRound(box, corner, theme.buttonEdge, 1.0f);
        if (checked)
        {
            Icon(ICON_CHECK, x, y + 3.0f, 0x10304F, 2.2f);
        }
    }
    else if (checked)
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

    if (rect.bottom <= rect.top || rect.right <= rect.left)
    {
        return;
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
        bool isSelected = static_cast<int>(i) == selected;
        UINT32 front = ui.RowFace(line, isSelected, ui.IsHot(line) && !row.isTitle);
        if (row.mark != NO_COLOR)
        {
            canvas.FillRound(D2D1::RectF(rect.left + 2.0f, y + 4.0f, rect.left + 5.0f, y + GRID_ROW - 4.0f), std::min(theme.corner, 1.5f), row.mark);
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

            // 진한 바탕의 고른 줄에서는 모든 칸을 같은 색으로 쓴다
            if (front != theme.text)
            {
                color = front;
            }

            // 뒤 칸이 모두 비었으면 그 자리까지 쓴다
            size_t end = c + 1;
            while (end < columns.size() && end < row.cells.size() && row.cells[end].empty())
            {
                ++end;
            }
            if (c == 0 && row.icon != ICON_NONE)
            {
                const float SPACE = 4.0f;
                size_t start = std::min(row.cells[0].find_first_not_of(L' '), row.cells[0].size());
                float iconLeft = lefts[0] + 7.0f + start * SPACE;
                if (front != theme.text)
                {
                    ui.Icon(row.icon, iconLeft, y + 3.0f, front);
                }
                else
                {
                    ui.ColorIcon(row.icon, iconLeft, y + 3.0f);
                }
                canvas.DrawText(row.cells[0].substr(start), D2D1::RectF(iconLeft + 21.0f, y, lefts[end] - 4.0f, y + GRID_ROW), font, 12.0f, TEXT_LEFT, color);
                continue;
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
