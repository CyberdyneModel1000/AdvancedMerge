// CDocument 의 구현

#include "Document.h"

#include "Syntax.h"

#include <algorithm>
#include <cwctype>
#include <regex>

static Side GetOtherSide(Side side)
{
    if (side == SIDE_LEFT)
    {
        return SIDE_RIGHT;
    }
    return SIDE_LEFT;
}

bool CDocument::Open(Side side, const std::wstring& path, std::wstring& error)
{
    CTextFile file;

    if (!file.Load(path))
    {
        error = file.GetError();
        return false;
    }

    m_options.pins.clear();
    m_files[side] = file;
    m_open[side] = true;
    m_distance[side] = 0;

    // 새 파일에는 이전 편집 기록을 적용할 수 없다
    if (m_distance[GetOtherSide(side)] != 0)
    {
        m_distance[GetOtherSide(side)] = LOST_POSITION;
    }
    m_undo.clear();
    m_redo.clear();
    Compare();
    return true;
}

bool CDocument::Reload(std::wstring& error)
{
    for (int i = SIDE_LEFT; i < SIDE_COUNT; ++i)
    {
        if (!m_open[i])
        {
            continue;
        }

        CTextFile file;
        if (!file.Load(m_files[i].GetPath()))
        {
            error = file.GetError();
            return false;
        }
        m_files[i] = file;
        m_distance[i] = 0;
    }

    m_undo.clear();
    m_redo.clear();
    Compare();
    return true;
}

void CDocument::SetOptions(const DiffOptions& options)
{
    // 직접 맞춘 짝은 이 문서에만 있는 것이라 설정이 바뀌어도 지키고 있어야 한다
    std::vector<LinePin> pins = m_options.pins;
    m_options = options;
    m_options.pins = pins;
    Compare();
}

const DiffOptions& CDocument::GetOptions() const
{
    return m_options;
}

void CDocument::Compare()
{
    std::vector<std::wstring> texts[SIDE_COUNT];

    ++m_revision;
    m_quickRow = -1;
    m_stale = false;
    m_rows.clear();
    m_hunks.clear();
    m_rowOfLine[SIDE_LEFT].assign(m_files[SIDE_LEFT].lines.size(), 0);
    m_rowOfLine[SIDE_RIGHT].assign(m_files[SIDE_RIGHT].lines.size(), 0);

    for (int side = SIDE_LEFT; side < SIDE_COUNT; ++side)
    {
        texts[side].reserve(m_files[side].lines.size());
        for (const TextLine& line : m_files[side].lines)
        {
            texts[side].push_back(line.text);
        }
    }

    // 한쪽만 열린 동안에는 모든 줄이 추가나 삭제로 칠해지므로, 비교하지 않고 내용만 보여 준다
    if (!m_open[SIDE_LEFT] || !m_open[SIDE_RIGHT])
    {
        for (int side = SIDE_LEFT; side < SIDE_COUNT; ++side)
        {
            for (size_t i = 0; i < texts[side].size(); ++i)
            {
                DiffRow row;
                row.line[side] = static_cast<int>(i);
                m_rowOfLine[side][i] = static_cast<int>(m_rows.size());
                m_rows.push_back(row);
            }
        }
        return;
    }

    // 주석 규칙은 C 계열 코드에만 맞는다. 일반 글에서 // 뒤를 지우면 인터넷 주소까지 사라진다.
    DiffOptions options = m_options;
    if (!IsCodeFile(m_files[SIDE_LEFT].GetPath()) && !IsCodeFile(m_files[SIDE_RIGHT].GetPath()))
    {
        options.ignoreComment = false;
    }
    m_rows = m_engine.Compare(texts[SIDE_LEFT], texts[SIDE_RIGHT], options);
    for (size_t i = 0; i < m_rows.size(); ++i)
    {
        for (int side = SIDE_LEFT; side < SIDE_COUNT; ++side)
        {
            if (m_rows[i].line[side] >= 0)
            {
                m_rowOfLine[side][m_rows[i].line[side]] = static_cast<int>(i);
            }
        }
    }
    BuildHunks();
}

