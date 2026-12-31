// CMergeEngine 의 구현

#include "MergeEngine.h"

static std::vector<std::wstring> GetTexts(const CTextFile& file)
{
    std::vector<std::wstring> texts;

    texts.reserve(file.lines.size());
    for (const TextLine& line : file.lines)
    {
        texts.push_back(line.text);
    }
    return texts;
}

static std::vector<std::wstring> Slice(const CTextFile& file, int begin, int end)
{
    std::vector<std::wstring> texts;

    for (int i = begin; i < end; ++i)
    {
        texts.push_back(file.lines[i].text);
    }
    return texts;
}

bool CMergeEngine::Open(const std::wstring& left, const std::wstring& base, const std::wstring& right, std::wstring& error)
{
    const std::wstring paths[SIDE_COUNT] = { left, right };
    std::vector<int> match[SIDE_COUNT];
    CDiffEngine engine;
    DiffOptions options;

    if (!m_base.Load(base))
    {
        error = m_base.GetError();
        return false;
    }

    int baseCount = static_cast<int>(m_base.lines.size());
    options.findMoves = false;
    for (int side = SIDE_LEFT; side < SIDE_COUNT; ++side)
    {
        if (!m_files[side].Load(paths[side]))
        {
            error = m_files[side].GetError();
            return false;
        }

        // 기준 파일의 각 줄이 이쪽 파일의 몇 번째 줄과 똑같은지 적어 둔다
        match[side].assign(baseCount, -1);
        for (const DiffRow& row : engine.Compare(GetTexts(m_base), GetTexts(m_files[side]), options))
        {
            if (row.kind == ROW_SAME)
            {
                match[side][row.line[SIDE_LEFT]] = row.line[SIDE_RIGHT];
            }
        }
    }

    // 세 파일에 모두 그대로 남은 줄이 경계가 된다. 경계와 경계 사이가 하나의 변경 덩어리이다.
    m_chunks.clear();
    int next = 0;
    int nextSide[SIDE_COUNT] = { 0, 0 };
    int base0 = 0;
    while (base0 <= baseCount)
    {
        bool stable = base0 < baseCount && match[SIDE_LEFT][base0] >= 0 && match[SIDE_RIGHT][base0] >= 0;
        if (!stable && base0 < baseCount)
        {
            ++base0;
            continue;
        }

        MergeChunk change;
        change.baseBegin = next;
        change.baseEnd = base0;
        for (int side = SIDE_LEFT; side < SIDE_COUNT; ++side)
        {
            change.begin[side] = nextSide[side];
            change.end[side] = static_cast<int>(m_files[side].lines.size());
            if (base0 < baseCount)
            {
                change.end[side] = match[side][base0];
            }
        }

        bool isEmpty = change.baseBegin == change.baseEnd && change.begin[SIDE_LEFT] == change.end[SIDE_LEFT] && change.begin[SIDE_RIGHT] == change.end[SIDE_RIGHT];
        if (!isEmpty)
        {
            std::vector<std::wstring> original = Slice(m_base, change.baseBegin, change.baseEnd);
            std::vector<std::wstring> mine = Slice(m_files[SIDE_LEFT], change.begin[SIDE_LEFT], change.end[SIDE_LEFT]);
            std::vector<std::wstring> theirs = Slice(m_files[SIDE_RIGHT], change.begin[SIDE_RIGHT], change.end[SIDE_RIGHT]);

            change.kind = MERGE_CONFLICT;
            if (mine == theirs)
            {
                change.kind = MERGE_BOTH;
                change.choice = CHOICE_LEFT;
            }
            else if (mine == original)
            {
                change.kind = MERGE_RIGHT;
                change.choice = CHOICE_RIGHT;
            }
            else if (theirs == original)
            {
                change.kind = MERGE_LEFT;
                change.choice = CHOICE_LEFT;
            }
            m_chunks.push_back(change);
        }
        if (base0 >= baseCount)
        {
            break;
        }

        // 그대로인 줄이 이어지면 한 덩어리로 늘린다
        if (m_chunks.empty() || m_chunks.back().kind != MERGE_SAME)
        {
            MergeChunk same;
            same.choice = CHOICE_LEFT;
            same.baseBegin = base0;
            same.begin[SIDE_LEFT] = match[SIDE_LEFT][base0];
            same.begin[SIDE_RIGHT] = match[SIDE_RIGHT][base0];
            m_chunks.push_back(same);
        }
        MergeChunk& same = m_chunks.back();
        same.baseEnd = base0 + 1;
        for (int side = SIDE_LEFT; side < SIDE_COUNT; ++side)
        {
            same.end[side] = match[side][base0] + 1;
            nextSide[side] = same.end[side];
        }
        ++base0;
        next = base0;
    }
    return true;
}

