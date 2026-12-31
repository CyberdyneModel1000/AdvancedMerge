// CLogoScene 의 구현

#include "Logo.h"

#include <algorithm>
#include <cmath>

static const wchar_t LOGO_TEXT[] = L"AdvancedMerge";
static const float PI = 3.14159265f;

// 장면이 바뀌는 때(초)
static const float TIME_GATHER = 2.4f;
static const float TIME_BURST = 4.3f;
static const float TIME_FORMED = 5.7f;
static const float TIME_LEAVE = 14.0f;
static const float TIME_END = 15.6f;

// 양쪽에서 흘러오는 코드 조각의 수와, 그 가운데 글자로 그리는 것의 간격
static const int PIECE_COUNT = 620;
static const int WORD_STEP = 17;

struct LogoColors
{
    UINT32 left = 0;
    UINT32 right = 0;
    UINT32 merged = 0;
    float strength = 1.0f;
};

// 밝은 테마에서는 맑고 밝은 색을, 어두운 테마에서는 가라앉은 색을 쓴다
static LogoColors GetLogoColors(const Theme& theme)
{
    LogoColors colors;

    if (theme.dark)
    {
        colors.left = 0xC9743C;
        colors.right = 0x3A86CC;
        colors.merged = 0x8E78D8;
        colors.strength = 0.80f;
    }
    else
    {
        colors.left = 0xFF9A52;
        colors.right = 0x3BA4FA;
        colors.merged = 0x9A7BFF;
        colors.strength = 0.95f;
    }
    return colors;
}

// 0 과 1 사이에서 부드럽게 시작하고 부드럽게 멈춘다
static float Smooth(float ratio)
{
    ratio = std::clamp(ratio, 0.0f, 1.0f);
    return ratio * ratio * (3.0f - 2.0f * ratio);
}

static float Mix(float from, float to, float ratio)
{
    return from + (to - from) * ratio;
}

static UINT32 MixColor(UINT32 from, UINT32 to, float ratio)
{
    // 색을 촘촘하게 나누면 붓이 끝없이 늘어난다. 열여섯 단계면 눈으로 구분되지 않는다.
    int step = static_cast<int>(std::clamp(ratio, 0.0f, 1.0f) * 16.0f + 0.5f);
    UINT32 result = 0;

    for (int shift = 0; shift <= 16; shift += 8)
    {
        int a = (from >> shift) & 0xFF;
        int b = (to >> shift) & 0xFF;
        result |= static_cast<UINT32>(a + (b - a) * step / 16) << shift;
    }
    return result;
}

// 언제 그려도 같은 모습이 나오도록 직접 만든 난수를 쓴다
static float NextRandom(UINT32& seed)
{
    seed = seed * 1664525u + 1013904223u;
    return ((seed >> 8) & 0xFFFF) / 65535.0f;
}

CLogoScene::CLogoScene(CCanvas& canvas, const Settings& settings) : m_canvas(canvas), m_settings(settings)
{
}

void CLogoScene::Restart()
{
    m_time = 0.0f;
}

// 글자 모양을 만들고, 그 안쪽을 고르게 덮는 점을 골라 조각마다 하나씩 나눠 준다
void CLogoScene::Build(float size)
{
    static const wchar_t* const words[] =
    {
        L"if (left)", L"return", L"{", L"}", L"int", L"++", L"class", L"+ line", L"- line", L"void", L"for (;;)", L"==", L"diff", L"#include", L"auto", L"merge();"
    };
    std::vector<D2D1_POINT_2F> points;
    UINT32 seed = 20270101;

    m_size = size;
    m_pieces.clear();
    m_shape = m_canvas.CreateTextShape(LOGO_TEXT, size, m_width, m_height);
    if (m_shape.Get() == nullptr)
    {
        return;
    }

    // 점이 조각 수보다 넉넉해질 때까지 간격을 좁힌다
    float step = size / 7.0f;
    while (points.size() < static_cast<size_t>(PIECE_COUNT) && step > 1.0f)
    {
        points.clear();
        for (float y = -m_height; y < m_height * 0.4f; y += step)
        {
            for (float x = 0.0f; x < m_width; x += step)
            {
                BOOL inside = FALSE;
                m_shape->FillContainsPoint(D2D1::Point2F(x, y), nullptr, &inside);
                if (inside)
                {
                    points.push_back(D2D1::Point2F(x, y));
                }
            }
        }
        step *= 0.88f;
    }

    for (int i = 0; i < PIECE_COUNT && !points.empty(); ++i)
    {
        Piece piece;

        // 양쪽 모두 코드처럼 보이도록 줄을 맞추고, 들여쓰기와 길이를 다르게 한다
        float line = std::floor(NextRandom(seed) * 26.0f);
        float indent = std::floor(NextRandom(seed) * 5.0f) * 0.016f;
        piece.side = 1.0f;
        if (i % 2 == 0)
        {
            piece.side = -1.0f;
        }
        piece.startX = 0.02f + indent + std::floor(NextRandom(seed) * 7.0f) * 0.042f;
        piece.startY = (line + 0.5f) / 26.0f;
        piece.length = 8.0f + NextRandom(seed) * 26.0f;
        piece.phase = NextRandom(seed);

        D2D1_POINT_2F target = points[static_cast<size_t>(i) * points.size() / PIECE_COUNT];
        piece.targetX = target.x - m_width / 2.0f;
        piece.targetY = target.y + m_height * 0.36f;
        if (i % WORD_STEP == 0)
        {
            piece.word = words[(i / WORD_STEP) % ARRAYSIZE(words)];
        }
        m_pieces.push_back(piece);
    }
}

