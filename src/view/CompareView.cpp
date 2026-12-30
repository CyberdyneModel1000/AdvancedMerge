// 비교 화면의 구현
//
// 스크롤 값 m_scroll 은 항상 "일반 스타일로 늘어놓았을 때의 높이" 를 기준으로 한다.
// 연결 띠 스타일은 좌우 줄 수가 달라 같은 값을 그대로 쓸 수 없으므로 GetSideScroll 이 쪽마다 환산한다.
// 덕분에 스타일을 바꿔도 보던 자리가 유지된다.

#include "CompareView.h"

#include "../core/Syntax.h"

#include <algorithm>
#include <cmath>

static const float MAP_WIDTH = 26.0f;
static const float MIDDLE_NORMAL = 48.0f;
static const float MIDDLE_RIBBON = 96.0f;
static const float SIDE_SCROLL_HEIGHT = 12.0f;
static const float MAX_BUTTON_SIZE = 20.0f;

// 차이와 주변 보기에서 차이 앞뒤로 남겨 둘 줄 수
static const int CONTEXT_ROWS = 3;

// 한 줄이 이보다 길면 화면에는 여기까지만 보여 준다. 비교와 저장에는 영향이 없다.
// 압축된 js 처럼 한 줄이 수십만 자인 파일에서 화면이 멈추는 것을 막는다.
static const size_t MAX_SHOWN = 4000;

// 저장해 둘 글자 배치의 한도. 넘으면 비우고 다시 만든다.
static const size_t MAX_CACHE = 3000;

static DiffColor GetDiffColor(RowKind kind)
{
    switch (kind)
    {
    case ROW_ADDED:
        return DIFF_COLOR_ADDED;
    case ROW_REMOVED:
        return DIFF_COLOR_REMOVED;
    case ROW_MINOR:
        return DIFF_COLOR_MINOR;
    default:
        return DIFF_COLOR_MODIFIED;
    }
}

static UINT32 GetSyntaxColor(const Theme& theme, SyntaxKind kind)
{
    switch (kind)
    {
    case SYNTAX_KEYWORD:
        return theme.keyword;
    case SYNTAX_CONTROL:
        return theme.control;
    case SYNTAX_TYPE:
        return theme.type;
    case SYNTAX_FUNCTION:
        return theme.function;
    case SYNTAX_PREPROCESSOR:
        return theme.preprocessor;
    case SYNTAX_MACRO:
        return theme.macro;
    case SYNTAX_STRING:
        return theme.string;
    case SYNTAX_COMMENT:
        return theme.comment;
    case SYNTAX_NUMBER:
        return theme.number;
    default:
        return theme.text;
    }
}

static bool IsInside(const D2D1_RECT_F& rect, float x, float y)
{
    return x >= rect.left && x < rect.right && y >= rect.top && y < rect.bottom;
}

CCompareView::CCompareView(CCanvas& canvas, CDocument& document, const Settings& settings) : m_canvas(canvas), m_document(document), m_settings(settings)
{
}

void CCompareView::SetRect(const D2D1_RECT_F& rect)
{
    m_rect = rect;
    LimitScroll();
}

void CCompareView::ClearCache()
{
    m_cache[SIDE_LEFT].clear();
    m_cache[SIDE_RIGHT].clear();
}

void CCompareView::Update()
{
    int rowCount = static_cast<int>(m_document.GetRows().size());

    if (m_revision != m_document.GetRevision())
    {
        m_revision = m_document.GetRevision();
        m_unfolded.assign(rowCount, false);
        BuildCommentStates();
        ClearCache();
    }

    m_currentRow = std::clamp(m_currentRow, 0, std::max(0, rowCount - 1));
    m_currentHunk = FindHunk(m_currentRow);
    m_hover = CopyButton();
    BuildItems();
    LimitScroll();
}

void CCompareView::ResetPosition()
{
    m_scroll = 0.0f;
    m_sideScroll = 0.0f;
    m_currentRow = 0;
    Update();

    // 첫 줄부터 다르면 다음 차이로 넘어가지 않도록 첫 묶음을 직접 찾는다
    const std::vector<Hunk>& hunks = m_document.GetHunks();
    for (size_t i = 0; i < hunks.size(); ++i)
    {
        if (hunks[i].kind != ROW_MINOR)
        {
            SelectHunk(static_cast<int>(i));
            break;
        }
    }
}

