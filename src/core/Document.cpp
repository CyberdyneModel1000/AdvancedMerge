// CDocument 의 구현

#include "Document.h"

#include "Syntax.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cwctype>
#include <regex>

// 비교가 이 시간(ms) 안에 끝나는 파일은 화면을 멈추고 비교해도 느껴지지 않는다
static const int FAST_COMPARE = 4;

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

    SettleMerges();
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
    AttachLog(side);
    Compare();
    return true;
}

bool CDocument::Reload(std::wstring& error)
{
    CTextFile files[SIDE_COUNT];

    // 양쪽을 모두 읽은 뒤에 한꺼번에 바꾼다. 한쪽만 바꾸고 실패하면 줄 내용과 비교 결과가 어긋나서
    // 화면을 그릴 때 없는 줄을 읽게 된다.
    for (int i = SIDE_LEFT; i < SIDE_COUNT; ++i)
    {
        // 직접 고른 인코딩을 잊지 않도록 지금 것을 복사해 그 위에 읽는다
        files[i] = m_files[i];
        if (m_open[i] && !m_files[i].IsMemory() && !files[i].Load(m_files[i].GetPath()))
        {
            error = files[i].GetError();
            return false;
        }
    }
    SettleMerges();
    m_undo.clear();
    m_redo.clear();
    for (int i = SIDE_LEFT; i < SIDE_COUNT; ++i)
    {
        if (m_open[i] && !m_files[i].IsMemory())
        {
            m_files[i] = files[i];
            m_distance[i] = 0;
            AttachLog(static_cast<Side>(i));
        }
    }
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
    std::shared_ptr<CompareJob> job = BeginCompare();

    ++m_revision;
    m_quickRow = -1;
    m_stale = false;

    // 한쪽만 열린 동안에는 모든 줄이 추가나 삭제로 칠해지므로, 비교하지 않고 내용만 보여 준다
    if (!m_open[SIDE_LEFT] || !m_open[SIDE_RIGHT])
    {
        for (int side = SIDE_LEFT; side < SIDE_COUNT; ++side)
        {
            for (size_t i = 0; i < m_files[side].lines.size(); ++i)
            {
                DiffRow row;
                row.line[side] = static_cast<int>(i);
                job->rows.push_back(row);
            }
        }
        m_rows.swap(job->rows);
        m_hunks.clear();
        BuildLineIndex();
        return;
    }

    RunCompare(*job);
    m_compareTime = job->time;
    SetRows(job->rows);
}

std::shared_ptr<CompareJob> CDocument::BeginCompare() const
{
    std::shared_ptr<CompareJob> job = std::make_shared<CompareJob>();

    for (int side = SIDE_LEFT; side < SIDE_COUNT; ++side)
    {
        job->texts[side].reserve(m_files[side].lines.size());
        for (const TextLine& line : m_files[side].lines)
        {
            job->texts[side].push_back(line.text);
        }
    }

    // 주석 규칙은 C 계열 코드에만 맞는다. 일반 글에서 // 뒤를 지우면 인터넷 주소까지 사라진다.
    job->options = m_options;
    if (!IsCodeFile(m_files[SIDE_LEFT].GetPath()) && !IsCodeFile(m_files[SIDE_RIGHT].GetPath()))
    {
        job->options.ignoreComment = false;
    }
    job->revision = m_revision;
    return job;
}

void CDocument::RunCompare(CompareJob& job)
{
    CDiffEngine engine;
    auto begin = std::chrono::steady_clock::now();

    job.rows = engine.Compare(job.texts[SIDE_LEFT], job.texts[SIDE_RIGHT], job.options);
    job.time = static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - begin).count());
}

static bool IsSameRow(const DiffRow& a, const DiffRow& b)
{
    return a.kind == b.kind && a.line[SIDE_LEFT] == b.line[SIDE_LEFT] && a.line[SIDE_RIGHT] == b.line[SIDE_RIGHT] && a.moved == b.moved;
}

bool CDocument::FinishCompare(CompareJob& job)
{
    if (!m_stale || job.revision != m_revision)
    {
        return false;
    }
    m_stale = false;
    m_compareTime = job.time;

    // 글자를 치는 동안에는 짝이 그대로인 경우가 대부분이다. 그때는 화면이 만들어 둔 것을 버리지 않게 한다.
    if (m_rows.size() == job.rows.size() && std::equal(m_rows.begin(), m_rows.end(), job.rows.begin(), IsSameRow))
    {
        return true;
    }
    ++m_revision;
    m_quickRow = -1;
    SetRows(job.rows);
    return true;
}

