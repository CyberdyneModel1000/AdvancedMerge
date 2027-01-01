// CLogoScene 의 구현

#include "Logo.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

static const wchar_t LOGO_TEXT[] = L"AdvancedMerge";
static const float PI = 3.14159265f;

// 장면의 좌표로 적은 편집기 창의 크기
static const float LINE_HEIGHT = 18.4f;
static const float BAR_HEIGHT = 8.2f;
static const float CHAR_WIDTH = 8.0f;
static const float HEAD_HEIGHT = 34.0f;
static const float GUTTER = 42.0f;
static const float WINDOW_WIDTH = 57.0f * CHAR_WIDTH + 68.0f;
static const float SCENE_WIDTH = 1240.0f;
static const float SCENE_HEIGHT = 600.0f;
static const float TITLE_WIDTH = 1040.0f;
static const int ROW_COUNT = 27;

// 제목 글자를 가로로 나눈 결의 수. 코드 줄이 이 결로 모인다.
static const int GRAIN_COUNT = 10;

// 장면이 바뀌는 때(초). 다가가기, 끼어들기, 모이기, 글자가 됨
static const float TIME_MEET = 2.9f;
static const float TIME_OPEN = 3.75f;
static const float ROW_DELAY = 0.075f;
static const float TIME_DONE = TIME_OPEN + ROW_COUNT * ROW_DELAY + 0.7f;
static const float TIME_OUT = TIME_DONE + 0.7f;
static const float TIME_TITLE = TIME_OUT + 1.35f;

// 빛이 글자를 두 번 지나간 뒤에 쉰다
static const float TIME_REST = TIME_TITLE + 6.6f;
static const double REST_LENGTH = 25000.0;

enum BarKind
{
    BAR_TEXT,
    BAR_KEYWORD,
    BAR_TYPE,
    BAR_STRING,
    BAR_NUMBER,
    BAR_COMMENT,
    BAR_FUNCTION,
    BAR_MARK
};

struct CodeLine
{
    wchar_t tag;

    // 왼쪽 파일, 오른쪽 파일, 합친 결과의 막대. "시작 끝 종류" 가 이어진다.
    const char* left;
    const char* right;
    const char* merged;
};