// 보기 방식에 따라 화면에 놓일 항목을 만든다. 숨길 행이 이어지면 접힌 항목 하나로 줄인다.
void CCompareView::BuildItems()
{
    const std::vector<DiffRow>& rows = m_document.GetRows();
    int rowCount = static_cast<int>(rows.size());
    std::vector<bool> visible(rowCount, true);

    if (m_settings.viewMode != VIEW_ALL && m_document.GetDiffCount() > 0)
    {
        int context = 0;
        if (m_settings.viewMode == VIEW_DIFF_CONTEXT)
        {
            context = CONTEXT_ROWS;
        }

        visible = m_unfolded;
        for (const Hunk& hunk : m_document.GetHunks())
        {
            // 무시하기로 한 차이는 같은 줄처럼 접는다
            if (hunk.kind == ROW_MINOR)
            {
                continue;
            }

            int begin = std::max(0, hunk.rowBegin - context);
            int end = std::min(rowCount, hunk.rowEnd + context);
            for (int i = begin; i < end; ++i)
            {
                visible[i] = true;
            }
        }
    }

    m_items.clear();
    for (int side = SIDE_LEFT; side < SIDE_COUNT; ++side)
    {
        m_before[side].clear();
        m_sideItems[side].clear();
    }

    int i = 0;
    while (i < rowCount)
    {
        Item item;
        item.row = i;

        if (!visible[i])
        {
            int end = i;
            while (end < rowCount && !visible[end])
            {
                ++end;
            }
            item.folded = end - i;
        }

        int index = static_cast<int>(m_items.size());
        for (int side = SIDE_LEFT; side < SIDE_COUNT; ++side)
        {
            m_before[side].push_back(static_cast<int>(m_sideItems[side].size()));
            if (item.folded > 0 || rows[i].line[side] >= 0)
            {
                m_sideItems[side].push_back(index);
            }
        }
        m_items.push_back(item);
        i += std::max(1, item.folded);
    }

    // 마지막 항목의 아래쪽 경계도 구할 수 있도록 끝값을 하나 더 넣는다
    for (int side = SIDE_LEFT; side < SIDE_COUNT; ++side)
    {
        m_before[side].push_back(static_cast<int>(m_sideItems[side].size()));
    }
}

// 여러 줄 주석은 앞줄을 읽어야 알 수 있으므로 파일이 바뀔 때 한 번 훑어 둔다
void CCompareView::BuildCommentStates()
{
    m_longest = 0;

    for (int side = SIDE_LEFT; side < SIDE_COUNT; ++side)
    {
        const CTextFile& file = m_document.GetFile(static_cast<Side>(side));
        bool isCode = IsCodeFile(file.GetPath());
        bool inComment = false;

        m_inComment[side].assign(file.lines.size(), false);
        for (size_t i = 0; i < file.lines.size(); ++i)
        {
            const std::wstring& text = file.lines[i].text;
            int width = 0;

            m_inComment[side][i] = inComment;
            if (isCode)
            {
                ParseSyntax(text, inComment);
            }

            // 가로 스크롤 범위를 정하기 위한 어림값. 한글은 영문 두 글자 폭으로 센다.
            for (size_t k = 0; k < text.size() && k < MAX_SHOWN; ++k)
            {
                if (text[k] == L'\t')
                {
                    width += 4;
                }
                else if (text[k] >= 0x1100)
                {
                    width += 2;
                }
                else
                {
                    ++width;
                }
            }
            m_longest = std::max(m_longest, width);
        }
    }
}

D2D1_RECT_F CCompareView::GetMapRect() const
{
    return D2D1::RectF(m_rect.left, m_rect.top, m_rect.left + MAP_WIDTH, m_rect.bottom - GetDetailHeight());
}

D2D1_RECT_F CCompareView::GetMiddleRect() const
{
    float width = MIDDLE_NORMAL;
    if (m_settings.style == STYLE_RIBBON)
    {
        width = MIDDLE_RIBBON;
    }

    float center = (m_rect.left + MAP_WIDTH + m_rect.right) / 2.0f;
    float left = std::floor(center - width / 2.0f);
    return D2D1::RectF(left, m_rect.top, left + width, m_rect.top + GetViewHeight());
}

D2D1_RECT_F CCompareView::GetPaneRect(Side side) const
{
    D2D1_RECT_F middle = GetMiddleRect();

    if (side == SIDE_LEFT)
    {
        return D2D1::RectF(m_rect.left + MAP_WIDTH, middle.top, middle.left, middle.bottom);
    }
    return D2D1::RectF(middle.right, middle.top, m_rect.right, middle.bottom);
}

D2D1_RECT_F CCompareView::GetDetailRect() const
{
    return D2D1::RectF(m_rect.left, m_rect.bottom - GetDetailHeight(), m_rect.right, m_rect.bottom);
}

float CCompareView::GetDetailHeight() const
{
    return (m_settings.GetLineHeight() + 6.0f) * 2.0f + 12.0f;
}

// 줄 번호 칸은 가장 큰 번호가 들어가는 만큼 잡는다. 짧은 파일에서도 폭이 흔들리지 않게 네 자리는 비워 둔다.
float CCompareView::GetNumberWidth() const
{
    size_t lines = std::max(m_document.GetFile(SIDE_LEFT).lines.size(), m_document.GetFile(SIDE_RIGHT).lines.size());
    size_t digits = std::max<size_t>(4, std::to_wstring(lines).size());

    return digits * m_settings.GetFontSize() * 0.55f + 20.0f;
}

float CCompareView::GetSymbolWidth() const
{
    return m_settings.GetFontSize() + 5.0f;
}

void CCompareView::OnZoom(float ratio)
{
    // 맨 위에 보이던 줄이 확대한 뒤에도 맨 위에 남는다
    m_scroll *= ratio;
    m_sideScroll *= ratio;
    ClearCache();
    LimitScroll();
}

float CCompareView::GetViewHeight() const
{
    return std::max(1.0f, m_rect.bottom - m_rect.top - GetDetailHeight() - SIDE_SCROLL_HEIGHT);
}

float CCompareView::GetMaxScroll() const
{
    float total = m_items.size() * m_settings.GetLineHeight();
    return std::max(0.0f, total - GetViewHeight());
}

