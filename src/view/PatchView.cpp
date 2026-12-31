// CPatchView 의 구현

#include "PatchView.h"

#include <algorithm>
#include <cmath>
#include <cstring>

static const int ROW_HEADER = -1;
static const int ROW_NOTE = -2;
static const float BAR_WIDTH = 12.0f;
static const size_t MAX_CACHE = 2000;
static const size_t MAX_SHOWN = 1000;

CPatchView::CPatchView(CUi& ui, const Settings& settings) : m_ui(ui), m_settings(settings)
{
}

void CPatchView::SetFiles(const std::vector<PatchFile>& files, bool keepPlace)
{
    int last = 0;

    m_files = files;
    m_rows.clear();
    m_headers.clear();
    m_inComment.clear();
    m_longest = 0;
    for (size_t f = 0; f < m_files.size(); ++f)
    {
        const PatchFile& file = m_files[f];
        bool isCode = IsCodeFile(file.path);
        bool inComment = false;

        m_headers.push_back(static_cast<int>(m_rows.size()));
        m_rows.push_back({ static_cast<int>(f), ROW_HEADER });
        m_inComment.push_back(false);
        for (size_t i = 0; i < file.lines.size(); ++i)
        {
            const PatchLine& line = file.lines[i];
            if (line.kind == PATCH_BREAK)
            {
                // 떨어진 곳의 주석 상태는 알 수 없다. 주석이 아니라고 보고 다시 시작한다.
                inComment = false;
            }
            m_rows.push_back({ static_cast<int>(f), static_cast<int>(i) });
            m_inComment.push_back(inComment);
            if (isCode && line.kind != PATCH_BREAK)
            {
                ParseSyntax(line.text, inComment);
            }
            last = std::max({ last, line.oldLine, line.newLine });
            m_longest = std::max(m_longest, std::min(MAX_SHOWN, line.text.size()));
        }

        // 파일 사이를 띄우고, 보여 주지 못한 것이 있으면 여기에 적는다
        m_rows.push_back({ static_cast<int>(f), ROW_NOTE });
        m_inComment.push_back(false);
    }
    m_numberLetters = std::max(4, static_cast<int>(std::to_wstring(last).size()));
    m_cache.clear();
    if (keepPlace)
    {
        return;
    }
    m_scroll = 0.0f;
    m_sideScroll = 0.0f;
    m_motion.Stop();
}

const std::vector<PatchFile>& CPatchView::GetFiles() const
{
    return m_files;
}

void CPatchView::ClearCache()
{
    m_cache.clear();
}

float CPatchView::GetMaxScroll() const
{
    return std::max(0.0f, m_rows.size() * m_settings.GetLineHeight() - (m_rect.bottom - m_rect.top));
}

void CPatchView::Limit()
{
    float width = m_longest * m_settings.GetFontSize() * 0.62f + 40.0f - (m_rect.right - m_rect.left) * 0.7f;

    m_scroll = std::clamp(m_scroll, 0.0f, GetMaxScroll());
    m_sideScroll = std::clamp(m_sideScroll, 0.0f, std::max(0.0f, width));
}

bool CPatchView::Contains(float x, float y) const
{
    return x >= m_rect.left && x < m_rect.right && y >= m_rect.top && y < m_rect.bottom;
}

void CPatchView::ScrollBy(float rows)
{
    float wanted = m_scroll + rows * m_settings.GetLineHeight();

    m_scroll = wanted;
    Limit();
    if (GetMaxScroll() > 0.0f)
    {
        m_motion.Kick(wanted - m_scroll);
    }
}

void CPatchView::ScrollSide(float amount)
{
    m_sideScroll += amount;
    Limit();
}

void CPatchView::ShowFile(int index)
{
    if (index < 0 || index >= static_cast<int>(m_headers.size()))
    {
        return;
    }
    m_scroll = m_headers[index] * m_settings.GetLineHeight();
    Limit();
}

int CPatchView::GetTopFile() const
{
    int row = static_cast<int>(m_scroll / m_settings.GetLineHeight() + 0.5f);

    if (m_rows.empty())
    {
        return -1;
    }
    return m_rows[std::clamp(row, 0, static_cast<int>(m_rows.size()) - 1)].file;
}