// MergeEngine.cpp 에 있을 법한 코드 한 조각을 막대로 바꾼 것
static const CodeLine CODE[ROW_COUNT] =
{
    { L'=', "0 8 1 9 24 3", "0 8 1 9 24 3", "0 8 1 9 24 3" },
    { L'=', "", "", "" },
    { L'=', "0 2 5 3 5 5 6 14 5 15 19 5 20 24 5 25 31 5 32 38 5", "0 2 5 3 5 5 6 14 5 15 19 5 20 24 5 25 31 5 32 38 5", "0 2 5 3 5 5 6 14 5 15 19 5 20 24 5 25 31 5 32 38 5" },
    { L'=', "0 4 1 5 19 2 19 25 6 25 35 2 36 41 0 42 52 2 53 59 0", "0 4 1 5 19 2 19 25 6 25 35 2 36 41 0 42 52 2 53 59 0", "0 4 1 5 19 2 19 25 6 25 35 2 36 41 0 42 52 2 53 59 0" },
    { L'=', "0 1 7", "0 1 7", "0 1 7" },
    { L'L', "4 9 2 9 19 2 20 26 6 26 34 0", "", "4 9 2 9 19 2 20 26 6 26 34 0" },
    { L'=', "4 8 1 9 15 0 16 17 7 18 25 0 25 33 6 33 38 0 39 46 0", "4 8 1 9 15 0 16 17 7 18 25 0 25 33 6 33 38 0 39 46 0", "4 8 1 9 15 0 16 17 7 18 25 0 25 33 6 33 38 0 39 46 0" },
    { L'*', "4 10 1 11 16 0 17 18 7 19 21 4", "4 10 1 11 16 0 17 18 7 19 26 0 26 30 6 30 33 7", "4 10 1 11 16 0 17 18 7 19 26 0 26 30 6 30 33 7" },
    { L'=', "", "", "" },
    { L'=', "4 7 1 8 14 7 15 25 2 26 31 0 32 33 7 34 41 0", "4 7 1 8 14 7 15 25 2 26 31 0 32 33 7 34 41 0", "4 7 1 8 14 7 15 25 2 26 31 0 32 33 7 34 41 0" },
    { L'=', "4 5 7", "4 5 7", "4 5 7" },
    { L'R', "", "8 10 1 11 18 7 18 22 0 23 25 7 26 36 2", "8 10 1 11 18 7 18 22 0 23 25 7 26 36 2" },
    { L'R', "", "8 9 7", "8 9 7" },
    { L'R', "", "12 21 0 21 28 6 28 33 0 34 41 0", "12 21 0 21 28 6 28 33 0 34 41 0" },
    { L'R', "", "12 21 1", "12 21 1" },
    { L'R', "", "8 9 7", "8 9 7" },
    { L'L', "8 10 1 11 23 7 23 30 0", "", "8 10 1 11 23 7 23 30 0" },
    { L'L', "8 9 7", "", "8 9 7" },
    { L'L', "12 24 0 24 34 6 34 41 0", "", "12 24 0 24 34 6 34 41 0" },
    { L'L', "12 18 1 19 25 1", "", "12 18 1 19 25 1" },
    { L'L', "8 9 7", "", "8 9 7" },
    { L'*', "8 14 6 14 20 0 21 32 2", "8 14 6 14 20 0 21 33 2", "8 14 6 14 20 0 21 28 6 28 33 0 33 36 7" },
    { L'=', "4 5 7", "4 5 7", "4 5 7" },
    { L'R', "", "4 13 0 13 26 6 26 31 0 31 41 0", "4 13 0 13 26 6 26 31 0 31 41 0" },
    { L'L', "4 10 0 10 17 6 17 24 3 25 28 3 29 37 3 38 45 0", "", "4 10 0 10 17 6 17 24 3 25 28 3 29 37 3 38 45 0" },
    { L'=', "4 10 1 11 20 0 20 24 6 24 27 7", "4 10 1 11 20 0 20 24 6 24 27 7", "4 10 1 11 20 0 20 24 6 24 27 7" },
    { L'=', "0 1 7", "0 1 7", "0 1 7" }
};

static float Smooth(float ratio)
{
    ratio = std::clamp(ratio, 0.0f, 1.0f);
    return ratio * ratio * (3.0f - 2.0f * ratio);
}

// Smooth 보다 더 천천히 시작하고 더 천천히 멈춘다
static float Soft(float ratio)
{
    ratio = std::clamp(ratio, 0.0f, 1.0f);
    return ratio * ratio * ratio * (ratio * (6.0f * ratio - 15.0f) + 10.0f);
}

static float OutCubic(float ratio)
{
    float rest = 1.0f - std::clamp(ratio, 0.0f, 1.0f);
    return 1.0f - rest * rest * rest;
}

static float Mix(float from, float to, float ratio)
{
    return from + (to - from) * ratio;
}

// time 이 from 에서 to 까지 가는 동안 0 에서 1 이 된다
static float Segment(float time, float from, float to)
{
    return std::clamp((time - from) / (to - from), 0.0f, 1.0f);
}

// 끝에서 살짝 넘어갔다가 돌아온다. damp 가 작을수록, speed 가 클수록 많이 튕긴다.
static float Spring(float seconds, float damp, float speed)
{
    if (seconds <= 0.0f)
    {
        return 0.0f;
    }
    return 1.0f - std::exp(-damp * seconds) * (std::cos(speed * seconds) + damp / speed * std::sin(speed * seconds));
}

struct LogoColors
{
    UINT32 left = 0;
    UINT32 right = 0;
    UINT32 merged = 0;
};

static LogoColors GetLogoColors(const Theme& theme)
{
    LogoColors colors;

    colors.left = 0xF0803C;
    colors.right = 0x2F8FF0;
    colors.merged = 0x7F66F0;
    if (theme.dark)
    {
        colors.left = 0xFF9A5C;
        colors.right = 0x4EA8FF;
        colors.merged = 0x9D86FF;
    }
    if (theme.plainIcon)
    {
        // 색 수가 적은 테마에서는 그 테마의 색만 쓴다
        colors.left = theme.muted;
        colors.right = theme.accent;
        colors.merged = MixColor(theme.muted, theme.accent, 0.5f);
    }
    return colors;
}