// 이어진 다른 행을 묶음으로 만든다
void CDocument::BuildHunks()
{
    m_hunks.clear();

    int next[SIDE_COUNT] = { 0, 0 };
    int rowCount = static_cast<int>(m_rows.size());
    int row = 0;

    while (row < rowCount)
    {
        if (m_rows[row].kind == ROW_SAME)
        {
            ++next[SIDE_LEFT];
            ++next[SIDE_RIGHT];
            ++row;
            continue;
        }

        Hunk hunk;
        bool hasRemoved = false;
        bool hasAdded = false;
        bool hasModified = false;
        bool hasMinor = false;

        hunk.rowBegin = row;
        hunk.lineBegin[SIDE_LEFT] = next[SIDE_LEFT];
        hunk.lineBegin[SIDE_RIGHT] = next[SIDE_RIGHT];

        while (row < rowCount && m_rows[row].kind != ROW_SAME)
        {
            RowKind kind = m_rows[row].kind;

            if (kind == ROW_REMOVED)
            {
                hasRemoved = true;
            }
            if (kind == ROW_ADDED)
            {
                hasAdded = true;
            }
            if (kind == ROW_MODIFIED)
            {
                hasModified = true;
            }
            if (kind == ROW_MINOR)
            {
                hasMinor = true;
            }
            for (int side = SIDE_LEFT; side < SIDE_COUNT; ++side)
            {
                if (m_rows[row].line[side] >= 0)
                {
                    ++next[side];
                }
            }
            ++row;
        }

        hunk.rowEnd = row;
        hunk.lineEnd[SIDE_LEFT] = next[SIDE_LEFT];
        hunk.lineEnd[SIDE_RIGHT] = next[SIDE_RIGHT];

        if (hasModified || (hasRemoved && hasAdded))
        {
            hunk.kind = ROW_MODIFIED;
        }
        else if (hasRemoved)
        {
            hunk.kind = ROW_REMOVED;
        }
        else if (hasAdded)
        {
            hunk.kind = ROW_ADDED;
        }
        else if (hasMinor)
        {
            hunk.kind = ROW_MINOR;
        }
        m_hunks.push_back(hunk);
    }
}

void CDocument::ReplaceLines(Side side, int begin, const std::vector<TextLine>& from, const std::vector<TextLine>& to)
{
    std::vector<TextLine>& lines = m_files[side].lines;

    lines.erase(lines.begin() + begin, lines.begin() + begin + from.size());
    lines.insert(lines.begin() + begin, to.begin(), to.end());

    // 줄바꿈이 없는 줄은 파일의 맨 끝에만 있을 수 있다.
    // 중간에 끼어들면 다음 줄과 붙어 버리므로 줄바꿈을 채워 준다.
    for (size_t i = 0; i + 1 < lines.size(); ++i)
    {
        lines[i].hasEnding = true;
    }
}

void CDocument::PushEdit(const Edit& edit)
{
    ReplaceLines(edit.side, edit.begin, edit.before, edit.after);
    m_undo.push_back(edit);
    m_undo.back().group = m_group;

    // 저장 시점보다 뒤로 되돌아간 상태에서 새로 고치면, 저장된 상태로 가는 길이 사라진다
    if (m_distance[edit.side] < 0)
    {
        m_distance[edit.side] = LOST_POSITION;
    }
    else
    {
        ++m_distance[edit.side];
    }
    m_redo.clear();
}

void CDocument::CopyRange(const Hunk& range, Side from, bool append)
{
    Side to = GetOtherSide(from);
    const std::vector<TextLine>& source = m_files[from].lines;
    const std::vector<TextLine>& target = m_files[to].lines;
    LineEnding ending = m_files[to].GetMainEnding();

    // 마지막 줄의 줄바꿈 유무까지 되돌릴 수 있도록, 파일 전체가 아니라 묶음 범위와 그 앞줄까지 기록한다
    Edit edit;
    int begin = range.lineBegin[to];
    if (begin > 0)
    {
        --begin;
    }
    edit.side = to;
    edit.begin = begin;
    edit.caretBefore.line = range.lineBegin[to];
    edit.caretAfter.line = range.lineBegin[to];
    edit.before.assign(target.begin() + begin, target.begin() + range.lineEnd[to]);
    int keepEnd = range.lineBegin[to];
    if (append)
    {
        keepEnd = range.lineEnd[to];
    }
    edit.after.assign(target.begin() + begin, target.begin() + keepEnd);
    for (int i = range.lineBegin[from]; i < range.lineEnd[from]; ++i)
    {
        TextLine line = source[i];

        // 복사해 온 줄도 받는 파일의 줄바꿈 형식을 따른다
        line.ending = ending;
        edit.after.push_back(line);
    }

    bool atEnd = range.lineEnd[to] == static_cast<int>(target.size());
    for (size_t i = 0; i < edit.after.size(); ++i)
    {
        if (!atEnd || i + 1 < edit.after.size())
        {
            edit.after[i].hasEnding = true;
        }
    }
    PushEdit(edit);
}

