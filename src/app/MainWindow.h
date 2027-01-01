// 프로그램의 창 틀. 메뉴 줄, 도구 모음, 문서 탭, 왼쪽 목록 창, 아래 창, 상태 줄을 그리고
// 마우스와 키보드를 지금 보이는 화면(CPage)에 넘겨준다.
//
//   메뉴 줄 (찾기 칸 포함)
//   도구 모음
//   왼쪽 목록 | 탭
//            | 경로 줄
//            | 화면
//            | 문서 아래 줄
//   아래 창 (차이 목록, 찾기 결과)
//   상태 줄

#pragma once

#include "DiskWatch.h"
#include "FilePage.h"
#include "FolderPage.h"
#include "GitPage.h"
#include "MergePage.h"
#include "StatusPanel.h"
#include "WindowFrame.h"
#include "../view/Logo.h"

#include <memory>
#include <set>

// 명령줄이나 다른 실행에서 넘어온 부탁
// 우리 프로그램이 보낸 경로임을 알리는 표시
const ULONG_PTR OPEN_MARK = 0x414D4F50;

struct OpenRequest
{
    std::wstring left;
    std::wstring right;

    // 병합할 때만 쓴다
    std::wstring base;
    std::wstring output;
    // 저장소 화면으로 열 폴더
    std::wstring git;
    std::wstring leftName;
    std::wstring rightName;
    int line = 0;

    // 부른 쪽이 기다리고 있으면 마지막 탭을 닫을 때 프로그램도 끝낸다
    bool endWithTab = false;
};

class CMainWindow : public IHost
{
public:
    CMainWindow();

    bool Create(int show);
    void Open(const OpenRequest& request);
    void Recover();
    int Run();
    void Rescue();

    static const wchar_t* GetClassName();

    HWND GetWindow() override;
    CCanvas& GetCanvas() override;
    CUi& GetUi() override;
    Settings& GetSettings() override;
    void Redraw() override;
    void RedrawLine() override;
    void StartRest() override;
    void SetMessage(const std::wstring& text) override;
    void OpenPair(const std::wstring& left, const std::wstring& right) override;
    void OpenMemoryPair(const std::wstring& name, const std::string& left, const std::string& right, const std::wstring& leftName, const std::wstring& rightName) override;
    void OpenMerge(const std::wstring& left, const std::wstring& base, const std::wstring& right, const std::wstring& output) override;
    int ShowMenu(HMENU menu) override;
    int ShowMenuBelow(HMENU menu, const D2D1_RECT_F& rect) override;
    void ShowError(const std::wstring& text) override;
    bool IsCovered() const override;

private:
    enum EditId
    {
        EDIT_LEFT,
        EDIT_RIGHT,
        EDIT_FIND,
        EDIT_REPLACE,
        EDIT_COUNT
    };

    enum MenuId
    {
        MENU_FILE,
        MENU_EDIT,
        MENU_COMPARE,
        MENU_VIEW,
        MENU_GIT,
        MENU_TOOL,
        MENU_WINDOW,
        MENU_COUNT
    };

    enum BottomTab
    {
        BOTTOM_DIFF,
        BOTTOM_FIND,

        // 기록을 켰을 때만 보인다
        BOTTOM_MERGE,
        BOTTOM_COUNT
    };

    enum SideTab
    {
        SIDE_TAB_FOLDER,
        SIDE_TAB_RECENT,
        SIDE_TAB_COUNT
    };