float CCompareView::GetMaxSideScroll() const
{
    D2D1_RECT_F left = GetPaneRect(SIDE_LEFT);
    float shown = left.right - left.left - GetNumberWidth() - GetSymbolWidth();

    // 고정폭 글꼴의 한 글자 폭은 크기의 0.6배 안팎이다. 끝이 잘리지 않도록 조금 넉넉하게 잡는다.
    float total = (m_longest + 2) * m_settings.GetFontSize() * 0.62f;
    return std::max(0.0f, total - shown);
}

void CCompareView::LimitScroll()
{
    m_scroll = std::clamp(m_scroll, 0.0f, GetMaxScroll());
    m_sideScroll = std::clamp(m_sideScroll, 0.0f, GetMaxSideScroll());
}

// 항목 위치(소수 포함)를 그 쪽 파일만 세었을 때의 줄 위치로 바꾼다.
// 그 쪽에 줄이 없는 항목을 지나는 동안에는 값이 멈춰 있어, 반대쪽만 흘러가는 것처럼 보인다.
float CCompareView::GetLinePosition(Side side, float item) const
{
    int count = static_cast<int>(m_items.size());
    int index = std::clamp(static_cast<int>(item), 0, count);

    if (index >= count)
    {
        return static_cast<float>(m_before[side][count]);
    }

    int from = m_before[side][index];
    int to = m_before[side][index + 1];
    return from + (to - from) * (item - index);
}

// 화면의 한 지점(anchor)에서 좌우의 같은 줄이 만나도록 스크롤을 정한다.
// 보통은 위에서 3분의 1 지점이고, 파일의 처음과 끝에서는 좌우의 첫 줄과 마지막 줄이 맞도록 서서히 옮긴다.
float CCompareView::GetSideScroll(Side side) const
{
    if (m_settings.style == STYLE_NORMAL || m_items.empty())
    {
        return m_scroll;
    }

    float lineHeight = m_settings.GetLineHeight();
    float viewHeight = GetViewHeight();
    float remain = GetMaxScroll() - m_scroll;
    float anchor = viewHeight / 3.0f;

    if (m_scroll < anchor)
    {
        anchor = m_scroll;
    }
    if (viewHeight - remain > anchor)
    {
        anchor = viewHeight - remain;
    }
    if (GetMaxScroll() <= 0.0f)
    {
        anchor = 0.0f;
    }

    float position = GetLinePosition(side, (m_scroll + anchor) / lineHeight);
    return std::max(0.0f, position * lineHeight - anchor);
}

float CCompareView::GetItemTop(Side side, int item) const
{
    float lineHeight = m_settings.GetLineHeight();

    if (m_settings.style == STYLE_NORMAL)
    {
        return m_rect.top + item * lineHeight - m_scroll;
    }
    return m_rect.top + m_before[side][item] * lineHeight - GetSideScroll(side);
}

int CCompareView::FindItem(int row) const
{
    int low = 0;
    int high = static_cast<int>(m_items.size()) - 1;

    while (low < high)
    {
        int middle = (low + high + 1) / 2;
        if (m_items[middle].row <= row)
        {
            low = middle;
        }
        else
        {
            high = middle - 1;
        }
    }
    return low;
}

int CCompareView::FindItemAt(Side side, float y) const
{
    float lineHeight = m_settings.GetLineHeight();
    int index = static_cast<int>(std::floor((y - m_rect.top + GetSideScroll(side)) / lineHeight));

    if (index < 0)
    {
        return -1;
    }
    if (m_settings.style == STYLE_NORMAL)
    {
        if (index >= static_cast<int>(m_items.size()))
        {
            return -1;
        }
        return index;
    }
    if (index >= static_cast<int>(m_sideItems[side].size()))
    {
        return -1;
    }
    return m_sideItems[side][index];
}

int CCompareView::FindHunk(int row) const
{
    const std::vector<Hunk>& hunks = m_document.GetHunks();

    for (size_t i = 0; i < hunks.size(); ++i)
    {
        if (row >= hunks[i].rowBegin && row < hunks[i].rowEnd)
        {
            return static_cast<int>(i);
        }
        if (hunks[i].rowBegin > row)
        {
            break;
        }
    }
    return -1;
}

void CCompareView::SelectRow(int row)
{
    m_currentRow = row;
    m_currentHunk = FindHunk(row);
}

// 행이 화면 밖이거나 가장자리에 붙어 있으면 위에서 3분의 1 지점으로 옮긴다
void CCompareView::ShowRow(int row)
{
    float lineHeight = m_settings.GetLineHeight();
    float top = FindItem(row) * lineHeight;
    float viewHeight = GetViewHeight();

    if (top < m_scroll + lineHeight * 2.0f || top > m_scroll + viewHeight - lineHeight * 4.0f)
    {
        m_scroll = top - viewHeight / 3.0f;
        LimitScroll();
    }
}

void CCompareView::SelectHunk(int hunk)
{
    if (hunk < 0 || hunk >= static_cast<int>(m_document.GetHunks().size()))
    {
        return;
    }
    m_currentHunk = hunk;
    m_currentRow = m_document.GetHunks()[hunk].rowBegin;
    ShowRow(m_currentRow);
}

// 무시하기로 한 차이만 있는 묶음은 건너뛴다
void CCompareView::GoToNext()
{
    const std::vector<Hunk>& hunks = m_document.GetHunks();

    for (size_t i = 0; i < hunks.size(); ++i)
    {
        if (hunks[i].kind != ROW_MINOR && hunks[i].rowBegin > m_currentRow && static_cast<int>(i) != m_currentHunk)
        {
            SelectHunk(static_cast<int>(i));
            return;
        }
    }
}