int CDocument::GetCompareTime() const
{
    return m_compareTime;
}

void CDocument::SetRows(std::vector<DiffRow>& rows)
{
    m_rows.swap(rows);
    BuildLineIndex();
    BuildHunks();
}

void CDocument::BuildLineIndex()
{
    for (int side = SIDE_LEFT; side < SIDE_COUNT; ++side)
    {
        m_rowOfLine[side].assign(m_files[side].lines.size(), 0);
        for (size_t i = 0; i < m_rows.size(); ++i)
        {
            if (m_rows[i].line[side] >= 0)
            {
                m_rowOfLine[side][m_rows[i].line[side]] = static_cast<int>(i);
            }
        }
    }
}

// 바뀐 줄을 앞에서부터 하나씩 원래 행에 앉힌다. 남는 줄은 새 행으로 넣고, 없어진 줄은 자리를 비운다.
void CDocument::SpliceRows(Side side, int begin, int oldCount, int newCount)
{
    Side other = GetOtherSide(side);
    std::vector<DiffRow> rows;
    RowKind addedKind = ROW_ADDED;
    RowKind removedKind = ROW_REMOVED;
    int next = 0;

    if (side == SIDE_LEFT)
    {
        addedKind = ROW_REMOVED;
        removedKind = ROW_ADDED;
    }

    DiffRow added;
    added.kind = addedKind;
    added.line[side] = 0;
    rows.reserve(m_rows.size() + newCount);
    for (const DiffRow& old : m_rows)
    {
        DiffRow row = old;
        int line = old.line[side];
        int index = line - begin;

        // 지운 줄 없이 끼워 넣기만 했으면 그 자리의 줄 앞에 놓는다
        if (oldCount == 0 && index == 0)
        {
            rows.insert(rows.end(), newCount, added);
        }
        if (line >= 0 && index >= newCount && index < oldCount)
        {
            row.line[side] = -1;
            row.kind = removedKind;
            if (row.line[other] < 0)
            {
                continue;
            }
        }
        rows.push_back(row);
        if (line >= 0 && oldCount > 0 && index == oldCount - 1 && newCount > oldCount)
        {
            rows.insert(rows.end(), newCount - oldCount, added);
        }
    }
    if (oldCount == 0 && begin >= static_cast<int>(m_rowOfLine[side].size()))
    {
        rows.insert(rows.end(), newCount, added);
    }

    // 줄 번호를 처음부터 다시 매기고, 내용이 바뀐 행은 종류도 다시 정한다
    for (DiffRow& row : rows)
    {
        if (row.line[side] < 0)
        {
            continue;
        }
        row.line[side] = next;
        ++next;
        if (row.line[other] >= 0 && row.line[side] >= begin && row.line[side] < begin + newCount)
        {
            row.kind = CDiffEngine::GetPairKind(m_files[SIDE_LEFT].lines[row.line[SIDE_LEFT]].text, m_files[SIDE_RIGHT].lines[row.line[SIDE_RIGHT]].text, m_options);
        }
    }
    SetRows(rows);
}