void CDocument::CopyHunk(int index, Side from, bool append)
{
    CompareNow();
    if (index < 0 || index >= static_cast<int>(m_hunks.size()))
    {
        return;
    }
    CopyRange(m_hunks[index], from, append);
    Compare();
}

void CDocument::CopyRows(int begin, int end, Side from)
{
    Hunk range;

    CompareNow();
    end = std::min(end, static_cast<int>(m_rows.size()));
    if (begin < 0 || begin >= end)
    {
        return;
    }
    for (int side = SIDE_LEFT; side < SIDE_COUNT; ++side)
    {
        // 범위 앞에 놓인 줄 수를 세면 그 쪽 파일에서의 시작 위치가 된다
        for (int i = 0; i < end; ++i)
        {
            if (m_rows[i].line[side] < 0)
            {
                continue;
            }
            ++range.lineEnd[side];
            if (i < begin)
            {
                ++range.lineBegin[side];
            }
        }
    }
    CopyRange(range, from);
    Compare();
}

void CDocument::CopyAll(Side from, bool onlyMinor)
{
    CompareNow();
    m_group = ++m_lastGroup;

    // 뒤에서부터 복사해야 앞쪽 묶음의 줄 번호가 밀리지 않는다
    for (size_t i = m_hunks.size(); i > 0; --i)
    {
        const Hunk& hunk = m_hunks[i - 1];
        if (!onlyMinor || hunk.kind == ROW_MINOR)
        {
            CopyRange(hunk, from);
        }
    }
    m_group = 0;
    Compare();
}

std::wstring CDocument::GetText(Side side, TextPos begin, TextPos end) const
{
    const std::vector<TextLine>& lines = m_files[side].lines;
    std::wstring text;

    for (int i = begin.line; i <= end.line && i < static_cast<int>(lines.size()); ++i)
    {
        size_t from = 0;
        size_t to = lines[i].text.size();
        if (i == begin.line)
        {
            from = std::min(to, static_cast<size_t>(begin.column));
        }
        if (i == end.line)
        {
            to = std::min(to, static_cast<size_t>(end.column));
        }
        if (to > from)
        {
            text += lines[i].text.substr(from, to - from);
        }
        if (i < end.line)
        {
            text += L"\r\n";
        }
    }
    return text;
}

