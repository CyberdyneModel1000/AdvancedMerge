// 단추, 아이콘, 목록 같은 화면 부품을 테마에 맞춰 그린다.
//
// 부품을 그리는 함수가 그 자리와 명령을 함께 기록해 두고, 마우스가 눌리면 기록에서 찾는다.
// 그래서 부품마다 따로 배치와 누름 판정을 만들 필요가 없다. 그린 자리가 곧 누르는 자리이다.

#pragma once

#include "Canvas.h"
#include "../app/Settings.h"

#include <string>
#include <vector>

enum IconId
{
    ICON_NONE,
    ICON_FILE,
    ICON_FOLDER,
    ICON_SAVE,
    ICON_UNDO,
    ICON_REDO,
    ICON_UP,
    ICON_DOWN,
    ICON_LEFT,
    ICON_RIGHT,
    ICON_LOCK,
    ICON_UNLOCK,
    ICON_REFRESH,
    ICON_SWAP,
    ICON_SEARCH,
    ICON_CLOSE,
    ICON_CHEVRON_DOWN,
    ICON_CHEVRON_RIGHT,
    ICON_GEAR,
    ICON_MERGE,
    ICON_BRANCH,
    ICON_PLUS,
    ICON_CHECK,
    ICON_LIST,
    ICON_PULL,
    ICON_PUSH,
    ICON_COUNT
};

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
    void AddHit(const D2D1_RECT_F& rect, int command, int value, bool enabled, const std::wstring& tip);

    void Icon(IconId icon, float x, float y, UINT32 color, float width = 1.2f);

    // 아이콘만 있는 네모 단추
    void IconButton(const D2D1_RECT_F& rect, IconId icon, int command, int value, const std::wstring& tip, bool enabled = true, bool checked = false);

    // 도구 모음의 단추를 x 자리에 그리고 x 를 다음 자리로 옮긴다. 아이콘이나 글자 중 하나는 비워도 된다.
    void ToolButton(float& x, float y, IconId icon, const std::wstring& text, int command, const std::wstring& tip, bool enabled = true, bool checked = false);
    void ToolSeparator(float& x, float y);

    // 누르면 메뉴가 펼쳐지는 칸
    void Combo(const D2D1_RECT_F& rect, const std::wstring& text, int command, int value, const std::wstring& tip);
    void TextButton(const D2D1_RECT_F& rect, const std::wstring& text, int command, int value, bool enabled = true, bool primary = false);
    void CheckBox(float x, float y, const std::wstring& text, bool checked, int command, int value);
    void Label(const std::wstring& text, float x, float y, UINT32 color, float size = 12.5f);

    // 그 자리에 있는 부품의 설명을 띄운다. 모든 것을 그린 뒤에 부른다.
    void Tooltip();

    CCanvas& GetCanvas();
    const Theme& GetTheme() const;

private:
    CCanvas& m_canvas;
    const Settings& m_settings;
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
    bool m_drag = false;
    bool m_hasHeader = true;
};