bool CPatchView::OnMouseDown(float x, float y)
{
    if (!Contains(x, y) || x < m_rect.right - BAR_WIDTH || GetMaxScroll() <= 0.0f)
    {
        return false;
    }
    m_drag = true;
    return OnMouseMove(y, true);
}

bool CPatchView::OnMouseMove(float y, bool pressed)
{
    if (!m_drag || !pressed)
    {
        return false;
    }
    m_scroll = (y - m_rect.top) / (m_rect.bottom - m_rect.top) * GetMaxScroll();
    m_motion.Follow();
    Limit();
    return true;
}

void CPatchView::OnMouseUp()
{
    m_drag = false;
}

const CPatchView::CachedLine& CPatchView::GetCachedLine(const Row& row, int index)
{
    CCanvas& canvas = m_ui.GetCanvas();
    const Theme& theme = m_ui.GetTheme();
    const PatchFile& file = m_files[row.file];

    // 글자 배치에 든 붓은 그래픽 장치가 바뀌면 쓸 수 없다. 장치를 먼저 준비시킨 뒤에 번호를 견준다.
    canvas.GetBrush(theme.text);
    if (m_deviceNumber != canvas.GetDeviceNumber())
    {
        m_deviceNumber = canvas.GetDeviceNumber();
        m_cache.clear();
    }
    auto found = m_cache.find(index);
    if (found != m_cache.end())
    {
        return found->second;
    }
    if (m_cache.size() > MAX_CACHE)
    {
        m_cache.clear();
    }

    CachedLine cached;
    std::wstring text = file.lines[row.line].text.substr(0, MAX_SHOWN);
    cached.layout = canvas.CreateLayout(text, FONT_CODE, m_settings.GetFontSize(), m_settings.GetLineHeight());
    if (cached.layout.Get() != nullptr)
    {
        cached.chars = CCanvas::GetCharPositions(cached.layout.Get(), text.size());
        if (IsCodeFile(file.path))
        {
            bool inComment = m_inComment[index];
            for (const SyntaxSpan& span : ParseSyntax(text, inComment))
            {
                DWRITE_TEXT_RANGE range = { static_cast<UINT32>(span.begin), static_cast<UINT32>(span.length) };
                cached.layout->SetDrawingEffect(canvas.GetBrush(GetSyntaxColor(theme, span.kind)), range);
            }
        }
    }
    m_cache[index] = cached;
    return m_cache[index];
}

void CPatchView::DrawHeader(int index, const D2D1_RECT_F& rect, int openCommand)
{
    CCanvas& canvas = m_ui.GetCanvas();
    const Theme& theme = m_ui.GetTheme();
    const PatchFile& file = m_files[index];
    std::wstring name = file.path;
    float right = rect.right - 8.0f;

    if (!file.oldPath.empty())
    {
        name = file.oldPath + L"  →  " + file.path;
    }
    m_ui.FillBar(rect, theme.headShade, theme.bar);
    canvas.DrawLine(rect.left, rect.top + 0.5f, rect.right, rect.top + 0.5f, theme.border, 1.0f);
    canvas.DrawLine(rect.left, rect.bottom - 0.5f, rect.right, rect.bottom - 0.5f, theme.border, 1.0f);

    D2D1_RECT_F button = D2D1::RectF(right - 82.0f, rect.top + 1.0f, right, rect.bottom - 1.0f);
    m_ui.HoverFace(button, std::min(theme.corner, 4.0f));
    canvas.DrawText(L"나란히 보기", button, FONT_UI, 12.0f, TEXT_CENTER, theme.accent);
    m_ui.AddHit(button, openCommand, index, true, std::wstring());
    right = button.left - 8.0f;

    // 바뀐 줄 수. 색만으로 구분하지 않도록 기호를 함께 적는다.
    std::wstring removed = L"-" + std::to_wstring(file.removed);
    std::wstring added = L"+" + std::to_wstring(file.added);
    float width = canvas.MeasureText(removed, FONT_CODE, 12.0f) + 10.0f;
    float corner = std::min(theme.corner, 3.0f);
    canvas.FillRound(D2D1::RectF(right - width, rect.top + 3.0f, right, rect.bottom - 3.0f), corner, theme.lineColor[DIFF_COLOR_REMOVED]);
    canvas.DrawText(removed, D2D1::RectF(right - width, rect.top, right, rect.bottom), FONT_CODE, 12.0f, TEXT_CENTER, theme.text);
    right -= width + 4.0f;
    width = canvas.MeasureText(added, FONT_CODE, 12.0f) + 10.0f;
    canvas.FillRound(D2D1::RectF(right - width, rect.top + 3.0f, right, rect.bottom - 3.0f), corner, theme.lineColor[DIFF_COLOR_ADDED]);
    canvas.DrawText(added, D2D1::RectF(right - width, rect.top, right, rect.bottom), FONT_CODE, 12.0f, TEXT_CENTER, theme.text);
    canvas.DrawText(name, D2D1::RectF(rect.left + 10.0f, rect.top, right - width - 8.0f, rect.bottom), FONT_UI, 12.5f, TEXT_LEFT, theme.text);
}

