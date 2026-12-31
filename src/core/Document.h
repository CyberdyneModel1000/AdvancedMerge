// 비교 중인 두 파일과 그 결과를 함께 들고 있는 클래스.
// 화면은 이 클래스가 주는 행 목록만 보고 그리고, 복사와 되돌리기도 모두 여기서 처리한다.

#pragma once

#include "DiffEngine.h"
#include "TextFile.h"

#include <memory>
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

// 글자 하나의 위치
struct TextPos
{
    int line = 0;
    int column = 0;
};

struct FindOptions
{
    bool matchCase = false;
    bool wholeWord = false;
    bool useRegex = false;
};

struct FindHit
{
    Side side = SIDE_LEFT;
    int line = 0;
    int column = 0;
    int length = 0;
};

// 뒤쪽 스레드에 맡기는 비교 한 번. 시작할 때의 내용을 복사해 가므로 그동안 계속 고쳐도 된다.
struct CompareJob
{
    std::vector<std::wstring> texts[SIDE_COUNT];
    DiffOptions options;
    int revision = 0;

    // 결과
    std::vector<DiffRow> rows;
    int time = 0;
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
    // append 면 받는 쪽의 줄을 지우지 않고 그 뒤에 덧붙인다
    void CopyHunk(int hunk, Side from, bool append = false);

    // 화면의 행 범위만 복사한다. end 는 포함하지 않는다.
    void CopyRows(int begin, int end, Side from);

    // 모든 차이를 한꺼번에 복사한다. onlyMinor 면 무시하기로 한 차이만 복사한다. 되돌리기는 한 번에 된다.
    void CopyAll(Side from, bool onlyMinor);

    // begin 부터 end 앞까지를 text 로 바꾼다. 바뀐 뒤 커서가 있을 자리를 돌려준다.
    // typing 이면 이어서 친 글자를 되돌리기 한 번으로 묶는다.
    TextPos EditText(Side side, TextPos begin, TextPos end, const std::wstring& text, bool typing);
    // 파일 안의 자리가 되도록 줄과 열을 당긴다
    TextPos LimitPosition(Side side, TextPos position) const;

    std::wstring GetText(Side side, TextPos begin, TextPos end) const;

    // 한 줄만 고쳤을 때는 그 줄만 먼저 갱신하고 전체 비교를 미룬다. 미뤄 둔 비교가 있으면 지금 한다.
    bool NeedsCompare() const;
    void CompareNow();

    // 오래 걸리는 비교를 뒤쪽 스레드에 맡길 때 쓴다. Begin 과 Finish 는 화면 스레드에서, Run 은 아무 데서나 부른다.
    // Finish 는 그 사이에 내용이 또 바뀌었으면 결과를 버리고 false 를 돌려준다.
    std::shared_ptr<CompareJob> BeginCompare() const;
    static void RunCompare(CompareJob& job);
    bool FinishCompare(CompareJob& job);

    // 지난번 비교에 걸린 시간(ms). 화면을 멈추고 해도 되는지 판단할 때 쓴다.
    int GetCompareTime() const;

    // 바로 앞의 변경이 한 줄만 갱신한 것이면 그 행. 아니면 -1
    int GetQuickRow() const;

    std::vector<FindHit> Find(const std::wstring& text, const FindOptions& options) const;

    // 찾은 곳을 모두 바꾸고 바꾼 수를 돌려준다
    int ReplaceAll(Side side, const std::wstring& text, const std::wstring& to, const FindOptions& options);

    // 두 줄을 직접 맞춘다. 이미 맞춘 줄이면 푼다.
    void TogglePin(int left, int right);
    void ClearPins();
    bool IsPinned(Side side, int line) const;

    // 파일이 아닌 내용을 한쪽에 넣는다
    void OpenMemory(Side side, const std::wstring& name, const std::string& bytes);
    bool ReloadAs(Side side, TextEncoding encoding, std::wstring& error);

    bool CanUndo() const;
    bool CanRedo() const;

    // 되돌린 자리를 알 수 있도록 바뀐 쪽과 커서 자리를 돌려준다. 되돌릴 것이 없으면 false
    bool Undo(Side& side, TextPos& caret);
    bool Redo(Side& side, TextPos& caret);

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

    // 그 쪽의 줄이 몇 번째 행에 있는지
    int GetRowOfLine(Side side, int line) const;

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
        TextPos caretBefore;
        TextPos caretAfter;
        bool typing = false;

        // 같은 번호의 변경은 함께 되돌린다. 0 이면 혼자다.
        int group = 0;
    };

    void PushEdit(const Edit& edit);
    void CopyRange(const Hunk& range, Side from, bool append = false);
    void BuildHunks();
    int FindSameHunk(const Hunk& wanted) const;

    void Compare();
    void SetRows(std::vector<DiffRow>& rows);
    void BuildLineIndex();

    // 줄 수가 바뀐 편집을 전체 비교 없이 행에 먼저 반영한다. 짝은 나중에 다시 맞춘다.
    void SpliceRows(Side side, int begin, int oldCount, int newCount);
    void AfterLineChange(Side side, int begin, int oldCount, int newCount);
    void ReplaceLines(Side side, int begin, const std::vector<TextLine>& from, const std::vector<TextLine>& to);

    CTextFile m_files[SIDE_COUNT];
    bool m_open[SIDE_COUNT] = { false, false };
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
    int m_quickRow = -1;
    int m_compareTime = 0;
    bool m_stale = false;
    int m_group = 0;
    int m_lastGroup = 0;
    std::vector<int> m_rowOfLine[SIDE_COUNT];
};