CLogoScene::CLogoScene(CCanvas& canvas, const Settings& settings) : m_canvas(canvas), m_settings(settings)
{
}

void CLogoScene::BuildRows()
{
    int rightCount = 0;

    for (const CodeLine& line : CODE)
    {
        Row row;
        const char* texts[] = { line.left, line.right, line.merged };
        std::vector<Bar>* lists[] = { &row.left, &row.right, &row.merged };

        row.tag = line.tag;
        if (line.tag != L'R')
        {
            row.leftLine = m_leftCount;
            ++m_leftCount;
        }
        if (line.tag != L'L')
        {
            row.rightLine = rightCount;
            ++rightCount;
        }
        for (int i = 0; i < 3; ++i)
        {
            char* next = const_cast<char*>(texts[i]);
            while (*next != '\0')
            {
                Bar bar;
                bar.from = strtof(next, &next);
                bar.to = strtof(next, &next);
                bar.kind = strtol(next, &next, 10);
                lists[i]->push_back(bar);
            }
        }
        m_rows.push_back(row);
    }
}

void CLogoScene::BuildTitle(float width)
{
    const float SAMPLE = 60.0f;

    // 먼저 작게 만들어 폭을 재고, 원하는 폭이 되는 크기로 다시 만든다
    m_wanted = width;
    m_canvas.CreateTextShape(LOGO_TEXT, SAMPLE, m_width, m_height);
    if (m_width <= 0.0f)
    {
        return;
    }
    m_size = SAMPLE * width / m_width;
    m_shape = m_canvas.CreateTextShape(LOGO_TEXT, m_size, m_width, m_height);
}

D2D1_RECT_F CLogoScene::ToScreen(float x, float y, float width, float height) const
{
    float left = m_centerX + x * m_scale;
    float top = m_centerY + y * m_scale;

    return D2D1::RectF(left, top, left + width * m_scale, top + height * m_scale);
}

UINT32 CLogoScene::GetCodeColor(int kind) const
{
    const Theme& theme = m_settings.GetTheme();

    switch (kind)
    {
    case BAR_KEYWORD:
        return theme.keyword;
    case BAR_TYPE:
        return theme.type;
    case BAR_STRING:
        return theme.string;
    case BAR_NUMBER:
        return theme.number;
    case BAR_COMMENT:
        return theme.comment;
    case BAR_FUNCTION:
        return theme.function;
    case BAR_MARK:
        return theme.muted;
    default:
        return MixColor(theme.text, theme.background, 0.15f);
    }
}

// 제목의 왼쪽 끝(-1)에서 오른쪽 끝(1)까지의 색
UINT32 CLogoScene::GetAcross(float position) const
{
    LogoColors colors = GetLogoColors(m_settings.GetTheme());

    if (position < 0.0f)
    {
        return MixColor(colors.merged, colors.left, -position);
    }
    return MixColor(colors.merged, colors.right, position);
}

// 끼어들 자리가 벌어진 정도. 줄마다 조금씩 늦게 시작해 물결처럼 열린다.
float CLogoScene::GetOpening(int row, float time) const
{
    return Spring(time - TIME_OPEN - row * ROW_DELAY, 6.5f, 8.5f);
}

// 줄은 제 파일의 자리(line)에서 합친 뒤의 자리(row)로 옮겨 간다
float CLogoScene::GetRowY(const Frame& frame, int row, int line) const
{
    float place = Mix(static_cast<float>(line), static_cast<float>(row), GetOpening(row, frame.time));

    return frame.top + HEAD_HEIGHT + 9.0f + LINE_HEIGHT * (place + 0.5f);
}

