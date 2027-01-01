// Direct2D 와 DirectWrite 를 감싸 그리기를 단순하게 만든 클래스.
// 좌표 단위는 96 DPI 기준의 논리 픽셀이다. 화면 배율은 여기서 알아서 처리한다.

#pragma once

#include <windows.h>

#include <d2d1.h>
#include <dwrite.h>

#include <string>
#include <unordered_map>
#include <vector>

// COM 객체를 들고 있다가 사라질 때 Release 를 불러 주는 간단한 포인터
template <class T>
class ComRef
{
public:
    ComRef()
    {
    }

    ComRef(const ComRef& other) : m_ptr(other.m_ptr)
    {
        if (m_ptr != nullptr)
        {
            m_ptr->AddRef();
        }
    }

    ~ComRef()
    {
        Reset();
    }

    ComRef& operator=(const ComRef& other)
    {
        if (other.m_ptr != nullptr)
        {
            other.m_ptr->AddRef();
        }
        Reset();
        m_ptr = other.m_ptr;
        return *this;
    }

    void Reset()
    {
        if (m_ptr != nullptr)
        {
            m_ptr->Release();
            m_ptr = nullptr;
        }
    }

    T* Get() const
    {
        return m_ptr;
    }

    // 객체를 만들어 주는 함수에 넘길 주소. 들고 있던 것은 먼저 놓는다.
    T** Put()
    {
        Reset();
        return &m_ptr;
    }

    T* operator->() const
    {
        return m_ptr;
    }

private:
    T* m_ptr = nullptr;
};

enum TextAlign
{
    TEXT_LEFT,
    TEXT_CENTER,
    TEXT_RIGHT
};

enum FontKind
{
    FONT_UI,
    FONT_CODE,

    // 창 제목 줄의 글자. 테마마다 다르다.
    FONT_TITLE
};

class CCanvas
{
public:
    bool Create(HWND window);
    void Resize();

    // 코드 글꼴을 바꾼다. 이름이 비었거나 설치되어 있지 않으면 자동으로 고른다.
    void SetCodeFont(const std::wstring& name);

    // 제목 줄의 글꼴. 이름이 비었거나 없으면 메뉴와 같은 글꼴을 쓴다.
    void SetTitleFont(const std::wstring& name, bool isBold);

    // 창 둘레에서 창 틀이 차지하는 폭. 그 안쪽의 왼쪽 위가 (0, 0) 이 되므로 나머지 코드는 창 틀을 몰라도 된다.
    void SetFrame(float left, float top, float right, float bottom);
    const D2D1_RECT_F& GetFrame() const;

    // 창 안의 픽셀 자리와 그리는 좌표를 서로 바꾼다
    D2D1_POINT_2F FromPixel(int x, int y) const;
    POINT ToPixel(float x, float y) const;
    RECT ToPixels(const D2D1_RECT_F& rect) const;

    // 그리기를 시작한다. 그래픽 장치를 쓸 수 없으면 false 를 돌려준다.
    bool Begin();

    // 그리기를 끝낸다. false 면 그래픽 장치가 바뀐 것이므로 저장해 둔 글자 배치를 버리고 다시 그려야 한다.
    bool End();

    void FillRect(const D2D1_RECT_F& rect, UINT32 color);
    void FillRound(const D2D1_RECT_F& rect, float corner, UINT32 color);
    void FrameRound(const D2D1_RECT_F& rect, float corner, UINT32 color, float width);

    // alpha 는 0(안 보임)에서 1(불투명) 사이
    void FillAlpha(const D2D1_RECT_F& rect, float corner, UINT32 color, float alpha);
    void FrameAlpha(const D2D1_RECT_F& rect, float corner, UINT32 color, float width, float alpha);
    void FillCircle(float x, float y, float radius, UINT32 color, float alpha);
    void FrameCircle(float x, float y, float radius, UINT32 color, float width, float alpha);

