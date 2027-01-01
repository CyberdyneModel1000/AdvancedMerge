// CFolderView 의 구현

#include "FolderView.h"

#include <algorithm>
#include <cmath>

static const float HEADER_HEIGHT = 28.0f;
static const float MIDDLE_WIDTH = 44.0f;
static const float BAR_WIDTH = 12.0f;
static const float INDENT = 18.0f;
static const float SIZE_WIDTH = 84.0f;
static const float TIME_WIDTH = 124.0f;

static std::wstring FormatSize(unsigned long long size)
{
    std::wstring text = std::to_wstring(size);

    for (int i = static_cast<int>(text.size()) - 3; i > 0; i -= 3)
    {
        text.insert(i, L",");
    }
    return text;
}

static std::wstring FormatTime(const FILETIME& time)
{
    SYSTEMTIME utc = {};
    SYSTEMTIME local = {};
    wchar_t text[32] = {};

    FileTimeToSystemTime(&time, &utc);
    SystemTimeToTzSpecificLocalTime(nullptr, &utc, &local);
    swprintf(text, 32, L"%04d-%02d-%02d %02d:%02d", local.wYear, local.wMonth, local.wDay, local.wHour, local.wMinute);
    return text;
}

CFolderView::CFolderView(CCanvas& canvas, CUi& ui, const Settings& settings) : m_canvas(canvas), m_ui(ui), m_settings(settings)
{
}

void CFolderView::SetRect(const D2D1_RECT_F& rect)
{
    m_rect = rect;
    LimitScroll();
}

void CFolderView::Reset()
{
    m_entries.clear();
    m_closed.clear();
    m_selected.clear();
    m_scroll = 0.0f;
    m_motion.Stop();
    BuildItems();
}

void CFolderView::SetEntries(const std::vector<FolderEntry>& entries)
{
    m_entries = entries;
    BuildItems();
    LimitScroll();
}

void CFolderView::SetFilter(FolderFilter filter)
{
    m_filter = filter;
    BuildItems();
    ShowSelected();
}

FolderFilter CFolderView::GetFilter() const
{
    return m_filter;
}

void CFolderView::SetNameFilter(const std::wstring& text)
{
    std::wstring word;

    m_include.clear();
    m_exclude.clear();
    for (wchar_t c : text + L";")
    {
        if (c != L';')
        {
            word.push_back(static_cast<wchar_t>(towlower(c)));
            continue;
        }

        size_t begin = word.find_first_not_of(L' ');
        size_t end = word.find_last_not_of(L' ');
        std::wstring pattern;
        if (begin != std::wstring::npos)
        {
            pattern = word.substr(begin, end - begin + 1);
        }
        word.clear();

        bool isExclude = !pattern.empty() && pattern[0] == L'-';
        if (isExclude)
        {
            pattern.erase(0, 1);
        }
        if (pattern.empty())
        {
            continue;
        }
        if (pattern.find_first_of(L"*?") == std::wstring::npos)
        {
            pattern = L"*" + pattern + L"*";
        }
        if (isExclude)
        {
            m_exclude.push_back(pattern);
        }
        else
        {
            m_include.push_back(pattern);
        }
    }
    BuildItems();
    LimitScroll();
}

// 별표는 아무 글자 여러 개, 물음표는 한 개에 맞는다
static bool MatchName(const wchar_t* pattern, const wchar_t* name)
{
    const wchar_t* star = nullptr;
    const wchar_t* retry = nullptr;

    while (*name != L'\0')
    {
        if (*pattern == L'*')
        {
            star = pattern;
            retry = name;
            ++pattern;
            continue;
        }
        if (*pattern == L'?' || *pattern == *name)
        {
            ++pattern;
            ++name;
            continue;
        }
        if (star == nullptr)
        {
            return false;
        }

        // 맞지 않으면 앞의 별표가 한 글자를 더 먹은 것으로 보고 다시 맞춰 본다
        pattern = star + 1;
        ++retry;
        name = retry;
    }
    while (*pattern == L'*')
    {
        ++pattern;
    }
    return *pattern == L'\0';
}

