// 열린 탭이 없을 때 첫 화면에 나오는 움직이는 로고.
//
// 편집기 창 두 개가 다가와 겹치고, 다른 줄이 끼어들며 창 하나로 합쳐진 뒤, 그 줄들이 모여 AdvancedMerge 글자가 된다.
// 모든 자리는 저장해 두지 않고 지난 시간만으로 계산한다. 그래서 중간에 멈췄다가 이어도 어긋나지 않는다.
// 글자가 다 만들어지고 나면 그리기를 멈추고 쉬었다가, 한참 뒤에 처음부터 다시 보여 준다.

#pragma once

#include "Canvas.h"
#include "../app/Settings.h"

#include <string>
#include <vector>

class CLogoScene
{
public:
    CLogoScene(CCanvas& canvas, const Settings& settings);

    // active 가 false 면 그 순간의 모습에서 멈춘다
    void Draw(const D2D1_RECT_F& area, bool active);

    // 쉬는 시간이 끝났으면 처음으로 되돌리고 true. 1초마다 부른다.
    bool Wake();

private:
    // 코드의 단어 하나. 글자 대신 막대로 그린다. 자리는 글자 칸 수이다.
    struct Bar
    {
        float from = 0.0f;
        float to = 0.0f;
        int kind = 0;
    };

    struct Row
    {
        // '=' 양쪽이 같음, 'L' 왼쪽에만, 'R' 오른쪽에만, '*' 서로 다르게 고침
        wchar_t tag = L'=';

        // 그 파일에서 몇 번째 줄인지. 없으면 -1
        int leftLine = -1;
        int rightLine = -1;
        std::vector<Bar> left;
        std::vector<Bar> right;
        std::vector<Bar> merged;
    };

    // 한 장면을 그리는 동안 함께 쓰는 값. 길이는 장면의 좌표이고 화면에 그릴 때 scale 을 곱한다.
    struct Frame
    {
        float time = 0.0f;
        float width = 0.0f;
        float height = 0.0f;
        float top = 0.0f;
        float joined = 0.0f;
        float meeting = 0.0f;
        float leave = 0.0f;
        float calm = 1.0f;
    };

    void BuildRows();
    void BuildTitle(float width);

    D2D1_RECT_F ToScreen(float x, float y, float width, float height) const;
    float GetOpening(int row, float time) const;
    float GetRowY(const Frame& frame, int row, int line) const;
    void DrawWindow(float x, float y, float width, float height, const std::wstring& name, float alpha);
    void DrawBars(const std::vector<Bar>& bars, float x, float y, float alpha, float grow);
    void DrawBand(float x, float y, float width, UINT32 color, float alpha);
    void DrawNumber(float x, float y, int number, float alpha);
    void DrawSide(const Frame& frame, bool isRight);
    void DrawInserted(const Frame& frame);
    void DrawSweep(const Frame& frame);
    void DrawGather(const Frame& frame, float ratio, float alpha);
    void DrawTitle(float show, float grow, float time);
    void FillTitle(float alpha);
    UINT32 GetCodeColor(int kind) const;
    UINT32 GetAcross(float position) const;

    CCanvas& m_canvas;
    const Settings& m_settings;
    std::vector<Row> m_rows;
    int m_leftCount = 0;

    // 장면의 좌표를 화면으로 옮기는 값
    float m_scale = 1.0f;
    float m_centerX = 0.0f;
    float m_centerY = 0.0f;

    ComRef<ID2D1PathGeometry> m_shape;
    float m_wanted = 0.0f;
    float m_size = 0.0f;
    float m_width = 0.0f;
    float m_height = 0.0f;

    // 지금까지 보여 준 시간(초)
    float m_time = 0.0f;
    double m_last = 0.0;
    double m_restStart = 0.0;
};