void CPatchView::DrawRow(const Row& row, int index, const D2D1_RECT_F& rect)
{
    CCanvas& canvas = m_ui.GetCanvas();
    const Theme& theme = m_ui.GetTheme();
    const PatchFile& file = m_files[row.file];

    if (row.line == ROW_NOTE)
    {
        std::wstring note;
        if (file.isBinary)
        {
            note = L"글이 아닌 파일이라 내용을 보여 주지 않습니다";
        }
        else if (file.isCut)
        {
            note = L"너무 길어 앞부분만 보여 줍니다. 나란히 보기에서 전체를 볼 수 있습니다";
        }
        else if (file.lines.empty())
        {
            note = L"내용은 바뀌지 않았습니다";
        }
        canvas.DrawText(note, D2D1::RectF(rect.left + 14.0f, rect.top, rect.right, rect.bottom), FONT_UI, 12.0f, TEXT_LEFT, theme.muted);
        return;
    }

    const PatchLine& line = file.lines[row.line];
    if (line.kind == PATCH_BREAK)
    {
        canvas.FillAlpha(rect, 0.0f, theme.accent, 0.08f);
        canvas.DrawText(L"⋯  " + line.text, D2D1::RectF(rect.left + 14.0f, rect.top, rect.right - 8.0f, rect.bottom), FONT_CODE, 12.0f, TEXT_LEFT, theme.muted);
        return;
    }

    float size = m_settings.GetFontSize();
    float number = m_numberLetters * size * 0.55f + 12.0f;
    float left = rect.left + number * 2.0f;
    std::wstring mark;
    DiffColor color = DIFF_COLOR_ADDED;
    if (line.kind == PATCH_ADDED)
    {
        mark = L"+";
    }
    if (line.kind == PATCH_REMOVED)
    {
        mark = L"-";
        color = DIFF_COLOR_REMOVED;
    }
    if (line.kind != PATCH_SAME)
    {
        if (theme.outline)
        {
            canvas.FillRect(D2D1::RectF(rect.left, rect.top, rect.left + 3.0f, rect.bottom), theme.wordColor[color]);
        }
        else
        {
            canvas.FillRect(rect, theme.lineColor[color]);
        }
    }
    if (line.oldLine > 0)
    {
        canvas.DrawText(std::to_wstring(line.oldLine), D2D1::RectF(rect.left, rect.top, rect.left + number - 6.0f, rect.bottom), FONT_CODE, size * 0.85f, TEXT_RIGHT, theme.lineNumber);
    }
    if (line.newLine > 0)
    {
        canvas.DrawText(std::to_wstring(line.newLine), D2D1::RectF(rect.left + number, rect.top, left - 6.0f, rect.bottom), FONT_CODE, size * 0.85f, TEXT_RIGHT, theme.lineNumber);
    }
    canvas.DrawText(mark, D2D1::RectF(left, rect.top, left + size + 4.0f, rect.bottom), FONT_CODE, size, TEXT_CENTER, theme.text);

    D2D1_RECT_F code = D2D1::RectF(left + size + 6.0f, rect.top, rect.right, rect.bottom);
    const CachedLine& cached = GetCachedLine(row, index);
    canvas.PushClip(code);
    for (const TextRange& word : line.words)
    {
        size_t begin = std::min(static_cast<size_t>(word.begin), cached.chars.size() - 1);
        size_t end = std::min(static_cast<size_t>(word.begin + word.length), cached.chars.size() - 1);
        if (!cached.chars.empty() && begin < end)
        {
            canvas.FillRound(D2D1::RectF(code.left - m_sideScroll + cached.chars[begin], rect.top + 1.0f, code.left - m_sideScroll + cached.chars[end], rect.bottom - 1.0f), 2.0f, theme.wordColor[color]);
        }
    }
    if (cached.layout.Get() != nullptr)
    {
        canvas.DrawLayout(cached.layout.Get(), code.left - m_sideScroll, rect.top, theme.text);
    }
    canvas.PopClip();
}