bool CFolderView::IsNameShown(const std::wstring& name) const
{
    std::wstring lower = name;
    bool included = m_include.empty();

    for (wchar_t& c : lower)
    {
        c = static_cast<wchar_t>(towlower(c));
    }
    for (const std::wstring& pattern : m_exclude)
    {
        if (MatchName(pattern.c_str(), lower.c_str()))
        {
            return false;
        }
    }
    for (const std::wstring& pattern : m_include)
    {
        if (MatchName(pattern.c_str(), lower.c_str()))
        {
            included = true;
        }
    }
    return included;
}

// 거르기와 접기를 적용해 보일 줄을 정한다.
// 보이는 파일이 하나라도 있는 폴더는 함께 보여야 어디에 있는 파일인지 알 수 있다.
void CFolderView::BuildItems()
{
    std::vector<bool> visible(m_entries.size(), false);
    std::vector<bool> hidden(m_entries.size(), false);

    for (size_t i = m_entries.size(); i > 0; --i)
    {
        size_t index = i - 1;
        const FolderEntry& entry = m_entries[index];
        bool oneSide = entry.state == FOLDER_LEFT_ONLY || entry.state == FOLDER_RIGHT_ONLY;

        // 이름으로 거를 때 폴더는 맞는 파일이 안에 있을 때만 보인다
        bool isFiltered = !m_include.empty() || !m_exclude.empty();
        bool isHiddenName = isFiltered && (entry.isFolder || !IsNameShown(entry.name));

        if (isHiddenName)
        {
            if (visible[index] && entry.parent >= 0)
            {
                visible[entry.parent] = true;
            }
            continue;
        }
        if (m_filter == FOLDER_SHOW_ALL || oneSide)
        {
            visible[index] = true;
        }
        if (m_filter == FOLDER_SHOW_DIFFERENT && (entry.state == FOLDER_DIFFERENT || entry.state == FOLDER_ERROR))
        {
            visible[index] = true;
        }
        if (visible[index] && entry.parent >= 0)
        {
            visible[entry.parent] = true;
        }
    }

    m_items.clear();
    for (size_t i = 0; i < m_entries.size(); ++i)
    {
        const FolderEntry& entry = m_entries[i];

        // 상위가 항상 앞에 있으므로 상위의 판정이 이미 끝나 있다
        if (entry.parent >= 0)
        {
            hidden[i] = hidden[entry.parent] || m_closed.count(m_entries[entry.parent].path) > 0;
        }
        if (visible[i] && !hidden[i])
        {
            m_items.push_back(static_cast<int>(i));
        }
    }
}

float CFolderView::GetMaxScroll() const
{
    float shown = m_rect.bottom - m_rect.top - HEADER_HEIGHT;
    return std::max(0.0f, m_items.size() * m_settings.GetLineHeight() - shown);
}

void CFolderView::LimitScroll()
{
    m_scroll = std::clamp(m_scroll, 0.0f, GetMaxScroll());
}

void CFolderView::ScrollBy(float rows)
{
    float wanted = m_scroll + rows * m_settings.GetLineHeight();

    m_scroll = wanted;
    LimitScroll();
    if (m_settings.motion == MOTION_FULL && GetMaxScroll() > 0.0f)
    {
        m_motion.Kick(wanted - m_scroll);
    }
}

void CFolderView::ScrollPage(int direction)
{
    m_scroll += direction * (m_rect.bottom - m_rect.top - HEADER_HEIGHT - m_settings.GetLineHeight());
    LimitScroll();
}

const FolderEntry* CFolderView::GetSelected() const
{
    for (int index : m_items)
    {
        if (m_entries[index].path == m_selected)
        {
            return &m_entries[index];
        }
    }
    return nullptr;
}

void CFolderView::ShowSelected()
{
    float lineHeight = m_settings.GetLineHeight();
    float shown = m_rect.bottom - m_rect.top - HEADER_HEIGHT;

    for (size_t i = 0; i < m_items.size(); ++i)
    {
        if (m_entries[m_items[i]].path == m_selected)
        {
            float top = i * lineHeight;
            m_scroll = std::min(m_scroll, top);
            m_scroll = std::max(m_scroll, top + lineHeight - shown);
        }
    }
    LimitScroll();
}

void CFolderView::MoveSelection(int amount)
{
    int count = static_cast<int>(m_items.size());
    int current = -1;

    if (count == 0)
    {
        return;
    }
    for (int i = 0; i < count; ++i)
    {
        if (m_entries[m_items[i]].path == m_selected)
        {
            current = i;
        }
    }
    current = std::clamp(current + amount, 0, count - 1);
    m_selected = m_entries[m_items[current]].path;
    ShowSelected();
}

