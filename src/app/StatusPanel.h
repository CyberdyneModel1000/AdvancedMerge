// 제목 줄의 상태 표시(CPU, 메모리)와, 그것을 누르면 위에서 내려오는 상태 패널.
//
// 패널에는 PC 상태, 폴더 열기, 최근에 본 것, 빠른 설정이 있다.
// 무엇을 보여 줄지는 MainWindow 가 PanelContent 에 담아 주고, 누른 것은 보통 단추처럼 명령으로 돌아간다.

#pragma once

#include "Settings.h"
#include "../core/SystemMonitor.h"
#include "../view/Ui.h"

#include <string>
#include <vector>

// 탐색기로 열 수 있는 곳
struct PanelPlace
{
    std::wstring name;
    std::wstring path;
    IconId icon = ICON_FOLDER;
};

// 눌러서 켜고 끄는 설정
struct PanelSwitch
{
    std::wstring name;
    IconId icon = ICON_NONE;
    int command = 0;
    bool isOn = false;
};

struct PanelContent
{
    std::vector<PanelPlace> places;
    std::vector<PanelSwitch> switches;

    // 저장소 이름. 누르면 CMD_PANEL_GIT 과 순서가 온다.
    std::vector<std::wstring> gits;

    // 남은 용량을 보여 줄 드라이브 (L"C:\\")
    std::wstring drive;
};

class CStatusPanel
{
public:
    CStatusPanel(CCanvas& canvas, CUi& ui, const Settings& settings);

    // 1초마다 부른다
    void Update();

    // 제목 줄의 작은 표시. right 는 오른쪽 끝이고, 자리가 모자라면 그리지 않는다. 차지한 자리를 돌려준다.
    D2D1_RECT_F DrawPill(float left, float right, float top, float bottom);
    void RedrawPill();

    void Toggle();
    void Close();

    // 열렸거나 닫히는 중이라 화면을 덮고 있는지
    bool IsShown() const;
    bool IsOpen() const;
    bool Contains(float x, float y) const;
    void Draw(const D2D1_SIZE_F& size, const PanelContent& content);

private:
    void DrawTitle(IconId icon, const wchar_t* text, float x, float y, float right);
    void DrawGraph(const D2D1_RECT_F& rect, const std::vector<float>& history, UINT32 color);
    void DrawSystem(float x, float y, float right, const std::wstring& drive);
    void DrawPlaces(float x, float y, float right, const PanelContent& content);
    void DrawRecent(float x, float y, float right, const PanelContent& content);
    void DrawSwitches(float x, float y, float right, const PanelContent& content);
    void DrawRow(const D2D1_RECT_F& rect, IconId icon, const std::wstring& name, const std::wstring& note, int command, int value);
    UINT32 GetLevelColor(float value, UINT32 normal) const;

    CCanvas& m_canvas;
    CUi& m_ui;
    const Settings& m_settings;
    CSystemMonitor m_monitor;
    bool m_isOpen = false;
    CAnim m_slide;
    D2D1_RECT_F m_rect = {};
    D2D1_RECT_F m_pill = {};
};