void CCompareView::GoToPrevious()
{
    const std::vector<Hunk>& hunks = m_document.GetHunks();

    for (size_t i = hunks.size(); i > 0; --i)
    {
        const Hunk& hunk = hunks[i - 1];
        if (hunk.kind != ROW_MINOR && hunk.rowEnd <= m_currentRow && static_cast<int>(i - 1) != m_currentHunk)
        {
            SelectHunk(static_cast<int>(i - 1));
            return;
        }
    }
}

int CCompareView::GetCurrentHunk() const
{
    return m_currentHunk;
}

int CCompareView::GetCurrentLine(Side side) const
{
    const std::vector<DiffRow>& rows = m_document.GetRows();

    if (m_currentRow >= static_cast<int>(rows.size()))
    {
        return -1;
    }
    return rows[m_currentRow].line[side];
}

std::wstring CCompareView::GetCurrentText(Side side) const
{
    int line = GetCurrentLine(side);

    if (line < 0)
    {
        return std::wstring();
    }
    return m_document.GetFile(side).lines[line].text;
}

void CCompareView::ScrollBy(float rows)
{
    m_scroll += rows * m_settings.GetLineHeight();
    LimitScroll();
}

void CCompareView::ScrollPage(int direction)
{
    m_scroll += direction * (GetViewHeight() - m_settings.GetLineHeight() * 2.0f);
    LimitScroll();
}

void CCompareView::ScrollToEnd(bool bottom)
{
    m_scroll = 0.0f;
    if (bottom)
    {
        m_scroll = GetMaxScroll();
    }
}

void CCompareView::ScrollSide(float amount)
{
    m_sideScroll += amount;
    LimitScroll();
}

void CCompareView::MoveCurrentRow(int amount)
{
    if (m_items.empty())
    {
        return;
    }

    int item = FindItem(m_currentRow) + amount;
    item = std::clamp(item, 0, static_cast<int>(m_items.size()) - 1);
    SelectRow(m_items[item].row);

    // 한 줄씩 움직일 때는 화면을 크게 옮기지 않고 필요한 만큼만 따라간다
    float lineHeight = m_settings.GetLineHeight();
    float top = item * lineHeight;
    if (top < m_scroll)
    {
        m_scroll = top;
    }
    if (top + lineHeight > m_scroll + GetViewHeight())
    {
        m_scroll = top + lineHeight - GetViewHeight();
    }
    LimitScroll();
}

void CCompareView::ScrollToMap(float y)
{
    D2D1_RECT_F map = GetMapRect();
    int rowCount = static_cast<int>(m_document.GetRows().size());

    if (rowCount == 0)
    {
        return;
    }

    float ratio = std::clamp((y - map.top) / (map.bottom - map.top), 0.0f, 1.0f);
    int item = FindItem(static_cast<int>(ratio * (rowCount - 1)));
    m_scroll = item * m_settings.GetLineHeight() - GetViewHeight() / 2.0f;
    LimitScroll();
}

ViewAction CCompareView::OnMouseDown(float x, float y)
{
    if (m_hover.hunk >= 0)
    {
        m_currentHunk = m_hover.hunk;
        m_currentRow = m_document.GetHunks()[m_hover.hunk].rowBegin;
        return m_hover.action;
    }
    if (IsInside(GetMapRect(), x, y))
    {
        m_dragMap = true;
        ScrollToMap(y);
        return VIEW_ACTION_REDRAW;
    }

    float viewBottom = m_rect.top + GetViewHeight();
    if (y >= viewBottom && y < viewBottom + SIDE_SCROLL_HEIGHT && GetMaxSideScroll() > 0.0f)
    {
        m_dragSide = true;
        return OnMouseMove(x, y, true);
    }

    for (int side = SIDE_LEFT; side < SIDE_COUNT; ++side)
    {
        if (!IsInside(GetPaneRect(static_cast<Side>(side)), x, y))
        {
            continue;
        }

        int item = FindItemAt(static_cast<Side>(side), y);
        if (item < 0)
        {
            return VIEW_ACTION_NONE;
        }
        if (m_items[item].folded > 0)
        {
            Item fold = m_items[item];
            for (int i = 0; i < fold.folded; ++i)
            {
                m_unfolded[fold.row + i] = true;
            }
            BuildItems();
            LimitScroll();
            return VIEW_ACTION_REDRAW;
        }
        SelectRow(m_items[item].row);
        return VIEW_ACTION_REDRAW;
    }
    return VIEW_ACTION_NONE;
}

ViewAction CCompareView::OnMouseMove(float x, float y, bool pressed)
{
    m_mouseY = y;

    if (pressed && m_dragMap)
    {
        ScrollToMap(y);
        return VIEW_ACTION_REDRAW;
    }
    if (pressed && m_dragSide)
    {
        D2D1_RECT_F left = GetPaneRect(SIDE_LEFT);
        float width = m_rect.right - left.left;
        float shown = width / (width + GetMaxSideScroll());
        float ratio = (x - left.left - width * shown / 2.0f) / (width * (1.0f - shown));
        m_sideScroll = ratio * GetMaxSideScroll();
        LimitScroll();
        return VIEW_ACTION_REDRAW;
    }

    CopyButton found;
    for (const CopyButton& button : m_buttons)
    {
        if (IsInside(button.rect, x, y))
        {
            found = button;
            break;
        }
    }

    bool overMap = IsInside(GetMapRect(), x, y);
    bool changed = false;
    if (overMap || m_overMap || found.hunk != m_hover.hunk || found.action != m_hover.action)
    {
        changed = true;
    }
    m_overMap = overMap;
    m_hover = found;
    if (changed)
    {
        return VIEW_ACTION_REDRAW;
    }
    return VIEW_ACTION_NONE;
}

