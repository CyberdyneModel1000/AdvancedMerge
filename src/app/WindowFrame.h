// 테마에 맞춘 창 틀. 제목 줄, 최소화와 최대화와 닫기 단추, 테두리를 Direct2D 로 직접 그린다.
//
// Windows 의 제목 줄은 없애지만 창의 성질은 그대로 둔다. 그래서 끌어서 붙이기, 두 번 눌러 최대화,
// 가장자리로 크기 바꾸기, Windows 11 의 배치 고르기가 모두 원래대로 된다.
// 설정에서 끄면 Windows 가 그리는 보통 제목 줄로 돌아간다.

#pragma once

#include "Settings.h"
#include "../view/Ui.h"

#include <windows.h>

#include <string>

class CWindowFrame
{
public:
    // isDialog 면 닫기 단추만 있고 크기를 바꿀 수 없다
    CWindowFrame(CCanvas& canvas, CUi& ui, const Settings& settings, bool isDialog);

    void Attach(HWND window);

    // 테마, 배율, 최대화 상태가 바뀌었을 때 부른다. 안쪽 자리가 달라졌으면 true
    bool Update();

    // 창 틀이 처리할 메시지면 true 이고 result 를 그대로 돌려주면 된다
    bool OnMessage(UINT message, WPARAM wp, LPARAM lp, LRESULT& result);
    void Draw(const std::wstring& title);

    // 제목 줄 안에서 창을 끄는 대신 누를 수 있게 비워 둘 자리(상태 표시)
    void SetClientArea(const D2D1_RECT_F& rect);

    // 제목 글자와 겹치지 않게 상태 표시가 놓일 수 있는 오른쪽 끝. 제목 줄을 직접 그리지 않으면 false
    bool GetFreeArea(D2D1_RECT_F& rect) const;

private:
    enum Button
    {
        BUTTON_NONE,
        BUTTON_MINIMIZE,
        BUTTON_MAXIMIZE,
        BUTTON_CLOSE
    };

    // 96 DPI 기준의 크기. edge 는 제목 줄 위의 테두리 두께이다.
    struct Metrics
    {
        float side = 0.0f;
        float edge = 0.0f;
        float title = 0.0f;
    };

    bool IsCustom() const;
    CaptionStyle GetStyle() const;
    Metrics GetMetrics() const;
    float Snap(float value) const;
    void SetSystemColors();
    LRESULT HitTest(POINT point) const;
    bool GetButtonRect(Button button, D2D1_RECT_F& rect) const;
    void SetHot(Button button);
    void Press(Button button);
    void Redraw();

    float GetTitleEnd() const;

    // 창 전체의 자리. 안쪽 왼쪽 위가 (0, 0) 이라 왼쪽과 위는 음수이다.
    D2D1_RECT_F GetWhole() const;
    void DrawFlat(const std::wstring& title);
    void DrawMac(const std::wstring& title, bool isAqua);
    void DrawClassic(const std::wstring& title);
    void DrawLuna(const std::wstring& title);
    void DrawAero(const std::wstring& title);
    void DrawRing(const D2D1_RECT_F& whole, float inset, UINT32 upper, UINT32 lower);
    void DrawIconMark(float x, float middle);
    void DrawGlyph(Button button, const D2D1_RECT_F& rect, UINT32 color);
    void DrawPixelGlyph(Button button, const D2D1_RECT_F& rect, UINT32 color, float size, float thick);

    HWND m_window = nullptr;
    CCanvas& m_canvas;
    CUi& m_ui;
    const Settings& m_settings;
    bool m_isDialog = false;
    bool m_isActive = true;
    bool m_isZoomed = false;
    bool m_wasCustom = false;

    // Windows 11 은 테두리를 스스로 그린다. 그보다 앞선 버전에서는 우리가 한 줄 긋는다.
    bool m_hasSystemEdge = false;
    D2D1_RECT_F m_clientArea = {};
    Button m_hot = BUTTON_NONE;
    Button m_pressed = BUTTON_NONE;
};