bool CFolderView::SelectDifferent(int direction)
{
    int count = static_cast<int>(m_entries.size());
    int current = -1;

    if (direction < 0)
    {
        current = count;
    }
    for (int i = 0; i < count; ++i)
    {
        if (m_entries[i].path == m_selected)
        {
            current = i;
        }
    }

    for (int i = current + direction; i >= 0 && i < count; i += direction)
    {
        const FolderEntry& entry = m_entries[i];
        if (entry.isFolder || entry.state == FOLDER_SAME || entry.state == FOLDER_PENDING)
        {
            continue;
        }

        // 접힌 폴더 안에 있으면 보이도록 상위를 모두 편다
        for (int parent = entry.parent; parent >= 0; parent = m_entries[parent].parent)
        {
            m_closed.erase(m_entries[parent].path);
        }
        m_selected = entry.path;
        BuildItems();
        ShowSelected();
        return true;
    }
    return false;
}

int CFolderView::FindItemAt(float x, float y) const
{
    if (x < m_rect.left || x >= m_rect.right - BAR_WIDTH || y < m_rect.top + HEADER_HEIGHT || y >= m_rect.bottom)
    {
        return -1;
    }

    int item = static_cast<int>((y - m_rect.top - HEADER_HEIGHT + m_shownScroll) / m_settings.GetLineHeight());
    if (item >= static_cast<int>(m_items.size()))
    {
        return -1;
    }
    return item;
}

bool CFolderView::IsOnRow(float x, float y) const
{
    return FindItemAt(x, y) >= 0;
}

bool CFolderView::OnMouseDown(float x, float y)
{
    if (x >= m_rect.right - BAR_WIDTH && y >= m_rect.top + HEADER_HEIGHT && GetMaxScroll() > 0.0f)
    {
        m_dragBar = true;
        return OnMouseMove(x, y, true);
    }

    int item = FindItemAt(x, y);
    if (item < 0)
    {
        return false;
    }

    const FolderEntry& entry = m_entries[m_items[item]];
    float middle = (m_rect.left + m_rect.right - BAR_WIDTH) / 2.0f;
    float left = m_rect.left;
    if (x > middle)
    {
        left = middle + MIDDLE_WIDTH / 2.0f;
    }

    float mark = left + 8.0f + entry.depth * INDENT;
    m_selected = entry.path;
    if (entry.isFolder && x >= mark && x < mark + INDENT)
    {
        ToggleSelected(m_closed.count(entry.path) > 0);
    }
    return true;
}

bool CFolderView::OnMouseMove(float, float y, bool pressed)
{
    if (!pressed || !m_dragBar)
    {
        return false;
    }

    float top = m_rect.top + HEADER_HEIGHT;
    m_scroll = (y - top) / (m_rect.bottom - top) * GetMaxScroll();
    m_motion.Follow();
    LimitScroll();
    return true;
}

void CFolderView::OnMouseUp()
{
    m_dragBar = false;
}

void CFolderView::ToggleSelected(bool open)
{
    const FolderEntry* entry = GetSelected();

    if (entry == nullptr || !entry->isFolder)
    {
        return;
    }
    if (open)
    {
        m_closed.erase(entry->path);
    }
    else
    {
        m_closed.insert(entry->path);
    }
    BuildItems();
    LimitScroll();
}

void CFolderView::FlipSelected()
{
    ToggleSelected(m_closed.count(m_selected) > 0);
}

UINT32 CFolderView::GetStateColor(FolderState state, bool line) const
{
    const Theme& theme = m_settings.GetTheme();
    DiffColor color = DIFF_COLOR_MODIFIED;
    DiffColor leftOnly = DIFF_COLOR_REMOVED;
    DiffColor rightOnly = DIFF_COLOR_ADDED;

    if (m_settings.newLeft)
    {
        std::swap(leftOnly, rightOnly);
    }
    if (state == FOLDER_LEFT_ONLY)
    {
        color = leftOnly;
    }
    if (state == FOLDER_RIGHT_ONLY)
    {
        color = rightOnly;
    }
    if (line)
    {
        return theme.lineColor[color];
    }
    return theme.wordColor[color];
}

