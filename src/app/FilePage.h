// 파일 비교 화면. 글자 편집, 복사, 저장, 찾기를 맡는다.

#pragma once

#include <memory>
#include <thread>

#include "Page.h"
#include "../core/Document.h"
#include "../view/CompareView.h"

class CFilePage : public CPage
{
public:
    explicit CFilePage(IHost& host);
    ~CFilePage();

    // 한쪽 파일을 연다. 실패하면 알리고 false
    bool OpenSide(Side side, const std::wstring& path);

    // 짝이 없는 파일은 한쪽을 비워 둔다
    bool OpenPair(const std::wstring& left, const std::wstring& right);
    void OpenMemory(const std::wstring& name, const std::string& left, const std::string& right);
    // 비정상 종료 때 남은 내용을 한쪽에 되살린다. 저장은 하지 않는다.
    bool Restore(Side side, const std::wstring& text);
    void SetNames(const std::wstring& left, const std::wstring& right);
    void GoToLine(int line);

    CDocument& GetDocument();
    CCompareView& GetView();

    // 찾을 글을 정한다. 처음 찾은 곳으로 가지는 않는다.
    void SetFind(const std::wstring& text, const FindOptions& options);
    const std::vector<FindHit>& GetHits() const;
    void GoToHit(int index);

    // 바꾸기. 현재 고른 것이 찾은 것이면 바꾸고 다음으로 간다.
    void ReplaceOne(const std::wstring& to);
    int ReplaceAll(const std::wstring& to);

    // 화면의 차이 목록이 바뀔 때마다 늘어난다
    int GetRevision() const;

    std::wstring GetTitle() const override;
    IconId GetIcon() const override;
    bool IsModified() const override;
    bool GetPaths(std::wstring& left, std::wstring& right) const override;
    void SetRect(const D2D1_RECT_F& rect) override;
    void Draw() override;
    void DrawLine() override;
    void OnSettings() override;
    bool OnMouseDown(float x, float y, int clicks, bool shift) override;
    bool OnMouseMove(float x, float y, bool pressed) override;
    void OnMouseUp() override;
    void OnContextMenu(float x, float y) override;
    void OnWheel(float notches, bool sideways) override;
    bool OnKey(WPARAM key, bool control, bool shift) override;
    void OnChar(wchar_t c) override;
    void OnFocus(bool focused) override;
    bool OnBlink() override;
    void OnIdle() override;
    void OnRest() override;
    void OnResult() override;
    bool OnCommand(int command, int value) override;
    bool IsEnabled(int command) const override;
    void OnActivate() override;
    bool CanClose() override;
    std::wstring GetIssueText() const override;
    std::wstring GetPositionText() const override;
    bool GetCaretRect(D2D1_RECT_F& rect) const override;

private:
    // 고치기 전의 상태. 고친 뒤와 견주어 한 줄만 다시 그릴지 정한다.
    struct EditState
    {
        CCompareView::Shape shape;
        bool modified = false;
        bool canUndo = false;
        bool canRedo = false;
    };

    EditState GetEditState() const;
    void RedrawAfter(const EditState& before);
    bool HandleKey(WPARAM key, bool control, bool shift);
    bool IsLocked();
    void AfterChange();
    void UpdateRecovery();
    void StartCompare();
    static void RunCompareThread(std::shared_ptr<CompareJob> job, HWND window, int page);
    // 다른 프로그램이 바꾼 파일을 다루는 알림 줄
    void UpdateDiskState();
    void DrawNotice();
    bool ReloadChanged();
    void CopyToClipboard();
    void Paste();
    bool SaveSide(Side side);
    void BackUp(const std::wstring& path) const;
    void SaveAs(Side side);
    void CopyRows(Side from);
    void ShowCopy(int revisionBefore);
    int GetMergeAtCaret() const;
    void CompareWithBefore(Side side);
    void PinLine();
    void ChooseEncoding(Side side);

    CDocument m_document;
    CCompareView m_view;
    std::wstring m_names[SIDE_COUNT];
    std::wstring m_findText;
    FindOptions m_findOptions;
    std::vector<FindHit> m_hits;
    int m_hitRevision = -1;
    int m_recoveryRevision = -1;
    bool m_hasRecovery[SIDE_COUNT] = { false, false };
    Side m_pinSide = SIDE_LEFT;
    int m_pinLine = -1;
    int m_compareTime = 0;

    // 뒤쪽 스레드에서 도는 비교. 없으면 비어 있다.
    std::shared_ptr<CompareJob> m_job;
    std::thread m_thread;

    // 디스크의 내용이 읽어 둔 것과 다른 쪽
    bool m_changed[SIDE_COUNT] = { false, false };
    CAnim m_noticeAnim;

    // 글자를 고치지 않고 커서만 옮겼는지. 손을 멈추면 그 자리의 이름을 표시한다.
    bool m_caretMoved = false;
};