// 둥근 모서리, 창 단추, 이름만 있는 담백한 편집기 창
void CLogoScene::DrawWindow(float x, float y, float width, float height, const std::wstring& name, float alpha)
{
    static const UINT32 LIGHTS[] = { 0xFF5F57, 0xFEBC2E, 0x28C840 };
    const Theme& theme = m_settings.GetTheme();
    float corner = 11.0f * m_scale;
    float shade = 0.012f;
    D2D1_RECT_F rect = ToScreen(x, y, width, height);
    D2D1_RECT_F head = ToScreen(x, y, width, HEAD_HEIGHT);

    if (alpha <= 0.005f)
    {
        return;
    }
    if (theme.dark)
    {
        shade = 0.035f;
    }

    // 흐릿한 그림자 대신 옅은 둥근 네모를 여러 겹 겹친다
    for (float spread = 26.0f; spread >= 2.0f; spread -= 4.0f)
    {
        float grow = spread * m_scale;
        float drop = 14.0f * m_scale;
        m_canvas.FillAlpha(D2D1::RectF(rect.left - grow, rect.top - grow + drop, rect.right + grow, rect.bottom + grow + drop), corner + grow, 0x000000, shade * alpha);
    }
    m_canvas.FillAlpha(rect, corner, theme.background, alpha);

    // 머리 부분은 위쪽만 둥글어야 하므로 아래로 더 큰 네모를 그리고 잘라 낸다
    m_canvas.PushClip(head);
    m_canvas.FillAlpha(D2D1::RectF(head.left, head.top, head.right, head.bottom + corner * 2.0f), corner, theme.bar, alpha);
    m_canvas.PopClip();
    m_canvas.FillAlpha(D2D1::RectF(head.left, head.bottom - 1.0f, head.right, head.bottom), 0.0f, theme.border, alpha);
    for (int i = 0; i < 3; ++i)
    {
        m_canvas.FillCircle(m_centerX + (x + 20.0f + i * 19.0f) * m_scale, (head.top + head.bottom) / 2.0f, 5.6f * m_scale, LIGHTS[i], alpha);
    }

    float size = std::max(9.0f, std::round(12.5f * m_scale));
    float textWidth = m_canvas.MeasureText(name, FONT_UI, size);
    m_canvas.DrawFaded(name, (head.left + head.right - textWidth) / 2.0f, (head.top + head.bottom) / 2.0f - size * 0.7f, FONT_UI, size, theme.muted, alpha);
    m_canvas.FrameAlpha(rect, corner, theme.border, 1.0f, alpha);
}

void CLogoScene::DrawBars(const std::vector<Bar>& bars, float x, float y, float alpha, float grow)
{
    float end = 0.0f;
    float strength = 0.62f;

    if (alpha <= 0.01f || bars.empty())
    {
        return;
    }
    if (m_settings.GetTheme().dark)
    {
        strength = 0.70f;
    }
    end = bars.back().to * grow;
    for (const Bar& bar : bars)
    {
        if (bar.from > end)
        {
            break;
        }

        float to = std::min(end, bar.to);
        float width = std::max(1.0f, (to - bar.from) * CHAR_WIDTH - 1.6f);
        D2D1_RECT_F rect = ToScreen(x + bar.from * CHAR_WIDTH, y - BAR_HEIGHT / 2.0f, width, BAR_HEIGHT);
        m_canvas.FillAlpha(rect, BAR_HEIGHT * 0.38f * m_scale, GetCodeColor(bar.kind), strength * alpha);
    }
}

// 고친 줄의 바탕과 왼쪽 끝의 짙은 띠
void CLogoScene::DrawBand(float x, float y, float width, UINT32 color, float alpha)
{
    if (alpha <= 0.01f)
    {
        return;
    }
    m_canvas.FillAlpha(ToScreen(x, y - LINE_HEIGHT / 2.0f, width, LINE_HEIGHT), 0.0f, color, alpha);
    m_canvas.FillAlpha(ToScreen(x, y - LINE_HEIGHT / 2.0f, 2.5f, LINE_HEIGHT), 0.0f, color, std::min(1.0f, alpha * 4.2f));
}

