// 비교 엔진의 구현. 각 단계의 큰 그림은 DiffEngine.h 의 첫머리에 적어 두었다.

#include "DiffEngine.h"

#include "Syntax.h"

#include <algorithm>
#include <cwctype>
#include <regex>
#include <unordered_map>

// 두 줄을 짝으로 인정하는 최소 유사도(1000점 만점).
// 낮추면 덜 닮은 줄도 나란히 놓이고, 높이면 추가와 삭제로 갈라지는 줄이 늘어난다.
static const int MIN_SIMILARITY = 500;

// 유사 줄 맞춤에서 한 번에 계산할 칸 수의 한도. 왼쪽 줄 수와 오른쪽 줄 수의 곱이다.
// 키우면 큰 구간의 품질이 좋아지지만 그만큼 느려지고 메모리를 더 쓴다.
static const long long MAX_CELLS = 4000000;

// 같은 줄이 반복되는 파일에서 분할이 끝없이 깊어지는 것을 막는 한도
static const int MAX_DEPTH = 64;

// 옮겨진 블록으로 인정할 최소 줄 수. 작게 잡으면 우연히 같은 줄까지 이동으로 표시된다.
static const int MIN_MOVE_LINES = 3;

// 줄 안의 단어 비교에서 한쪽 단어 수의 한도. 넘으면 앞뒤 공통 부분만 빼고 전부 다르다고 본다.
static const size_t MAX_WORDS = 600;

// 한쪽에만 있는 줄이라도 무시할 내용뿐이면 차이로 치지 않는다.
// 주석 무시에서는 주석만 적힌 줄이, 공백 무시에서는 빈 줄이 여기에 해당한다.
static bool IsIgnoredLine(const std::wstring& text, const std::wstring& key, const DiffOptions& options)
{
    if (key.find_first_not_of(L" \t") != std::wstring::npos)
    {
        return false;
    }
    if (options.ignoreSpace)
    {
        return true;
    }

    // 주석을 지워서 비게 된 줄만 무시한다. 원래 빈 줄이면 공백 규칙이 정할 일이다.
    return options.ignoreComment && text.find_first_not_of(L" \t") != std::wstring::npos;
}

static bool IsPinLess(const LinePin& a, const LinePin& b)
{
    return a.left < b.left;
}