TextPos CDocument::EditText(Side side, TextPos begin, TextPos end, const std::wstring& text, bool typing)
{
    const std::vector<TextLine>& lines = m_files[side].lines;
    TextLine last;
    Edit edit;

    // 빈 파일에는 줄이 하나도 없다. 줄바꿈 없는 빈 줄 하나가 있는 것처럼 다룬다.
    last.ending = m_files[side].GetMainEnding();
    last.hasEnding = false;
    std::wstring head;
    std::wstring tail;
    if (!lines.empty())
    {
        last = lines[end.line];
        head = lines[begin.line].text.substr(0, begin.column);
        tail = last.text.substr(end.column);
        edit.before.assign(lines.begin() + begin.line, lines.begin() + end.line + 1);
    }
    edit.side = side;
    edit.begin = begin.line;
    edit.caretBefore = end;
    edit.typing = typing;

    // 붙여 넣은 글을 줄로 나눈다. CRLF, LF, CR 을 모두 줄바꿈으로 본다.
    std::vector<std::wstring> parts(1, head);
    for (size_t i = 0; i < text.size(); ++i)
    {
        if (text[i] == L'\r' || text[i] == L'\n')
        {
            if (text[i] == L'\r' && i + 1 < text.size() && text[i + 1] == L'\n')
            {
                ++i;
            }
            parts.push_back(std::wstring());
            continue;
        }
        parts.back().push_back(text[i]);
    }

    TextPos caret;
    caret.line = begin.line + static_cast<int>(parts.size()) - 1;
    caret.column = static_cast<int>(parts.back().size());
    parts.back() += tail;
    for (size_t i = 0; i < parts.size(); ++i)
    {
        TextLine line = last;
        line.text = parts[i];
        if (i + 1 < parts.size())
        {
            line.ending = m_files[side].GetMainEnding();
            line.hasEnding = true;
        }
        edit.after.push_back(line);
    }
    edit.caretAfter = caret;

    // 같은 줄에 이어서 친 글자는 앞의 변경에 합친다. 저장한 뒤라면 합치지 않아야 저장된 상태로 되돌아갈 수 있다.
    // 선택한 글자를 덮어쓴 입력은 새로 시작하고, 그 뒤에 이어 친 글자는 거기에 합친다.
    bool isInsert = begin.line == end.line && begin.column == end.column;
    bool merge = typing && isInsert && !m_undo.empty() && m_redo.empty() && m_distance[side] != 0 && edit.before.size() == 1 && edit.after.size() == 1;
    if (merge)
    {
        const Edit& previous = m_undo.back();
        merge = previous.typing && previous.side == side && previous.begin == edit.begin && previous.after.size() == 1
            && previous.caretAfter.line == end.line && previous.caretAfter.column == end.column;
    }
    if (merge)
    {
        ReplaceLines(side, edit.begin, edit.before, edit.after);
        m_undo.back().after = edit.after;
        m_undo.back().caretAfter = caret;
    }
    else
    {
        PushEdit(edit);
    }

    if (edit.before.size() != 1 || edit.after.size() != 1)
    {
        // 줄 수가 바뀌면 고정해 둔 짝의 번호도 밀린다
        int shift = static_cast<int>(edit.after.size()) - static_cast<int>(edit.before.size());
        for (LinePin& pin : m_options.pins)
        {
            int* line = &pin.left;
            if (side == SIDE_RIGHT)
            {
                line = &pin.right;
            }
            if (*line > end.line)
            {
                *line += shift;
            }
        }
        Compare();
        return caret;
    }

    int rowIndex = m_rowOfLine[side][begin.line];
    DiffRow& row = m_rows[rowIndex];
    if (row.line[SIDE_LEFT] >= 0 && row.line[SIDE_RIGHT] >= 0)
    {
        row.kind = CDiffEngine::GetPairKind(m_files[SIDE_LEFT].lines[row.line[SIDE_LEFT]].text, m_files[SIDE_RIGHT].lines[row.line[SIDE_RIGHT]].text, m_options);
        BuildHunks();
    }
    ++m_revision;
    m_quickRow = rowIndex;
    m_stale = true;
    return caret;
}

bool CDocument::NeedsCompare() const
{
    return m_stale;
}

void CDocument::CompareNow()
{
    if (m_stale)
    {
        Compare();
    }
}

int CDocument::GetQuickRow() const
{
    return m_quickRow;
}

int CDocument::GetRowOfLine(Side side, int line) const
{
    if (line < 0 || line >= static_cast<int>(m_rowOfLine[side].size()))
    {
        return -1;
    }
    return m_rowOfLine[side][line];
}

static bool IsWordChar(wchar_t c)
{
    return c == L'_' || iswalnum(c) != 0;
}

// 한 줄에서 찾은 곳을 모두 넣는다
static void FindInLine(const std::wstring& line, const std::wstring& text, const std::wregex* regex, const FindOptions& options, std::vector<TextRange>& ranges)
{
    ranges.clear();
    if (regex != nullptr)
    {
        std::wsregex_iterator end;
        for (std::wsregex_iterator it(line.begin(), line.end(), *regex); it != end; ++it)
        {
            TextRange range;
            range.begin = static_cast<int>(it->position());
            range.length = static_cast<int>(it->length());
            if (range.length > 0)
            {
                ranges.push_back(range);
            }
        }
        return;
    }

    std::wstring target = line;
    if (!options.matchCase)
    {
        for (wchar_t& c : target)
        {
            c = static_cast<wchar_t>(towlower(c));
        }
    }
    for (size_t at = target.find(text); at != std::wstring::npos; at = target.find(text, at + text.size()))
    {
        size_t end = at + text.size();
        bool startsWord = at == 0 || !IsWordChar(target[at - 1]);
        bool endsWord = end >= target.size() || !IsWordChar(target[end]);

        if (options.wholeWord && (!startsWord || !endsWord))
        {
            continue;
        }
        TextRange range;
        range.begin = static_cast<int>(at);
        range.length = static_cast<int>(text.size());
        ranges.push_back(range);
    }
}