// 비교가 금방 끝나는 파일이면 바로 하고, 오래 걸리는 파일이면 행만 맞춰 두고 입력이 멈춘 뒤로 미룬다
void CDocument::AfterLineChange(Side side, int begin, int oldCount, int newCount)
{
    if (m_compareTime <= FAST_COMPARE || !m_open[SIDE_LEFT] || !m_open[SIDE_RIGHT])
    {
        Compare();
        return;
    }
    SpliceRows(side, begin, oldCount, newCount);
    ++m_revision;
    m_quickRow = -1;
    m_stale = true;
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

    if (from.size() == to.size())
    {
        // 줄 수가 같으면 뒤의 줄을 밀지 않아도 된다
        std::copy(to.begin(), to.end(), lines.begin() + begin);
        return;
    }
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

    // 여러 변경을 묶어 할 때는 다 끝난 뒤에 한 번만 한다
    if (m_group == 0)
    {
        UpdateShownMerges();
    }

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
        line.mark = 0;
        line.cut = 0;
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

    // 무엇을 넣었는지 적어 둔다. 내용이 달라지지 않는 복사는 합친 것이 아니다.
    int insertBegin = begin + (keepEnd - begin);
    int insertCount = static_cast<int>(edit.after.size()) - (keepEnd - begin);
    Merge merge;
    if (!append)
    {
        merge.record.before.assign(target.begin() + range.lineBegin[to], target.begin() + range.lineEnd[to]);
    }

    bool changed = static_cast<int>(merge.record.before.size()) != insertCount;
    for (int i = 0; i < insertCount && !changed; ++i)
    {
        changed = merge.record.before[i].text != edit.after[keepEnd - begin + i].text;
    }
    if (changed)
    {
        SYSTEMTIME now = {};
        wchar_t time[32] = {};

        GetLocalTime(&now);
        swprintf(time, 32, L"%02d-%02d %02d:%02d", now.wMonth, now.wDay, now.wHour, now.wMinute);
        merge.side = to;
        merge.record.id = ++m_lastMerge;
        merge.record.time = time;
        merge.record.from = m_files[from].GetPath();
        merge.record.toRight = to == SIDE_RIGHT;
        merge.record.endingBefore = target.empty() || target.back().hasEnding;
        edit.merge = merge.record.id;
        for (size_t i = keepEnd - begin; i < edit.after.size(); ++i)
        {
            edit.after[i].mark = merge.record.id;
            merge.record.after.push_back(edit.after[i].text);
        }
        if (insertCount == 0 && !edit.after.empty())
        {
            edit.after.back().cut = merge.record.id;
        }
        else if (insertCount == 0 && range.lineEnd[to] < static_cast<int>(target.size()))
        {
            // 맨 앞을 지우면 표시를 달 윗줄이 없다. 바로 아래 줄까지 변경에 넣고 거기에 단다.
            edit.before.push_back(target[range.lineEnd[to]]);
            edit.after.push_back(target[range.lineEnd[to]]);
            edit.after.back().cut = -merge.record.id;
        }
        m_merges.push_back(merge);
    }
    PushEdit(edit);
    if (changed)
    {
        CMergeLog::Remember(m_merges.back().record, m_files[to].lines, insertBegin, insertBegin + insertCount);
    }
}

void CDocument::CopyHunk(int index, Side from, bool append)
{
    if (index < 0 || index >= static_cast<int>(m_hunks.size()))
    {
        return;
    }
    if (m_stale)
    {
        // 미뤄 둔 비교를 하면 묶음의 번호가 달라질 수 있다. 고른 묶음을 줄 번호로 다시 찾는다.
        Hunk wanted = m_hunks[index];
        CompareNow();
        index = FindSameHunk(wanted);
        if (index < 0)
        {
            return;
        }
    }
    CopyRange(m_hunks[index], from, append);
    Compare();
}

int CDocument::FindSameHunk(const Hunk& wanted) const
{
    for (size_t i = 0; i < m_hunks.size(); ++i)
    {
        for (int side = SIDE_LEFT; side < SIDE_COUNT; ++side)
        {
            int begin = std::max(wanted.lineBegin[side], m_hunks[i].lineBegin[side]);
            int end = std::min(wanted.lineEnd[side], m_hunks[i].lineEnd[side]);
            if (begin < end)
            {
                return static_cast<int>(i);
            }
        }
    }
    return -1;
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
    UpdateShownMerges();
    Compare();
}

