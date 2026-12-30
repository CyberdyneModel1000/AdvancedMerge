// 프로그램의 주 창. 도구 모음과 경로 칸, 상태 줄을 그리고 명령을 처리한다.
// 비교 화면의 본체는 CCompareView 가 맡는다.

#pragma once

#include "Settings.h"
#include "../core/Document.h"
#include "../view/Canvas.h"
#include "../view/CompareView.h"

#include <windows.h>

#include <string>
#include <vector>

class CMainWindow
{
public:
    CMainWindow();

    bool Create(int show);

    // 경로가 비어 있는 쪽은 건너뛴다
    void OpenFiles(const std::wstring& left, const std::wstring& right);

    int Run();

private:
    struct ToolButton
    {
        int command = 0;
        std::wstring text;
        D2D1_RECT_F rect = {};
        bool checked = false;
        bool enabled = true;
    };

    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wp, LPARAM lp);
    static LRESULT CALLBACK EditProc(HWND window, UINT message, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR data);

    LRESULT OnMessage(UINT message, WPARAM wp, LPARAM lp);
    void OnCreate();
    void OnPaint();
    void OnCommand(int command);
    void OnKeyDown(WPARAM key);
    void OnMouseDown(float x, float y);
    void OnContextMenu(float x, float y);
    void OnDropFiles(HDROP drop);

    void Layout();
    void AddButton(std::vector<ToolButton>& buttons, int command, const wchar_t* text, bool checked, bool enabled, float& x);
    void DrawButtons();
    void DrawStatus();
    void ApplyTheme();
    void Refresh();
    void UpdateTitle();

    bool OpenSide(Side side, const std::wstring& path);
    void BrowseFile(Side side);
    void Reload();
    bool SaveAll();
    bool ConfirmDiscard();
    void CheckDiskChange();
    void ShowThemeMenu();
    void ShowRuleMenu();
    void ShowError(const std::wstring& text);
    const ToolButton* FindButton(int command) const;

    HWND m_window = nullptr;
    HWND m_edits[SIDE_COUNT] = { nullptr, nullptr };
    HFONT m_editFont = nullptr;
    HBRUSH m_editBrush = nullptr;
    HACCEL m_accelerators = nullptr;

    Settings m_settings;
    CDocument m_document;
    CCanvas m_canvas;
    CCompareView m_view;

    std::vector<ToolButton> m_buttons;
    D2D1_RECT_F m_editRects[SIDE_COUNT] = {};
    int m_hoverCommand = 0;
    bool m_tracking = false;
    bool m_checkingDisk = false;
    int m_compareTime = 0;
};