// 어느 때에 조각이 놓일 자리
D2D1_POINT_2F CLogoScene::GetPlace(const Piece& piece, const D2D1_RECT_F& area, float centerX, float centerY, float time) const
{
    float width = area.right - area.left;
    float height = area.bottom - area.top;
    float wave = std::sin(time * 2.1f + piece.startY * 9.0f + piece.startX * 14.0f);

    // 처음 자리. 바깥에서 밀려 들어와 물결처럼 일렁인다.
    float arrive = 1.0f - Smooth(time / 1.3f - piece.phase * 0.35f);
    float edge = area.left + piece.startX * width;
    if (piece.side > 0.0f)
    {
        edge = area.right - piece.startX * width - piece.length;
    }
    float startX = edge + piece.side * arrive * width * 0.35f + wave * 9.0f - piece.side * std::min(time, TIME_GATHER) * width * 0.012f;
    float startY = area.top + piece.startY * height + std::sin(time * 1.7f + piece.startX * 22.0f + piece.side) * 8.0f;
    if (time <= TIME_GATHER)
    {
        return D2D1::Point2F(startX, startY);
    }

    // 가운데를 돌면서 빨려 들어간다. 가까울수록 빨리 돌아야 소용돌이로 보인다.
    float gather = Smooth((time - TIME_GATHER - piece.phase * 0.35f) / (TIME_BURST - TIME_GATHER - 0.35f));
    float angle = gather * gather * PI * 3.4f;
    float reach = (1.0f - gather) + 0.10f * std::sin(gather * PI);
    float fromX = startX - centerX;
    float fromY = startY - centerY;
    float x = centerX + (fromX * std::cos(angle) - fromY * std::sin(angle)) * reach;
    float y = centerY + (fromX * std::sin(angle) + fromY * std::cos(angle) * 0.86f) * reach;
    if (time <= TIME_BURST)
    {
        return D2D1::Point2F(x, y);
    }

    // 한 점에서 터져 나와 글자의 제자리로 간다. 가운데 글자부터 자리를 잡는다.
    float reachOut = std::abs(piece.targetX) / std::max(1.0f, m_width);
    float form = GetEase(EASE_ELASTIC, (time - TIME_BURST - reachOut * 0.35f) / 1.05f);
    float twist = (1.0f - std::min(1.0f, form)) * PI * 1.2f * piece.side;
    float targetX = piece.targetX * std::cos(twist) - piece.targetY * std::sin(twist) * 2.0f;
    float targetY = piece.targetX * std::sin(twist) * 0.45f + piece.targetY * std::cos(twist);
    x = centerX + targetX * form;
    y = centerY + targetY * form;
    if (time <= TIME_LEAVE)
    {
        return D2D1::Point2F(x, y);
    }

    // 다시 양쪽으로 흩어져 처음으로 이어진다
    float leave = Smooth((time - TIME_LEAVE) / (TIME_END - TIME_LEAVE));
    return D2D1::Point2F(x + piece.side * leave * leave * width * 0.75f, y + (startY - y) * leave);
}

