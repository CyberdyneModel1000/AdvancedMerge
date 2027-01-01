// 단추, 아이콘, 목록 같은 화면 부품을 테마에 맞춰 그린다.
//
// 부품을 그리는 함수가 그 자리와 명령을 함께 기록해 두고, 마우스가 눌리면 기록에서 찾는다.
// 그래서 부품마다 따로 배치와 누름 판정을 만들 필요가 없다. 그린 자리가 곧 누르는 자리이다.

#pragma once

#include "Canvas.h"
#include "Icons.h"
#include "Motion.h"
#include "../app/Settings.h"

#include <map>
#include <string>
#include <vector>

struct UiHit
{
    D2D1_RECT_F rect = {};
    int command = 0;
    int value = 0;
    bool enabled = true;
    std::wstring tip;
};

class CUi
{
public:
    CUi(CCanvas& canvas, const Settings& settings);

    // 한 화면을 그리기 시작할 때 부른다
    void Begin();

    void SetMouse(float x, float y);
    void ClearMouse();
    bool IsHot(const D2D1_RECT_F& rect) const;

    // 화면의 일부만 다시 그리는 동안 누를 수 있는 자리가 두 번 등록되지 않게 한다
    void KeepHits();
    void DropNewHits();

    // 그 자리에 있는 부품. 겹쳐 있으면 나중에 그린 것이 위이다. 없으면 nullptr
    const UiHit* Find(float x, float y) const;
    const UiHit* GetHot() const;

    // 누른 자리에서 물결이 퍼지게 한다. 단추를 그리는 함수들이 이 자리를 보고 함께 그린다.
    void Press(const UiHit& hit, float x, float y);

    // 마우스를 올린 정도(0~1). 올리거나 뗄 때 서서히 바뀐다.
    float GetHover(const D2D1_RECT_F& rect);

    // 막대나 단추의 바탕. 테마가 색 변화를 정하지 않았으면 단색으로 칠한다.
    void FillBar(const D2D1_RECT_F& rect, const Shade& shade, UINT32 color);
    void Gloss(const D2D1_RECT_F& rect, float corner, const Shade& shade, UINT32 edge);
    void HoverFace(const D2D1_RECT_F& rect, float corner);

    // 튀어나오거나 들어간 것처럼 두 겹의 선을 두른다 (Windows 95)
    void DrawBevel(const D2D1_RECT_F& rect, bool raised);

    // 글을 넣거나 고르는 칸의 바탕과 테두리
    void Field(const D2D1_RECT_F& rect, float corner, UINT32 back, UINT32 edge);

    // 도구 모음을 그리는 동안 켜 둔다. 도구 모음만 어두운 테마에서 글자색이 달라진다.
    void SetToolBar(bool isToolBar);
    void AddHit(const D2D1_RECT_F& rect, int command, int value, bool enabled, const std::wstring& tip);

    void Icon(IconId icon, float x, float y, UINT32 color, float width = 1.2f);

    // 테마에 맞는 색과 생김새로 그린다. 누를 수 없는 것은 흐리게 나온다.
    void ColorIcon(IconId icon, float x, float y, bool enabled = true);

    // 속을 채운 작은 도형 (ICON_TRIANGLE)
    void SolidIcon(IconId icon, float x, float y, UINT32 color);

    // 목록에서 고르거나 마우스를 올린 줄의 바탕을 그리고, 그 위에 쓸 글자색을 돌려준다
    UINT32 RowFace(const D2D1_RECT_F& rect, bool selected, bool hot);

    // 아이콘만 있는 네모 단추
    void IconButton(const D2D1_RECT_F& rect, IconId icon, int command, int value, const std::wstring& tip, bool enabled = true, bool checked = false);

    // 도구 모음의 단추를 x 자리에 그리고 x 를 다음 자리로 옮긴다. 아이콘이나 글자 중 하나는 비워도 된다.
    void ToolButton(float& x, float y, IconId icon, const std::wstring& text, int command, const std::wstring& tip, bool enabled = true, bool checked = false);
    void ToolSeparator(float& x, float y);

    // 도구 모음의 처음과 끝에서 부른다. 구분선 사이의 단추들을 한 묶음으로 보고, 테마에 따라 묶음마다 바탕을 깐다.
    void ToolStart(float x, float y);
    void ToolEnd(float x, float y);

    // 누르면 메뉴가 펼쳐지는 칸
    void Combo(const D2D1_RECT_F& rect, const std::wstring& text, int command, int value, const std::wstring& tip);
    void TextButton(const D2D1_RECT_F& rect, const std::wstring& text, int command, int value, bool enabled = true, bool primary = false);
    void CheckBox(float x, float y, const std::wstring& text, bool checked, int command, int value);
    void Label(const std::wstring& text, float x, float y, UINT32 color, float size = 12.5f);