void CFolderView::Draw()
{
    const Theme& theme = m_settings.GetTheme();
    float lineHeight = m_settings.GetLineHeight();
    float middle = (m_rect.left + m_rect.right - BAR_WIDTH) / 2.0f;
    D2D1_RECT_F header = D2D1::RectF(m_rect.left, m_rect.top, m_rect.right, m_rect.top + HEADER_HEIGHT);
    D2D1_RECT_F body = D2D1::RectF(m_rect.left, header.bottom, m_rect.right, m_rect.bottom);

    m_shownScroll = m_motion.Step(m_scroll, body.bottom - body.top, m_settings.motion);
    if (m_motion.IsMoving())
    {
        m_canvas.RequestFrame();
    }
    m_canvas.FillRect(m_rect, theme.background);

    m_canvas.PushClip(body);
    for (size_t i = static_cast<size_t>(std::max(0.0f, m_shownScroll) / lineHeight); i < m_items.size(); ++i)
    {
        float top = body.top + i * lineHeight - m_shownScroll;
        if (top > body.bottom)
        {
            break;
        }

        const FolderEntry& entry = m_entries[m_items[i]];
        DrawEntry(entry, top, entry.path == m_selected);
    }
    m_canvas.PopClip();

    m_canvas.FillRect(header, theme.panel);
    m_canvas.DrawLine(header.left, header.bottom - 0.5f, header.right, header.bottom - 0.5f, theme.border, 1.0f);
    for (int side = SIDE_LEFT; side < SIDE_COUNT; ++side)
    {
        float left = m_rect.left;
        float right = middle - MIDDLE_WIDTH / 2.0f;
        if (side == SIDE_RIGHT)
        {
            left = middle + MIDDLE_WIDTH / 2.0f;
            right = m_rect.right - BAR_WIDTH;
        }
        m_canvas.DrawText(L"이름", D2D1::RectF(left + 26.0f, header.top, right, header.bottom), FONT_UI, 12.0f, TEXT_LEFT, theme.muted);
        m_canvas.DrawText(L"크기", D2D1::RectF(right - TIME_WIDTH - SIZE_WIDTH, header.top, right - TIME_WIDTH, header.bottom), FONT_UI, 12.0f, TEXT_RIGHT, theme.muted);
        m_canvas.DrawText(L"수정한 날짜", D2D1::RectF(right - TIME_WIDTH, header.top, right - 8.0f, header.bottom), FONT_UI, 12.0f, TEXT_RIGHT, theme.muted);
    }

    float maxScroll = GetMaxScroll();
    if (maxScroll > 0.0f)
    {
        float height = body.bottom - body.top;
        float bar = std::max(24.0f, height * height / (height + maxScroll));
        float top = body.top + std::clamp(m_shownScroll, 0.0f, maxScroll) / maxScroll * (height - bar);
        m_canvas.FillRound(D2D1::RectF(m_rect.right - 9.0f, top + 2.0f, m_rect.right - 3.0f, top + bar - 2.0f), 3.0f, theme.border);
    }
}