std::vector<DiffRow> CDiffEngine::Compare(const std::vector<std::wstring>& left, const std::vector<std::wstring>& right, const DiffOptions& options)
{
    std::vector<std::wstring> keys[SIDE_COUNT];
    std::unordered_map<std::wstring, int> ids;

    keys[SIDE_LEFT] = MakeKeys(left, options);
    keys[SIDE_RIGHT] = MakeKeys(right, options);
    m_pairs.clear();

    // 문자열 비교는 느리므로 같은 내용의 줄에 같은 번호를 주고 이후에는 번호만 비교한다
    for (int side = SIDE_LEFT; side < SIDE_COUNT; ++side)
    {
        m_lines[side].assign(keys[side].size(), Line());
        for (size_t i = 0; i < keys[side].size(); ++i)
        {
            Line& line = m_lines[side][i];
            int nextId = static_cast<int>(ids.size());

            line.id = ids.emplace(keys[side][i], nextId).first->second;
            line.weight = GetWeight(keys[side][i]);
            MakeWords(keys[side][i], line.words);
        }
    }

    int leftCount = static_cast<int>(left.size());
    int rightCount = static_cast<int>(right.size());

    // 사용자가 정한 짝을 먼저 놓고, 그 사이를 따로따로 맞춘다. 순서가 엇갈리는 짝은 함께 놓을 수 없어 뺀다.
    std::vector<LinePin> pins = options.pins;
    int leftDone = 0;
    int rightDone = 0;

    std::sort(pins.begin(), pins.end(), IsPinLess);
    for (const LinePin& pin : pins)
    {
        if (pin.left < leftDone || pin.right < rightDone || pin.left >= leftCount || pin.right >= rightCount)
        {
            continue;
        }
        Split(leftDone, pin.left, rightDone, pin.right, 0);
        m_pairs.push_back({ pin.left, pin.right });
        leftDone = pin.left + 1;
        rightDone = pin.right + 1;
    }
    Split(leftDone, leftCount, rightDone, rightCount, 0);
    std::sort(m_pairs.begin(), m_pairs.end(), IsPairLess);

    // 짝 목록을 화면에 놓일 순서대로 펼친다. 짝 사이에 남은 줄은 삭제를 먼저, 추가를 나중에 둔다.
    std::vector<DiffRow> rows;
    int nextLeft = 0;
    int nextRight = 0;

    m_pairs.push_back({ leftCount, rightCount });
    for (const Pair& pair : m_pairs)
    {
        while (nextLeft < pair.left)
        {
            DiffRow row;
            row.kind = ROW_REMOVED;
            row.line[SIDE_LEFT] = nextLeft;
            if (IsIgnoredLine(left[nextLeft], keys[SIDE_LEFT][nextLeft], options))
            {
                row.kind = ROW_MINOR;
            }
            rows.push_back(row);
            ++nextLeft;
        }
        while (nextRight < pair.right)
        {
            DiffRow row;
            row.kind = ROW_ADDED;
            row.line[SIDE_RIGHT] = nextRight;
            if (IsIgnoredLine(right[nextRight], keys[SIDE_RIGHT][nextRight], options))
            {
                row.kind = ROW_MINOR;
            }
            rows.push_back(row);
            ++nextRight;
        }
        if (pair.left == leftCount)
        {
            break;
        }

        DiffRow row;
        row.line[SIDE_LEFT] = pair.left;
        row.line[SIDE_RIGHT] = pair.right;
        if (left[pair.left] == right[pair.right])
        {
            row.kind = ROW_SAME;
        }
        else if (m_lines[SIDE_LEFT][pair.left].id == m_lines[SIDE_RIGHT][pair.right].id)
        {
            row.kind = ROW_MINOR;
        }
        else
        {
            row.kind = ROW_MODIFIED;
        }
        rows.push_back(row);
        ++nextLeft;
        ++nextRight;
    }

    if (options.findMoves)
    {
        FindMoves(rows);
    }
    return rows;
}

// 삭제된 줄 묶음이 다른 곳에 그대로 추가되어 있으면 옮겨진 것으로 표시한다.
// 추가된 줄을 차례로 보면서, 같은 내용으로 시작하는 삭제된 줄을 찾아 이어지는 만큼 늘려 본다.
void CDiffEngine::FindMoves(std::vector<DiffRow>& rows) const
{
    std::unordered_map<int, std::vector<int>> removed;
    std::vector<int> removedRows(m_lines[SIDE_LEFT].size(), -1);
    std::vector<int> addedRows(m_lines[SIDE_RIGHT].size(), -1);

    for (size_t i = 0; i < rows.size(); ++i)
    {
        if (rows[i].kind == ROW_REMOVED)
        {
            int line = rows[i].line[SIDE_LEFT];
            removedRows[line] = static_cast<int>(i);
            if (m_lines[SIDE_LEFT][line].weight > 1)
            {
                removed[m_lines[SIDE_LEFT][line].id].push_back(line);
            }
        }
        if (rows[i].kind == ROW_ADDED)
        {
            addedRows[rows[i].line[SIDE_RIGHT]] = static_cast<int>(i);
        }
    }

    int rightCount = static_cast<int>(addedRows.size());
    int leftCount = static_cast<int>(removedRows.size());
    int right = 0;
    while (right < rightCount)
    {
        int bestLeft = -1;
        int bestLength = 0;

        auto found = removed.find(m_lines[SIDE_RIGHT][right].id);
        if (addedRows[right] >= 0 && found != removed.end())
        {
            for (int left : found->second)
            {
                int length = 0;
                while (left + length < leftCount && right + length < rightCount && removedRows[left + length] >= 0 && addedRows[right + length] >= 0
                    && rows[removedRows[left + length]].moved < 0 && m_lines[SIDE_LEFT][left + length].id == m_lines[SIDE_RIGHT][right + length].id)
                {
                    ++length;
                }
                if (length > bestLength)
                {
                    bestLength = length;
                    bestLeft = left;
                }
            }
        }
        if (bestLength < MIN_MOVE_LINES)
        {
            ++right;
            continue;
        }

        for (int k = 0; k < bestLength; ++k)
        {
            rows[removedRows[bestLeft + k]].moved = right + k;
            rows[addedRows[right + k]].moved = bestLeft + k;
        }
        right += bestLength;
    }
}