TextPos CDocument::LimitPosition(Side side, TextPos position) const
{
    const std::vector<TextLine>& lines = m_files[side].lines;

    if (lines.empty())
    {
        return TextPos();
    }
    position.line = std::clamp(position.line, 0, static_cast<int>(lines.size()) - 1);
    position.column = std::clamp(position.column, 0, static_cast<int>(lines[position.line].text.size()));
    return position;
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

    begin = LimitPosition(side, begin);
    end = LimitPosition(side, end);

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

        // 여러 줄을 넣으면 첫 줄과 끝 줄만 원래 줄의 표시를 이어받는다. 가운데는 새로 쓴 줄이다.
        if (parts.size() > 1 && i + 1 < parts.size())
        {
            line.mark = 0;
            line.cut = 0;
            if (i == 0 && !edit.before.empty())
            {
                line.mark = edit.before[0].mark;
                line.cut = std::min(0, edit.before[0].cut);
            }
        }
        else if (parts.size() > 1)
        {
            line.cut = std::max(0, line.cut);
        }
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
        AfterLineChange(side, edit.begin, static_cast<int>(edit.before.size()), static_cast<int>(edit.after.size()));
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
        std::shared_ptr<CompareJob> job = BeginCompare();
        RunCompare(*job);
        FinishCompare(*job);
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
        if (line.size() > CDiffEngine::MAX_REGEX_LINE)
        {
            return;
        }
        try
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
        }
        catch (const std::regex_error&)
        {
            // 맞춰 보는 데 너무 오래 걸리거나 스택이 모자란 줄이다. 찾지 못한 것으로 본다.
            ranges.clear();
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
            try
            {
                changed = std::regex_replace(line.text, regex, to);
            }
            catch (const std::regex_error&)
            {
                continue;
            }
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
    UpdateShownMerges();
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
    SettleMerges();
    m_files[side].SetMemory(name, bytes);
    m_open[side] = true;
    m_distance[side] = 0;
    AttachLog(side);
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
    SettleMerges();
    m_distance[side] = 0;
    m_undo.clear();
    m_redo.clear();
    AttachLog(side);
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
    UpdateShownMerges();
    if (group != 0)
    {
        Compare();
        return true;
    }
    AfterLineChange(side, m_redo.back().begin, static_cast<int>(m_redo.back().after.size()), static_cast<int>(m_redo.back().before.size()));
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
    UpdateShownMerges();
    if (group != 0)
    {
        Compare();
        return true;
    }
    AfterLineChange(side, m_undo.back().begin, static_cast<int>(m_undo.back().before.size()), static_cast<int>(m_undo.back().after.size()));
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
    for (Merge& merge : m_merges)
    {
        merge.side = GetOtherSide(merge.side);
        merge.record.toRight = !merge.record.toRight;
    }
    Compare();
}

// 되돌리기 목록이 비워지기 전에, 그 목록에 기대어 살아 있던 기록을 따로 세운다
void CDocument::SettleMerges()
{
    std::vector<Merge> kept;

    for (const Merge& merge : m_merges)
    {
        if (IsActive(merge))
        {
            kept.push_back(merge);
            kept.back().settled = true;
        }
    }
    m_merges = kept;
}

// 되돌린 기록인지는 되돌리기 목록만 보면 알 수 있다. 상태를 따로 적어 두지 않으므로 서로 어긋날 일이 없다.
bool CDocument::IsActive(const Merge& merge) const
{
    bool active = merge.settled;

    if (merge.confirmed)
    {
        return false;
    }
    for (const Edit& edit : m_undo)
    {
        if (edit.merge == merge.record.id)
        {
            active = true;
        }
        if (edit.revert == merge.record.id)
        {
            active = false;
        }
    }
    return active;
}

void CDocument::UpdateShownMerges()
{
    m_shownMerges.clear();
    if (m_merges.empty())
    {
        return;
    }

    // 기록이 수백 개여도 되돌리기 목록은 한 번만 훑는다
    std::vector<int> made;
    std::vector<int> reverted;
    for (const Edit& edit : m_undo)
    {
        if (edit.merge != 0)
        {
            made.push_back(edit.merge);
        }
        if (edit.revert != 0)
        {
            reverted.push_back(edit.revert);
        }
    }
    std::sort(made.begin(), made.end());
    std::sort(reverted.begin(), reverted.end());
    for (const Merge& merge : m_merges)
    {
        int id = merge.record.id;
        bool alive = merge.settled || std::binary_search(made.begin(), made.end(), id);
        if (alive && !merge.confirmed && !std::binary_search(reverted.begin(), reverted.end(), id))
        {
            m_shownMerges.push_back(id);
        }
    }
    std::sort(m_shownMerges.begin(), m_shownMerges.end());
}

bool CDocument::IsMergeShown(int id) const
{
    return id != 0 && std::binary_search(m_shownMerges.begin(), m_shownMerges.end(), id);
}