void CLogoScene::DrawPieces(const D2D1_RECT_F& area, float centerX, float centerY, float time)
{
    const float TRAIL = 0.035f;
    const Theme& theme = m_settings.GetTheme();
    LogoColors colors = GetLogoColors(theme);
    float merged = Smooth((time - TIME_GATHER) / (TIME_BURST - TIME_GATHER));

    for (const Piece& piece : m_pieces)
    {
        D2D1_POINT_2F place = GetPlace(piece, area, centerX, centerY, time);
        D2D1_POINT_2F before = GetPlace(piece, area, centerX, centerY, std::max(0.0f, time - TRAIL));
        float moveX = place.x - before.x;
        float moveY = place.y - before.y;
        float speed = std::sqrt(moveX * moveX + moveY * moveY);

        // 처음에는 가로로 누운 코드 줄이고, 빨라질수록 나아가는 방향으로 눕는다
        float turn = std::min(1.0f, speed / 7.0f);
        float length = Mix(piece.length, 7.0f, merged);
        float dirX = 1.0f;
        float dirY = 0.0f;
        if (speed > 0.5f)
        {
            dirX = Mix(1.0f, std::abs(moveX) / speed, turn);
            dirY = moveY / speed * turn;
            if (moveX < 0.0f)
            {
                dirY = -dirY;
            }
            length += std::min(26.0f, speed * 0.9f) * turn;
        }

        // 왼쪽 색과 오른쪽 색이 가운데에서 섞인다
        UINT32 color = colors.left;
        if (piece.side > 0.0f)
        {
            color = colors.right;
        }
        float mix = merged * 0.75f;
        if (time > TIME_BURST)
        {
            float position = std::clamp(piece.targetX / std::max(1.0f, m_width) + 0.5f, 0.0f, 1.0f);
            color = MixColor(colors.left, colors.right, position);
            mix = 0.35f * std::sin(position * PI);
        }
        color = MixColor(color, colors.merged, mix);

        float shimmer = 0.72f + 0.28f * std::sin(time * 3.0f + piece.phase * 6.28f + piece.startX * 9.0f);
        float alpha = colors.strength * shimmer * std::min(1.0f, time * 1.4f);

        // 글자가 제 모습을 갖추면 조각은 그 안으로 스며든다
        if (time > TIME_BURST + 0.9f)
        {
            alpha *= 1.0f - 0.92f * Smooth((time - TIME_BURST - 0.9f) / 0.8f);
        }
        if (time > TIME_LEAVE)
        {
            float leave = (time - TIME_LEAVE) / (TIME_END - TIME_LEAVE);
            alpha = colors.strength * shimmer * std::sin(std::min(1.0f, leave) * PI);
        }
        if (alpha < 0.02f)
        {
            continue;
        }

        float wordShare = 0.0f;
        if (piece.word != nullptr)
        {
            wordShare = 1.0f - Smooth((merged - 0.55f) / 0.4f);
        }
        if (wordShare > 0.02f && time < TIME_BURST)
        {
            m_canvas.DrawFaded(piece.word, place.x, place.y - 9.0f, FONT_CODE, 13.0f, color, alpha * wordShare);
            continue;
        }
        m_canvas.DrawStroke(place.x, place.y, place.x + dirX * length, place.y + dirY * length, color, 2.6f, alpha);
    }

    // 모두 모인 순간의 빛과, 터질 때 퍼지는 고리
    float glow = 0.0f;
    if (time > TIME_BURST - 1.1f && time < TIME_BURST + 0.7f)
    {
        glow = std::sin((time - TIME_BURST + 1.1f) / 1.8f * PI);
    }
    for (int i = 0; i < 14 && glow > 0.0f; ++i)
    {
        m_canvas.FillCircle(centerX, centerY, m_size * (0.2f + i * 0.11f) * (0.5f + glow * 0.7f), colors.merged, 0.045f * glow);
    }
    for (float delay : { 0.0f, 0.12f, 0.26f })
    {
        float ring = (time - TIME_BURST - delay) / 1.1f;
        if (ring > 0.0f && ring < 1.0f)
        {
            float open = GetEase(EASE_OUT, ring);
            m_canvas.FrameCircle(centerX, centerY, m_width * 0.72f * open, colors.merged, Mix(5.0f, 1.0f, ring), 0.5f * (1.0f - ring) * colors.strength);
        }
    }
}

