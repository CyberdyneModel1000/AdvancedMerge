// 저장소 화면. 설치된 git.exe 를 실행해 이력, 브랜치, 바뀐 파일을 보여 주고 받기와 올리기를 한다.
// 저장 방식은 모두 Git 에 맡기므로, 같은 저장소를 다른 Git 프로그램과 함께 써도 된다.

#pragma once

#include "Page.h"

#include <mutex>
#include <thread>

struct GitCommit
{
    std::string hash;
    std::vector<std::string> parents;
    std::wstring author;
    std::wstring date;
    std::wstring subject;

    // 제목을 포함한 메시지 전체
    std::wstring message;
    std::wstring refs;

    // 가지 그림에서 이 커밋이 놓이는 칸과, 다음 줄로 이어지는 선(위 칸, 아래 칸)
    int lane = 0;
    std::vector<std::pair<int, int>> links;
};

struct GitFile
{
    std::wstring path;

    // 커밋할 목록에 올린 상태와 작업 폴더의 상태. Git 의 두 글자 표시와 같다.
    wchar_t staged = L' ';
    wchar_t changed = L' ';
};

struct GitBranch
{
    std::wstring name;
    bool isCurrent = false;
    bool isRemote = false;

    // 올리거나 받을 것이 있는지. 예: ↑2 ↓1
    std::wstring track;
};

struct GitState
{
    bool ok = false;
    std::wstring error;
    std::vector<GitCommit> commits;
    std::vector<GitFile> files;
    std::vector<GitBranch> branches;
    int laneCount = 1;
};

class CGitPage : public CPage
{
public:
    CGitPage(IHost& host);
    ~CGitPage();

    // root 는 PrepareRepository 로 확인한 저장소의 맨 위 폴더
    void Open(const std::wstring& root);
    const std::wstring& GetRoot() const;

    std::wstring GetTitle() const override;
    IconId GetIcon() const override;
    void DrawTools(float& x, float y) override;
    void Draw() override;
    bool OnMouseDown(float x, float y, int clicks, bool shift) override;
    bool OnMouseMove(float x, float y, bool pressed) override;
    void OnMouseUp() override;
    void OnContextMenu(float x, float y) override;
    void OnWheel(float notches, bool sideways) override;
    bool OnKey(WPARAM key, bool control, bool shift) override;
    bool OnCommand(int command, int value) override;
    bool IsEnabled(int command) const override;
    void OnActivate() override;
    void OnDeactivate() override;
    void OnResult() override;
    void OnSettings() override;
    bool CanClose() override;
    std::wstring GetIssueText() const override;
    std::wstring GetPositionText() const override;
    bool IsBusy() const override;

private:
    typedef std::vector<std::vector<std::wstring>> CommandList;

    // 명령을 차례로 실행하고 저장소 상태를 다시 읽는다. 뒤쪽 스레드에서 돈다.
    void Execute(const CommandList& commands, const std::wstring& message);
    static void Run(CGitPage* self, CommandList commands);
    static GitState ReadState(const std::wstring& root);
    static void MakeLanes(GitState& state);

    bool IsWorking() const;
    void FillGrids();
    void FillFiles();
    void OpenFile(int row);
    void OpenVersions(const std::wstring& name, const std::string& older, const std::string& newer);
    void OpenConflict(const GitFile& file);
    void Commit();
    const GitBranch* GetSelectedBranch() const;
    void DrawGraph();
    void ShowEdit(bool show);
    HWND CreateEdit(DWORD style);
    void ShowMessage(const D2D1_RECT_F& rect);
    void HideMessage();

    std::wstring m_root;
    GitState m_state;
    CGrid m_branchGrid;
    CGrid m_commitGrid;
    CGrid m_fileGrid;

    // 고른 커밋에서 바뀐 파일. 작업 중인 변경을 보고 있으면 m_state.files 와 같다.
    std::vector<GitFile> m_files;
    std::wstring m_running;
    std::wstring m_doneMessage;

    std::thread m_thread;
    std::mutex m_lock;
    GitState m_next;
    std::wstring m_nextError;
    bool m_hasNext = false;
    bool m_busy = false;

    // 고른 커밋의 메시지. 긁어서 복사할 수 있도록 읽기 전용 입력 칸으로 보여 준다.
    HWND m_message = nullptr;
    std::string m_messageHash;
    D2D1_RECT_F m_messageRect = {};

    HWND m_edit = nullptr;
    HFONT m_editFont = nullptr;
    HBRUSH m_editBrush = nullptr;
    D2D1_RECT_F m_editRect = {};
};