// 정규식은 글자마다 함수를 겹쳐 부르며 맞춰 보므로 긴 줄에서는 스택이 넘쳐 프로그램이 꺼진다.
// Visual Studio 의 정규식은 넘치기 전에 예외를 던진다. 그런 줄은 정규식을 쓰지 않은 것으로 본다.
static void RemovePattern(std::wstring& line, const std::wregex& pattern)
{
    if (line.size() > CDiffEngine::MAX_REGEX_LINE)
    {
        return;
    }
    try
    {
        line = std::regex_replace(line, pattern, L"");
    }
    catch (const std::regex_error&)
    {
    }
}

bool CDiffEngine::IsValidPattern(const std::wstring& pattern)
{
    try
    {
        std::wregex test(pattern);
    }
    catch (const std::regex_error&)
    {
        return false;
    }
    return true;
}

RowKind CDiffEngine::GetPairKind(const std::wstring& left, const std::wstring& right, const DiffOptions& options)
{
    if (left == right)
    {
        return ROW_SAME;
    }
    if (MakeKeys({ left }, options)[0] == MakeKeys({ right }, options)[0])
    {
        return ROW_MINOR;
    }
    return ROW_MODIFIED;
}

bool CDiffEngine::IsPairLess(const Pair& a, const Pair& b)
{
    return a.left < b.left;
}

static bool IsNameChar(wchar_t c)
{
    return c == L'_' || iswalnum(c);
}

// 이름 전체가 같을 때만 바꾼다. Count 를 바꾸면서 CountMax 까지 건드리면 안 된다.
static void ReplaceName(std::wstring& text, const RenamePair& rename)
{
    size_t length = rename.from.size();
    size_t at = text.find(rename.from);

    while (length > 0 && at != std::wstring::npos)
    {
        bool startsName = at == 0 || !IsNameChar(text[at - 1]);
        bool endsName = at + length == text.size() || !IsNameChar(text[at + length]);
        size_t next = at + 1;
        if (startsName && endsName)
        {
            text.replace(at, length, rename.to);
            next = at + rename.to.size();
        }
        at = text.find(rename.from, next);
    }
}