void CFolderView::DrawEntry(const FolderEntry& entry, float top, bool selected)
{
    const Theme& theme = m_settings.GetTheme();
    float bottom = top + m_settings.GetLineHeight();
    float center = (top + bottom) / 2.0f;
    float right = m_rect.right - BAR_WIDTH;
    float middle = (m_rect.left + right) / 2.0f;
    bool different = entry.state != FOLDER_SAME && entry.state != FOLDER_PENDING;
    D2D1_RECT_F row = D2D1::RectF(m_rect.left, top, right, bottom);
    std::wstring symbol;

    if (different && !entry.isFolder)
    {
        if (theme.outline)
        {
            m_canvas.FillRect(D2D1::RectF(row.left, top, row.left + 3.0f, bottom), GetStateColor(entry.state, false));
        }
        else
        {
            m_canvas.FillRect(row, GetStateColor(entry.state, true));
        }
    }

    for (int side = SIDE_LEFT; side < SIDE_COUNT; ++side)
    {
        float begin = m_rect.left;
        float end = middle - MIDDLE_WIDTH / 2.0f;
        if (side == SIDE_RIGHT)
        {
            begin = middle + MIDDLE_WIDTH / 2.0f;
            end = right;
        }
        if (!entry.exists[side])
        {
            continue;
        }

        // 창이 좁아지면 이름이 먼저 보이도록 날짜와 크기를 차례로 감춘다
        float nameEnd = end - 8.0f;
        float nameBegin = begin + 8.0f + entry.depth * INDENT;
        if (!entry.isFolder && end - begin > 460.0f)
        {
            m_canvas.DrawText(FormatTime(entry.time[side]), D2D1::RectF(end - TIME_WIDTH, top, end - 8.0f, bottom), FONT_UI, 12.0f, TEXT_RIGHT, theme.muted);
            nameEnd = end - TIME_WIDTH - SIZE_WIDTH;
            m_canvas.DrawText(FormatSize(entry.size[side]), D2D1::RectF(nameEnd, top, end - TIME_WIDTH, bottom), FONT_UI, 12.0f, TEXT_RIGHT, theme.muted);
        }

        if (entry.isFolder)
        {
            float x = nameBegin + 7.0f;
            if (m_closed.count(entry.path) > 0)
            {
                m_canvas.DrawLine(x - 2.0f, center - 4.0f, x + 2.0f, center, theme.muted, 1.5f);
                m_canvas.DrawLine(x + 2.0f, center, x - 2.0f, center + 4.0f, theme.muted, 1.5f);
            }
            else
            {
                m_canvas.DrawLine(x - 4.0f, center - 2.0f, x, center + 2.0f, theme.muted, 1.5f);
                m_canvas.DrawLine(x, center + 2.0f, x + 4.0f, center - 2.0f, theme.muted, 1.5f);
            }
        }

        UINT32 color = theme.text;
        if (entry.isFolder)
        {
            color = theme.accent;
        }

        IconId icon = ICON_FILE;
        if (entry.isFolder)
        {
            icon = ICON_FOLDER;
        }
        m_ui.ColorIcon(icon, nameBegin + INDENT, std::floor(center - 8.0f));
        m_canvas.DrawText(entry.name, D2D1::RectF(nameBegin + INDENT + 21.0f, top, nameEnd, bottom), FONT_UI, m_settings.GetFontSize(), TEXT_LEFT, color);
    }

    const wchar_t* leftOnly = L"-";
    const wchar_t* rightOnly = L"+";
    if (m_settings.newLeft)
    {
        std::swap(leftOnly, rightOnly);
    }
    switch (entry.state)
    {
    case FOLDER_SAME:
        symbol = L"=";
        break;
    case FOLDER_DIFFERENT:
        symbol = L"\x2260";
        break;
    case FOLDER_LEFT_ONLY:
        symbol = leftOnly;
        break;
    case FOLDER_RIGHT_ONLY:
        symbol = rightOnly;
        break;
    case FOLDER_ERROR:
        symbol = L"!";
        break;
    default:
        symbol = L"\x2026";
        break;
    }
    m_canvas.DrawText(symbol, D2D1::RectF(middle - MIDDLE_WIDTH / 2.0f, top, middle + MIDDLE_WIDTH / 2.0f, bottom), FONT_CODE, m_settings.GetFontSize(), TEXT_CENTER, theme.text);

    if (selected)
    {
        m_canvas.FrameRound(row, 0.0f, theme.accent, 1.0f);
    }
}

std::wstring CFolderView::GetSummary() const
{
    int same = 0;
    int different = 0;
    int left = 0;
    int right = 0;
    int pending = 0;
    int error = 0;

    for (const FolderEntry& entry : m_entries)
    {
        if (entry.isFolder)
        {
            continue;
        }
        switch (entry.state)
        {
        case FOLDER_SAME:
            ++same;
            break;
        case FOLDER_DIFFERENT:
            ++different;
            break;
        case FOLDER_LEFT_ONLY:
            ++left;
            break;
        case FOLDER_RIGHT_ONLY:
            ++right;
            break;
        case FOLDER_ERROR:
            ++error;
            break;
        default:
            ++pending;
            break;
        }
    }

    std::wstring text = L"다름 " + std::to_wstring(different) + L"   왼쪽만 " + std::to_wstring(left) + L"   오른쪽만 " + std::to_wstring(right) + L"   같음 " + std::to_wstring(same);
    if (error > 0)
    {
        text += L"   읽지 못함 " + std::to_wstring(error);
    }
    if (pending > 0)
    {
        text += L"   비교 중 " + std::to_wstring(pending);
    }
    return text;
}
