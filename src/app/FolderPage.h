// 폴더 비교 화면. 목록 보기, 파일 열기, 폴더 사이 복사와 삭제를 맡는다.

#pragma once

#include "Page.h"
#include "../core/FolderCompare.h"
#include "../view/FolderView.h"

class CFolderPage : public CPage
{
public:
    CFolderPage(IHost& host);

    void OpenSide(Side side, const std::wstring& path);
    void Start();
    void SetNameFilter(const std::wstring& text);

    const std::vector<FolderEntry>& GetEntries() const;

    // 결과가 바뀔 때마다 늘어난다. 왼쪽 목록 창이 다시 그릴지 정할 때 쓴다.
    int GetRevision() const;

    // 상대 경로의 파일을 파일 비교로 연다
    void OpenEntry(const std::wstring& path);

    // 방향으로 가장 가까운 다른 파일을 연다
    void OpenNext(int direction);

    std::wstring GetTitle() const override;
    IconId GetIcon() const override;
    bool GetPaths(std::wstring& left, std::wstring& right) const override;
    void DrawTools(float& x, float y) override;
    void SetRect(const D2D1_RECT_F& rect) override;
    void Draw() override;
    bool OnMouseDown(float x, float y, int clicks, bool shift) override;
    bool OnMouseMove(float x, float y, bool pressed) override;
    void OnMouseUp() override;
    void OnContextMenu(float x, float y) override;
    void OnWheel(float notches, bool sideways) override;
    bool OnKey(WPARAM key, bool control, bool shift) override;
    bool OnCommand(int command, int value) override;
    bool IsEnabled(int command) const override;
    void OnResult() override;
    void OnSettings() override;
    std::wstring GetIssueText() const override;
    std::wstring GetPositionText() const override;
    bool IsBusy() const override;

private:
    void OpenSelected();
    void CopySelected(Side from);
    void DeleteSelected(Side side);

    std::wstring m_roots[SIDE_COUNT];
    CFolderView m_view;
    CFolderCompare m_compare;
    int m_revision = 0;
    bool m_skipBuildFiles = true;
};
