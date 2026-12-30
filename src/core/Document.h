// 비교 중인 두 파일과 그 결과를 함께 들고 있는 클래스.
// 화면은 이 클래스가 주는 행 목록만 보고 그리고, 복사와 되돌리기도 모두 여기서 처리한다.

#pragma once

#include "DiffEngine.h"
#include "TextFile.h"

#include <string>
#include <vector>

// 이어진 다른 줄의 묶음. "다음 차이" 와 "오른쪽으로 복사" 의 단위이다.
struct Hunk
{
    // GetRows 의 위치. end 는 포함하지 않는다.
    int rowBegin = 0;
    int rowEnd = 0;

    // 각 파일에서 이 묶음이 차지하는 줄 범위. 한쪽에만 있는 묶음이면 반대쪽은 begin 과 end 가 같다.
    int lineBegin[SIDE_COUNT] = { 0, 0 };
    int lineEnd[SIDE_COUNT] = { 0, 0 };

    // 묶음을 대표하는 종류. 띠와 위치 막대의 색을 정할 때 쓴다.
    RowKind kind = ROW_MODIFIED;
};

class CDocument
{
public:
    // 한쪽 파일을 연다. 실패하면 error 에 이유를 넣고 기존 내용을 유지한다.
    bool Open(Side side, const std::wstring& path, std::wstring& error);

    // 두 파일을 다시 읽는다. 되돌리기 기록은 사라진다.
    bool Reload(std::wstring& error);

    void SetOptions(const DiffOptions& options);
    const DiffOptions& GetOptions() const;

    // 묶음 하나를 from 쪽에서 반대쪽으로 복사한다
    void CopyHunk(int hunk, Side from);

    bool CanUndo() const;
    bool CanRedo() const;
    void Undo();
    void Redo();

    void SwapSides();

    // 한쪽을 비운다. 한쪽에만 있는 파일을 열 때 쓴다.
    void Close(Side side);

    bool IsOpen(Side side) const;
    bool IsModified(Side side) const;
    SaveResult Save(Side side, int& badLine);

    CTextFile& GetFile(Side side);
    const CTextFile& GetFile(Side side) const;
    const std::vector<DiffRow>& GetRows() const;
    const std::vector<Hunk>& GetHunks() const;

    // 무시하기로 한 것을 뺀 진짜 차이의 수
    int GetDiffCount() const;

    // 내용이 바뀔 때마다 1씩 늘어난다. 화면이 저장해 둔 글자 배치를 버려야 하는지 판단할 때 쓴다.
    int GetRevision() const;

private:
    // 되돌리기 한 번에 해당하는 변경. before 를 after 로 바꾼 기록이다.
    struct Edit
    {
        Side side = SIDE_LEFT;
        int begin = 0;
        std::vector<TextLine> before;
        std::vector<TextLine> after;
    };

    void Compare();
    void ReplaceLines(Side side, int begin, const std::vector<TextLine>& from, const std::vector<TextLine>& to);

    CTextFile m_files[SIDE_COUNT];
    bool m_open[SIDE_COUNT] = { false, false };
    CDiffEngine m_engine;
    DiffOptions m_options;
    std::vector<DiffRow> m_rows;
    std::vector<Hunk> m_hunks;

    std::vector<Edit> m_undo;
    std::vector<Edit> m_redo;

    // 저장된 내용과 지금 내용이 얼마나 떨어져 있는지 센다. 0 이면 저장된 상태와 같다.
    // 저장한 상태로 더는 돌아갈 수 없게 되면 LOST_POSITION 을 넣는다.
    static const int LOST_POSITION = 1000000000;
    int m_distance[SIDE_COUNT] = { 0, 0 };

    int m_revision = 0;
};