// 찾을 글을 준비한다. 정규식이 잘못되었거나 찾을 것이 없으면 false
static bool PrepareFind(std::wstring& text, const FindOptions& options, std::wregex& regex)
{
    if (text.empty())
    {
        return false;
    }
    if (options.useRegex)
    {
        std::wregex::flag_type flags = std::wregex::ECMAScript;
        if (!CDiffEngine::IsValidPattern(text))
        {
            return false;
        }
        if (!options.matchCase)
        {
            flags |= std::wregex::icase;
        }
        regex = std::wregex(text, flags);
        return true;
    }
    if (!options.matchCase)
    {
        for (wchar_t& c : text)
        {
            c = static_cast<wchar_t>(towlower(c));
        }
    }
    return true;
}

std::vector<FindHit> CDocument::Find(const std::wstring& text, const FindOptions& options) const
{
    std::vector<FindHit> hits;
    std::vector<TextRange> ranges;
    std::wstring target = text;
    std::wregex regex;
    const std::wregex* pattern = nullptr;

    if (!PrepareFind(target, options, regex))
    {
        return hits;
    }
    if (options.useRegex)
    {
        pattern = &regex;
    }

    for (int side = SIDE_LEFT; side < SIDE_COUNT; ++side)
    {
        const std::vector<TextLine>& lines = m_files[side].lines;
        for (size_t i = 0; i < lines.size(); ++i)
        {
            FindInLine(lines[i].text, target, pattern, options, ranges);
            for (const TextRange& range : ranges)
            {
                FindHit hit;
                hit.side = static_cast<Side>(side);
                hit.line = static_cast<int>(i);
                hit.column = range.begin;
                hit.length = range.length;
                hits.push_back(hit);
            }
        }
    }
    return hits;
}

int CDocument::ReplaceAll(Side side, const std::wstring& text, const std::wstring& to, const FindOptions& options)
{
    std::vector<TextRange> ranges;
    std::wstring target = text;
    std::wregex regex;
    const std::wregex* pattern = nullptr;
    int count = 0;

    if (!PrepareFind(target, options, regex))
    {
        return 0;
    }
    if (options.useRegex)
    {
        pattern = &regex;
    }

    m_group = ++m_lastGroup;
    for (size_t i = 0; i < m_files[side].lines.size(); ++i)
    {
        const TextLine line = m_files[side].lines[i];
        std::wstring changed;

        FindInLine(line.text, target, pattern, options, ranges);
        if (ranges.empty())
        {
            continue;
        }
        if (options.useRegex)
        {
            // $1 처럼 묶음을 다시 쓰는 표현이 통하도록 정규식 쪽에 맡긴다
            changed = std::regex_replace(line.text, regex, to);
        }
        else
        {
            size_t from = 0;
            for (const TextRange& range : ranges)
            {
                changed += line.text.substr(from, range.begin - from) + to;
                from = range.begin + range.length;
            }
            changed += line.text.substr(from);
        }

        Edit edit;
        edit.side = side;
        edit.begin = static_cast<int>(i);
        edit.caretBefore.line = edit.begin;
        edit.caretAfter.line = edit.begin;
        edit.before.push_back(line);
        edit.after.push_back(line);
        edit.after[0].text = changed;
        PushEdit(edit);
        count += static_cast<int>(ranges.size());
    }
    m_group = 0;
    if (count > 0)
    {
        Compare();
    }
    return count;
}

void CDocument::TogglePin(int left, int right)
{
    for (size_t i = m_options.pins.size(); i > 0; --i)
    {
        const LinePin pin = m_options.pins[i - 1];

        // 한 줄은 한 곳에만 맞출 수 있으므로 같은 줄을 쓰는 옛 짝은 지운다
        if (pin.left == left || pin.right == right)
        {
            m_options.pins.erase(m_options.pins.begin() + (i - 1));
        }
        if (pin.left == left && pin.right == right)
        {
            Compare();
            return;
        }
    }
    m_options.pins.push_back({ left, right });
    Compare();
}