const CTextFile& CMergeEngine::GetFile(Side side) const
{
    return m_files[side];
}

const CTextFile& CMergeEngine::GetBase() const
{
    return m_base;
}

const std::vector<MergeChunk>& CMergeEngine::GetChunks() const
{
    return m_chunks;
}

void CMergeEngine::SetChoice(int chunk, MergeChoice choice)
{
    m_chunks[chunk].choice = choice;
}

void CMergeEngine::SetCustom(int chunk, const std::vector<std::wstring>& lines)
{
    m_chunks[chunk].choice = CHOICE_CUSTOM;
    m_chunks[chunk].custom = lines;
}

int CMergeEngine::GetConflicts() const
{
    int count = 0;

    for (const MergeChunk& chunk : m_chunks)
    {
        if (chunk.kind == MERGE_CONFLICT)
        {
            ++count;
        }
    }
    return count;
}

int CMergeEngine::GetOpenConflicts() const
{
    int count = 0;

    for (const MergeChunk& chunk : m_chunks)
    {
        if (chunk.choice == CHOICE_NONE)
        {
            ++count;
        }
    }
    return count;
}

std::vector<std::wstring> CMergeEngine::GetResult(int index) const
{
    const MergeChunk& chunk = m_chunks[index];
    std::vector<std::wstring> mine = Slice(m_files[SIDE_LEFT], chunk.begin[SIDE_LEFT], chunk.end[SIDE_LEFT]);
    std::vector<std::wstring> theirs = Slice(m_files[SIDE_RIGHT], chunk.begin[SIDE_RIGHT], chunk.end[SIDE_RIGHT]);

    switch (chunk.choice)
    {
    case CHOICE_LEFT:
        return mine;
    case CHOICE_RIGHT:
        return theirs;
    case CHOICE_LEFT_RIGHT:
        mine.insert(mine.end(), theirs.begin(), theirs.end());
        return mine;
    case CHOICE_RIGHT_LEFT:
        theirs.insert(theirs.end(), mine.begin(), mine.end());
        return theirs;
    case CHOICE_BASE:
        return Slice(m_base, chunk.baseBegin, chunk.baseEnd);
    case CHOICE_CUSTOM:
        return chunk.custom;
    default:
        return std::vector<std::wstring>();
    }
}

SaveResult CMergeEngine::Save(const std::wstring& path, int& badLine) const
{
    CTextFile file = m_files[SIDE_LEFT];
    LineEnding ending = file.GetMainEnding();
    bool lastEnding = file.lines.empty() || file.lines.back().hasEnding;

    file.lines.clear();
    for (size_t i = 0; i < m_chunks.size(); ++i)
    {
        const MergeChunk& chunk = m_chunks[i];
        std::vector<std::wstring> texts = GetResult(static_cast<int>(i));

        if (chunk.choice == CHOICE_NONE)
        {
            std::vector<std::wstring> mine = Slice(m_files[SIDE_LEFT], chunk.begin[SIDE_LEFT], chunk.end[SIDE_LEFT]);
            std::vector<std::wstring> theirs = Slice(m_files[SIDE_RIGHT], chunk.begin[SIDE_RIGHT], chunk.end[SIDE_RIGHT]);

            texts.push_back(L"<<<<<<< LEFT");
            texts.insert(texts.end(), mine.begin(), mine.end());
            texts.push_back(L"=======");
            texts.insert(texts.end(), theirs.begin(), theirs.end());
            texts.push_back(L">>>>>>> RIGHT");
        }
        for (const std::wstring& text : texts)
        {
            TextLine line;
            line.text = text;
            line.ending = ending;
            file.lines.push_back(line);
        }
    }
    if (!file.lines.empty())
    {
        file.lines.back().hasEnding = lastEnding;
    }
    file.SetPath(path);
    file.ResolveEncoding(m_files[SIDE_RIGHT]);
    return file.Save(badLine);
}