    // 그 자리에 있는 부품의 설명을 띄운다. 모든 것을 그린 뒤에 부른다.
    void Tooltip();

    CCanvas& GetCanvas();
    const Theme& GetTheme() const;
    MotionLevel GetMotion() const;

private:
    struct Hover
    {
        D2D1_RECT_F rect = {};
        float value = 0.0f;
    };

    struct Ripple
    {
        D2D1_RECT_F rect = {};
        float x = 0.0f;
        float y = 0.0f;
        CAnim anim;
    };

    // 도구 모음의 단추 묶음. 끝나는 자리는 다 그린 뒤에야 알 수 있으므로 앞 그림의 것을 쓴다.
    struct ToolGroup
    {
        float left = 0.0f;
        float right = 0.0f;
        int buttons = 0;
    };

    // 아이콘 도형은 처음 쓸 때 만들어 둔다
    struct IconPath
    {
        bool isReady = false;
        ComRef<ID2D1PathGeometry> face;
        ComRef<ID2D1PathGeometry> line;
    };

    const IconPath& GetIconPath(IconId icon);
    UINT32 GetTone(IconTone tone) const;
    bool DrawPixelIcon(IconId icon, float x, float y);
    bool DrawArrowIcon(IconId icon, float x, float y);
    void DrawOrb(IconId icon, float x, float y, UINT32 top, UINT32 bottom, UINT32 edge);
    bool HasToolBack() const;
    void DrawToolBack(float x, float y);
    void EndGroup(float x);
    void DrawComboButton(const D2D1_RECT_F& rect, float corner, UINT32 edge);
    void DrawShade(const D2D1_RECT_F& rect, float corner, const Shade& shade, float alpha);
    void CheckedFace(const D2D1_RECT_F& rect, float corner);
    void DrawRipple(const D2D1_RECT_F& rect, float corner);
    bool IsDarkTool() const;
    UINT32 GetTextColor() const;
    UINT32 GetDisabledColor() const;

    CCanvas& m_canvas;
    const Settings& m_settings;
    std::vector<Hover> m_hovers;
    Ripple m_ripple;
    double m_drawTime = 0.0;

    // 앞 그림을 그린 뒤 지난 시간(ms)
    float m_elapsed = 0.0f;
    bool m_isToolBar = false;

    std::vector<ToolGroup> m_groups;
    int m_group = -1;
    ToolGroup m_openGroup;

    IconPath m_icons[ICON_COUNT];
    std::map<int, ComRef<ID2D1Bitmap>> m_pixelIcons;
    int m_pixelDevice = -1;
    std::vector<UiHit> m_hits;
    size_t m_keptHits = 0;

    // 직전에 그린 화면의 부품. 그리는 도중에는 새 목록이 아직 덜 찼으므로 이쪽을 본다.
    std::vector<UiHit> m_shown;
    float m_mouseX = -1.0f;
    float m_mouseY = -1.0f;
};

// 열이 있는 목록. 보이는 줄만 그리므로 줄이 많아도 느려지지 않는다.
struct GridColumn
{
    std::wstring title;

    // 0 이면 남는 폭을 모두 쓴다
    float width = 0.0f;
    bool isCode = false;
};

struct GridRow
{
    std::vector<std::wstring> cells;

    // 첫 칸 앞에 그릴 색 표시. NO_COLOR 면 그리지 않는다.
    UINT32 mark = NO_COLOR;
    bool bold = false;

    // 첫 칸의 글자 앞에 그릴 그림. 글자 앞의 빈칸만큼 들여 그린다.
    IconId icon = ICON_NONE;

    // 묶음의 제목. 흐리게 그리고 고를 수 없다.
    bool isTitle = false;
};

class CGrid
{
public:
    std::vector<GridColumn> columns;
    std::vector<GridRow> rows;
    int selected = -1;

    void Draw(CUi& ui, const D2D1_RECT_F& rect, int command);
    void Scroll(float rowCount);
    void ShowSelected();

    // 줄의 위쪽 좌표. 그리드 위에 덧그릴 것(저장소의 가지 그림)이 있을 때 쓴다.
    float GetRowTop(int row) const;
    static float GetRowHeight();
    bool Contains(float x, float y) const;

    // 스크롤 막대를 잡았으면 true
    bool OnMouseDown(float x, float y);
    bool OnMouseMove(float y, bool pressed);
    void OnMouseUp();
    void Limit();

private:
    float GetMaxScroll() const;

    D2D1_RECT_F m_rect = {};
    float m_scroll = 0.0f;

    // 지금 화면에 보이는 스크롤 위치. 움직이는 동안에는 m_scroll 과 다르다.
    float m_shownScroll = 0.0f;
    CSmoothScroll m_motion;
    bool m_drag = false;
    bool m_hasHeader = true;
};