void CDocument::ClearPins()
{
    m_options.pins.clear();
    Compare();
}

bool CDocument::IsPinned(Side side, int line) const
{
    for (const LinePin& pin : m_options.pins)
    {
        if ((side == SIDE_LEFT && pin.left == line) || (side == SIDE_RIGHT && pin.right == line))
        {
            return true;
        }
    }
    return false;
}

void CDocument::OpenMemory(Side side, const std::wstring& name, const std::string& bytes)
{
    m_files[side].SetMemory(name, bytes);
    m_open[side] = true;
    m_distance[side] = 0;
    m_undo.clear();
    m_redo.clear();
    m_options.pins.clear();
    Compare();
}

bool CDocument::ReloadAs(Side side, TextEncoding encoding, std::wstring& error)
{
    if (!m_files[side].LoadAs(encoding))
    {
        error = m_files[side].GetError();
        return false;
    }
    m_distance[side] = 0;
    m_undo.clear();
    m_redo.clear();
    Compare();
    return true;
}

bool CDocument::CanUndo() const
{
    return !m_undo.empty();
}

bool CDocument::CanRedo() const
{
    return !m_redo.empty();
}

bool CDocument::Undo(Side& side, TextPos& caret)
{
    if (m_undo.empty())
    {
        return false;
    }

    int group = m_undo.back().group;
    do
    {
        Edit edit = m_undo.back();
        m_undo.pop_back();
        ReplaceLines(edit.side, edit.begin, edit.after, edit.before);
        --m_distance[edit.side];
        side = edit.side;
        caret = edit.caretBefore;
        m_redo.push_back(edit);
    }
    while (group != 0 && !m_undo.empty() && m_undo.back().group == group);
    Compare();
    return true;
}

bool CDocument::Redo(Side& side, TextPos& caret)
{
    if (m_redo.empty())
    {
        return false;
    }

    int group = m_redo.back().group;
    do
    {
        Edit edit = m_redo.back();
        m_redo.pop_back();
        ReplaceLines(edit.side, edit.begin, edit.before, edit.after);
        ++m_distance[edit.side];
        side = edit.side;
        caret = edit.caretAfter;
        m_undo.push_back(edit);
    }
    while (group != 0 && !m_redo.empty() && m_redo.back().group == group);
    Compare();
    return true;
}

void CDocument::SwapSides()
{
    std::swap(m_files[SIDE_LEFT], m_files[SIDE_RIGHT]);
    std::swap(m_open[SIDE_LEFT], m_open[SIDE_RIGHT]);
    std::swap(m_distance[SIDE_LEFT], m_distance[SIDE_RIGHT]);
    for (Edit& edit : m_undo)
    {
        edit.side = GetOtherSide(edit.side);
    }
    for (Edit& edit : m_redo)
    {
        edit.side = GetOtherSide(edit.side);
    }
    Compare();
}

bool CDocument::IsOpen(Side side) const
{
    return m_open[side];
}

bool CDocument::IsModified(Side side) const
{
    return m_distance[side] != 0;
}

SaveResult CDocument::Save(Side side, int& badLine)
{
    SaveResult result = m_files[side].Save(badLine);
    if (result == SAVE_OK)
    {
        m_distance[side] = 0;
    }
    return result;
}

CTextFile& CDocument::GetFile(Side side)
{
    return m_files[side];
}

const CTextFile& CDocument::GetFile(Side side) const
{
    return m_files[side];
}

const std::vector<DiffRow>& CDocument::GetRows() const
{
    return m_rows;
}

const std::vector<Hunk>& CDocument::GetHunks() const
{
    return m_hunks;
}

int CDocument::GetRevision() const
{
    return m_revision;
}

void CDocument::Close(Side side)
{
    m_files[side] = CTextFile();
    m_open[side] = false;
    m_distance[side] = 0;
    m_undo.clear();
    m_redo.clear();
    Compare();
}

int CDocument::GetDiffCount() const
{
    int count = 0;

    for (const Hunk& hunk : m_hunks)
    {
        if (hunk.kind != ROW_MINOR)
        {
            ++count;
        }
    }
    return count;
}