// 무시하기로 한 것을 뺀 비교용 문자열을 만든다. 두 줄의 이 문자열이 같으면 같은 줄로 취급한다.
std::vector<std::wstring> CDiffEngine::MakeKeys(const std::vector<std::wstring>& lines, const DiffOptions& options)
{
    std::vector<std::wstring> keys;
    std::vector<std::wregex> patterns;
    bool inComment = false;

    for (const std::wstring& pattern : options.ignorePatterns)
    {
        if (IsValidPattern(pattern))
        {
            patterns.push_back(std::wregex(pattern));
        }
    }

    keys.reserve(lines.size());
    for (const std::wstring& line : lines)
    {
        std::wstring key = line;

        if (options.ignoreComment)
        {
            std::vector<SyntaxSpan> spans = ParseSyntax(line, inComment);

            // 뒤에서부터 지워야 앞쪽 위치가 밀리지 않는다
            for (size_t k = spans.size(); k > 0; --k)
            {
                const SyntaxSpan& span = spans[k - 1];
                if (span.kind == SYNTAX_COMMENT)
                {
                    key.erase(span.begin, span.length);
                }
            }

            // 주석을 지우고 남은 줄 끝 공백 때문에 다르다고 나오지 않게 한다
            while (!key.empty() && iswspace(key.back()))
            {
                key.pop_back();
            }
        }
        for (const std::wregex& pattern : patterns)
        {
            RemovePattern(key, pattern);
        }
        for (const RenamePair& rename : options.renames)
        {
            ReplaceName(key, rename);
        }
        if (options.ignoreSpace)
        {
            std::wstring packed;
            for (wchar_t c : key)
            {
                if (!iswspace(c))
                {
                    packed.push_back(c);
                }
            }
            key = packed;
        }
        if (options.ignoreCase)
        {
            for (wchar_t& c : key)
            {
                c = static_cast<wchar_t>(towlower(c));
            }
        }
        keys.push_back(key);
    }

    return keys;
}

// 줄이 얼마나 중요한 기준점인지 정한다.
// 중괄호나 빈 줄은 어디에나 있어 믿을 수 없고, 함수나 클래스 선언은 파일에 하나뿐이라 믿을 만하다.
int CDiffEngine::GetWeight(const std::wstring& key)
{
    size_t begin = key.find_first_not_of(L" \t");
    if (begin == std::wstring::npos)
    {
        return 1;
    }

    size_t end = key.find_last_not_of(L" \t") + 1;
    std::wstring text = key.substr(begin, end - begin);
    if (text.size() <= 2)
    {
        return 1;
    }

    if (text.compare(0, 6, L"class ") == 0 || text.compare(0, 7, L"struct ") == 0 || text.compare(0, 5, L"enum ") == 0)
    {
        return 14;
    }

    // 들여쓰기 없이 시작하고 괄호가 있으며 세미콜론으로 끝나지 않으면 함수 정의로 본다
    if (begin == 0 && text.find(L'(') != std::wstring::npos && text.back() != L';')
    {
        return 12;
    }
    if (text[0] == L'#')
    {
        return 6;
    }
    if (text.compare(0, 5, L"case ") == 0)
    {
        return 6;
    }
    if (text == L"else" || text == L"break;" || text == L"return;")
    {
        return 1;
    }
    return 4;
}

// 줄을 단어로 나눠 해시값의 정렬된 목록으로 만든다. 정렬해 두면 공통 단어 수를 빠르게 셀 수 있다.
void CDiffEngine::MakeWords(const std::wstring& key, std::vector<uint32_t>& words)
{
    const uint32_t START = 2166136261u;
    const uint32_t PRIME = 16777619u;

    uint32_t hash = START;
    bool inWord = false;

    words.clear();
    for (size_t i = 0; i <= key.size(); ++i)
    {
        wchar_t c = L' ';
        if (i < key.size())
        {
            c = key[i];
        }

        if (c == L'_' || iswalnum(c))
        {
            hash = (hash ^ static_cast<uint32_t>(c)) * PRIME;
            inWord = true;
        }
        else
        {
            if (inWord)
            {
                words.push_back(hash);
            }
            hash = START;
            inWord = false;
        }
    }
    std::sort(words.begin(), words.end());
}

// 공통 단어의 비율로 유사도를 구한다. 1000 이면 같은 줄이다.
int CDiffEngine::GetSimilarity(const Line& a, const Line& b)
{
    if (a.id == b.id)
    {
        return 1000;
    }
    if (a.words.empty() || b.words.empty())
    {
        return 0;
    }

    size_t i = 0;
    size_t j = 0;
    size_t common = 0;

    while (i < a.words.size() && j < b.words.size())
    {
        if (a.words[i] == b.words[j])
        {
            ++common;
            ++i;
            ++j;
        }
        else if (a.words[i] < b.words[j])
        {
            ++i;
        }
        else
        {
            ++j;
        }
    }
    return static_cast<int>(2000 * common / (a.words.size() + b.words.size()));
}