void CLogoScene::DrawNumber(float x, float y, int number, float alpha)
{
    float size = std::max(7.0f, std::round(10.0f * m_scale));
    std::wstring text = std::to_wstring(number);

    if (alpha <= 0.01f)
    {
        return;
    }
    float width = m_canvas.MeasureText(text, FONT_CODE, size);
    m_canvas.DrawFaded(text, m_centerX + x * m_scale - width, m_centerY + y * m_scale - size * 0.7f, FONT_CODE, size, m_settings.GetTheme().lineNumber, alpha);
}

void CLogoScene::DrawSide(const Frame& frame, bool isRight)
{
    LogoColors colors = GetLogoColors(m_settings.GetTheme());
    float start = 0.15f;
    float x = Mix(-300.0f, 0.0f, frame.meeting);
    float shown = 1.0f;
    UINT32 color = colors.left;
    std::wstring name = L"MergeEngine.cpp (내 PC)";
    float band = 0.15f;

    if (isRight)
    {
        start = 0.27f;
        x = -x;
        shown = 1.0f - frame.joined;
        color = colors.right;
        name = L"MergeEngine.cpp (서버)";
    }
    if (frame.joined > 0.5f)
    {
        name = L"MergeEngine.cpp";
    }
    if (m_settings.GetTheme().dark)
    {
        band = 0.13f;
    }

    // 처음에는 아래에서 살짝 떠오르며 나타난다
    float enter = Spring(frame.time - start, 6.5f, 7.0f);
    float alpha = std::clamp(enter * 1.4f, 0.0f, 1.0f);
    float drop = (1.0f - enter) * 46.0f;
    x -= frame.width / 2.0f;
    DrawWindow(x, frame.top + drop, frame.width, frame.height, name, alpha * (1.0f - frame.leave) * shown);

    m_canvas.PushClip(ToScreen(x - 40.0f, frame.top + drop, frame.width + 80.0f, frame.height));
    for (int i = 0; i < ROW_COUNT && frame.time < TIME_OUT; ++i)
    {
        const Row& row = m_rows[i];
        int line = row.leftLine;
        const std::vector<Bar>* bars = &row.left;
        if (isRight)
        {
            line = row.rightLine;
            bars = &row.right;
        }
        if (line < 0)
        {
            continue;
        }

        float y = GetRowY(frame, i, line) + drop;
        float begin = TIME_OPEN + i * ROW_DELAY;
        float typed = OutCubic(Segment(frame.time, 0.55f + line * 0.03f, 1.15f + line * 0.03f));
        float lit = Smooth(Segment(frame.time, 1.5f + line * 0.03f, 1.9f + line * 0.03f));
        float barAlpha = alpha * shown;
        float bandAlpha = band * lit * frame.calm * alpha;

        // 양쪽이 다르게 고친 줄은 합친 줄에 자리를 내주고 사라진다
        if (row.tag == L'*')
        {
            barAlpha = alpha * (1.0f - Smooth(Segment(frame.time, begin, begin + 0.35f)));
            bandAlpha *= 1.0f - Smooth(Segment(frame.time, begin + 0.2f, begin + 0.6f));
        }
        else if (row.tag != L'=')
        {
            barAlpha = alpha;
        }
        if (row.tag != L'=')
        {
            DrawBand(x + 1.0f, y, frame.width - 2.0f, color, bandAlpha);
        }
        if (isRight || frame.time < TIME_OPEN)
        {
            DrawNumber(x + GUTTER - 12.0f, y, line + 1, alpha * typed * shown);
        }
        DrawBars(*bars, x + GUTTER, y, barAlpha * typed, typed);
    }
    m_canvas.PopClip();
}

