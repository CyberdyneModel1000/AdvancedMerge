// 두 줄 목록을 비교해 어느 줄끼리 짝인지 정하는 엔진.
// 화면을 전혀 모르므로 단독으로 시험하거나 다른 프로그램에서 가져다 쓸 수 있다.
//
// 순서는 다음과 같다.
//   1. 줄마다 비교용 문자열을 만들고 번호와 가중치를 매긴다
//   2. 앞뒤의 같은 줄을 걷어낸다
//   3. 양쪽에 한 번씩만 나오는 줄을 기준점으로 잡아 구간을 나누고 2번부터 되풀이한다
//   4. 더 나눌 수 없는 구간은 비슷한 줄끼리 짝을 짓는다
//
// 4번이 결과의 품질을 좌우한다. 이 단계가 없으면 바뀐 구간의 줄이 위에서부터 차례로 붙어
// 엉뚱한 줄끼리 나란히 놓인다.

#pragma once

#include <cstdint>
#include <string>
#include <vector>

enum Side
{
    SIDE_LEFT,
    SIDE_RIGHT,
    SIDE_COUNT
};

enum RowKind
{
    ROW_SAME,

    // 양쪽에 있고 내용이 다른 줄
    ROW_MODIFIED,

    // 오른쪽에만 있는 줄
    ROW_ADDED,

    // 왼쪽에만 있는 줄
    ROW_REMOVED,

    // 글자는 다르지만 비교 규칙에서 무시하기로 한 차이
    ROW_MINOR
};

struct DiffRow
{
    RowKind kind = ROW_SAME;

    // 각 파일에서의 줄 번호(0부터). 그쪽에 줄이 없으면 -1
    int line[SIDE_COUNT] = { -1, -1 };

    // 추가나 삭제된 줄이 사실은 다른 곳으로 옮겨진 것이면 반대쪽 파일에서의 줄 번호. 아니면 -1
    int moved = -1;
};

// 사용자가 "이 줄과 저 줄을 맞춰라" 하고 직접 정한 짝
struct LinePin
{
    int left = 0;
    int right = 0;
};

// 이름이 바뀐 변수나 클래스. 두 이름을 같은 것으로 보고 비교한다.
struct RenamePair
{
    std::wstring from;
    std::wstring to;
};

struct DiffOptions
{
    bool ignoreSpace = false;
    bool ignoreCase = false;
    bool ignoreComment = false;

    // 비교하기 전에 지울 글자의 정규식. 날짜나 버전 번호처럼 매번 바뀌는 글자를 무시할 때 쓴다.
    std::vector<std::wstring> ignorePatterns;

    std::vector<RenamePair> renames;

    // 다른 곳으로 옮겨진 줄을 찾을지
    bool findMoves = true;

    std::vector<LinePin> pins;
};

// 한 줄 안에서 달라진 글자의 범위
struct TextRange
{
    int begin = 0;
    int length = 0;
};

class CDiffEngine
{
public:
    std::vector<DiffRow> Compare(const std::vector<std::wstring>& left, const std::vector<std::wstring>& right, const DiffOptions& options);

    // 짝이 된 두 줄이 같은지, 무시할 차이인지, 다른지 정한다. 한 줄만 고쳤을 때 전체를 다시 비교하지 않으려고 쓴다.
    static RowKind GetPairKind(const std::wstring& left, const std::wstring& right, const DiffOptions& options);

    // 정규식으로 쓸 수 있는 글인지 확인한다
    // 이보다 긴 줄에는 정규식을 쓰지 않는다
    static const size_t MAX_REGEX_LINE = 4000;

    static bool IsValidPattern(const std::wstring& pattern);

    // 짝이 된 두 줄에서 단어 단위로 달라진 곳을 찾는다
    static void CompareWords(const std::wstring& left, const std::wstring& right, std::vector<TextRange>& leftRanges, std::vector<TextRange>& rightRanges);

private:
    struct Line
    {
        int id = 0;
        int weight = 1;
        std::vector<uint32_t> words;
    };

    struct Pair
    {
        int left = 0;
        int right = 0;
    };

    static bool IsPairLess(const Pair& a, const Pair& b);
    static std::vector<std::wstring> MakeKeys(const std::vector<std::wstring>& lines, const DiffOptions& options);
    static int GetWeight(const std::wstring& key);
    static void MakeWords(const std::wstring& key, std::vector<uint32_t>& words);
    static int GetSimilarity(const Line& a, const Line& b);

    void FindMoves(std::vector<DiffRow>& rows) const;
    void Split(int leftBegin, int leftEnd, int rightBegin, int rightEnd, int depth);
    std::vector<Pair> FindAnchors(int leftBegin, int leftEnd, int rightBegin, int rightEnd) const;
    void AlignBlock(int leftBegin, int leftEnd, int rightBegin, int rightEnd);
    void AlignSmallBlock(int leftBegin, int leftEnd, int rightBegin, int rightEnd);

    std::vector<Line> m_lines[SIDE_COUNT];
    std::vector<Pair> m_pairs;
};