void CDiffEngine::Split(int leftBegin, int leftEnd, int rightBegin, int rightEnd, int depth)
{
    const std::vector<Line>& left = m_lines[SIDE_LEFT];
    const std::vector<Line>& right = m_lines[SIDE_RIGHT];

    while (leftBegin < leftEnd && rightBegin < rightEnd && left[leftBegin].id == right[rightBegin].id)
    {
        m_pairs.push_back({ leftBegin, rightBegin });
        ++leftBegin;
        ++rightBegin;
    }
    while (leftBegin < leftEnd && rightBegin < rightEnd && left[leftEnd - 1].id == right[rightEnd - 1].id)
    {
        --leftEnd;
        --rightEnd;
        m_pairs.push_back({ leftEnd, rightEnd });
    }
    if (leftBegin >= leftEnd || rightBegin >= rightEnd)
    {
        return;
    }

    std::vector<Pair> anchors;
    if (depth < MAX_DEPTH)
    {
        anchors = FindAnchors(leftBegin, leftEnd, rightBegin, rightEnd);
    }
    if (anchors.empty())
    {
        AlignBlock(leftBegin, leftEnd, rightBegin, rightEnd);
        return;
    }

    for (const Pair& anchor : anchors)
    {
        Split(leftBegin, anchor.left, rightBegin, anchor.right, depth + 1);
        m_pairs.push_back(anchor);
        leftBegin = anchor.left + 1;
        rightBegin = anchor.right + 1;
    }
    Split(leftBegin, leftEnd, rightBegin, rightEnd, depth + 1);
}

// 양쪽에 정확히 한 번씩 나오는 줄을 모은 뒤, 순서가 엇갈리지 않으면서 가중치 합이 가장 큰 묶음을 고른다.
// 위치가 엇갈린 줄(옮겨진 줄)은 이 과정에서 빠진다.
std::vector<CDiffEngine::Pair> CDiffEngine::FindAnchors(int leftBegin, int leftEnd, int rightBegin, int rightEnd) const
{
    struct Count
    {
        int left = 0;
        int right = 0;
        int rightLine = 0;
    };

    const std::vector<Line>& left = m_lines[SIDE_LEFT];
    const std::vector<Line>& right = m_lines[SIDE_RIGHT];
    std::unordered_map<int, Count> table;
    std::vector<Pair> candidates;

    for (int i = leftBegin; i < leftEnd; ++i)
    {
        ++table[left[i].id].left;
    }
    for (int j = rightBegin; j < rightEnd; ++j)
    {
        auto found = table.find(right[j].id);
        if (found != table.end())
        {
            ++found->second.right;
            found->second.rightLine = j;
        }
    }
    for (int i = leftBegin; i < leftEnd; ++i)
    {
        const Count& count = table[left[i].id];
        if (count.left == 1 && count.right == 1 && left[i].weight > 1)
        {
            candidates.push_back({ i, count.rightLine });
        }
    }
    if (candidates.empty())
    {
        return candidates;
    }

    // 펜윅 트리로 "이 위치보다 앞에서 끝나는 묶음 가운데 가장 큰 가중치 합" 을 빠르게 구한다.
    // 후보가 수만 개여도 시간이 거의 비례해서만 늘어난다.
    int count = static_cast<int>(candidates.size());
    int size = rightEnd - rightBegin + 2;
    std::vector<long long> best(size, 0);
    std::vector<int> owner(size, -1);
    std::vector<int> previous(count, -1);
    long long total = 0;
    int last = -1;

    for (int k = 0; k < count; ++k)
    {
        int position = candidates[k].right - rightBegin + 1;
        long long value = 0;

        for (int x = position - 1; x > 0; x -= x & -x)
        {
            if (best[x] > value)
            {
                value = best[x];
                previous[k] = owner[x];
            }
        }
        value += left[candidates[k].left].weight;
        for (int x = position; x < size; x += x & -x)
        {
            if (best[x] < value)
            {
                best[x] = value;
                owner[x] = k;
            }
        }
        if (value > total)
        {
            total = value;
            last = k;
        }
    }

    std::vector<Pair> chain;
    for (int k = last; k >= 0; k = previous[k])
    {
        chain.push_back(candidates[k]);
    }
    std::reverse(chain.begin(), chain.end());
    return chain;
}