    // 끝이 둥근 선과, 흐리게 그리는 글자
    void DrawStroke(float x0, float y0, float x1, float y1, UINT32 color, float width, float alpha);
    void DrawFaded(const std::wstring& text, float x, float y, FontKind font, float size, UINT32 color, float alpha);

    // 글자의 윤곽을 도형으로 만든다. 왼쪽 아래(기준선)가 원점이다. 그릴 자리는 PushMove 로 정한다.
    ComRef<ID2D1PathGeometry> CreateTextShape(const std::wstring& text, float size, float& width, float& height);

    // 아이콘의 그리기 명령(Icons.h)을 도형으로 만든다
    ComRef<ID2D1PathGeometry> CreateIconPath(const char* text);

    // 아이콘 도형을 (x, y) 에 칠하거나 긋는다
    void FillIcon(ID2D1Geometry* path, float x, float y, UINT32 color, float alpha);
    void ShadeIcon(ID2D1Geometry* path, float x, float y, UINT32 left, UINT32 right);
    void StrokeIcon(ID2D1Geometry* path, float x, float y, UINT32 color, float width);

    // 도형을 칠하거나 두른다. from 에서 to 까지 가로로 가면서 색이 바뀐다.
    void FillShape(ID2D1Geometry* shape, float from, float to, UINT32 left, UINT32 right, float alpha);
    void FrameShape(ID2D1Geometry* shape, float from, float to, UINT32 left, UINT32 right, float line, float alpha);

    // 위에서 아래로 색이 바뀌게 칠한다
    void FillShade(const D2D1_RECT_F& rect, float corner, UINT32 top, UINT32 bottom, float alpha = 1.0f);
    void DrawLine(float x0, float y0, float x1, float y1, UINT32 color, float width);

    // 왼쪽 구간(leftTop~leftBottom)과 오른쪽 구간을 부드러운 곡선으로 잇는 띠를 그린다
    void DrawRibbon(float x0, float x1, float leftTop, float leftBottom, float rightTop, float rightBottom, UINT32 fill, UINT32 edge);

    // 화살표. direction 이 1 이면 오른쪽, -1 이면 왼쪽을 가리킨다.
    void DrawArrow(float x, float y, int direction, UINT32 color);

    // 속이 찬 세모 화살표
    void DrawPlay(float x, float y, int direction, UINT32 color);

    // 빗금으로 채운다. 화면 좌표에 맞춰 칠하므로 이어 붙인 칸 사이에서 빗금이 끊기지 않는다.
    void FillHatch(const D2D1_RECT_F& rect, UINT32 color);

    void DrawText(const std::wstring& text, const D2D1_RECT_F& rect, FontKind font, float size, TextAlign align, UINT32 color);
    void DrawLayout(IDWriteTextLayout* layout, float x, float y, UINT32 color);
    float MeasureText(const std::wstring& text, FontKind font, float size);

    // 한 줄짜리 글자 배치를 만든다. 코드 한 줄을 여러 색으로 그릴 때 쓴다.
    ComRef<IDWriteTextLayout> CreateLayout(const std::wstring& text, FontKind font, float size, float lineHeight);

    // 배치 안에서 글자마다 시작하는 가로 위치. 끝 위치까지 있어 length 보다 하나 많다.
    static std::vector<float> GetCharPositions(IDWriteTextLayout* layout, size_t length);

    // 픽셀을 직접 채워 그림을 만든다. 사각형 수천 개를 매번 그리는 대신 한 번 만들어 두고 쓴다.
    // 픽셀은 파랑, 초록, 빨강, 투명도 순서이고 색에 투명도를 미리 곱해 둔 값이다.
    ComRef<ID2D1Bitmap> CreatePicture(const std::vector<UINT32>& pixels, int width, int height);
    void DrawPicture(ID2D1Bitmap* picture, float x, float y);

    void PushClip(const D2D1_RECT_F& rect);
    void PopClip();