void CCompareView::OnMouseUp()
{
    m_dragMap = false;
    m_dragSide = false;
}

void CCompareView::OnMouseLeave()
{
    m_overMap = false;
    m_hover = CopyButton();
}

bool CCompareView::SelectAt(float x, float y, Side& side)
{
    for (int i = SIDE_LEFT; i < SIDE_COUNT; ++i)
    {
        side = static_cast<Side>(i);
        if (!IsInside(GetPaneRect(side), x, y))
        {
            continue;
        }

        int item = FindItemAt(side, y);
        if (item < 0 || m_items[item].folded > 0)
        {
            return false;
        }
        SelectRow(m_items[item].row);
        return true;
    }
    return false;
}

void CCompareView::Draw()
{
    const Theme& theme = m_settings.GetTheme();

    m_canvas.FillRect(m_rect, theme.background);
    m_buttons.clear();

    if (!m_items.empty())
    {
        DrawPane(SIDE_LEFT);
        DrawPane(SIDE_RIGHT);
    }
    DrawMiddle();
    DrawMap();
    DrawSideScroll();
    DrawDetail();
    DrawMapTip();
}

void CCompareView::DrawPane(Side side)
{
    D2D1_RECT_F pane = GetPaneRect(side);
    float lineHeight = m_settings.GetLineHeight();
    float scroll = GetSideScroll(side);
    int first = static_cast<int>(scroll / lineHeight);
    int count = static_cast<int>((pane.bottom - pane.top) / lineHeight) + 2;
    int total = static_cast<int>(m_items.size());

    if (m_settings.style == STYLE_RIBBON)
    {
        total = static_cast<int>(m_sideItems[side].size());
    }

    m_canvas.PushClip(pane);
    for (int i = first; i < first + count && i < total; ++i)
    {
        int item = i;
        if (m_settings.style == STYLE_RIBBON)
        {
            item = m_sideItems[side][i];
        }
        DrawItem(side, item, pane, pane.top + i * lineHeight - scroll);
    }
    m_canvas.PopClip();
}

// 그 쪽에 줄이 없는 자리를 빗금으로 채운다. 화면 좌표에 맞춰 그어야 이어진 여러 줄의 빗금이 끊기지 않는다.
void CCompareView::DrawGap(const D2D1_RECT_F& rect)
{
    const float STEP = 9.0f;
    UINT32 color = m_settings.GetTheme().gap;
    float height = rect.bottom - rect.top;
    float start = std::floor((rect.left + rect.top) / STEP) * STEP;

    m_canvas.PushClip(rect);
    for (float c = start; c < rect.right + rect.bottom; c += STEP)
    {
        m_canvas.DrawLine(c - rect.bottom, rect.bottom, c - rect.bottom + height, rect.top, color, 2.0f);
    }
    m_canvas.PopClip();
}

void CCompareView::DrawItem(Side side, int index, const D2D1_RECT_F& pane, float top)
{
    static const wchar_t* const symbols[] = { L"", L"~", L"+", L"-", L"\x00B7" };

    const Theme& theme = m_settings.GetTheme();
    const Item& item = m_items[index];
    const DiffRow& row = m_document.GetRows()[item.row];
    D2D1_RECT_F rect = D2D1::RectF(pane.left, top, pane.right, top + m_settings.GetLineHeight());

    if (item.folded > 0)
    {
        m_canvas.FillRect(rect, theme.bar);
        m_canvas.DrawText(L"같은 줄 " + std::to_wstring(item.folded) + L"개 펼치기", rect, FONT_UI, 12.0f, TEXT_CENTER, theme.accent);
        return;
    }

    int line = row.line[side];
    if (line < 0)
    {
        DrawGap(rect);
    }
    else
    {
        if (row.kind != ROW_SAME)
        {
            DiffColor color = GetDiffColor(row.kind);
            if (theme.outline)
            {
                m_canvas.FillRect(D2D1::RectF(rect.left, rect.top, rect.left + 3.0f, rect.bottom), theme.wordColor[color]);
            }
            else
            {
                m_canvas.FillRect(rect, theme.lineColor[color]);
            }
        }

        D2D1_RECT_F number = D2D1::RectF(rect.left, rect.top, rect.left + GetNumberWidth() - 8.0f, rect.bottom);
        D2D1_RECT_F symbol = D2D1::RectF(number.right, rect.top, number.right + GetSymbolWidth(), rect.bottom);
        D2D1_RECT_F text = D2D1::RectF(rect.left + GetNumberWidth() + GetSymbolWidth() - 4.0f, rect.top, rect.right, rect.bottom);

        m_canvas.DrawText(std::to_wstring(line + 1), number, FONT_CODE, m_settings.GetFontSize() * 0.85f, TEXT_RIGHT, theme.lineNumber);
        m_canvas.DrawText(symbols[row.kind], symbol, FONT_CODE, m_settings.GetFontSize(), TEXT_CENTER, theme.text);

        const CachedLine& cached = GetCachedLine(side, item.row);
        m_canvas.PushClip(text);
        for (const D2D1_RECT_F& word : cached.words)
        {
            D2D1_RECT_F mark = D2D1::RectF(text.left + word.left - m_sideScroll, rect.top + 1.0f, text.left + word.right - m_sideScroll, rect.bottom - 1.0f);
            m_canvas.FillRound(mark, 2.0f, theme.wordColor[GetDiffColor(row.kind)]);
        }
        if (cached.layout.Get() != nullptr)
        {
            m_canvas.DrawLayout(cached.layout.Get(), text.left - m_sideScroll, rect.top, theme.text);
        }
        m_canvas.PopClip();
    }

    if (item.row == m_currentRow)
    {
        m_canvas.DrawLine(rect.left, rect.top + 0.5f, rect.right, rect.top + 0.5f, theme.accent, 1.0f);
        m_canvas.DrawLine(rect.left, rect.bottom - 0.5f, rect.right, rect.bottom - 0.5f, theme.accent, 1.0f);
    }
}