// 구간이 너무 크면 같은 비율로 잘라 여러 번에 나눠 맞춘다.
// 자른 경계에서는 짝을 놓칠 수 있지만, 구간 전체를 차례대로 붙이는 것보다는 훨씬 낫다.
void CDiffEngine::AlignBlock(int leftBegin, int leftEnd, int rightBegin, int rightEnd)
{
    long long leftCount = leftEnd - leftBegin;
    long long rightCount = rightEnd - rightBegin;
    long long parts = 1;

    while ((leftCount / parts + 1) * (rightCount / parts + 1) > MAX_CELLS)
    {
        ++parts;
    }

    for (long long k = 0; k < parts; ++k)
    {
        int a0 = leftBegin + static_cast<int>(leftCount * k / parts);
        int a1 = leftBegin + static_cast<int>(leftCount * (k + 1) / parts);
        int b0 = rightBegin + static_cast<int>(rightCount * k / parts);
        int b1 = rightBegin + static_cast<int>(rightCount * (k + 1) / parts);

        AlignSmallBlock(a0, a1, b0, b1);
    }
}

// 유사도와 가중치를 점수로 삼아, 순서를 지키면서 점수 합이 최대가 되는 짝을 고른다.
// 줄 하나를 건너뛰거나 두 줄을 짝짓는 세 가지 선택을 표에 채워 나가는 동적 계획법이다.
void CDiffEngine::AlignSmallBlock(int leftBegin, int leftEnd, int rightBegin, int rightEnd)
{
    enum Step : uint8_t
    {
        STEP_NONE,
        STEP_SKIP_LEFT,
        STEP_SKIP_RIGHT,
        STEP_PAIR
    };

    int leftCount = leftEnd - leftBegin;
    int rightCount = rightEnd - rightBegin;
    if (leftCount == 0 || rightCount == 0)
    {
        return;
    }

    size_t width = static_cast<size_t>(rightCount) + 1;
    std::vector<int> above(width, 0);
    std::vector<int> current(width, 0);
    std::vector<uint8_t> steps((static_cast<size_t>(leftCount) + 1) * width, STEP_NONE);

    for (int i = 1; i <= leftCount; ++i)
    {
        const Line& a = m_lines[SIDE_LEFT][leftBegin + i - 1];

        for (int j = 1; j <= rightCount; ++j)
        {
            const Line& b = m_lines[SIDE_RIGHT][rightBegin + j - 1];
            int score = above[j];
            uint8_t step = STEP_SKIP_LEFT;

            if (current[j - 1] > score)
            {
                score = current[j - 1];
                step = STEP_SKIP_RIGHT;
            }

            int similarity = GetSimilarity(a, b);
            if (similarity >= MIN_SIMILARITY)
            {
                int paired = above[j - 1] + similarity * std::min(a.weight, b.weight);
                if (paired >= score)
                {
                    score = paired;
                    step = STEP_PAIR;
                }
            }

            current[j] = score;
            steps[i * width + j] = step;
        }
        std::swap(above, current);
    }

    // 표의 끝에서 거꾸로 따라가며 실제로 고른 짝을 꺼낸다
    int i = leftCount;
    int j = rightCount;
    while (i > 0 && j > 0)
    {
        uint8_t step = steps[i * width + j];
        if (step == STEP_PAIR)
        {
            --i;
            --j;
            m_pairs.push_back({ leftBegin + i, rightBegin + j });
        }
        else if (step == STEP_SKIP_LEFT)
        {
            --i;
        }
        else
        {
            --j;
        }
    }
}

