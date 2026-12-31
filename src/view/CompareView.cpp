// 비교 화면의 구현
//
// 스크롤 값 m_scroll 은 항상 "일반 스타일로 늘어놓았을 때의 높이" 를 기준으로 한다.
// 연결 띠 스타일은 좌우 줄 수가 달라 같은 값을 그대로 쓸 수 없으므로 GetSideScroll 이 쪽마다 환산한다.
// 덕분에 스타일을 바꿔도 보던 자리가 유지된다.

#include "CompareView.h"

#include "../core/Syntax.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <cwctype>

static const float MAP_WIDTH = 26.0f;
static const float CODE_MAP_WIDTH = 104.0f;

// 위치 막대에서 차이 표시와 현재 화면 사각형의 최소 높이
static const float MIN_MARK = 2.0f;
static const float MIN_BOX = 8.0f;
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

static bool IsWordChar(wchar_t c)
{
    return c == L'_' || iswalnum(c) != 0;
}

static bool IsBefore(const TextPos& a, const TextPos& b)
{
    return a.line < b.line || (a.line == b.line && a.column < b.column);
}

static bool IsHitBefore(const FindHit& a, const FindHit& b)
{
    if (a.side != b.side)
    {
        return a.side < b.side;
    }
    return a.line < b.line;
}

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

static bool IsInside(const D2D1_RECT_F& rect, float x, float y)
{
    return x >= rect.left && x < rect.right && y >= rect.top && y < rect.bottom;
}

CCompareView::CCompareView(CCanvas& canvas, CDocument& document, const Settings& settings) : m_canvas(canvas), m_document(document), m_settings(settings)
{
}

void CCompareView::SetRect(const D2D1_RECT_F& rect)
{
    if (memcmp(&rect, &m_rect, sizeof(rect)) != 0)
    {
        m_motion.Follow();
    }
    m_rect = rect;
    LimitScroll();
}

void CCompareView::ClearCache()
{
    m_cache[SIDE_LEFT].clear();
    m_cache[SIDE_RIGHT].clear();
    m_detailRow = -1;
    ++m_rebuilds;
}

// 펼쳐 둔 줄을 줄 번호로 옮겨 적는다. 고친 뒤 행 번호가 달라져도 펼친 곳이 다시 접히지 않게 하기 위해서다.
void CCompareView::KeepUnfolded()
{
    const std::vector<DiffRow>& rows = m_document.GetRows();
    std::vector<bool> unfolded(rows.size(), false);

    for (size_t i = 0; i < rows.size(); ++i)
    {
        int line = rows[i].line[SIDE_LEFT];
        if (line >= 0 && line < static_cast<int>(m_unfoldedLines.size()))
        {
            unfolded[i] = m_unfoldedLines[line];
        }
    }
    m_unfolded = unfolded;
}

void CCompareView::Update()
{
    const std::vector<DiffRow>& rows = m_document.GetRows();
    int rowCount = static_cast<int>(rows.size());
    int quickRow = m_document.GetQuickRow();
    size_t itemCount = m_items.size();

    // 줄 번호로 적어 둔 표시는 내용이 바뀌면 맞지 않는다
    if (m_revision != m_document.GetRevision())
    {
        ClearSymbol();
        m_copyAnim.Stop();
    }

    if (m_revision + 1 == m_document.GetRevision() && quickRow >= 0)
    {
        // 한 줄만 바뀌었으면 그 줄만 다시 만든다. 큰 파일에서도 글자를 칠 때 버벅이지 않는다.
        m_revision = m_document.GetRevision();
        m_cache[SIDE_LEFT].erase(quickRow);
        m_cache[SIDE_RIGHT].erase(quickRow);
        UpdateCommentStates(quickRow);
    }
    else if (m_revision != m_document.GetRevision())
    {
        m_revision = m_document.GetRevision();
        KeepUnfolded();
        BuildCommentStates();
        ClearCache();
    }

    // 되돌리기나 복사로 내용이 짧아졌을 수 있다. 줄뿐 아니라 열도 새 내용 안으로 당겨야 한다.
    m_caret = m_document.LimitPosition(m_focus, m_caret);
    m_anchor = m_document.LimitPosition(m_focus, m_anchor);
    m_currentRow = std::clamp(m_currentRow, 0, std::max(0, rowCount - 1));

    // 고치는 동안 행이 밀려도 커서가 있는 줄을 따라간다. 빈자리를 고른 상태라면 그대로 둔다.
    if (m_currentRow < rowCount && rows[m_currentRow].line[m_focus] >= 0)
    {
        m_currentRow = std::max(0, m_document.GetRowOfLine(m_focus, m_caret.line));
    }
    m_currentHunk = FindHunk(m_currentRow);
    m_hover = CopyButton();
    BuildItems();
    LimitScroll();
    if (m_items.size() != itemCount)
    {
        m_motion.Follow();
    }
}

// 확인 창이 떠 있는 동안에도 화면은 다시 그려진다. 문서가 먼저 바뀌어 있으면 줄 번호가 어긋나므로 쓰기 전에 맞춘다.
void CCompareView::EnsureUpdated()
{
    if (m_revision != m_document.GetRevision())
    {
        Update();
    }
}

void CCompareView::ResetPosition()
{
    m_scroll = 0.0f;
    m_sideScroll = 0.0f;
    m_currentRow = 0;
    m_caret = TextPos();
    m_anchor = TextPos();
    m_unfoldedLines.clear();
    m_motion.Stop();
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

        // 고치는 중인 줄이 같아졌다고 눈앞에서 접히면 안 된다
        if (m_currentRow < rowCount)
        {
            visible[m_currentRow] = true;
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
// 가로 스크롤 범위를 정하기 위한 어림값. 한글은 영문 두 글자 폭으로 센다.
static int GetTextWidth(const std::wstring& text)
{
    int width = 0;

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
    return width;
}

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

            m_inComment[side][i] = inComment;
            if (isCode && (inComment || text.find(L"/*") != std::wstring::npos))
            {
                // 여러 줄 주석과 상관없는 줄은 상태가 바뀔 수 없으므로 읽지 않는다
                ParseSyntax(text, inComment);
            }
            m_longest = std::max(m_longest, GetTextWidth(text));
        }
    }
}

// 한 줄만 바뀌었을 때 주석 상태를 고친다. 다음 줄의 상태가 전과 같아지면 그 아래는 볼 필요가 없다.
void CCompareView::UpdateCommentStates(int row)
{
    for (int side = SIDE_LEFT; side < SIDE_COUNT; ++side)
    {
        const CTextFile& file = m_document.GetFile(static_cast<Side>(side));
        int line = m_document.GetRows()[row].line[side];
        int count = static_cast<int>(file.lines.size());

        if (line < 0 || line >= count)
        {
            continue;
        }
        m_longest = std::max(m_longest, GetTextWidth(file.lines[line].text));
        if (!IsCodeFile(file.GetPath()))
        {
            continue;
        }

        bool inComment = m_inComment[side][line];
        for (int i = line; i + 1 < count; ++i)
        {
            ParseSyntax(file.lines[i].text, inComment);
            if (m_inComment[side][i + 1] == inComment)
            {
                break;
            }
            m_inComment[side][i + 1] = inComment;
            ++m_rebuilds;
            m_cache[side].erase(m_document.GetRowOfLine(static_cast<Side>(side), i + 1));
        }
    }
}

float CCompareView::GetMapWidth() const
{
    if (m_settings.codeMap)
    {
        return CODE_MAP_WIDTH;
    }
    return MAP_WIDTH;
}

D2D1_RECT_F CCompareView::GetMapRect() const
{
    return D2D1::RectF(m_rect.left, m_rect.top, m_rect.left + GetMapWidth(), m_rect.bottom - GetDetailHeight());
}

D2D1_RECT_F CCompareView::GetMiddleRect() const
{
    float width = MIDDLE_NORMAL;
    if (m_settings.style == STYLE_RIBBON)
    {
        width = MIDDLE_RIBBON;
    }

    float center = (m_rect.left + GetMapWidth() + m_rect.right) / 2.0f;
    float left = std::floor(center - width / 2.0f);
    return D2D1::RectF(left, m_rect.top, left + width, m_rect.top + GetViewHeight());
}