const CCompareView::CachedLine& CCompareView::GetCachedLine(Side side, int row)
{
    std::unordered_map<int, CachedLine>& cache = m_cache[side];

    auto found = cache.find(row);
    if (found != cache.end())
    {
        return found->second;
    }
    if (cache.size() > MAX_CACHE)
    {
        cache.clear();
    }
    cache[row] = MakeLine(side, row, m_settings.GetFontSize(), m_settings.GetLineHeight());
    return cache[row];
}

// n 번째 글자가 시작하는 가로 위치를 모두 구한다. 글자 여러 개가 한 덩어리로 그려지면 같은 위치를 갖는다.
static std::vector<float> GetCharPositions(IDWriteTextLayout* layout, size_t length)
{
    std::vector<float> positions;
    UINT32 count = 0;
    float x = 0.0f;

    layout->GetClusterMetrics(nullptr, 0, &count);
    std::vector<DWRITE_CLUSTER_METRICS> clusters(count);
    if (count > 0)
    {
        layout->GetClusterMetrics(&clusters[0], count, &count);
    }

    for (const DWRITE_CLUSTER_METRICS& cluster : clusters)
    {
        positions.insert(positions.end(), cluster.length, x);
        x += cluster.width;
    }

    // 끝 위치까지 물어볼 수 있도록 한 칸 더 채운다
    positions.resize(length + 1, x);
    return positions;
}

CCompareView::CachedLine CCompareView::MakeLine(Side side, int rowIndex, float fontSize, float lineHeight)
{
    const Theme& theme = m_settings.GetTheme();
    const DiffRow& row = m_document.GetRows()[rowIndex];
    const CTextFile& file = m_document.GetFile(side);
    int lineIndex = row.line[side];
    CachedLine line;

    if (lineIndex < 0)
    {
        return line;
    }

    std::wstring text = file.lines[lineIndex].text;
    if (text.size() > MAX_SHOWN)
    {
        text.resize(MAX_SHOWN);
        text += L" ...";
    }
    line.layout = m_canvas.CreateLayout(text, FONT_CODE, fontSize, lineHeight);
    if (line.layout.Get() == nullptr)
    {
        return line;
    }

    if (IsCodeFile(file.GetPath()))
    {
        bool inComment = m_inComment[side][lineIndex];
        for (const SyntaxSpan& span : ParseSyntax(text, inComment))
        {
            UINT32 color = GetSyntaxColor(theme, span.kind);
            DWRITE_TEXT_RANGE range = { static_cast<UINT32>(span.begin), static_cast<UINT32>(span.length) };
            line.layout->SetDrawingEffect(m_canvas.GetBrush(color), range);
        }
    }

    if (row.line[SIDE_LEFT] < 0 || row.line[SIDE_RIGHT] < 0 || row.kind == ROW_SAME)
    {
        return line;
    }

    // 양쪽에 있는 다른 줄이면 달라진 단어의 위치를 네모로 바꿔 둔다
    std::vector<TextRange> ranges[SIDE_COUNT];
    const std::wstring& leftText = m_document.GetFile(SIDE_LEFT).lines[row.line[SIDE_LEFT]].text;
    const std::wstring& rightText = m_document.GetFile(SIDE_RIGHT).lines[row.line[SIDE_RIGHT]].text;
    CDiffEngine::CompareWords(leftText, rightText, ranges[SIDE_LEFT], ranges[SIDE_RIGHT]);

    std::vector<float> positions = GetCharPositions(line.layout.Get(), text.size());

    for (const TextRange& range : ranges[side])
    {
        int begin = std::min(range.begin, static_cast<int>(text.size()));
        int end = std::min(range.begin + range.length, static_cast<int>(text.size()));
        float left = positions[begin];
        float right = positions[end];

        if (begin == end)
        {
            break;
        }
        line.words.push_back(D2D1::RectF(left, 0.0f, right, lineHeight));
    }
    return line;
}