    // 마우스로 끌고 있는 것
    enum DragKind
    {
        DRAG_NONE,
        DRAG_PAGE,
        DRAG_SIDE_SPLIT,
        DRAG_BOTTOM_SPLIT,
        DRAG_GRID
    };

    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wp, LPARAM lp);
    static LRESULT CALLBACK EditProc(HWND window, UINT message, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR data);
    LRESULT OnMessage(UINT message, WPARAM wp, LPARAM lp);

    void OnCreate();
    void OnPaint();
    void PaintAll();
    void PaintLine();
    void OnClose();
    void OnMouseDown(float x, float y, int clicks, bool shift);
    void OnMouseMove(float x, float y, bool pressed);
    void OnMouseUp();
    void OnPanelClick(float x, float y);
    void OnWheel(float x, float y, float notches, bool sideways, bool control);
    void OnKeyDown(WPARAM key);
    bool OnMenuKey(WPARAM key);
    void OnDropFiles(HDROP drop);
    void OnEditReturn(EditId id);

    // 부품에서 온 명령. rect 는 누른 부품의 자리이다.
    void OnHit(const UiHit& hit);
    void OnCommand(int command, int value);
    bool IsEnabled(int command) const;
    bool IsChecked(int command) const;

    HMENU BuildMenu(MenuId menu) const;
    void AddMenuItem(HMENU menu, int command, const wchar_t* text) const;
    void ShowViewMenu(const D2D1_RECT_F& rect);
    void ShowRuleMenu(const D2D1_RECT_F& rect);
    void ShowThemeList(const D2D1_RECT_F& rect);
    void ShowZoomMenu(const D2D1_RECT_F& rect);
    void ShowBrowseMenu(int side, const D2D1_RECT_F& rect);
    void ShowTabList(const D2D1_RECT_F& rect);

    void Layout();
    void PlaceEdit(EditId id, const D2D1_RECT_F& rect, bool visible);
    void DrawMenuBar();
    void DrawToolBar();
    void DrawSide();
    void DrawFolderTree(const D2D1_RECT_F& rect);
    void DrawTabs();
    void DrawPathBar();
    void DrawDocumentStatus();
    void DrawBottom();
    void DrawStatus();
    void DrawEmpty();
    void DrawBusyWave();
    void DrawCardShadow(const D2D1_RECT_F& rect);
    void DrawCardEdge(const D2D1_RECT_F& rect);
    void DrawPanelTitle(const D2D1_RECT_F& rect, IconId icon, const std::wstring& text, int closeCommand);
    UINT32 DrawTabFace(const D2D1_RECT_F& rect, bool active, bool hot);
    void DrawPill();
    void DrawCoveredEdits();
    PanelContent GetPanelContent() const;
    void DrawPanelTab(float& x, float top, const std::wstring& text, int command, int value, bool active);

    void ApplyTheme();
    void Refresh();
    void UpdateWatch();
    void WaitFrame();
    void UpdateTitle();
    void UpdatePathBoxes();
    void FillDiffGrid();
    void FillFindGrid();
    void FillMergeGrid();
    void GoToMerge(int row);
    void SetZoom(int zoom);
    void ToggleRule(int command);

    CPage* GetPage() const;
    CFilePage* GetFilePage() const;

    // 왼쪽 목록에 보여 줄 폴더 비교. 지금 화면이 아니어도 가장 최근 것을 찾는다.
    CFolderPage* GetFolderPage() const;
    int AddPage(std::unique_ptr<CPage> page);
    void SelectPage(int index);
    bool ClosePage(int index);
    void BuryPage(int index);
    int FindPage(const CPage* page) const;
    void OpenPath(Side side, const std::wstring& path);
    void OpenGit(const std::wstring& folder);
    void ShowGit(const std::wstring& root);
    void OpenClipboard();
    void OpenNextFile(int direction);
    void StartFind(bool replace);
    int ShowMenuBar(int index);
    void ResetEdits();
    void UpdateFrame();
    float GetSearchLeft() const;
    void UpdateFind();
    std::wstring GetEditText(EditId id) const;

    HWND m_window = nullptr;
    HWND m_edits[EDIT_COUNT] = {};
    D2D1_RECT_F m_editRects[EDIT_COUNT] = {};
    bool m_editShown[EDIT_COUNT] = {};
    HFONT m_editFont = nullptr;
    HBRUSH m_editBrush = nullptr;
    HACCEL m_accelerators = nullptr;

    Settings m_settings;
    CCanvas m_canvas;
    CUi m_ui;
    CWindowFrame m_frame;
    CStatusPanel m_panel;
    bool m_pillPending = false;

    // 패널이 없으면 보여야 할 입력 칸인지
    bool m_editWanted[EDIT_COUNT] = {};

    std::vector<std::unique_ptr<CPage>> m_pages;

    // 닫았지만 아직 지우지 않은 화면
    std::vector<std::unique_ptr<CPage>> m_closedPages;
    int m_active = -1;
    int m_nextId = 1;
    int m_lastFolderId = 0;

    D2D1_RECT_F m_menuRect = {};

    // 메뉴 글자가 시작하는 자리와 마지막 글자가 끝나는 자리
    float m_menuLeft[MENU_COUNT] = {};
    float m_menuEnd = 420.0f;

    // 펼쳐져 있는 메뉴. 없으면 -1
    int m_openMenu = -1;
    D2D1_RECT_F m_toolRect = {};
    D2D1_RECT_F m_sideRect = {};
    D2D1_RECT_F m_tabRect = {};
    D2D1_RECT_F m_pathRect = {};
    // 경로 칸, 화면, 상태 표시를 담은 카드
    D2D1_RECT_F m_cardRect = {};
    D2D1_RECT_F m_pageRect = {};
    D2D1_RECT_F m_docRect = {};
    D2D1_RECT_F m_bottomRect = {};
    D2D1_RECT_F m_statusRect = {};
    DragKind m_drag = DRAG_NONE;

    // 탭이 많아 넘칠 때 왼쪽으로 민 거리
    float m_tabScroll = 0.0f;

    int m_sideTab = SIDE_TAB_FOLDER;
    CGrid m_recentGrid;
    std::set<std::wstring> m_closedFolders;
    float m_treeScroll = 0.0f;
    CSmoothScroll m_treeMotion;
    float m_treeHeight = 0.0f;

    int m_bottomTab = BOTTOM_DIFF;
    CGrid m_diffGrid;
    CGrid m_findGrid;
    CGrid m_mergeGrid;
    std::vector<MergeItem> m_mergeItems;
    int m_gridPage = -1;
    int m_gridRevision = -1;
    FindOptions m_findOptions;

    std::wstring m_message;
    bool m_showTip = false;
    bool m_tracking = false;
    float m_mouseX = 0.0f;
    float m_mouseY = 0.0f;
    int m_exitCode = 0;
    int m_paintFailures = 0;

    // 다음에 그릴 때 창 전체를 그릴지, 커서가 있는 줄만 그릴지
    bool m_fullPending = false;
    bool m_linePending = false;

    // 창 전체를 마지막으로 그린 그래픽 장치. 장치가 바뀌었으면 줄만 그려서는 안 된다.
    int m_paintedDevice = 0;

    // 움직임이 끝나지 않아 이어서 그려야 하는지와, 마지막으로 그린 시각
    bool m_moving = false;
    double m_frameTime = 0.0;

    CLogoScene m_logo;
    CDiskWatch m_watch;
    std::wstring m_watched[SIDE_COUNT];
    std::wstring m_title;
    bool m_endWithTab = false;

    // 다른 실행에서 넘겨받아 아직 열지 않은 것
    std::vector<OpenRequest> m_requests;
};