// 단어, 공백 묶음, 기호 하나를 각각 한 조각으로 나눈다
static std::vector<TextRange> SplitWords(const std::wstring& text)
{
    std::vector<TextRange> words;
    size_t i = 0;

    while (i < text.size())
    {
        size_t end = i + 1;

        if (text[i] == L'_' || iswalnum(text[i]))
        {
            while (end < text.size() && (text[end] == L'_' || iswalnum(text[end])))
            {
                ++end;
            }
        }
        else if (iswspace(text[i]))
        {
            while (end < text.size() && iswspace(text[end]))
            {
                ++end;
            }
        }

        TextRange range;
        range.begin = static_cast<int>(i);
        range.length = static_cast<int>(end - i);
        words.push_back(range);
        i = end;
    }
    return words;
}

static bool IsSameWord(const std::wstring& a, const TextRange& ra, const std::wstring& b, const TextRange& rb)
{
    return ra.length == rb.length && a.compare(ra.begin, ra.length, b, rb.begin, rb.length) == 0;
}

// 이어지는 조각은 하나로 합쳐 화면에 강조가 끊겨 보이지 않게 한다
static void AddRange(std::vector<TextRange>& ranges, const TextRange& word)
{
    if (!ranges.empty() && ranges.back().begin + ranges.back().length == word.begin)
    {
        ranges.back().length += word.length;
        return;
    }
    ranges.push_back(word);
}

void CDiffEngine::CompareWords(const std::wstring& left, const std::wstring& right, std::vector<TextRange>& leftRanges, std::vector<TextRange>& rightRanges)
{
    std::vector<TextRange> a = SplitWords(left);
    std::vector<TextRange> b = SplitWords(right);
    size_t head = 0;
    size_t aEnd = a.size();
    size_t bEnd = b.size();

    leftRanges.clear();
    rightRanges.clear();

    while (head < aEnd && head < bEnd && IsSameWord(left, a[head], right, b[head]))
    {
        ++head;
    }
    while (aEnd > head && bEnd > head && IsSameWord(left, a[aEnd - 1], right, b[bEnd - 1]))
    {
        --aEnd;
        --bEnd;
    }

    size_t n = aEnd - head;
    size_t m = bEnd - head;
    if (n > MAX_WORDS || m > MAX_WORDS)
    {
        for (size_t i = head; i < aEnd; ++i)
        {
            AddRange(leftRanges, a[i]);
        }
        for (size_t j = head; j < bEnd; ++j)
        {
            AddRange(rightRanges, b[j]);
        }
        return;
    }

    // 뒤에서부터 채운 공통 부분 길이 표. 앞에서부터 읽으며 다른 조각만 골라낸다.
    std::vector<int> table((n + 1) * (m + 1), 0);
    for (size_t i = n; i > 0; --i)
    {
        for (size_t j = m; j > 0; --j)
        {
            size_t at = (i - 1) * (m + 1) + (j - 1);
            if (IsSameWord(left, a[head + i - 1], right, b[head + j - 1]))
            {
                table[at] = table[i * (m + 1) + j] + 1;
            }
            else
            {
                table[at] = std::max(table[i * (m + 1) + (j - 1)], table[(i - 1) * (m + 1) + j]);
            }
        }
    }

    size_t i = 0;
    size_t j = 0;
    while (i < n || j < m)
    {
        if (i < n && j < m && IsSameWord(left, a[head + i], right, b[head + j]))
        {
            ++i;
            ++j;
        }
        else if (j >= m || (i < n && table[(i + 1) * (m + 1) + j] >= table[i * (m + 1) + (j + 1)]))
        {
            AddRange(leftRanges, a[head + i]);
            ++i;
        }
        else
        {
            AddRange(rightRanges, b[head + j]);
            ++j;
        }
    }
}