void CCompareView::DrawMiddle()
{
    const Theme& theme = m_settings.GetTheme();
    const std::vector<Hunk>& hunks = m_document.GetHunks();
    D2D1_RECT_F middle = GetMiddleRect();

    m_canvas.PushClip(middle);
    if (m_settings.style == STYLE_NORMAL)
    {
        m_canvas.FillRect(middle, theme.panel);
        m_canvas.DrawLine(middle.left + 0.5f, middle.top, middle.left + 0.5f, middle.bottom, theme.border, 1.0f);
        m_canvas.DrawLine(middle.right - 0.5f, middle.top, middle.right - 0.5f, middle.bottom, theme.border, 1.0f);
    }

    for (size_t i = 0; i < hunks.size(); ++i)
    {
        int first = FindItem(hunks[i].rowBegin);
        int end = FindItem(hunks[i].rowEnd - 1) + 1;
        float top[SIDE_COUNT] = { GetItemTop(SIDE_LEFT, first), GetItemTop(SIDE_RIGHT, first) };
        float bottom[SIDE_COUNT] = { GetItemTop(SIDE_LEFT, end), GetItemTop(SIDE_RIGHT, end) };

        if (std::max(bottom[SIDE_LEFT], bottom[SIDE_RIGHT]) < middle.top)
        {
            continue;
        }
        if (std::min(top[SIDE_LEFT], top[SIDE_RIGHT]) > middle.bottom)
        {
            break;
        }

        UINT32 edge = theme.border;
        if (static_cast<int>(i) == m_currentHunk)
        {
            edge = theme.accent;
        }

        if (m_settings.style == STYLE_NORMAL)
        {
            m_canvas.DrawLine(middle.left, top[SIDE_LEFT] + 0.5f, middle.right, top[SIDE_LEFT] + 0.5f, edge, 1.0f);
            m_canvas.DrawLine(middle.left, bottom[SIDE_LEFT] - 0.5f, middle.right, bottom[SIDE_LEFT] - 0.5f, edge, 1.0f);
            DrawCopyButtons(static_cast<int>(i), top[SIDE_LEFT] + m_settings.GetLineHeight() / 2.0f);
        }
        else
        {
            DiffColor color = GetDiffColor(hunks[i].kind);
            UINT32 fill = theme.lineColor[color];
            if (theme.outline)
            {
                fill = theme.wordColor[color];
            }
            if (static_cast<int>(i) != m_currentHunk)
            {
                edge = theme.wordColor[color];
            }
            m_canvas.DrawRibbon(middle.left, middle.right, top[SIDE_LEFT], bottom[SIDE_LEFT], top[SIDE_RIGHT], bottom[SIDE_RIGHT], fill, edge);
            DrawCopyButtons(static_cast<int>(i), (top[SIDE_LEFT] + bottom[SIDE_LEFT] + top[SIDE_RIGHT] + bottom[SIDE_RIGHT]) / 4.0f);
        }
    }
    m_canvas.PopClip();
}

void CCompareView::DrawCopyButtons(int hunk, float center)
{
    const Theme& theme = m_settings.GetTheme();
    D2D1_RECT_F middle = GetMiddleRect();
    // 축소해서 줄이 낮아지면 위아래 단추가 겹치지 않도록 단추도 줄인다
    float size = std::min(MAX_BUTTON_SIZE, m_settings.GetLineHeight());
    float middleX = (middle.left + middle.right) / 2.0f;

    if (center < middle.top || center > middle.bottom)
    {
        return;
    }

    for (int k = 0; k < 2; ++k)
    {
        CopyButton button;
        int direction = 1;

        button.hunk = hunk;
        button.action = VIEW_ACTION_COPY_TO_RIGHT;
        button.rect = D2D1::RectF(middleX + 1.0f, center - size / 2.0f, middleX + 1.0f + size, center + size / 2.0f);
        if (k == 0)
        {
            direction = -1;
            button.action = VIEW_ACTION_COPY_TO_LEFT;
            button.rect.left = middleX - 1.0f - size;
            button.rect.right = middleX - 1.0f;
        }

        UINT32 color = theme.accent;
        if (hunk == m_hover.hunk && button.action == m_hover.action)
        {
            m_canvas.FillRound(button.rect, size / 2.0f, theme.accent);
            color = theme.accentText;
        }
        else if (m_settings.style == STYLE_RIBBON)
        {
            m_canvas.FillRound(button.rect, size / 2.0f, theme.background);
        }
        m_canvas.DrawArrow((button.rect.left + button.rect.right) / 2.0f, center, direction, color);
        m_buttons.push_back(button);
    }
}

void CCompareView::DrawMap()
{
    const Theme& theme = m_settings.GetTheme();
    const std::vector<Hunk>& hunks = m_document.GetHunks();
    D2D1_RECT_F map = GetMapRect();
    float height = map.bottom - map.top;
    float rowCount = static_cast<float>(m_document.GetRows().size());

    m_canvas.FillRect(map, theme.panel);
    m_canvas.DrawLine(map.right - 0.5f, map.top, map.right - 0.5f, map.bottom, theme.border, 1.0f);
    if (m_items.empty())
    {
        return;
    }

    // 작은 차이도 보이도록 최소 2픽셀로 그린다. 무시한 차이를 먼저 그려 중요한 차이에 덮이게 한다.
    for (int pass = 0; pass < 2; ++pass)
    {
        for (const Hunk& hunk : hunks)
        {
            bool isMinor = hunk.kind == ROW_MINOR;
            if (isMinor != (pass == 0))
            {
                continue;
            }

            float top = map.top + hunk.rowBegin / rowCount * height;
            float bottom = std::max(top + 2.0f, map.top + hunk.rowEnd / rowCount * height);
            m_canvas.FillRect(D2D1::RectF(map.left + 5.0f, top, map.right - 5.0f, bottom), theme.wordColor[GetDiffColor(hunk.kind)]);
        }
    }

    float lineHeight = m_settings.GetLineHeight();
    int lastItem = static_cast<int>(m_items.size()) - 1;
    int first = std::clamp(static_cast<int>(m_scroll / lineHeight), 0, lastItem);
    int last = std::clamp(static_cast<int>((m_scroll + GetViewHeight()) / lineHeight), 0, lastItem);
    float top = map.top + m_items[first].row / rowCount * height;
    float bottom = map.top + (m_items[last].row + 1) / rowCount * height;
    if (bottom < top + 8.0f)
    {
        bottom = top + 8.0f;
    }
    m_canvas.FrameRound(D2D1::RectF(map.left + 1.0f, top, map.right - 2.0f, bottom), 3.0f, theme.accent, 2.0f);

    float mark = map.top + (m_currentRow + 0.5f) / rowCount * height;
    m_canvas.DrawLine(map.left, mark, map.left + 5.0f, mark, theme.text, 3.0f);
}

