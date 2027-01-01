// 저장소 화면. 설치된 git.exe 를 실행해 이력, 브랜치, 바뀐 파일을 보여 주고 받기와 올리기를 한다.
// 저장 방식은 모두 Git 에 맡기므로, 같은 저장소를 다른 Git 프로그램과 함께 써도 된다.

#pragma once

#include "Page.h"

#include "../core/GitState.h"
#include "../view/PatchView.h"

#include <memory>
#include <mutex>
#include <thread>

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
    std::wstring GetFolder() const override;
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
    bool OnTick() override;
    LPCWSTR GetCursorShape(float x, float y) const override;

private:
    typedef std::vector<std::vector<std::wstring>> CommandList;

    // 왼쪽 목록의 한 줄이 무엇인지. index 는 m_state 안에서의 순서다.
    enum SideKind
    {
        SIDE_TITLE,
        SIDE_BRANCH,
        SIDE_REMOTE,
        SIDE_REMOTE_ADD,
        SIDE_TAG,
        SIDE_STASH
    };

    struct SideItem
    {
        SideKind kind = SIDE_TITLE;
        int index = 0;
    };

    enum SplitKind
    {
        SPLIT_NONE,
        SPLIT_COMMITS,
        SPLIT_FILES
    };

    // 명령을 차례로 실행하고 저장소 상태를 다시 읽는다. 뒤쪽 스레드에서 돈다.
    // isNetwork 면 진행 상황과 취소 단추를 보여 준다.
    void Execute(const CommandList& commands, const std::wstring& message, bool isNetwork = false);
    static void Run(CGitPage* self, CommandList commands, CProcessControl* control);

    // 고른 커밋의 바뀐 내용을 뒤에서 읽는다. 읽는 중에 다른 커밋을 고르면 앞의 것은 그만둔다.
    void StartPatch();
    static void RunPatch(CGitPage* self, std::string hash, bool isStash, std::vector<GitFile> files, bool hasCommit, CProcessControl* control);

    // 끝날 때까지 기다린다. 화면을 닫을 때만 부른다.
    void StopPatch();
    void OnPatch();

    // 고른 커밋이나 치워 둔 것. 작업 중인 변경을 보고 있으면 nullptr
    const GitCommit* GetShownCommit() const;
    bool IsWorking() const;
    bool IsStash() const;
    void ShowCommit(const std::string& hash);

    void FillGrids(const std::string& hash);
    void FillSide();
    void AddSide(SideKind kind, int index, const std::wstring& name, const std::wstring& note, bool bold);
    void ShowSelection();
    void FillFiles();
    void SelectSide(int row);

    // 파일 목록에서 고른 줄을 아래쪽 코드 화면에서도 보여 준다
    void ShowFilePatch(int row);
    void OpenFile(int row);
    void OpenVersions(const std::wstring& name, const std::string& older, const std::string& newer);
    void OpenConflict(const GitFile& file);

    void Commit();
    void ToggleAmend();
    void Pull(bool thenPush);
    void Push();
    std::wstring ChooseRemote();
    void AddRemote();
    void DeleteBranch();
    void ResetTo(bool hard);
    void RunOnCommit(int command);
    void RunOnStash(int command);
    void RunOnRemote(int command);
    void RunOnTag(int command);

    const GitBranch* GetSelectedBranch() const;
    const GitRemote* GetSelectedRemote() const;
    const GitTag* GetSelectedTag() const;
    const SideItem* GetSelectedSide() const;
    bool Ask(const std::wstring& text, bool isDangerous) const;

    void Layout();
    float DrawNotice(float top);
    void DrawCommitBox();
    void DrawGraph();
    SplitKind GetSplit(float x, float y) const;
    void ShowEdit(bool show);
    HWND CreateEdit(DWORD style);
    void ShowMessage(const D2D1_RECT_F& rect);
    void HideMessage();

    std::wstring m_root;
    GitState m_state;
    CGrid m_branchGrid;
    CGrid m_commitGrid;
    CGrid m_fileGrid;
    CPatchView m_patchView;
    std::vector<SideItem> m_side;

    // 치워 둔 것을 보고 있을 때 그 커밋. 아니면 비어 있다.
    std::string m_stashHash;

    // 고른 커밋에서 바뀐 파일. 작업 중인 변경을 보고 있으면 m_state.files 와 같다.
    std::vector<GitFile> m_files;

    // 화면을 나누는 비율과 그 결과
    float m_commitRatio = 0.40f;
    float m_fileRatio = 0.34f;
    SplitKind m_split = SPLIT_NONE;
    D2D1_RECT_F m_branchRect = {};
    D2D1_RECT_F m_commitRect = {};
    D2D1_RECT_F m_fileRect = {};
    D2D1_RECT_F m_patchRect = {};

    std::wstring m_running;
    std::wstring m_doneMessage;
    std::thread m_thread;
    std::unique_ptr<CProcessControl> m_control;
    std::mutex m_lock;
    GitState m_next;
    std::wstring m_nextError;
    bool m_nextRejected = false;
    bool m_hasNext = false;
    bool m_busy = false;
    bool m_isNetwork = false;

    std::thread m_patchThread;
    std::unique_ptr<CProcessControl> m_patchControl;
    std::vector<PatchFile> m_patchNext;
    bool m_hasPatch = false;
    bool m_patchBusy = false;

    // 읽는 중에 다른 것을 골라서, 끝나면 다시 읽어야 하는지
    bool m_patchAgain = false;

    // 지금 읽고 있거나 읽은 커밋. 작업 중인 변경은 빈 문자열이다.
    std::string m_patchWanted;
    ULONGLONG m_patchStart = 0;

    // m_patchView 에 들어 있는 것이 어느 커밋의 것인지. 작업 중인 변경은 빈 문자열이다.
    std::string m_patchHash;
    bool m_hasPatchView = false;

    // 커밋할 때 마지막 커밋을 고쳐 쓸지, 커밋한 뒤 바로 올릴지
    bool m_amend = false;
    bool m_pushAfter = false;

    // 고른 커밋의 메시지. 긁어서 복사할 수 있도록 읽기 전용 입력 칸으로 보여 준다.
    HWND m_message = nullptr;
    std::string m_messageHash;
    D2D1_RECT_F m_messageRect = {};

    HWND m_edit = nullptr;
    HFONT m_editFont = nullptr;
    HBRUSH m_editBrush = nullptr;
    D2D1_RECT_F m_editRect = {};
};