// 오른쪽 창이 사라진 뒤, 거기서 온 줄이 옆에서 밀려 들어와 자리를 잡는다
void CLogoScene::DrawInserted(const Frame& frame)
{
    LogoColors colors = GetLogoColors(m_settings.GetTheme());
    float x = -frame.width / 2.0f;

    m_canvas.PushClip(ToScreen(x - 40.0f, frame.top, frame.width + 120.0f, frame.height));
    for (int i = 0; i < ROW_COUNT; ++i)
    {
        const Row& row = m_rows[i];
        float begin = TIME_OPEN + i * ROW_DELAY;
        float shown = Smooth(Segment(frame.time, begin + 0.15f, begin + 0.5f));
        int line = row.leftLine;

        if (line < 0)
        {
            line = row.rightLine;
        }
        float y = GetRowY(frame, i, line);
        if (row.tag == L'R' && frame.joined >= 1.0f)
        {
            float opening = GetOpening(i, frame.time);
            float alpha = Mix(0.12f, 1.0f, Smooth(opening * 1.1f));
            DrawBand(x + 1.0f, y, frame.width - 2.0f, colors.right, 0.14f * frame.calm * alpha);
            DrawBars(row.right, x + GUTTER + (1.0f - opening) * 46.0f, y, alpha, 1.0f);
        }
        DrawNumber(x + GUTTER - 12.0f, y, i + 1, shown);
        if (row.tag == L'*')
        {
            DrawBand(x + 1.0f, y, frame.width - 2.0f, colors.merged, 0.17f * shown * frame.calm);
            DrawBars(row.merged, x + GUTTER, y, shown, 1.0f);
        }
    }
    m_canvas.PopClip();
}

// 다 합쳐진 결과를 위에서 아래로 한 번 훑는 빛
void CLogoScene::DrawSweep(const Frame& frame)
{
    const int SLICES = 12;
    const float TAIL = 90.0f;
    float ratio = Segment(frame.time, TIME_DONE - 0.1f, TIME_DONE + 0.75f);
    UINT32 color = GetLogoColors(m_settings.GetTheme()).merged;

    if (ratio <= 0.0f || ratio >= 1.0f)
    {
        return;
    }

    float x = -frame.width / 2.0f;
    float y = Mix(frame.top + HEAD_HEIGHT, frame.top + frame.height, Smooth(ratio));
    m_canvas.PushClip(ToScreen(x, frame.top + HEAD_HEIGHT, frame.width, frame.height - HEAD_HEIGHT));
    for (int i = 0; i < SLICES; ++i)
    {
        float step = TAIL / SLICES;
        m_canvas.FillAlpha(ToScreen(x, y - TAIL + i * step, frame.width, step), 0.0f, color, 0.17f * (i + 1) / SLICES);
    }
    m_canvas.FillAlpha(ToScreen(x, y, frame.width, 1.4f), 0.0f, color, 0.6f * std::sin(ratio * PI));
    m_canvas.PopClip();
}

// 창이 물러나면서 줄들이 제목의 결로 모인다
void CLogoScene::DrawGather(const Frame& frame, float ratio, float alpha)
{
    float full = m_width / m_scale;
    float high = m_height / m_scale;

    for (int i = 0; i < ROW_COUNT; ++i)
    {
        const std::vector<Bar>& bars = m_rows[i].merged;
        if (bars.empty())
        {
            continue;
        }

        // 가운데 줄이 먼저 움직인다
        float delay = 0.2f * std::abs(static_cast<float>(i) / ROW_COUNT - 0.5f) * 2.0f;
        float e = Soft(ratio * 1.2f - delay);
        int grain = i * GRAIN_COUNT / ROW_COUNT;
        float charWidth = Mix(CHAR_WIDTH, full / bars.back().to, e);
        float x = Mix(-frame.width / 2.0f + GUTTER, -full / 2.0f, e);
        float y = Mix(GetRowY(frame, i, i), ((grain + 0.5f) / GRAIN_COUNT - 0.5f) * high, e);
        float height = Mix(BAR_HEIGHT, high / GRAIN_COUNT * 0.58f, e);
        float fade = alpha * (1.0f - 0.6f * Smooth(Segment(ratio, 0.75f, 1.0f))) * 0.72f;

        for (const Bar& bar : bars)
        {
            float middle = std::clamp((x + (bar.from + bar.to) / 2.0f * charWidth) / (full / 2.0f), -1.0f, 1.0f);
            UINT32 color = MixColor(GetCodeColor(bar.kind), GetAcross(middle), Smooth(e * 1.3f));
            float width = std::max(1.0f, (bar.to - bar.from) * charWidth - 1.6f);
            m_canvas.FillAlpha(ToScreen(x + bar.from * charWidth, y - height / 2.0f, width, height), height * 0.42f * m_scale, color, fade);
        }
    }
}