// 저장해 둔 기록을 읽어 지금 내용에서 자리를 찾는다
void CDocument::AttachLog(Side side)
{
    std::vector<Merge> kept;
    CTextFile& file = m_files[side];

    for (const Merge& merge : m_merges)
    {
        if (merge.side != side)
        {
            kept.push_back(merge);
        }
    }
    m_merges = kept;
    if (!file.IsMemory())
    {
        for (const MergeRecord& record : CMergeLog::Load(file.GetPath()))
        {
            Merge merge;
            merge.side = side;
            merge.settled = true;
            merge.record = record;
            merge.record.id = ++m_lastMerge;

            int at = CMergeLog::Locate(record, file.lines);
            int count = static_cast<int>(record.now.size());
            for (int i = 0; at >= 0 && i < count; ++i)
            {
                file.lines[at + i].mark = merge.record.id;
            }
            if (count == 0 && at > 0)
            {
                file.lines[at - 1].cut = merge.record.id;
            }
            if (count == 0 && at == 0 && !file.lines.empty())
            {
                file.lines[0].cut = -merge.record.id;
            }
            m_merges.push_back(merge);
        }
    }
    UpdateShownMerges();
}

// 줄을 한 번만 훑어 모든 기록의 자리를 구한다
CDocument::Spans CDocument::FindSpans() const
{
    Spans spans;

    for (int side = SIDE_LEFT; side < SIDE_COUNT; ++side)
    {
        const std::vector<TextLine>& lines = m_files[side].lines;
        spans.marks[side].resize(m_lastMerge + 1);
        spans.cuts[side].resize(m_lastMerge + 1);
        for (size_t i = 0; i < lines.size(); ++i)
        {
            Span& mark = spans.marks[side][lines[i].mark];
            Span& cut = spans.cuts[side][std::abs(lines[i].cut)];
            if (mark.count == 0)
            {
                mark.begin = static_cast<int>(i);
            }
            mark.end = static_cast<int>(i) + 1;
            ++mark.count;
            cut.begin = static_cast<int>(i) + static_cast<int>(lines[i].cut >= 0);
            ++cut.count;
        }
    }
    return spans;
}

MergeItem CDocument::GetItem(const Merge& merge, const Spans& spans) const
{
    const std::vector<TextLine>& lines = m_files[merge.side].lines;
    MergeItem item;

    item.side = merge.side;
    item.record = merge.record;
    if (merge.record.after.empty())
    {
        // 줄을 나누면 표시가 둘로 늘 수 있다. 하나로 정할 수 없으면 찾지 못한 것으로 본다.
        const Span& cut = spans.cuts[merge.side][merge.record.id];
        if (cut.count == 1)
        {
            item.begin = cut.begin;
        }

        // 파일을 통째로 비웠으면 표시를 달 줄이 하나도 없다
        if (lines.empty())
        {
            item.begin = 0;
        }
        item.end = item.begin;
        if (item.begin >= 0)
        {
            item.state = MERGE_STATE_KEPT;
        }
        return item;
    }

    const Span& mark = spans.marks[merge.side][merge.record.id];
    if (mark.count == 0)
    {
        return item;
    }

    // 넣은 줄이 끊기지 않고, 글자 하나까지 같을 때만 그대로 있는 것이다
    item.begin = mark.begin;
    item.end = mark.end;
    item.state = MERGE_STATE_EDITED;
    if (mark.end - mark.begin == mark.count && mark.count == static_cast<int>(merge.record.after.size()))
    {
        item.state = MERGE_STATE_KEPT;
        for (int i = 0; i < mark.count; ++i)
        {
            if (lines[item.begin + i].text != merge.record.after[i])
            {
                item.state = MERGE_STATE_EDITED;
            }
        }
    }
    return item;
}

std::vector<MergeItem> CDocument::GetMergeItems() const
{
    std::vector<MergeItem> items;

    if (m_shownMerges.empty())
    {
        return items;
    }

    Spans spans = FindSpans();
    for (const Merge& merge : m_merges)
    {
        if (IsMergeShown(merge.record.id))
        {
            items.push_back(GetItem(merge, spans));
        }
    }
    return items;
}