void CLogoScene::DrawLetters(float centerX, float centerY, float time)
{
    LogoColors colors = GetLogoColors(m_settings.GetTheme());
    float show = Smooth((time - TIME_BURST - 0.75f) / 0.8f) * (1.0f - Smooth((time - TIME_LEAVE) / 0.7f));

    if (show <= 0.0f || m_shape.Get() == nullptr)
    {
        return;
    }

    // 자리를 잡는 순간 한 번 크게 부풀었다가 제 크기로 돌아온다
    float grow = 1.0f + 0.10f * (1.0f - GetEase(EASE_ELASTIC, (time - TIME_BURST - 0.75f) / 0.9f));
    float left = centerX - m_width / 2.0f;
    float base = centerY + m_height * 0.36f;

    m_canvas.PushMove(left, base, grow, grow, m_width / 2.0f, -m_height * 0.36f);

    // 강조되는 동안 글자 둘레가 은은하게 빛난다
    float flash = std::max(0.0f, 1.0f - (time - TIME_FORMED) / 1.6f);
    if (time < TIME_FORMED)
    {
        flash = show;
    }
    for (int half = 0; half < 2; ++half)
    {
        // 두 색을 바로 이으면 가운데가 잿빛이 된다. 가운데에 섞인 색을 두고 반씩 나누어 칠한다.
        float middle = m_width / 2.0f;
        float from = half * middle;
        D2D1_RECT_F area = D2D1::RectF(from, -m_size * 1.5f, from + middle, m_size);
        UINT32 first = colors.left;
        UINT32 second = colors.merged;
        if (half == 0)
        {
            area.left -= m_size;
        }
        else
        {
            area.right += m_size;
            first = colors.merged;
            second = colors.right;
        }
        m_canvas.PushClip(area);
        for (float width : { 14.0f, 8.0f, 4.0f })
        {
            m_canvas.FrameShape(m_shape.Get(), from, from + middle, first, second, width, 0.13f * show * (0.25f + 0.75f * flash));
        }
        m_canvas.FillShape(m_shape.Get(), from, from + middle, first, second, show);
        m_canvas.PopClip();
    }

    // 빛줄기가 글자 위를 지나간다. 밝은 바탕에서는 흰빛이 글자를 지우므로 짙은 빛으로 바꾼다.
    const int SLICES = 14;
    float pass = std::fmod(time - TIME_FORMED + 0.45f, 2.9f) / 1.15f;
    UINT32 light = colors.merged;
    if (m_settings.GetTheme().dark)
    {
        light = 0xFFFFFF;
    }
    for (int i = 0; i < SLICES && time > TIME_FORMED - 0.45f && pass < 1.0f; ++i)
    {
        float slice = m_width * 0.022f;
        float left = Mix(-m_width * 0.35f, m_width, pass) + i * slice;
        float strength = std::sin((i + 0.5f) / SLICES * PI);
        m_canvas.PushClip(D2D1::RectF(left, -m_size * 1.5f, left + slice, m_size));
        m_canvas.FillShape(m_shape.Get(), 0.0f, m_width, light, light, 0.75f * strength * show);
        m_canvas.PopClip();
    }
    m_canvas.PopMove();
}

void CLogoScene::Draw(const D2D1_RECT_F& area, float centerY, bool active)
{
    const float LARGEST = 82.0f;
    double now = GetMotionTime();
    float centerX = (area.left + area.right) / 2.0f;
    float size = std::floor(std::min(LARGEST, (area.right - area.left) / 9.5f));

    if (size != m_size || m_shape.Get() == nullptr)
    {
        Build(size);
    }

    // 창이 뒤로 가면 시간이 멈춘다. 그동안 그래픽 카드도 쉰다.
    if (active)
    {
        m_time += static_cast<float>(std::min(50.0, now - m_last) / 1000.0);
    }
    m_last = now;

    if (m_settings.motion == MOTION_OFF)
    {
        DrawLetters(centerX, centerY, TIME_LEAVE - 0.5f);
        return;
    }
    if (m_settings.motion == MOTION_SIMPLE && m_time > TIME_LEAVE - 0.5f)
    {
        // 한 번만 보여 주고 글자를 남겨 둔다
        m_time = TIME_LEAVE - 0.5f;
        active = false;
    }
    if (m_time >= TIME_END)
    {
        m_time = 0.0f;
    }

    m_canvas.PushClip(area);
    DrawPieces(area, centerX, centerY, m_time);
    DrawLetters(centerX, centerY, m_time);
    m_canvas.PopClip();
    if (active)
    {
        m_canvas.RequestFrame();
    }
}