// 두 색을 바로 이으면 가운데가 잿빛이 된다. 가운데에 섞인 색을 두고 반씩 나누어 칠한다.
void CLogoScene::FillTitle(float alpha)
{
    LogoColors colors = GetLogoColors(m_settings.GetTheme());
    float middle = m_width / 2.0f;

    m_canvas.PushClip(D2D1::RectF(-m_size, -m_size * 1.5f, middle, m_size));
    m_canvas.FillShape(m_shape.Get(), 0.0f, middle, colors.left, colors.merged, alpha);
    m_canvas.PopClip();
    m_canvas.PushClip(D2D1::RectF(middle, -m_size * 1.5f, m_width + m_size, m_size));
    m_canvas.FillShape(m_shape.Get(), middle, m_width, colors.merged, colors.right, alpha);
    m_canvas.PopClip();
}

void CLogoScene::DrawTitle(float show, float grow, float time)
{
    const int SLICES = 14;
    LogoColors colors = GetLogoColors(m_settings.GetTheme());
    float solid = Smooth(Segment(show, 0.55f, 1.0f));

    // 글자의 기준선. 대문자의 가운데가 장면의 가운데에 오게 한다.
    float base = m_size * 0.36f;

    if (show <= 0.0f || m_shape.Get() == nullptr)
    {
        return;
    }
    m_canvas.PushMove(m_centerX - m_width / 2.0f, m_centerY + base, grow, grow, m_width / 2.0f, -base);

    // 글자 둘레의 은은한 빛
    for (float width : { 12.0f, 7.0f, 3.5f })
    {
        m_canvas.FrameShape(m_shape.Get(), 0.0f, m_width, colors.left, colors.right, width, 0.05f * solid);
    }

    // 결마다 가운데에서 바깥으로 열리며 글자가 드러난다
    if (solid < 1.0f)
    {
        // g 의 아래로 내려온 부분까지 덮는다
        float top = -m_height * 1.15f;
        float step = (m_height * 1.15f + m_size * 0.28f) / GRAIN_COUNT;
        for (int i = 0; i < GRAIN_COUNT; ++i)
        {
            float delay = 0.05f * std::abs(i - GRAIN_COUNT / 2.0f + 0.5f);
            float half = m_width / 2.0f * OutCubic(Segment(show, delay, delay + 0.55f));
            m_canvas.PushClip(D2D1::RectF(m_width / 2.0f - half, top + i * step, m_width / 2.0f + half, top + (i + 1) * step - 1.0f));
            FillTitle(0.6f * (1.0f - solid));
            m_canvas.PopClip();
        }
    }
    FillTitle(solid);

    // 빛줄기가 글자 위를 지나간다. 밝은 바탕에서는 흰빛이 글자를 지우므로 짙은 빛으로 바꾼다.
    float pass = std::fmod(time - TIME_TITLE - 0.6f, 2.9f) / 1.25f;
    UINT32 light = MixColor(colors.merged, 0xFFFFFF, 0.55f);
    if (m_settings.GetTheme().dark)
    {
        light = 0xFFFFFF;
    }
    for (int i = 0; i < SLICES && time > TIME_TITLE + 0.6f && pass < 1.0f; ++i)
    {
        float slice = m_width * 0.018f;
        float left = Mix(-m_width * 0.26f, m_width, pass) + i * slice;
        m_canvas.PushClip(D2D1::RectF(left, -m_size * 1.5f, left + slice, m_size));
        m_canvas.FillShape(m_shape.Get(), 0.0f, m_width, light, light, 0.55f * std::sin((i + 0.5f) / SLICES * PI) * solid);
        m_canvas.PopClip();
    }
    m_canvas.PopMove();
}