D2D1_RECT_F CCompareView::GetPaneRect(Side side) const
{
    D2D1_RECT_F middle = GetMiddleRect();

    if (side == SIDE_LEFT)
    {
        return D2D1::RectF(m_rect.left + GetMapWidth(), middle.top, middle.left, middle.bottom);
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
    m_motion.Stop();

    // 새 크기로 바로 바꾸고, 옛 크기에서 늘어나는 것처럼 보이게만 한다
    float from = 1.0f / ratio;
    if (m_zoomAnim.IsRunning())
    {
        from *= m_zoomAnim.Get();
    }
    if (m_settings.motion == MOTION_FULL)
    {
        m_zoomAnim.Start(from, 1.0f, 460.0f, EASE_ELASTIC);
    }
    if (m_settings.motion == MOTION_SIMPLE)
    {
        m_zoomAnim.Start(from, 1.0f, 180.0f, EASE_OUT);
    }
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

    // 끝에서 튕기는 동안에는 범위를 넘은 값이 온다. 넘은 만큼은 양쪽에 똑같이 더한다.
    float scroll = std::clamp(m_scroll, 0.0f, GetMaxScroll());
    float over = m_scroll - scroll;
    float remain = GetMaxScroll() - scroll;
    float anchor = viewHeight / 3.0f;

    if (scroll < anchor)
    {
        anchor = scroll;
    }
    if (viewHeight - remain > anchor)
    {
        anchor = viewHeight - remain;
    }
    if (GetMaxScroll() <= 0.0f)
    {
        anchor = 0.0f;
    }

    float position = GetLinePosition(side, (scroll + anchor) / lineHeight);
    return std::max(0.0f, position * lineHeight - anchor) + over;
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
    const std::vector<DiffRow>& rows = m_document.GetRows();

    m_currentRow = row;
    m_currentHunk = FindHunk(row);
    if (row < 0 || row >= static_cast<int>(rows.size()))
    {
        return;
    }

    // 지금 쪽에 줄이 없으면 반대쪽으로 커서를 옮긴다
    if (rows[row].line[m_focus] < 0)
    {
        Side other = SIDE_LEFT;
        if (m_focus == SIDE_LEFT)
        {
            other = SIDE_RIGHT;
        }
        m_focus = other;
    }
    m_caret.line = std::max(0, rows[row].line[m_focus]);
    m_caret.column = 0;
    m_anchor = m_caret;
    m_wantedX = -1.0f;
}

Side CCompareView::GetFocusSide() const
{
    return m_focus;
}

TextPos CCompareView::GetCaret() const
{
    return m_caret;
}

void CCompareView::SetCaret(Side side, TextPos position, bool extend)
{
    if (side != m_focus)
    {
        extend = false;
    }
    m_focus = side;
    position = m_document.LimitPosition(side, position);
    m_caret = position;
    if (!extend)
    {
        m_anchor = position;
    }

    int row = m_document.GetRowOfLine(side, position.line);
    if (row >= 0)
    {
        m_currentRow = row;
        m_currentHunk = FindHunk(row);

        // 접힌 곳으로 커서가 가면 그 구간을 편다
        if (!m_items.empty())
        {
            Item item = m_items[FindItem(row)];
            for (int i = 0; i < item.folded; ++i)
            {
                Unfold(item.row + i);
            }
            if (item.folded > 0)
            {
                BuildItems();
            }
        }
    }
    m_caretVisible = true;
    m_wantedX = -1.0f;
    ShowCaret();
}

bool CCompareView::HasSelection() const
{
    return m_caret.line != m_anchor.line || m_caret.column != m_anchor.column;
}

void CCompareView::GetSelection(TextPos& begin, TextPos& end) const
{
    begin = m_anchor;
    end = m_caret;
    if (IsBefore(m_caret, m_anchor))
    {
        begin = m_caret;
        end = m_anchor;
    }
}

void CCompareView::SelectAll()
{
    const std::vector<TextLine>& lines = m_document.GetFile(m_focus).lines;

    if (lines.empty())
    {
        return;
    }
    m_anchor = TextPos();
    m_caret.line = static_cast<int>(lines.size()) - 1;
    m_caret.column = static_cast<int>(lines.back().text.size());
}

void CCompareView::GetSelectedRows(int& begin, int& end) const
{
    TextPos from;
    TextPos to;

    begin = m_currentRow;
    end = m_currentRow + 1;
    if (!HasSelection())
    {
        return;
    }
    GetSelection(from, to);

    // 다음 줄 맨 앞에서 끝난 선택은 그 줄을 고른 것이 아니다
    if (to.column == 0 && to.line > from.line)
    {
        --to.line;
    }
    begin = m_document.GetRowOfLine(m_focus, from.line);
    end = m_document.GetRowOfLine(m_focus, to.line) + 1;
}

bool CCompareView::CanCopyRows() const
{
    const std::vector<DiffRow>& rows = m_document.GetRows();

    if (HasSelection())
    {
        return true;
    }
    return m_currentRow >= 0 && m_currentRow < static_cast<int>(rows.size()) && rows[m_currentRow].kind != ROW_SAME;
}

void CCompareView::GoToDifferentRow(int row)
{
    const std::vector<DiffRow>& rows = m_document.GetRows();

    for (int i = std::max(0, row); i < static_cast<int>(rows.size()); ++i)
    {
        if (rows[i].kind != ROW_SAME && rows[i].kind != ROW_MINOR)
        {
            SelectRow(i);
            ShowRow(i);
            return;
        }
    }
}

void CCompareView::InsertText(const std::wstring& text, bool typing)
{
    TextPos begin;
    TextPos end;

    GetSelection(begin, end);
    TextPos caret = m_document.EditText(m_focus, begin, end, text, typing);
    Update();
    SetCaret(m_focus, caret, false);
}

void CCompareView::DeleteText(bool forward, bool word)
{
    const std::vector<TextLine>& lines = m_document.GetFile(m_focus).lines;
    TextPos begin = m_caret;
    TextPos end = m_caret;

    if (HasSelection())
    {
        InsertText(std::wstring(), false);
        return;
    }
    if (lines.empty())
    {
        return;
    }

    const std::wstring& text = lines[m_caret.line].text;
    if (forward)
    {
        if (m_caret.column < static_cast<int>(text.size()))
        {
            end.column = m_caret.column + 1;

            // 이모지처럼 두 칸을 쓰는 글자는 함께 지운다. 반만 남으면 저장할 수 없는 글자가 된다.
            if (end.column < static_cast<int>(text.size()) && IS_SURROGATE_PAIR(text[m_caret.column], text[end.column]))
            {
                ++end.column;
            }
            while (word && end.column < static_cast<int>(text.size()) && IsWordChar(text[end.column]) == IsWordChar(text[m_caret.column]))
            {
                ++end.column;
            }
        }
        else if (m_caret.line + 1 < static_cast<int>(lines.size()))
        {
            end.line = m_caret.line + 1;
            end.column = 0;
        }
    }
    else
    {
        if (m_caret.column > 0)
        {
            begin.column = m_caret.column - 1;
            if (begin.column > 0 && IS_SURROGATE_PAIR(text[begin.column - 1], text[begin.column]))
            {
                --begin.column;
            }
            while (word && begin.column > 0 && IsWordChar(text[begin.column - 1]) == IsWordChar(text[m_caret.column - 1]))
            {
                --begin.column;
            }
        }
        else if (m_caret.line > 0)
        {
            begin.line = m_caret.line - 1;
            begin.column = static_cast<int>(lines[begin.line].text.size());
        }
    }
    if (!IsBefore(begin, end))
    {
        return;
    }

    TextPos caret = m_document.EditText(m_focus, begin, end, std::wstring(), false);
    Update();
    SetCaret(m_focus, caret, false);
}

void CCompareView::SelectWord()
{
    const std::vector<TextLine>& lines = m_document.GetFile(m_focus).lines;
    if (lines.empty())
    {
        return;
    }

    const std::wstring& text = lines[m_caret.line].text;
    int begin = m_caret.column;
    int end = m_caret.column;
    while (begin > 0 && IsWordChar(text[begin - 1]))
    {
        --begin;
    }
    while (end < static_cast<int>(text.size()) && IsWordChar(text[end]))
    {
        ++end;
    }
    m_anchor = { m_caret.line, begin };
    m_caret.column = end;
}

float CCompareView::GetTextLeft(Side side) const
{
    return GetPaneRect(side).left + GetNumberWidth() + GetSymbolWidth() - 4.0f;
}

float CCompareView::GetColumnX(Side side, int row, int column)
{
    const CachedLine& line = GetCachedLine(side, row);

    if (line.chars.empty())
    {
        return 0.0f;
    }
    return line.chars[std::min(static_cast<size_t>(column), line.chars.size() - 1)];
}

// 화면의 가로 위치에서 가장 가까운 글자 사이를 찾는다
TextPos CCompareView::GetTextAt(Side side, int row, float x)
{
    const CachedLine& line = GetCachedLine(side, row);
    float wanted = x - GetTextLeft(side) + m_sideScroll;
    TextPos position;

    position.line = m_document.GetRows()[row].line[side];
    if (position.line < 0)
    {
        // 그 쪽에 줄이 없는 자리. 빈 파일에서는 어디를 짚어도 여기로 온다.
        return TextPos();
    }
    for (size_t i = 0; i + 1 < line.chars.size(); ++i)
    {
        if (wanted < (line.chars[i] + line.chars[i + 1]) / 2.0f)
        {
            break;
        }
        position.column = static_cast<int>(i) + 1;
    }

    int length = static_cast<int>(m_document.GetFile(side).lines[position.line].text.size());
    position.column = std::min(position.column, length);
    return position;
}

// 커서가 화면 밖이면 보일 만큼만 옮긴다
void CCompareView::ShowCaret()
{
    int row = m_document.GetRowOfLine(m_focus, m_caret.line);
    if (row < 0 || m_items.empty())
    {
        return;
    }

    float lineHeight = m_settings.GetLineHeight();
    float bottom = m_rect.top + GetViewHeight();
    int item = FindItem(row);

    // 연결 띠에서는 한쪽을 1만큼 옮기려면 전체를 다른 만큼 움직여야 해서 몇 번 나눠 다가간다
    for (int i = 0; i < 8; ++i)
    {
        float top = GetItemTop(m_focus, item);
        if (top < m_rect.top)
        {
            m_scroll -= m_rect.top - top;
        }
        else if (top + lineHeight > bottom)
        {
            m_scroll += top + lineHeight - bottom;
        }
        else
        {
            break;
        }
        LimitScroll();
    }

    float x = GetColumnX(m_focus, row, m_caret.column);
    float shown = GetPaneRect(m_focus).right - GetTextLeft(m_focus);
    if (x < m_sideScroll)
    {
        m_sideScroll = std::max(0.0f, x - 40.0f);
    }
    if (x > m_sideScroll + shown - 20.0f)
    {
        m_sideScroll = x - shown + 60.0f;
    }
    LimitScroll();
}

// 같은 쪽에서 줄이 있는 다음 행으로 옮긴다. 빈자리와 접힌 곳은 건너뛴다.
void CCompareView::MoveCaretRow(int amount, bool extend)
{
    const std::vector<DiffRow>& rows = m_document.GetRows();
    int row = m_document.GetRowOfLine(m_focus, m_caret.line);
    int step = 1;

    if (row < 0 || m_items.empty())
    {
        return;
    }
    if (m_wantedX < 0.0f)
    {
        m_wantedX = GetColumnX(m_focus, row, m_caret.column);
    }
    if (amount < 0)
    {
        step = -1;
        amount = -amount;
    }

    int item = FindItem(row);
    int target = item;
    while (amount > 0)
    {
        item += step;
        if (item < 0 || item >= static_cast<int>(m_items.size()))
        {
            break;
        }
        if (m_items[item].folded == 0 && rows[m_items[item].row].line[m_focus] >= 0)
        {
            target = item;
            --amount;
        }
    }

    float wanted = m_wantedX;
    SetCaret(m_focus, GetTextAt(m_focus, m_items[target].row, GetTextLeft(m_focus) + wanted - m_sideScroll), extend);
    m_wantedX = wanted;
}

bool CCompareView::OnKey(WPARAM key, bool control, bool shift)
{
    const std::vector<TextLine>& lines = m_document.GetFile(m_focus).lines;
    int page = std::max(1, static_cast<int>(GetViewHeight() / m_settings.GetLineHeight()) - 1);
    int length = 0;
    TextPos next = m_caret;

    if (!lines.empty())
    {
        length = static_cast<int>(lines[m_caret.line].text.size());
    }
    switch (key)
    {
    case VK_UP:
        if (control)
        {
            ScrollBy(-1.0f);
            return true;
        }
        MoveCaretRow(-1, shift);
        return true;

    case VK_DOWN:
        if (control)
        {
            ScrollBy(1.0f);
            return true;
        }
        MoveCaretRow(1, shift);
        return true;

    case VK_PRIOR:
        m_scroll -= page * m_settings.GetLineHeight();
        LimitScroll();
        MoveCaretRow(-page, shift);
        return true;

    case VK_NEXT:
        m_scroll += page * m_settings.GetLineHeight();
        LimitScroll();
        MoveCaretRow(page, shift);
        return true;

    case VK_LEFT:
        if (HasSelection() && !shift)
        {
            TextPos end;
            GetSelection(next, end);
        }
        else if (m_caret.column > 0)
        {
            const std::wstring& text = lines[m_caret.line].text;
            --next.column;

            // 단어 이동은 공백을 지나 앞 단어의 처음까지 간다
            while (control && next.column > 0 && iswspace(text[next.column]))
            {
                --next.column;
            }
            while (control && next.column > 0 && IsWordChar(text[next.column]) && IsWordChar(text[next.column - 1]))
            {
                --next.column;
            }
        }
        else if (m_caret.line > 0)
        {
            --next.line;
            next.column = static_cast<int>(lines[next.line].text.size());
        }
        SetCaret(m_focus, next, shift);
        return true;

    case VK_RIGHT:
        if (HasSelection() && !shift)
        {
            TextPos begin;
            GetSelection(begin, next);
        }
        else if (m_caret.column < length)
        {
            const std::wstring& text = lines[m_caret.line].text;
            ++next.column;
            while (control && next.column < length && IsWordChar(text[next.column]) && IsWordChar(text[next.column - 1]))
            {
                ++next.column;
            }
            while (control && next.column < length && iswspace(text[next.column]))
            {
                ++next.column;
            }
        }
        else if (m_caret.line + 1 < static_cast<int>(lines.size()))
        {
            ++next.line;
            next.column = 0;
        }
        SetCaret(m_focus, next, shift);
        return true;

    case VK_HOME:
        next.column = 0;
        if (control)
        {
            next.line = 0;
        }
        else if (!lines.empty())
        {
            // 첫 번째는 글자가 시작하는 곳, 한 번 더 누르면 줄의 맨 앞으로 간다
            size_t first = lines[m_caret.line].text.find_first_not_of(L" \t");
            if (first != std::wstring::npos && static_cast<int>(first) != m_caret.column)
            {
                next.column = static_cast<int>(first);
            }
        }
        SetCaret(m_focus, next, shift);
        return true;

    case VK_END:
        next.column = length;
        if (control && !lines.empty())
        {
            next.line = static_cast<int>(lines.size()) - 1;
            next.column = static_cast<int>(lines.back().text.size());
        }
        SetCaret(m_focus, next, shift);
        return true;
    }
    return false;
}

void CCompareView::SetFocused(bool focused)
{
    m_focused = focused;
    m_caretVisible = true;
}

void CCompareView::BlinkCaret()
{
    m_caretVisible = !m_caretVisible;
}

void CCompareView::SetHits(const std::vector<FindHit>* hits)
{
    m_hits = hits;
}

void CCompareView::SetPendingPin(Side side, int line)
{
    m_pinSide = side;
    m_pinLine = line;
}

bool CCompareView::GetCaretRect(D2D1_RECT_F& rect) const
{
    int row = m_document.GetRowOfLine(m_focus, m_caret.line);
    if (row < 0 || m_items.empty() || m_revision != m_document.GetRevision())
    {
        return false;
    }

    auto found = m_cache[m_focus].find(row);
    float x = GetTextLeft(m_focus) - m_sideScroll;
    if (found != m_cache[m_focus].end() && !found->second.chars.empty())
    {
        x += found->second.chars[std::min(static_cast<size_t>(m_caret.column), found->second.chars.size() - 1)];
    }

    float top = GetItemTop(m_focus, FindItem(row));
    rect = D2D1::RectF(x, top, x + 1.0f, top + m_settings.GetLineHeight());
    return top >= m_rect.top - 1.0f && top < m_rect.top + GetViewHeight();
}

void CCompareView::Unfold(int row)
{
    int line = m_document.GetRows()[row].line[SIDE_LEFT];

    m_unfolded[row] = true;
    if (line >= 0)
    {
        if (line >= static_cast<int>(m_unfoldedLines.size()))
        {
            m_unfoldedLines.resize(line + 1, false);
        }
        m_unfoldedLines[line] = true;
    }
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
    SelectRow(m_document.GetHunks()[hunk].rowBegin);
    m_currentHunk = hunk;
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

void CCompareView::GoToHunk(int hunk)
{
    SelectHunk(hunk);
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
    float wanted = m_scroll + rows * m_settings.GetLineHeight();

    m_scroll = wanted;
    LimitScroll();

    // 끝에서 더 돌리면 살짝 밀렸다가 돌아온다
    if (m_settings.motion == MOTION_FULL && GetMaxScroll() > 0.0f && !m_dragText)
    {
        m_motion.Kick(wanted - m_scroll);
    }
}

void CCompareView::SettleScroll()
{
    m_scroll += m_motion.GetOffset();
    LimitScroll();
    m_motion.Stop();
}

// 복사 애니메이션의 전체 시간과, 그 안에서 줄 하나가 날아가는 시간(ms). 나머지는 빛이 지나가는 시간이다.
static const float COPY_TIME = 1050.0f;
static const float COPY_FLY = 430.0f;
static const float COPY_STAGGER = 130.0f;
static const float COPY_LIGHT = 560.0f;

void CCompareView::StartCopy(Side side, int begin, int end)
{
    if (m_settings.motion == MOTION_OFF)
    {
        return;
    }
    m_copySide = side;
    m_copyBegin = begin;
    m_copyEnd = end;

    // 값은 진행된 시간(ms)이다. 곡선은 줄마다 따로 태운다.
    m_copyAnim.Start(0.0f, COPY_TIME, COPY_TIME, EASE_LINEAR);
}

bool CCompareView::IsCopying(Side side, int line) const
{
    return side == m_copySide && line >= m_copyBegin && line < m_copyEnd && m_copyAnim.IsRunning();
}

void CCompareView::StartSwap()
{
    if (m_settings.motion == MOTION_FULL)
    {
        m_swapAnim.Start(1.0f, 0.0f, 480.0f, EASE_SPRING);
    }
    if (m_settings.motion == MOTION_SIMPLE)
    {
        m_swapAnim.Start(1.0f, 0.0f, 220.0f, EASE_OUT);
    }
}

void CCompareView::ClearSymbol()
{
    m_symbol.clear();
    m_symbolLines.clear();
    m_symbolCount[SIDE_LEFT] = 0;
    m_symbolCount[SIDE_RIGHT] = 0;
}

const std::wstring& CCompareView::GetSymbol() const
{
    return m_symbol;
}

int CCompareView::GetSymbolCount(Side side) const
{
    return m_symbolCount[side];
}

bool CCompareView::IsFunctionSymbol() const
{
    return m_symbolIsFunction;
}

static bool IsQuietKind(SyntaxKind kind)
{
    return kind == SYNTAX_COMMENT || kind == SYNTAX_STRING;
}

// 한 줄에서 표시할 이름이 시작하는 자리를 모두 찾는다. count 가 counter 의 일부로 잡히지 않게 앞뒤 글자를 확인한다.
std::vector<int> CCompareView::FindSymbol(const std::wstring& text, const std::vector<SyntaxSpan>& quiet) const
{
    std::vector<int> found;
    size_t length = m_symbol.size();

    for (size_t at = text.find(m_symbol); at != std::wstring::npos; at = text.find(m_symbol, at + length))
    {
        bool whole = (at == 0 || !IsWordChar(text[at - 1])) && (at + length >= text.size() || !IsWordChar(text[at + length]));
        for (const SyntaxSpan& span : quiet)
        {
            if (static_cast<int>(at) >= span.begin && static_cast<int>(at) < span.begin + span.length)
            {
                whole = false;
            }
        }
        if (whole)
        {
            found.push_back(static_cast<int>(at));
        }
    }
    return found;
}

// 컴파일러처럼 뜻까지 가리지는 않는다. 서로 다른 함수에 있는 같은 이름의 변수도 함께 표시된다.
void CCompareView::MarkSymbol()
{
    const CTextFile& file = m_document.GetFile(m_focus);
    std::wstring symbol;
    bool isFunction = false;

    if (!HasSelection() && m_caret.line < static_cast<int>(file.lines.size()))
    {
        const std::wstring& text = file.lines[m_caret.line].text;
        size_t begin = std::min(static_cast<size_t>(m_caret.column), text.size());
        size_t end = begin;
        while (begin > 0 && IsWordChar(text[begin - 1]))
        {
            --begin;
        }
        while (end < text.size() && IsWordChar(text[end]))
        {
            ++end;
        }
        if (end > begin && iswdigit(text[begin]) == 0)
        {
            symbol = text.substr(begin, end - begin);
        }

        size_t next = text.find_first_not_of(L" \t", end);
        isFunction = next != std::wstring::npos && text[next] == L'(';

        // 예약어, 주석, 문자열은 이름이 아니다
        if (IsCodeFile(file.GetPath()) && m_caret.line < static_cast<int>(m_inComment[m_focus].size()))
        {
            bool inComment = m_inComment[m_focus][m_caret.line];
            for (const SyntaxSpan& span : ParseSyntax(text, inComment))
            {
                bool covers = static_cast<int>(begin) >= span.begin && static_cast<int>(begin) < span.begin + span.length;
                if (covers && (IsQuietKind(span.kind) || span.kind == SYNTAX_KEYWORD || span.kind == SYNTAX_CONTROL || span.kind == SYNTAX_PREPROCESSOR))
                {
                    symbol.clear();
                }
            }
        }
    }
    m_symbolIsFunction = isFunction;
    if (symbol == m_symbol)
    {
        return;
    }
    ClearSymbol();
    m_symbol = symbol;
    if (symbol.empty())
    {
        return;
    }

    for (int i = SIDE_LEFT; i < SIDE_COUNT; ++i)
    {
        const CTextFile& target = m_document.GetFile(static_cast<Side>(i));
        bool isCode = IsCodeFile(target.GetPath());

        for (size_t line = 0; line < target.lines.size(); ++line)
        {
            // 대부분의 줄에는 이름이 없다. 있는 줄만 주석과 문자열을 가려내도 충분히 빠르다.
            const std::wstring& text = target.lines[line].text;
            if (text.find(symbol) == std::wstring::npos)
            {
                continue;
            }

            std::vector<SyntaxSpan> quiet;
            if (isCode && line < m_inComment[i].size())
            {
                bool inComment = m_inComment[i][line];
                for (const SyntaxSpan& span : ParseSyntax(text, inComment))
                {
                    if (IsQuietKind(span.kind))
                    {
                        quiet.push_back(span);
                    }
                }
            }

            int count = static_cast<int>(FindSymbol(text, quiet).size());
            if (count > 0)
            {
                SymbolLine found;
                found.side = static_cast<Side>(i);
                found.line = static_cast<int>(line);
                m_symbolLines.push_back(found);
                m_symbolCount[i] += count;
            }
        }
    }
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

// 위치 막대의 한 지점이 가리키는 행. 비교한 것이 없으면 -1
// 긴 파일에서는 막대의 1픽셀이 수십 줄이라 눈으로 정확히 맞출 수 없다. 표시된 차이 위를 짚으면 그 차이로 맞춰 준다.
int CCompareView::GetMapRow(float y) const
{
    const float REACH = 3.0f;
    D2D1_RECT_F map = GetMapRect();
    int rowCount = static_cast<int>(m_document.GetRows().size());
    float height = map.bottom - map.top;
    float lineHeight = m_settings.GetLineHeight();

    if (rowCount == 0)
    {
        return -1;
    }

    float ratio = std::clamp((y - map.top) / height, 0.0f, 1.0f);
    int row = std::min(rowCount - 1, static_cast<int>(ratio * rowCount));
    if (rowCount > height)
    {
        float best = REACH;
        for (const Hunk& hunk : m_document.GetHunks())
        {
            float top = map.top + hunk.rowBegin * height / rowCount;
            float bottom = std::max(top + MIN_MARK, map.top + hunk.rowEnd * height / rowCount);
            float distance = std::max({ 0.0f, top - y, y - bottom });
            int size = hunk.rowEnd - hunk.rowBegin;
            if (hunk.kind == ROW_MINOR || distance >= best || size * lineHeight > GetViewHeight())
            {
                continue;
            }
            best = distance;
            row = hunk.rowBegin + size / 2;
        }
    }

    return row;
}

// 위치 막대에서 짚은 곳을 화면 가운데로 가져온다
void CCompareView::ScrollToMap(float y)
{
    int row = GetMapRow(y);

    if (row < 0)
    {
        return;
    }

    // 연결 띠에서는 좌우의 같은 줄이 위에서 3분의 1 지점에서 만난다. 그 자리에 놓아야 양쪽이 함께 보인다.
    float place = 0.5f;
    if (m_settings.style == STYLE_RIBBON)
    {
        place = 1.0f / 3.0f;
    }
    m_scroll = (FindItem(row) + 0.5f) * m_settings.GetLineHeight() - GetViewHeight() * place;
    LimitScroll();
    m_motion.Follow();
}

// 지금 화면에 보이는 첫 행과, 마지막 행의 다음 행
void CCompareView::GetShownRows(int& begin, int& end) const
{
    float lineHeight = m_settings.GetLineHeight();
    int rowCount = static_cast<int>(m_document.GetRows().size());

    begin = rowCount;
    end = 0;
    for (int side = SIDE_LEFT; side < SIDE_COUNT; ++side)
    {
        // 연결 띠에서는 좌우가 따로 움직이므로 양쪽에 보이는 범위를 합친다
        float scroll = GetSideScroll(static_cast<Side>(side));
        int total = static_cast<int>(m_items.size());
        if (m_settings.style == STYLE_RIBBON)
        {
            total = static_cast<int>(m_sideItems[side].size());
        }
        if (total == 0)
        {
            continue;
        }

        int first = std::clamp(static_cast<int>(scroll / lineHeight), 0, total - 1);
        int last = std::clamp(static_cast<int>(std::ceil((scroll + GetViewHeight()) / lineHeight)) - 1, first, total - 1);
        if (m_settings.style == STYLE_RIBBON)
        {
            first = m_sideItems[side][first];
            last = m_sideItems[side][last];
        }
        begin = std::min(begin, m_items[first].row);
        end = std::max(end, m_items[last].row + std::max(1, m_items[last].folded));
    }
}

ViewAction CCompareView::OnMouseDown(float x, float y, int clicks, bool shift)
{
    EnsureUpdated();
    SettleScroll();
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
            // 글이 끝난 아래쪽을 누르면 마지막 줄 끝으로 간다
            TextPos last;
            last.line = static_cast<int>(m_document.GetFile(static_cast<Side>(side)).lines.size());
            last.column = 1000000;
            SetCaret(static_cast<Side>(side), last, shift);
            return VIEW_ACTION_REDRAW;
        }
        if (m_items[item].folded > 0)
        {
            Item fold = m_items[item];
            for (int i = 0; i < fold.folded; ++i)
            {
                Unfold(fold.row + i);
            }
            BuildItems();
            LimitScroll();
            return VIEW_ACTION_REDRAW;
        }

        int row = m_items[item].row;
        if (m_document.GetRows()[row].line[side] < 0)
        {
            // 줄이 없는 빈자리. 커서를 둘 곳은 없지만 묶음은 고를 수 있어야 한다.
            m_currentRow = row;
            m_currentHunk = FindHunk(row);
            return VIEW_ACTION_REDRAW;
        }
        SetCaret(static_cast<Side>(side), GetTextAt(static_cast<Side>(side), row, x), shift);
        MarkSymbol();
        if (clicks == 2)
        {
            SelectWord();
        }
        else
        {
            m_dragText = true;
        }
        return VIEW_ACTION_REDRAW;
    }
    return VIEW_ACTION_NONE;
}

ViewAction CCompareView::OnMouseMove(float x, float y, bool pressed)
{
    EnsureUpdated();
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

    if (pressed && m_dragText)
    {
        // 위아래로 벗어나면 화면을 밀면서 계속 고른다
        if (y < m_rect.top)
        {
            ScrollBy(-1.0f);
        }
        if (y > m_rect.top + GetViewHeight())
        {
            ScrollBy(1.0f);
        }

        float inside = std::clamp(y, m_rect.top + 1.0f, m_rect.top + std::max(1.0f, GetViewHeight() - 1.0f));
        int item = FindItemAt(m_focus, inside);
        if (item >= 0 && m_items[item].folded == 0 && m_document.GetRows()[m_items[item].row].line[m_focus] >= 0)
        {
            SetCaret(m_focus, GetTextAt(m_focus, m_items[item].row, x), true);
        }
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
    if (m_settings.motion == MOTION_FULL && found.hunk >= 0 && (found.hunk != m_hover.hunk || found.action != m_hover.action))
    {
        m_buttonAnim.Start(1.0f, 1.18f, 420.0f, EASE_ELASTIC);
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
    m_dragText = false;
}

void CCompareView::OnMouseLeave()
{
    m_overMap = false;
    m_hover = CopyButton();
}

bool CCompareView::SelectAt(float x, float y, Side& side)
{
    SettleScroll();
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

        // 고른 글자가 있을 때 우클릭하면 그 선택에 대해 명령을 쓰려는 것이므로 그대로 둔다
        if (!HasSelection() && m_document.GetRows()[m_items[item].row].line[side] >= 0)
        {
            SetCaret(side, GetTextAt(side, m_items[item].row, x), false);
        }
        return true;
    }
    return false;
}

void CCompareView::Draw()
{
    EnsureUpdated();

    // 그리는 동안만 스크롤 값을 "보이는 자리" 로 바꿔 둔다. 그리는 함수들은 움직임을 몰라도 된다.
    // 픽셀에 맞추지 않으면 움직이는 동안 줄 경계가 어른거린다.
    float real = m_scroll;
    float scale = m_canvas.GetScale();
    float shown = m_motion.Step(m_scroll, GetViewHeight(), m_settings.motion);
    if (m_motion.IsMoving())
    {
        shown = std::round(shown * scale) / scale;
        m_canvas.RequestFrame();
    }

    // 그리는 도중에 끝나더라도 마지막 모습을 한 번 더 그리도록 먼저 확인한다
    if (m_swapAnim.IsRunning() || m_zoomAnim.IsRunning() || m_buttonAnim.IsRunning() || m_copyAnim.IsRunning())
    {
        m_canvas.RequestFrame();
    }
    m_scroll = shown;
    DrawScene();
    m_scroll = real;
}

void CCompareView::DrawScene()
{
    const Theme& theme = m_settings.GetTheme();
    bool moving = m_swapAnim.IsRunning() || m_zoomAnim.IsRunning();

    m_canvas.FillRect(m_rect, theme.background);
    m_buttons.clear();

    if (!m_items.empty() && !moving)
    {
        DrawPane(SIDE_LEFT);
        DrawPane(SIDE_RIGHT);
    }
    if (m_zoomAnim.IsRunning())
    {
        D2D1_RECT_F middle = GetMiddleRect();
        m_canvas.PushClip(middle);
        m_canvas.PushMove(0.0f, 0.0f, 1.0f, m_zoomAnim.Get(), middle.left, middle.top);
        DrawMiddle();
        m_canvas.PopMove();
        m_canvas.PopClip();
    }
    else
    {
        DrawMiddle();
    }

    // 자리를 바꾸는 동안에는 코드가 가운데 칸 위로 지나간다
    if (!m_items.empty() && moving)
    {
        DrawMovingPane(SIDE_LEFT);
        DrawMovingPane(SIDE_RIGHT);
    }
    if (m_copyAnim.IsRunning() && !m_items.empty() && !moving)
    {
        DrawCopying();
    }
    DrawMap();
    DrawSideScroll();
    DrawDetail();
    DrawMapTip();
}

// 빛 한 줄기가 왼쪽에서 오른쪽으로 지나간다. ratio 는 0 에서 1
void CCompareView::DrawLight(const D2D1_RECT_F& rect, float ratio)
{
    const float SLICE = 5.0f;
    float width = (rect.right - rect.left) * 0.42f;
    float left = rect.left - width + (rect.right - rect.left + width) * ratio;
    UINT32 color = m_settings.GetTheme().mergeMark;

    m_canvas.PushClip(rect);
    for (float x = 0.0f; x < width; x += SLICE)
    {
        // 앞쪽이 밝고 뒤로 갈수록 옅은 꼬리가 남아야 물결처럼 보인다
        float place = x / width;
        float light = place * place * std::sin(place * 3.14159f) * 1.7f;
        m_canvas.FillAlpha(D2D1::RectF(left + x, rect.top, left + x + SLICE, rect.bottom), 0.0f, color, 0.42f * light);
    }
    m_canvas.PopClip();
}

void CCompareView::DrawCopying()
{
    const float WAVE = 7.0f;
    const Theme& theme = m_settings.GetTheme();
    const std::vector<DiffRow>& rows = m_document.GetRows();
    Side from = SIDE_LEFT;
    if (m_copySide == SIDE_LEFT)
    {
        from = SIDE_RIGHT;
    }

    D2D1_RECT_F pane = GetPaneRect(m_copySide);
    float distance = GetPaneRect(from).left - pane.left;
    float lineHeight = m_settings.GetLineHeight();
    float time = m_copyAnim.Get();
    float landed = COPY_FLY + COPY_STAGGER * 0.5f;
    std::vector<int> items;

    // 화면에 보이는 줄만 움직인다. 수천 줄을 복사해도 그리는 양은 한 화면뿐이다.
    for (int line = m_copyBegin; line < m_copyEnd; ++line)
    {
        int row = m_document.GetRowOfLine(m_copySide, line);
        if (row < 0)
        {
            continue;
        }

        int item = FindItem(row);
        float top = GetItemTop(m_copySide, item);
        if (top > pane.bottom)
        {
            break;
        }
        if (top + lineHeight >= pane.top && m_items[item].folded == 0)
        {
            items.push_back(item);
        }
    }

    D2D1_RECT_F area = D2D1::RectF(GetPaneRect(SIDE_LEFT).left, pane.top, m_rect.right, pane.bottom);
    m_canvas.PushClip(area);
    for (size_t i = 0; i < items.size(); ++i)
    {
        // 위의 줄부터 차례로 출발한다. 줄이 많아도 기다리는 시간은 늘지 않는다.
        float delay = COPY_STAGGER * i / items.size();
        float ratio = std::clamp((time - delay) / COPY_FLY, 0.0f, 1.0f);
        float move = GetEase(EASE_ELASTIC, ratio);
        if (m_settings.motion == MOTION_SIMPLE)
        {
            move = GetEase(EASE_OUT, ratio);
        }

        float top = GetItemTop(m_copySide, items[i]);
        float rise = GetItemTop(from, items[i]) - top;
        float x = distance * (1.0f - move);
        float y = rise * (1.0f - move);
        if (m_settings.motion == MOTION_FULL)
        {
            y += std::sin(ratio * 9.0f + i * 0.75f) * WAVE * (1.0f - ratio) * std::min(1.0f, ratio * 6.0f);
        }

        D2D1_RECT_F line = D2D1::RectF(pane.left, top, pane.right, top + lineHeight);
        m_canvas.PushMove(x, y, 1.0f, 1.0f, 0.0f, 0.0f);
        if (ratio < 1.0f)
        {
            m_canvas.FillAlpha(line, 3.0f, theme.background, 0.92f);
            m_canvas.FillAlpha(line, 3.0f, theme.mergeMark, 0.22f * (1.0f - ratio * 0.6f));
        }
        DrawItem(m_copySide, items[i], pane, top);
        m_canvas.PopMove();

        int number = rows[m_items[items[i]].row].line[m_copySide];
        float light = (time - landed - i * 14.0f) / COPY_LIGHT;
        if (light > 0.0f && light < 1.0f)
        {
            DrawLight(line, light);
        }

        // 띠는 줄이 닿은 뒤에 튀어나온다
        float grow = GetEase(EASE_ELASTIC, (time - landed - i * 10.0f) / 420.0f);
        DrawMergeMark(m_document.GetFile(m_copySide).lines[number], line, pane.left + GetNumberWidth(), grow);
    }

    // 지우기만 한 자리는 경계를 따라 빛이 지나간다
    if (m_copyBegin == m_copyEnd)
    {
        int count = static_cast<int>(m_document.GetFile(m_copySide).lines.size());
        float y = pane.top;
        if (m_copyBegin < count)
        {
            y = GetItemTop(m_copySide, FindItem(m_document.GetRowOfLine(m_copySide, m_copyBegin)));
        }
        else if (count > 0)
        {
            y = GetItemTop(m_copySide, FindItem(m_document.GetRowOfLine(m_copySide, count - 1))) + lineHeight;
        }
        DrawLight(D2D1::RectF(pane.left, y - 5.0f, pane.right, y + 5.0f), std::min(1.0f, time / COPY_LIGHT));
    }
    m_canvas.PopClip();
}

// 합쳐서 들어온 줄은 줄 번호 옆에 띠를, 줄이 지워진 자리는 경계에 작은 표시를 남긴다
void CCompareView::DrawMergeMark(const TextLine& line, const D2D1_RECT_F& rect, float x, float grow)
{
    const float WIDTH = 3.5f;
    UINT32 color = m_settings.GetTheme().mergeMark;

    if (!m_settings.mergeLog || grow <= 0.0f)
    {
        return;
    }
    if (m_document.IsMergeShown(line.mark))
    {
        float middle = (rect.top + rect.bottom) / 2.0f;
        float half = (rect.bottom - rect.top) / 2.0f * std::min(1.0f, grow);
        m_canvas.FillRect(D2D1::RectF(x - 7.0f, middle - half, x - 7.0f + WIDTH * grow, middle + half), color);
    }
    if (m_document.IsMergeShown(std::abs(line.cut)))
    {
        float y = rect.bottom;
        if (line.cut < 0)
        {
            y = rect.top + 2.0f;
        }
        m_canvas.FillRect(D2D1::RectF(x - 7.0f, y - 2.0f, x + 9.0f, y), color);
    }
}

void CCompareView::DrawMovingPane(Side side)
{
    D2D1_RECT_F pane = GetPaneRect(side);
    D2D1_RECT_F area = pane;
    float distance = GetPaneRect(SIDE_RIGHT).left - GetPaneRect(SIDE_LEFT).left;
    float move = 0.0f;
    float scale = 1.0f;

    if (m_swapAnim.IsRunning())
    {
        area.left = GetPaneRect(SIDE_LEFT).left;
        area.right = m_rect.right;
        move = distance * m_swapAnim.Get();
        if (side == SIDE_RIGHT)
        {
            move = -move;
        }
    }
    if (m_zoomAnim.IsRunning())
    {
        scale = m_zoomAnim.Get();
    }

    m_canvas.PushClip(area);
    m_canvas.PushMove(move, 0.0f, scale, scale, pane.left, pane.top);

    // 작게 줄여 그리는 동안에는 줄이 더 많이 보여야 아래가 비지 않는다
    pane.right = pane.left + (pane.right - pane.left) / scale;
    pane.bottom = pane.top + (pane.bottom - pane.top) / scale;
    m_canvas.FillRect(pane, m_settings.GetTheme().background);
    DrawPane(side, pane);
    m_canvas.PopMove();
    m_canvas.PopClip();
}

CCompareView::Shape CCompareView::GetShape() const
{
    const std::vector<DiffRow>& rows = m_document.GetRows();
    Shape shape;

    shape.focus = m_focus;
    shape.row = m_currentRow;
    shape.hunk = m_currentHunk;
    if (m_currentRow >= 0 && m_currentRow < static_cast<int>(rows.size()))
    {
        shape.kind = rows[m_currentRow].kind;
    }
    shape.hunkCount = m_document.GetHunks().size();
    shape.rebuilds = m_rebuilds;
    shape.scroll = m_scroll;
    shape.sideScroll = m_sideScroll;
    shape.selected = HasSelection();

    shape.symbol = m_symbol;

    // 찾은 곳 표시나 위치 막대의 말풍선이 줄 위에 겹쳐 있으면 그 줄만 따로 그릴 수 없다
    shape.covered = m_overMap || (m_hits != nullptr && !m_hits->empty()) || m_motion.IsMoving() || m_swapAnim.IsRunning() || m_zoomAnim.IsRunning() || m_copyAnim.IsRunning();
    return shape;
}

bool CCompareView::IsSameShape(const Shape& a, const Shape& b)
{
    return a.focus == b.focus && a.row == b.row && a.hunk == b.hunk && a.kind == b.kind && a.hunkCount == b.hunkCount && a.rebuilds == b.rebuilds
        && a.scroll == b.scroll && a.sideScroll == b.sideScroll && a.symbol == b.symbol && !a.selected && !b.selected && !a.covered && !b.covered;
}

void CCompareView::DrawCurrentLine()
{
    const Theme& theme = m_settings.GetTheme();
    float lineHeight = m_settings.GetLineHeight();

    EnsureUpdated();
    if (m_items.empty())
    {
        return;
    }

    int item = FindItem(m_currentRow);
    for (int i = SIDE_LEFT; i < SIDE_COUNT; ++i)
    {
        Side side = static_cast<Side>(i);
        D2D1_RECT_F pane = GetPaneRect(side);
        float top = GetItemTop(side, item);
        int index = item;
        int total = static_cast<int>(m_items.size());

        if (m_settings.style == STYLE_RIBBON)
        {
            index = m_before[side][item];
            total = static_cast<int>(m_sideItems[side].size());
        }

        // 줄의 경계가 픽셀 중간에 걸리면 위아래 줄과 색이 섞인다. 한 픽셀 넓게 지우고 이웃한 줄까지 다시 그린다.
        D2D1_RECT_F clip = D2D1::RectF(pane.left, std::max(pane.top, top - 1.0f), pane.right, std::min(pane.bottom, top + lineHeight + 1.0f));
        if (clip.bottom <= clip.top)
        {
            continue;
        }
        m_canvas.PushClip(clip);
        m_canvas.FillRect(clip, theme.background);
        for (int k = std::max(0, index - 1); k <= index + 1 && k < total; ++k)
        {
            int shown = k;
            if (m_settings.style == STYLE_RIBBON)
            {
                shown = m_sideItems[side][k];
            }
            DrawItem(side, shown, pane, top + (k - index) * lineHeight);
        }
        m_canvas.PopClip();
    }
    DrawSideScroll();
    DrawDetail();
}

void CCompareView::DrawPane(Side side)
{
    DrawPane(side, GetPaneRect(side));
}

void CCompareView::DrawPane(Side side, const D2D1_RECT_F& pane)
{
    float lineHeight = m_settings.GetLineHeight();
    float scroll = GetSideScroll(side);
    int first = std::max(0, static_cast<int>(scroll / lineHeight));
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

        // 날아오는 줄은 DrawCopying 이 그린다
        if (m_items[item].folded == 0 && IsCopying(side, m_document.GetRows()[m_items[item].row].line[side]))
        {
            continue;
        }
        DrawItem(side, item, pane, pane.top + i * lineHeight - scroll);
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
        m_canvas.FillHatch(rect, theme.gap);
    }
    else
    {
        if (row.kind != ROW_SAME)
        {
            DiffColor color = GetDiffColor(m_settings.GetShownKind(row.kind));
            if (row.moved >= 0)
            {
                color = DIFF_COLOR_MOVED;
            }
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
        std::wstring mark = symbols[m_settings.GetShownKind(row.kind)];
        if (row.moved >= 0)
        {
            mark = L"\x2195";
        }
        if (m_document.IsPinned(side, line) || (m_pinSide == side && m_pinLine == line))
        {
            float center = (rect.top + rect.bottom) / 2.0f;
            m_canvas.FillRound(D2D1::RectF(rect.left + 3.0f, center - 3.0f, rect.left + 9.0f, center + 3.0f), 3.0f, theme.accent);
        }
        if (!IsCopying(side, line))
        {
            DrawMergeMark(m_document.GetFile(side).lines[line], rect, rect.left + GetNumberWidth(), 1.0f);
        }
        m_canvas.DrawText(mark, symbol, FONT_CODE, m_settings.GetFontSize(), TEXT_CENTER, theme.text);

        const CachedLine& cached = GetCachedLine(side, item.row);
        m_canvas.PushClip(text);
        DrawSelection(side, item.row, line, text);
        DrawSymbols(side, item.row, line, text);
        for (const D2D1_RECT_F& word : cached.words)
        {
            D2D1_RECT_F mark = D2D1::RectF(text.left + word.left - m_sideScroll, rect.top + 1.0f, text.left + word.right - m_sideScroll, rect.bottom - 1.0f);
            m_canvas.FillRound(mark, 2.0f, theme.wordColor[GetDiffColor(m_settings.GetShownKind(row.kind))]);
        }
        if (cached.layout.Get() != nullptr)
        {
            m_canvas.DrawLayout(cached.layout.Get(), text.left - m_sideScroll, rect.top, theme.text);
        }
        if (m_focused && m_caretVisible && side == m_focus && line == m_caret.line)
        {
            float x = std::floor(text.left + GetColumnX(side, item.row, m_caret.column) - m_sideScroll) + 0.5f;
            m_canvas.DrawLine(x, rect.top + 2.0f, x, rect.bottom - 2.0f, theme.text, 1.4f);
        }
        m_canvas.PopClip();
    }

    if (item.row == m_currentRow)
    {
        m_canvas.DrawLine(rect.left, rect.top + 0.5f, rect.right, rect.top + 0.5f, theme.accent, 1.0f);
        m_canvas.DrawLine(rect.left, rect.bottom - 0.5f, rect.right, rect.bottom - 0.5f, theme.accent, 1.0f);
    }
}

// 커서가 놓인 이름과 같은 이름에 네모를 친다. 바탕의 추가, 삭제 색이 비쳐 보이도록 옅게 칠한다.
void CCompareView::DrawSymbols(Side side, int row, int line, const D2D1_RECT_F& text)
{
    if (m_symbol.empty())
    {
        return;
    }

    UINT32 color = m_settings.GetTheme().accent;
    int length = static_cast<int>(m_symbol.size());
    std::vector<int> found = FindSymbol(m_document.GetFile(side).lines[line].text, GetCachedLine(side, row).quiet);
    for (int begin : found)
    {
        float left = text.left - m_sideScroll + GetColumnX(side, row, begin);
        float right = text.left - m_sideScroll + GetColumnX(side, row, begin + length);
        D2D1_RECT_F box = D2D1::RectF(left - 1.0f, text.top + 1.0f, right + 1.0f, text.bottom - 1.0f);
        m_canvas.FillAlpha(box, 2.0f, color, 0.20f);
        m_canvas.FrameAlpha(box, 2.0f, color, 1.0f, 0.75f);
    }
}

// 선택한 글자의 바탕과, 찾은 글자의 테두리를 그린다
void CCompareView::DrawSelection(Side side, int row, int line, const D2D1_RECT_F& text)
{
    const Theme& theme = m_settings.GetTheme();
    int length = static_cast<int>(m_document.GetFile(side).lines[line].text.size());

    if (side == m_focus && HasSelection())
    {
        TextPos begin;
        TextPos end;
        GetSelection(begin, end);
        if (line >= begin.line && line <= end.line)
        {
            int from = 0;
            int to = length;
            float extra = 0.0f;
            if (line == begin.line)
            {
                from = begin.column;
            }
            if (line == end.line)
            {
                to = end.column;
            }
            else
            {
                // 줄바꿈까지 고른 것이 보이도록 조금 더 칠한다
                extra = 6.0f;
            }

            float left = text.left - m_sideScroll + GetColumnX(side, row, from);
            float right = text.left - m_sideScroll + GetColumnX(side, row, to) + extra;
            m_canvas.FillRect(D2D1::RectF(left, text.top, right, text.bottom), theme.selection);
        }
    }
    if (m_hits == nullptr)
    {
        return;
    }

    FindHit first;
    first.side = side;
    first.line = line;
    for (auto it = std::lower_bound(m_hits->begin(), m_hits->end(), first, IsHitBefore); it != m_hits->end() && it->side == side && it->line == line; ++it)
    {
        float left = text.left - m_sideScroll + GetColumnX(side, row, it->column);
        float right = text.left - m_sideScroll + GetColumnX(side, row, it->column + it->length);
        m_canvas.FrameRound(D2D1::RectF(left - 1.0f, text.top + 1.0f, right + 1.0f, text.bottom - 1.0f), 2.0f, theme.accent, 1.0f);
    }
}

// 글자 배치에는 색을 칠할 붓이 들어 있고 붓은 그래픽 장치에 묶여 있다. 장치가 바뀌었으면 모두 버린다.
void CCompareView::DropOldLines()
{
    // 장치가 사라진 상태면 여기서 먼저 만들게 한다. 줄을 만드는 도중에 바뀌면 방금 만든 것까지 버리게 된다.
    m_canvas.GetBrush(m_settings.GetTheme().text);
    if (m_deviceNumber != m_canvas.GetDeviceNumber())
    {
        m_deviceNumber = m_canvas.GetDeviceNumber();
        ClearCache();
        m_mapPicture.Reset();
    }
}

const CCompareView::CachedLine& CCompareView::GetCachedLine(Side side, int row)
{
    std::unordered_map<int, CachedLine>& cache = m_cache[side];

    DropOldLines();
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

    line.chars = GetCharPositions(line.layout.Get(), text.size());
    if (IsCodeFile(file.GetPath()) && lineIndex < static_cast<int>(m_inComment[side].size()))
    {
        bool inComment = m_inComment[side][lineIndex];
        for (const SyntaxSpan& span : ParseSyntax(text, inComment))
        {
            UINT32 color = GetSyntaxColor(theme, span.kind);
            DWRITE_TEXT_RANGE range = { static_cast<UINT32>(span.begin), static_cast<UINT32>(span.length) };
            line.layout->SetDrawingEffect(m_canvas.GetBrush(color), range);
            if (IsQuietKind(span.kind))
            {
                line.quiet.push_back(span);
            }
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

    const std::vector<float>& positions = line.chars;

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
            DiffColor color = GetDiffColor(m_settings.GetShownKind(hunks[i].kind));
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
            float radius = size / 2.0f;
            if (m_buttonAnim.IsRunning())
            {
                radius *= m_buttonAnim.Get();
            }
            m_canvas.FillCircle((button.rect.left + button.rect.right) / 2.0f, center, radius, theme.accent, 1.0f);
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

    // 차이가 수천 개면 하나씩 칠하는 데만 오래 걸린다. 픽셀 줄마다 색을 먼저 정하고, 같은 색이 이어지면 한 번에 칠한다.
    // 작은 차이도 보이도록 최소 높이를 두고, 무시한 차이를 먼저 적어 중요한 차이에 덮이게 한다.
    int pixels = std::max(1, static_cast<int>(height));
    std::vector<int> colors(pixels, -1);
    for (int pass = 0; pass < 2; ++pass)
    {
        for (const Hunk& hunk : hunks)
        {
            bool isMinor = hunk.kind == ROW_MINOR;
            if (isMinor != (pass == 0))
            {
                continue;
            }

            int from = std::min(pixels - 1, static_cast<int>(hunk.rowBegin / rowCount * height));
            int to = std::max(from + static_cast<int>(MIN_MARK), static_cast<int>(std::ceil(hunk.rowEnd / rowCount * height)));
            for (int k = from; k < to && k < pixels; ++k)
            {
                colors[k] = GetDiffColor(m_settings.GetShownKind(hunk.kind));
            }
        }
    }
    for (int from = 0; from < pixels; )
    {
        int to = from + 1;
        while (to < pixels && colors[to] == colors[from])
        {
            ++to;
        }
        if (colors[from] >= 0)
        {
            float top = map.top + from;
            float bottom = map.top + to;
            UINT32 color = theme.wordColor[colors[from]];
            if (m_settings.codeMap)
            {
                // 코드 모양이 위에 겹치므로 옅은 색으로 깔고 왼쪽 끝만 진하게 한다
                m_canvas.FillRect(D2D1::RectF(map.left + 9.0f, top, map.right - 7.0f, bottom), theme.lineColor[colors[from]]);
                m_canvas.FillRect(D2D1::RectF(map.left + 5.0f, top, map.left + 9.0f, bottom), color);
            }
            else
            {
                m_canvas.FillRect(D2D1::RectF(map.left + 5.0f, top, map.right - 5.0f, bottom), color);
            }
        }
        from = to;
    }
    if (m_settings.codeMap)
    {
        DrawCodeMap(map);
    }

    // 찾은 곳은 오른쪽 끝에 짧은 선으로 표시한다
    if (m_hits != nullptr)
    {
        for (const FindHit& hit : *m_hits)
        {
            float y = map.top + (m_document.GetRowOfLine(hit.side, hit.line) + 0.5f) / rowCount * height;
            m_canvas.FillRect(D2D1::RectF(map.right - 6.0f, y - 1.0f, map.right - 1.0f, y + 1.0f), theme.accent);
        }
    }

    // 같은 이름이 있는 줄도 같은 자리에 표시한다. 한 픽셀에 여러 줄이 겹치면 한 번만 그린다.
    float marked = -MIN_MARK;
    Side markedSide = SIDE_LEFT;
    for (const SymbolLine& found : m_symbolLines)
    {
        float y = map.top + (m_document.GetRowOfLine(found.side, found.line) + 0.5f) / rowCount * height;
        if (found.side == markedSide && y - marked < MIN_MARK)
        {
            continue;
        }
        marked = y;
        markedSide = found.side;
        m_canvas.FillRect(D2D1::RectF(map.right - 8.0f, y - 1.0f, map.right - 1.0f, y + 1.0f), theme.text);
    }

    int begin = 0;
    int end = 0;
    GetShownRows(begin, end);
    float top = map.top + begin / rowCount * height;
    float bottom = map.top + end / rowCount * height;

    // 긴 파일에서는 사각형이 실제 범위보다 커진다. 위아래로 똑같이 늘리고, 진짜 범위는 오른쪽에 칠해 보여 준다.
    m_canvas.FillRect(D2D1::RectF(map.right - 5.0f, top, map.right - 2.0f, std::max(bottom, top + 1.0f)), theme.accent);
    if (bottom - top < MIN_BOX)
    {
        top = std::clamp((top + bottom - MIN_BOX) / 2.0f, map.top, std::max(map.top, map.bottom - MIN_BOX));
        bottom = top + MIN_BOX;
    }
    m_canvas.FrameRound(D2D1::RectF(map.left + 1.0f, top, map.right - 2.0f, bottom), 3.0f, theme.accent, 2.0f);

    float mark = map.top + (m_currentRow + 0.5f) / rowCount * height;
    m_canvas.DrawLine(map.left, mark, map.left + 5.0f, mark, theme.text, 3.0f);
}

// 코드의 글자 있는 자리만 가는 선으로 그려 파일의 생김새를 보여 준다.
// 줄이 픽셀보다 많으면 같은 자리에 겹치는 줄은 건너뛰므로 큰 파일에서도 느려지지 않는다.
void CCompareView::DrawCodeMap(const D2D1_RECT_F& map)
{
    float scale = m_canvas.GetScale();
    int width = static_cast<int>(std::ceil((map.right - map.left) * scale));
    int height = static_cast<int>(std::ceil((map.bottom - map.top) * scale));
    UINT32 color = m_settings.GetTheme().muted;

    // 낱말마다 사각형을 그리면 이 요약 하나가 화면 그리는 시간의 대부분을 차지한다.
    // 그림으로 만들어 두고 내용이나 크기가 바뀌었을 때만 다시 만든다.
    DropOldLines();
    if (m_mapPicture.Get() == nullptr || m_mapRevision != m_revision || m_mapWidth != width || m_mapHeight != height || m_mapColor != color)
    {
        BuildMapPicture(map, width, height);
        m_mapRevision = m_revision;
        m_mapWidth = width;
        m_mapHeight = height;
        m_mapColor = color;
    }
    m_canvas.DrawPicture(m_mapPicture.Get(), map.left, map.top);
}

void CCompareView::BuildMapPicture(const D2D1_RECT_F& map, int width, int height)
{
    const float CHAR_WIDTH = 0.8f;
    const float LINE_GAP = 2.0f;
    const float LEFT = 12.0f;
    const std::vector<DiffRow>& rows = m_document.GetRows();
    float scale = m_canvas.GetScale();
    size_t limit = static_cast<size_t>(std::max(0.0f, map.right - map.left - 8.0f - LEFT) / CHAR_WIDTH);
    float step = (map.bottom - map.top) / rows.size();
    float drawn = -LINE_GAP;
    int thick = std::max(1, static_cast<int>(scale + 0.5f));

    // 글자가 픽셀을 얼마나 덮는지를 먼저 모은다. 글자 폭이 한 픽셀보다 좁아서 나눠 담아야 한다.
    std::vector<float> cover(static_cast<size_t>(std::max(0, width)) * std::max(0, height), 0.0f);
    for (size_t i = 0; i < rows.size(); ++i)
    {
        float top = i * step;
        Side side = SIDE_RIGHT;
        size_t column = 0;

        if (top < drawn + LINE_GAP)
        {
            continue;
        }
        drawn = top;
        if (rows[i].line[side] < 0)
        {
            side = SIDE_LEFT;
        }

        int y = static_cast<int>(top * scale);
        const std::wstring& text = m_document.GetFile(side).lines[rows[i].line[side]].text;
        for (size_t k = 0; k < text.size() && column < limit; ++k)
        {
            if (text[k] == L'\t')
            {
                column += 4;
                continue;
            }
            if (text[k] != L' ')
            {
                float begin = (LEFT + column * CHAR_WIDTH) * scale;
                float end = begin + CHAR_WIDTH * scale;
                for (int x = static_cast<int>(begin); x < end && x < width; ++x)
                {
                    float part = std::min(end, x + 1.0f) - std::max(begin, static_cast<float>(x));
                    for (int line = y; line < y + thick && line < height; ++line)
                    {
                        cover[static_cast<size_t>(line) * width + x] += part;
                    }
                }
            }
            ++column;
        }
    }

    UINT32 color = m_settings.GetTheme().muted;
    std::vector<UINT32> pixels(cover.size(), 0);
    for (size_t i = 0; i < cover.size(); ++i)
    {
        float alpha = std::min(1.0f, cover[i]);
        if (alpha > 0.0f)
        {
            UINT32 red = static_cast<UINT32>(((color >> 16) & 0xFF) * alpha + 0.5f);
            UINT32 green = static_cast<UINT32>(((color >> 8) & 0xFF) * alpha + 0.5f);
            UINT32 blue = static_cast<UINT32>((color & 0xFF) * alpha + 0.5f);
            pixels[i] = (static_cast<UINT32>(alpha * 255.0f + 0.5f) << 24) | (red << 16) | (green << 8) | blue;
        }
    }
    m_mapPicture = m_canvas.CreatePicture(pixels, width, height);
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
    int index = GetMapRow(m_mouseY);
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
    float top = std::clamp(m_mouseY - 14.0f, map.top + 2.0f, std::max(map.top + 2.0f, map.bottom - 30.0f));
    D2D1_RECT_F rect = D2D1::RectF(map.right + 6.0f, top, map.right + 6.0f + width, top + 28.0f);
    m_canvas.FillRound(rect, theme.corner, theme.text);
    m_canvas.DrawText(text, D2D1::RectF(rect.left + 10.0f, rect.top, rect.right, rect.bottom), FONT_UI, 12.0f, TEXT_LEFT, theme.background);
}

void CCompareView::DrawSideScroll()
{
    const Theme& theme = m_settings.GetTheme();
    float top = m_rect.top + GetViewHeight();
    float left = m_rect.left + GetMapWidth();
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

        DropOldLines();
        if (m_detailRow != m_currentRow || m_detailRevision != m_revision)
        {
            m_detail[SIDE_LEFT] = MakeLine(SIDE_LEFT, m_currentRow, m_settings.GetFontSize() + 1.0f, LINE);
            m_detail[SIDE_RIGHT] = MakeLine(SIDE_RIGHT, m_currentRow, m_settings.GetFontSize() + 1.0f, LINE);
            m_detailRow = m_currentRow;
            m_detailRevision = m_revision;
        }
        const CachedLine& line = m_detail[side];
        float left = detail.left + 70.0f;
        m_canvas.PushClip(D2D1::RectF(left, top, detail.right, top + LINE));
        for (const D2D1_RECT_F& word : line.words)
        {
            m_canvas.FillRound(D2D1::RectF(left + word.left - m_sideScroll, top + 2.0f, left + word.right - m_sideScroll, top + LINE - 2.0f), 2.0f, theme.wordColor[GetDiffColor(m_settings.GetShownKind(rows[m_currentRow].kind))]);
        }
        if (line.layout.Get() != nullptr)
        {
            m_canvas.DrawLayout(line.layout.Get(), left - m_sideScroll, top, theme.text);
        }
        m_canvas.PopClip();
    }
}