void CPatchView::Draw(const D2D1_RECT_F& rect, int openCommand, const std::wstring& emptyText)
{
    CCanvas& canvas = m_ui.GetCanvas();
    const Theme& theme = m_ui.GetTheme();
    float height = m_settings.GetLineHeight();

    if (memcmp(&rect, &m_rect, sizeof(rect)) != 0)
    {
        m_motion.Follow();
    }
    m_rect = rect;
    Limit();
    m_shownScroll = m_motion.Step(m_scroll, rect.bottom - rect.top, m_ui.GetMotion());
    if (m_motion.IsMoving())
    {
        canvas.RequestFrame();
    }

    canvas.FillRect(rect, theme.background);
    if (m_rows.empty())
    {
        canvas.DrawText(emptyText, D2D1::RectF(rect.left, rect.top, rect.right, rect.top + 60.0f), FONT_UI, 12.5f, TEXT_CENTER, theme.muted);
        return;
    }

    D2D1_RECT_F body = D2D1::RectF(rect.left, rect.top, rect.right - BAR_WIDTH, rect.bottom);
    int first = std::max(0, static_cast<int>(m_shownScroll / height));
    canvas.PushClip(rect);
    for (int i = first; i < static_cast<int>(m_rows.size()); ++i)
    {
        float top = rect.top + i * height - m_shownScroll;
        if (top > rect.bottom)
        {
            break;
        }

        D2D1_RECT_F line = D2D1::RectF(body.left, top, body.right, top + height);
        if (m_rows[i].line == ROW_HEADER)
        {
            DrawHeader(m_rows[i].file, line, openCommand);
        }
        else
        {
            DrawRow(m_rows[i], i, line);
        }
    }

    // 지금 보는 파일의 머리글을 위에 붙여 둔다. 다음 파일의 머리글이 올라오면 밀려 올라간다.
    if (m_shownScroll > 0.0f && first < static_cast<int>(m_rows.size()))
    {
        int file = m_rows[first].file;
        float top = rect.top;
        if (file + 1 < static_cast<int>(m_headers.size()))
        {
            top = std::min(top, rect.top + m_headers[file + 1] * height - m_shownScroll - height);
        }
        DrawHeader(file, D2D1::RectF(body.left, top, body.right, top + height), openCommand);
    }

    float maxScroll = GetMaxScroll();
    if (maxScroll > 0.0f)
    {
        // 막대 옆에 파일이 시작하는 자리를 표시한다. 큰 커밋에서 얼마나 남았는지 가늠할 수 있다.
        float full = rect.bottom - rect.top;
        for (int header : m_headers)
        {
            float y = rect.top + header * full / m_rows.size();
            canvas.FillRect(D2D1::RectF(rect.right - BAR_WIDTH + 1.0f, y, rect.right - 1.0f, y + 1.0f), theme.accent);
        }
        float bar = std::max(24.0f, full * full / (full + maxScroll));
        float at = rect.top + std::clamp(m_shownScroll, 0.0f, maxScroll) / maxScroll * (full - bar);
        canvas.FillAlpha(D2D1::RectF(rect.right - 9.0f, at + 2.0f, rect.right - 3.0f, at + bar - 2.0f), 3.0f, theme.muted, 0.55f);
    }
    canvas.PopClip();
}