void CCompareView::DrawMapTip()
{
    const Theme& theme = m_settings.GetTheme();
    const std::vector<DiffRow>& rows = m_document.GetRows();
    D2D1_RECT_F map = GetMapRect();

    if (!m_overMap || rows.empty())
    {
        return;
    }

    float ratio = std::clamp((m_mouseY - map.top) / (map.bottom - map.top), 0.0f, 1.0f);
    size_t index = static_cast<size_t>(ratio * (rows.size() - 1));
    const DiffRow& row = rows[index];
    std::wstring text;

    for (int side = SIDE_LEFT; side < SIDE_COUNT; ++side)
    {
        if (side == SIDE_RIGHT)
        {
            text += L"   오른쪽 ";
        }
        else
        {
            text += L"왼쪽 ";
        }
        if (row.line[side] >= 0)
        {
            text += std::to_wstring(row.line[side] + 1) + L"줄";
        }
        else
        {
            text += L"없음";
        }
    }
    text += L"   " + std::to_wstring(static_cast<int>(ratio * 100.0f + 0.5f)) + L"%";

    float width = m_canvas.MeasureText(text, FONT_UI, 12.0f) + 20.0f;
    float top = std::clamp(m_mouseY - 14.0f, map.top + 2.0f, map.bottom - 30.0f);
    D2D1_RECT_F rect = D2D1::RectF(map.right + 6.0f, top, map.right + 6.0f + width, top + 28.0f);
    m_canvas.FillRound(rect, theme.corner, theme.text);
    m_canvas.DrawText(text, D2D1::RectF(rect.left + 10.0f, rect.top, rect.right, rect.bottom), FONT_UI, 12.0f, TEXT_LEFT, theme.background);
}

void CCompareView::DrawSideScroll()
{
    const Theme& theme = m_settings.GetTheme();
    float top = m_rect.top + GetViewHeight();
    float left = m_rect.left + MAP_WIDTH;
    float width = m_rect.right - left;
    float maxScroll = GetMaxSideScroll();

    m_canvas.FillRect(D2D1::RectF(left, top, m_rect.right, top + SIDE_SCROLL_HEIGHT), theme.panel);
    if (maxScroll <= 0.0f)
    {
        return;
    }

    float shown = width / (width + maxScroll);
    float offset = m_sideScroll / maxScroll * width * (1.0f - shown);
    m_canvas.FillRound(D2D1::RectF(left + offset + 2.0f, top + 3.0f, left + offset + width * shown - 2.0f, top + 9.0f), 3.0f, theme.border);
}

// 현재 줄의 좌우를 위아래로 겹쳐 보여 준다. 긴 줄에서 어디가 다른지 찾기 쉽다.
void CCompareView::DrawDetail()
{
    const Theme& theme = m_settings.GetTheme();
    const std::vector<DiffRow>& rows = m_document.GetRows();
    D2D1_RECT_F detail = GetDetailRect();
    const float LINE = m_settings.GetLineHeight() + 6.0f;

    m_canvas.FillRect(detail, theme.background);
    m_canvas.DrawLine(detail.left, detail.top + 0.5f, detail.right, detail.top + 0.5f, theme.border, 1.0f);

    for (int i = SIDE_LEFT; i < SIDE_COUNT; ++i)
    {
        Side side = static_cast<Side>(i);
        std::wstring name = L"왼쪽";
        float top = detail.top + 6.0f + i * LINE;

        if (side == SIDE_RIGHT)
        {
            name = L"오른쪽";
        }
        m_canvas.DrawText(name, D2D1::RectF(detail.left + 14.0f, top, detail.left + 70.0f, top + LINE), FONT_UI, 12.0f, TEXT_LEFT, theme.muted);
        if (m_currentRow >= static_cast<int>(rows.size()) || rows[m_currentRow].line[side] < 0)
        {
            continue;
        }

        CachedLine line = MakeLine(side, m_currentRow, m_settings.GetFontSize() + 1.0f, LINE);
        float left = detail.left + 70.0f;
        m_canvas.PushClip(D2D1::RectF(left, top, detail.right, top + LINE));
        for (const D2D1_RECT_F& word : line.words)
        {
            m_canvas.FillRound(D2D1::RectF(left + word.left - m_sideScroll, top + 2.0f, left + word.right - m_sideScroll, top + LINE - 2.0f), 2.0f, theme.wordColor[GetDiffColor(rows[m_currentRow].kind)]);
        }
        if (line.layout.Get() != nullptr)
        {
            m_canvas.DrawLayout(line.layout.Get(), left - m_sideScroll, top, theme.text);
        }
        m_canvas.PopClip();
    }
}
