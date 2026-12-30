// 기준 파일에서 갈라진 두 파일을 하나로 합치는 엔진(3-way 병합).
// 한쪽만 고친 곳은 자동으로 받아들이고, 양쪽이 다르게 고친 곳만 충돌로 남긴다.

#pragma once

#include "DiffEngine.h"
#include "TextFile.h"

#include <string>
#include <vector>

enum MergeKind
{
    MERGE_SAME,

    // 한쪽만 고쳤거나 양쪽이 똑같이 고쳐서 물어볼 것이 없는 곳
    MERGE_LEFT,
    MERGE_RIGHT,
    MERGE_BOTH,
    MERGE_CONFLICT
};

enum MergeChoice
{
    CHOICE_NONE,
    CHOICE_LEFT,
    CHOICE_RIGHT,
    CHOICE_LEFT_RIGHT,
    CHOICE_RIGHT_LEFT,
    CHOICE_BASE,

    // 사용자가 결과를 직접 고쳐 쓴 경우
    CHOICE_CUSTOM
};

struct MergeChunk
{
    MergeKind kind = MERGE_SAME;
    MergeChoice choice = CHOICE_NONE;

    int baseBegin = 0;
    int baseEnd = 0;
    int begin[SIDE_COUNT] = { 0, 0 };
    int end[SIDE_COUNT] = { 0, 0 };

    // CHOICE_CUSTOM 일 때의 내용
    std::vector<std::wstring> custom;
};

class CMergeEngine
{
public:
    bool Open(const std::wstring& left, const std::wstring& base, const std::wstring& right, std::wstring& error);

    const CTextFile& GetFile(Side side) const;
    const CTextFile& GetBase() const;
    const std::vector<MergeChunk>& GetChunks() const;

    void SetChoice(int chunk, MergeChoice choice);
    void SetCustom(int chunk, const std::vector<std::wstring>& lines);

    // 아직 고르지 않은 충돌의 수
    int GetOpenConflicts() const;
    int GetConflicts() const;

    // 그 덩어리의 결과 줄. 고르지 않은 충돌은 비어 있다.
    std::vector<std::wstring> GetResult(int chunk) const;

    // 결과를 저장한다. 형식은 왼쪽(내 파일)을 따른다. 남은 충돌은 Git 과 같은 표시로 적는다.
    SaveResult Save(const std::wstring& path, int& badLine) const;

private:
    CTextFile m_base;
    CTextFile m_files[SIDE_COUNT];
    std::vector<MergeChunk> m_chunks;
};