bool CDocument::RevertMerge(int id)
{
    if (!IsMergeShown(id))
    {
        return false;
    }

    CompareNow();
    for (const Merge& merge : m_merges)
    {
        if (merge.record.id != id)
        {
            continue;
        }

        MergeItem item = GetItem(merge, FindSpans());
        const std::vector<TextLine>& lines = m_files[merge.side].lines;
        if (item.state != MERGE_STATE_KEPT)
        {
            return false;
        }

        // 앞줄까지 함께 바꿔야 지운 자리의 표시와, 파일 끝의 줄바꿈 유무를 되돌릴 수 있다
        Edit edit;
        bool hasHead = item.begin > 0;
        bool atEnd = item.end == static_cast<int>(lines.size());
        edit.side = merge.side;
        edit.begin = item.begin - static_cast<int>(hasHead);
        edit.revert = id;
        edit.caretBefore.line = item.begin;
        edit.caretAfter.line = item.begin;
        edit.before.assign(lines.begin() + edit.begin, lines.begin() + item.end);
        if (hasHead)
        {
            edit.after.push_back(lines[edit.begin]);
            if (edit.after[0].cut == id)
            {
                edit.after[0].cut = 0;
            }
        }
        for (const TextLine& line : merge.record.before)
        {
            edit.after.push_back(line);
            edit.after.back().mark = 0;
            edit.after.back().cut = 0;
            edit.after.back().hasEnding = true;
        }
        if (atEnd && !edit.after.empty())
        {
            edit.after.back().hasEnding = merge.record.endingBefore;
        }
        if (!hasHead && !atEnd && lines[item.end].cut == -id)
        {
            edit.before.push_back(lines[item.end]);
            edit.after.push_back(lines[item.end]);
            edit.after.back().cut = 0;
        }
        PushEdit(edit);
        Compare();
        return true;
    }
    return false;
}

void CDocument::ConfirmMerge(int id)
{
    for (Merge& merge : m_merges)
    {
        if (merge.record.id != id)
        {
            continue;
        }
        merge.confirmed = true;
        UpdateShownMerges();

        // 저장해 둔 기록에서도 바로 지운다. 편집을 저장하지 않고 닫아도 다시 나타나지 않는다.
        if (!m_files[merge.side].IsMemory())
        {
            CMergeLog::Remove(m_files[merge.side].GetPath(), merge.record);
        }
        return;
    }
}

void CDocument::ConfirmAllMerges()
{
    std::vector<int> shown = m_shownMerges;

    for (int id : shown)
    {
        ConfirmMerge(id);
    }
}

bool CDocument::GetLastMerge(Side& side, int& begin, int& end) const
{
    if (m_undo.empty() || m_undo.back().merge == 0)
    {
        return false;
    }
    for (const Merge& merge : m_merges)
    {
        if (merge.record.id == m_undo.back().merge)
        {
            MergeItem item = GetItem(merge, FindSpans());
            side = item.side;
            begin = item.begin;
            end = item.end;
            return item.begin >= 0;
        }
    }
    return false;
}

// 지금 저장된 내용에 맞춰 기록을 쓴다. 자리와 앞뒤 줄을 새로 적어야 다음에 열었을 때 잘 찾는다.
void CDocument::WriteLog(Side side)
{
    std::vector<MergeRecord> records;

    if (m_files[side].IsMemory())
    {
        return;
    }

    Spans spans = FindSpans();
    for (Merge& merge : m_merges)
    {
        if (merge.side != side || !IsMergeShown(merge.record.id))
        {
            continue;
        }

        MergeItem item = GetItem(merge, spans);
        if (item.begin >= 0)
        {
            CMergeLog::Remember(merge.record, m_files[side].lines, item.begin, item.end);
        }
        records.push_back(merge.record);
    }
    CMergeLog::Save(m_files[side].GetPath(), records);
}

bool CDocument::ReadBeforeMerge(Side side, std::string& bytes) const
{
    if (m_files[side].IsMemory() || !m_open[side])
    {
        return false;
    }
    if (CMergeLog::ReadBase(m_files[side].GetPath(), bytes))
    {
        return true;
    }

    // 아직 저장하지 않았으면 디스크에 있는 것이 합치기 전의 내용이다
    CTextFile file;
    int badLine = 0;
    return file.Load(m_files[side].GetPath()) && file.Encode(bytes, badLine);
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
    Side other = SIDE_LEFT;
    if (side == SIDE_LEFT)
    {
        other = SIDE_RIGHT;
    }
    m_files[side].ResolveEncoding(m_files[other]);
    for (const MergeItem& item : GetMergeItems())
    {
        if (item.side == side)
        {
            CMergeLog::KeepBase(m_files[side].GetPath());
            break;
        }
    }

    SaveResult result = m_files[side].Save(badLine);
    if (result == SAVE_OK)
    {
        m_distance[side] = 0;
        WriteLog(side);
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
    SettleMerges();
    m_files[side] = CTextFile();
    m_open[side] = false;
    m_distance[side] = 0;
    m_undo.clear();
    m_redo.clear();
    AttachLog(side);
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