bool CLogoScene::Wake()
{
    if (m_settings.motion != MOTION_FULL || m_restStart == 0.0 || GetMotionTime() - m_restStart < REST_LENGTH)
    {
        return false;
    }
    m_restStart = 0.0;
    m_time = 0.0f;
    m_last = GetMotionTime();
    return true;
}

void CLogoScene::Draw(const D2D1_RECT_F& area, bool active)
{
    double now = GetMotionTime();
    float width = area.right - area.left;
    float height = area.bottom - area.top;
    Frame frame;

    if (m_rows.empty())
    {
        BuildRows();
    }
    if (width < 200.0f || height < 120.0f)
    {
        return;
    }
    m_scale = std::min(width / SCENE_WIDTH, height / SCENE_HEIGHT);
    m_centerX = (area.left + area.right) / 2.0f;
    m_centerY = (area.top + area.bottom) / 2.0f;

    float title = std::floor(std::min(TITLE_WIDTH * m_scale, width * 0.8f));
    if (std::abs(title - m_wanted) > 0.5f || m_shape.Get() == nullptr)
    {
        BuildTitle(title);
    }

    // 창이 뒤로 가면 시간이 멈춘다. 그동안 그래픽 카드도 쉰다.
    if (active)
    {
        m_time += static_cast<float>(std::min(50.0, now - m_last) / 1000.0);
    }
    m_last = now;
    if (m_settings.motion == MOTION_OFF)
    {
        m_time = TIME_REST;
    }
    if (m_time >= TIME_REST)
    {
        m_time = TIME_REST;
        active = false;
        if (m_restStart == 0.0)
        {
            m_restStart = now;
        }
    }

    float fullHeight = HEAD_HEIGHT + 18.0f + ROW_COUNT * LINE_HEIGHT;
    float ownHeight = HEAD_HEIGHT + 18.0f + m_leftCount * LINE_HEIGHT;
    float grown = std::clamp(Spring(m_time - TIME_OPEN - 0.4f, 4.5f, 4.0f), 0.0f, 1.0f);
    frame.time = m_time;
    frame.width = WINDOW_WIDTH;
    frame.height = Mix(ownHeight, fullHeight, grown);
    frame.top = -frame.height / 2.0f;
    frame.meeting = Spring(m_time - TIME_MEET, 5.2f, 6.2f);
    frame.joined = Smooth(Segment(m_time, TIME_OPEN, TIME_OPEN + 0.5f));
    frame.leave = Smooth(Segment(m_time, TIME_OUT, TIME_OUT + 0.7f));
    frame.calm = 1.0f - Smooth(Segment(m_time, TIME_DONE - 0.2f, TIME_DONE + 0.9f));

    m_canvas.PushClip(area);
    if (frame.leave < 1.0f)
    {
        DrawSide(frame, false);
        if (frame.joined < 1.0f)
        {
            // 다가올수록 위의 창이 비쳐 두 코드가 겹쳐 보인다
            m_canvas.PushFade(1.0f - 0.45f * Smooth(Segment(frame.meeting, 0.15f, 1.0f)));
            DrawSide(frame, true);
            m_canvas.PopLayer();
        }
        if (m_time >= TIME_OPEN && m_time < TIME_OUT)
        {
            DrawInserted(frame);
            DrawSweep(frame);
        }
    }
    if (m_time >= TIME_OUT && m_time < TIME_TITLE + 0.6f)
    {
        DrawGather(frame, Segment(m_time, TIME_OUT, TIME_TITLE), 1.0f - Smooth(Segment(m_time, TIME_TITLE - 0.1f, TIME_TITLE + 0.5f)));
    }

    // 글자가 되는 순간 조금 작았다가 제 크기로 튕겨 돌아온다
    float grow = 1.0f;
    if (m_time > TIME_TITLE - 0.1f)
    {
        grow = 1.0f + 0.035f * (Spring(m_time - TIME_TITLE + 0.1f, 5.0f, 9.0f) - 1.0f);
    }
    DrawTitle(Segment(m_time, TIME_TITLE - 0.4f, TIME_TITLE + 1.1f), grow, m_time);
    m_canvas.PopClip();
    if (active)
    {
        m_canvas.RequestFrame();
    }
}
