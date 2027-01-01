// 폴더 비교 화면. 좌우 트리를 한 줄씩 나란히 그리고, 고르기와 접기를 처리한다.
// 비교 자체는 core/FolderCompare 가 한다.

#pragma once

#include "Canvas.h"
#include "Ui.h"
#include "../app/Settings.h"
#include "../core/FolderCompare.h"

#include <set>
#include <string>
#include <vector>

enum FolderFilter
{
    FOLDER_SHOW_ALL,
    FOLDER_SHOW_DIFFERENT,
    FOLDER_SHOW_ONE_SIDE
};

class CFolderView
{
public:
    CFolderView(CCanvas& canvas, CUi& ui, const Settings& settings);

    void SetRect(const D2D1_RECT_F& rect);
    void SetEntries(const std::vector<FolderEntry>& entries);
    void SetFilter(FolderFilter filter);
    FolderFilter GetFilter() const;

    // 이름으로 거른다. 예: *.cpp;*.h;-*Test*  앞에 - 를 붙이면 뺀다. 별표가 없으면 이름에 들어 있는지 본다.
    void SetNameFilter(const std::wstring& text);
    void Draw();

    // 새 폴더를 열 때 고른 줄과 접은 폴더를 잊는다
    void Reset();

    void ScrollBy(float rows);
    void ScrollPage(int direction);
    void MoveSelection(int amount);

    // 방향으로 가장 가까운 다른 파일을 고른다. 없으면 false
    bool SelectDifferent(int direction);

    // 눌린 줄을 고른다. 폴더의 접기 표시를 눌렀으면 접거나 편다. 바뀐 것이 있으면 true
    bool OnMouseDown(float x, float y);
    bool OnMouseMove(float x, float y, bool pressed);
    void OnMouseUp();

    // 줄 위에 있는지. 두 번 눌러 열 때 빈 곳을 누른 경우를 가려낸다.
    bool IsOnRow(float x, float y) const;

    // 고른 폴더를 펴거나 접는다. FlipSelected 는 지금 상태의 반대로 바꾼다.
    void ToggleSelected(bool open);
    void FlipSelected();
    const FolderEntry* GetSelected() const;

    // 화면 아래쪽에 보여 줄 요약
    std::wstring GetSummary() const;

private:
    void BuildItems();
    bool IsNameShown(const std::wstring& name) const;
    void LimitScroll();
    float GetMaxScroll() const;
    int FindItemAt(float x, float y) const;
    void ShowSelected();
    void DrawEntry(const FolderEntry& entry, float top, bool selected);
    UINT32 GetStateColor(FolderState state, bool line) const;

    CCanvas& m_canvas;
    CUi& m_ui;
    const Settings& m_settings;
    D2D1_RECT_F m_rect = {};

    std::vector<FolderEntry> m_entries;

    // 화면에 보이는 줄. m_entries 의 위치이다.
    std::vector<int> m_items;

    // 접은 폴더의 경로. 다시 비교해 목록이 새로 만들어져도 접힌 상태가 유지된다.
    std::set<std::wstring> m_closed;

    std::wstring m_selected;
    FolderFilter m_filter = FOLDER_SHOW_ALL;
    std::vector<std::wstring> m_include;
    std::vector<std::wstring> m_exclude;
    float m_scroll = 0.0f;

    // 지금 화면에 보이는 스크롤 위치
    float m_shownScroll = 0.0f;
    CSmoothScroll m_motion;
    bool m_dragBar = false;
};