    // 모서리가 둥근 자리 안에만 그린다. 네모난 PushClip 보다 느리므로 물결처럼 잠깐 보이는 것에만 쓴다.
    void PushRoundClip(const D2D1_RECT_F& rect, float corner);
    void PopRoundClip();

    // 모양 안에만 그리거나, 그리는 것 전체를 옅게 한다. 짝을 맞춰 PopLayer 를 부른다.
    void PushShapeClip(ID2D1Geometry* shape);
    void PushFade(float alpha);
    void PopLayer();

    // 네 모서리의 바깥을 color 로 덮어 안쪽이 둥글게 보이게 한다. 이미 그린 내용을 카드처럼 다듬을 때 쓴다.
    void CoverCorners(const D2D1_RECT_F& rect, float corner, UINT32 color);

    // PopMove 를 부를 때까지 그리는 것을 옮기고 키운다. (x, y) 는 키울 때 움직이지 않는 점이다. 겹쳐 쓸 수 없다.
    void PushMove(float moveX, float moveY, float scaleX, float scaleY, float x, float y);
    void PopMove();

    // 움직임이 아직 끝나지 않았다고 알린다. 창이 이번 그림을 마친 뒤 곧바로 다음 그림을 그린다.
    void RequestFrame();
    bool NeedsFrame() const;

    // 그리는 중이 아닐 때 불러도 된다. 장치가 없으면 새로 만들고, 만들 수 없으면 nullptr 을 돌려준다.
    ID2D1SolidColorBrush* GetBrush(UINT32 color);

    // 그래픽 장치를 새로 만들 때마다 달라지는 번호. 붓을 넣어 둔 글자 배치는 이 번호가 바뀌면 버려야 한다.
    int GetDeviceNumber() const;
    float GetScale() const;
    D2D1_SIZE_F GetSize() const;

private:
    // 한 번 만든 글자 배치와 그 폭
    struct CachedText
    {
        ComRef<IDWriteTextLayout> layout;
        float width = 0.0f;
    };

    ID2D1LinearGradientBrush* GetShade(UINT32 from, UINT32 to);
    bool PrepareTarget();
    void DropTarget();
    void ChooseFonts();
    IDWriteTextFormat* GetFormat(FontKind font, float size, float lineHeight);
    const CachedText& GetText(const std::wstring& text, FontKind font, float size, float lineHeight);
    bool HasFont(IDWriteFontCollection* fonts, const wchar_t* name) const;

    HWND m_window = nullptr;
    float m_scale = 1.0f;
    D2D1_RECT_F m_frame = {};
    std::wstring m_titleFont;
    bool m_titleBold = false;
    ComRef<ID2D1Factory> m_factory;
    ComRef<IDWriteFactory> m_write;
    ComRef<ID2D1HwndRenderTarget> m_target;
    std::unordered_map<UINT32, ComRef<ID2D1SolidColorBrush>> m_brushes;
    std::unordered_map<UINT32, ComRef<ID2D1BitmapBrush>> m_hatches;

    // 위아래 두 색을 이어 붙인 값으로 찾는다
    std::unordered_map<UINT64, ComRef<ID2D1LinearGradientBrush>> m_shades;
    ComRef<ID2D1StrokeStyle> m_roundStroke;
    ComRef<ID2D1StrokeStyle> m_iconStroke;
    bool m_needsFrame = false;

    // 이번 화면을 그리는 동안 붓을 만들지 못했다
    bool m_broken = false;
    int m_deviceNumber = 0;

    // 메뉴나 줄 번호처럼 거의 바뀌지 않는 글자를 매번 새로 배치하면 글자를 칠 때 버벅인다.
    // 만든 것을 두었다가 다시 쓰고, 너무 많아지면 한꺼번에 버린다.
    std::unordered_map<std::wstring, ComRef<IDWriteTextFormat>> m_formats;
    std::unordered_map<std::wstring, CachedText> m_texts;
    std::wstring m_uiFont;
    std::wstring m_codeFont;
};
