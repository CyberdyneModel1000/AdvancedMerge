// CDocument 의 구현

#include "Document.h"

#include "Syntax.h"

#include <algorithm>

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
    m_options = options;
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
    m_rows.clear();
    m_hunks.clear();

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

void CDocument::CopyHunk(int index, Side from)
{
    if (index < 0 || index >= static_cast<int>(m_hunks.size()))
    {
        return;
    }

    const Hunk& hunk = m_hunks[index];
    Side to = GetOtherSide(from);
    const std::vector<TextLine>& source = m_files[from].lines;
    std::vector<TextLine>& target = m_files[to].lines;
    LineEnding ending = m_files[to].GetMainEnding();

    // 마지막 줄의 줄바꿈 유무까지 되돌릴 수 있도록, 파일 전체가 아니라 묶음 범위와 그 앞줄까지 기록한다
    Edit edit;
    int begin = hunk.lineBegin[to];
    if (begin > 0)
    {
        --begin;
    }
    edit.side = to;
    edit.begin = begin;
    edit.before.assign(target.begin() + begin, target.begin() + hunk.lineEnd[to]);
    edit.after.assign(target.begin() + begin, target.begin() + hunk.lineBegin[to]);
    for (int i = hunk.lineBegin[from]; i < hunk.lineEnd[from]; ++i)
    {
        TextLine line = source[i];

        // 복사해 온 줄도 받는 파일의 줄바꿈 형식을 따른다
        line.ending = ending;
        edit.after.push_back(line);
    }

    bool atEnd = false;
    if (hunk.lineEnd[to] == static_cast<int>(target.size()))
    {
        atEnd = true;
    }
    for (size_t i = 0; i < edit.after.size(); ++i)
    {
        if (!atEnd || i + 1 < edit.after.size())
        {
            edit.after[i].hasEnding = true;
        }
    }

    ReplaceLines(to, edit.begin, edit.before, edit.after);
    m_undo.push_back(edit);

    // 저장 시점보다 뒤로 되돌아간 상태에서 새로 고치면, 저장된 상태로 가는 길이 사라진다
    if (m_distance[to] < 0)
    {
        m_distance[to] = LOST_POSITION;
    }
    else
    {
        ++m_distance[to];
    }
    m_redo.clear();
    Compare();
}

bool CDocument::CanUndo() const
{
    return !m_undo.empty();
}

bool CDocument::CanRedo() const
{
    return !m_redo.empty();
}

void CDocument::Undo()
{
    if (m_undo.empty())
    {
        return;
    }

    Edit edit = m_undo.back();
    m_undo.pop_back();
    ReplaceLines(edit.side, edit.begin, edit.after, edit.before);
    --m_distance[edit.side];
    m_redo.push_back(edit);
    Compare();
}

void CDocument::Redo()
{
    if (m_redo.empty())
    {
        return;
    }

    Edit edit = m_redo.back();
    m_redo.pop_back();
    ReplaceLines(edit.side, edit.begin, edit.before, edit.after);
    ++m_distance[edit.side];
    m_undo.push_back(edit);
    Compare();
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
