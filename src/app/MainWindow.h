// 프로그램의 주 창. 도구 모음과 경로 칸, 상태 줄을 그리고 명령을 처리한다.
// 비교 화면의 본체는 CCompareView 가 맡는다.

#pragma once

#include "Settings.h"
#include "../core/Document.h"
#include "../view/Canvas.h"
#include "../view/CompareView.h"
#include "../view/FolderView.h"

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
    // 지금 창에 보이는 화면
    enum ScreenMode
    {
        SCREEN_FILE,
        SCREEN_FOLDER
    };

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
    void LayoutFileButtons(std::vector<ToolButton>& left, std::vector<ToolButton>& right, float& leftWidth, float& rightWidth);
    void LayoutFolderButtons(std::vector<ToolButton>& left, std::vector<ToolButton>& right, float& leftWidth, float& rightWidth);
    void AddButton(std::vector<ToolButton>& buttons, int command, const wchar_t* text, bool checked, bool enabled, float& x);
    void AddCommonButtons(std::vector<ToolButton>& buttons, float& x);
    void DrawButtons();
    void DrawStatus();
    void ApplyTheme();
    void Refresh();
    void UpdateTitle();
    void UpdatePathBoxes();

    // 파일이든 폴더든 그 쪽에 연다
    bool OpenSide(Side side, const std::wstring& path);
    bool OpenFile(Side side, const std::wstring& path);
    void OpenFolder(Side side, const std::wstring& path);
    void StartFolderCompare();
    void ShowFolderScreen();

    // 폴더 목록에서 고른 항목을 연다. 폴더면 접거나 펴고 파일이면 비교 화면으로 간다.
    void OpenSelectedEntry();
    void OpenNextFile(int direction);

    void ShowBrowseMenu(Side side);
    void BrowseFile(Side side);
    void BrowseFolder(Side side);
    void SetZoom(int zoom);
    std::wstring GetFileStatus() const;
    std::wstring GetFileDetail() const;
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

    ScreenMode m_screen = SCREEN_FILE;
    std::wstring m_folders[SIDE_COUNT];
    CFolderView m_folderView;

    // 뒤쪽 스레드가 이 창에 메시지를 보내므로 창보다 먼저 멈춰야 한다. OnMessage 의 WM_DESTROY 참고.
    CFolderCompare m_folderCompare;

    // 도구 모음은 창이 좁으면 두 줄이 된다
    float m_toolHeight = 46.0f;

    std::vector<ToolButton> m_buttons;
    D2D1_RECT_F m_editRects[SIDE_COUNT] = {};
    int m_hoverCommand = 0;
    bool m_tracking = false;
    bool m_checkingDisk = false;
    int m_compareTime = 0;
};
