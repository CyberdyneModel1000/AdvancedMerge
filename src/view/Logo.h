// 열린 탭이 없을 때 첫 화면에 나오는 움직이는 로고.
//
// 양쪽에서 흘러온 코드 줄이 가운데로 휘감기며 합쳐지고, 터지듯 흩어지면서 AdvancedMerge 글자가 된다.
// 조각의 자리는 저장해 두지 않고 시간만으로 계산한다. 그래서 중간에 멈췄다가 이어도 어긋나지 않는다.

#pragma once

#include "Canvas.h"
#include "../app/Settings.h"

#include <vector>

class CLogoScene
{
public:
    CLogoScene(CCanvas& canvas, const Settings& settings);

    // center 는 글자의 가운데. active 가 false 면 그 순간의 모습에서 멈춘다.
    void Draw(const D2D1_RECT_F& area, float centerY, bool active);

    // 처음부터 다시 보여 준다
    void Restart();

private:
    // 날아다니는 코드 조각 하나. 크기와 자리는 글자 높이나 화면 폭에 대한 비율로 적어 둔다.
    struct Piece
    {
        // 어느 쪽 파일에서 왔는지. -1 은 왼쪽, 1 은 오른쪽
        float side = 0.0f;
        float startX = 0.0f;
        float startY = 0.0f;
        float length = 0.0f;
        float phase = 0.0f;

        // 글자 안에서 자리 잡을 곳
        float targetX = 0.0f;
        float targetY = 0.0f;
        const wchar_t* word = nullptr;
    };

    void Build(float size);
    void DrawPieces(const D2D1_RECT_F& area, float centerX, float centerY, float time);
    void DrawLetters(float centerX, float centerY, float time);
    D2D1_POINT_2F GetPlace(const Piece& piece, const D2D1_RECT_F& area, float centerX, float centerY, float time) const;

    CCanvas& m_canvas;
    const Settings& m_settings;
    std::vector<Piece> m_pieces;
    ComRef<ID2D1PathGeometry> m_shape;
    float m_size = 0.0f;
    float m_width = 0.0f;
    float m_height = 0.0f;

    // 지금까지 보여 준 시간(초)
    float m_time = 0.0f;
    double m_last = 0.0;
};
