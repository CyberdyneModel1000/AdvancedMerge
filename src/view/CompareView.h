// 비교 화면의 본체. 위치 막대, 좌우 코드, 가운데 연결 부분, 아래쪽 상세 줄을 그리고 마우스를 처리한다.
// 창과 메뉴는 MainWindow 가 맡고, 이 클래스는 정해 준 네모 안에서만 움직인다.

#pragma once

#include "Canvas.h"
#include "../app/Settings.h"
#include "../core/Document.h"

#include <unordered_map>
#include <vector>

// 마우스 처리 결과로 창이 해야 할 일
enum ViewAction
{
    VIEW_ACTION_NONE,
    VIEW_ACTION_REDRAW,
    VIEW_ACTION_COPY_TO_LEFT,
    VIEW_ACTION_COPY_TO_RIGHT
};

class CCompareView
{
public:
    CCompareView(CCanvas& canvas, CDocument& document, const Settings& settings);

    void SetRect(const D2D1_RECT_F& rect);
    void Draw();

    // 문서 내용이나 보기 방식이 바뀐 뒤 부른다. 보던 위치는 최대한 유지한다.
    void Update();

    // 새 파일을 열었을 때 부른다. 첫 차이로 이동한다.
    void ResetPosition();

    // 색이나 글꼴이 바뀌었을 때 저장해 둔 글자 배치를 버린다
    void ClearCache();

    // 확대 비율이 바뀐 뒤 부른다. ratio 는 새 줄 높이를 옛 줄 높이로 나눈 값이다.
    void OnZoom(float ratio);

    void GoToNext();
    void GoToPrevious();
    int GetCurrentHunk() const;
    int GetCurrentLine(Side side) const;
    std::wstring GetCurrentText(Side side) const;

    void ScrollBy(float rows);
    void ScrollPage(int direction);
    void ScrollToEnd(bool bottom);
    void ScrollSide(float amount);
    void MoveCurrentRow(int amount);

    ViewAction OnMouseDown(float x, float y);
    ViewAction OnMouseMove(float x, float y, bool pressed);
    void OnMouseUp();
    void OnMouseLeave();

    // 우클릭한 줄을 현재 줄로 삼는다. 코드 영역이 아니면 false
    bool SelectAt(float x, float y, Side& side);

private:
    // 화면에 놓이는 한 줄. 실제 행이거나, 접혀서 한 줄로 줄어든 구간이다.
    struct Item
    {
        // CDocument::GetRows 의 위치. 접힌 구간이면 그 첫 행
        int row = 0;

        // 접힌 행의 수. 0 이면 접힌 구간이 아니다.
        int folded = 0;
    };

    // 한 줄의 글자 배치와 강조할 네모. 만드는 데 시간이 걸려 한 번 만든 것을 다시 쓴다.
    struct CachedLine
    {
        ComRef<IDWriteTextLayout> layout;
        std::vector<D2D1_RECT_F> words;
    };

    // 마우스 아래에 있는 복사 단추
    struct CopyButton
    {
        int hunk = -1;
        ViewAction action = VIEW_ACTION_NONE;
        D2D1_RECT_F rect = {};
    };

    void BuildItems();
    void BuildCommentStates();
    void LimitScroll();
    float GetViewHeight() const;
    float GetDetailHeight() const;
    float GetNumberWidth() const;
    float GetSymbolWidth() const;
    float GetMaxScroll() const;
    float GetMaxSideScroll() const;
    D2D1_RECT_F GetPaneRect(Side side) const;
    D2D1_RECT_F GetMiddleRect() const;
    D2D1_RECT_F GetMapRect() const;
    D2D1_RECT_F GetDetailRect() const;

    // 연결 띠 방식에서 그 쪽 파일이 얼마나 스크롤되어 있는지 구한다
    float GetSideScroll(Side side) const;
    float GetLinePosition(Side side, float item) const;
    float GetItemTop(Side side, int item) const;

    int FindItem(int row) const;
    int FindItemAt(Side side, float y) const;
    int FindHunk(int row) const;
    void ShowRow(int row);
    void SelectHunk(int hunk);
    void SelectRow(int row);
    void ScrollToMap(float y);

    void DrawMap();
    void DrawPane(Side side);
    void DrawItem(Side side, int item, const D2D1_RECT_F& pane, float top);
    void DrawGap(const D2D1_RECT_F& rect);
    void DrawMiddle();
    void DrawCopyButtons(int hunk, float center);
    void DrawDetail();
    void DrawSideScroll();
    void DrawMapTip();

    const CachedLine& GetCachedLine(Side side, int row);
    CachedLine MakeLine(Side side, int row, float fontSize, float lineHeight);

    CCanvas& m_canvas;
    CDocument& m_document;
    const Settings& m_settings;
    D2D1_RECT_F m_rect = {};

    std::vector<Item> m_items;

    // 사용자가 펼친 행
    std::vector<bool> m_unfolded;

    // m_before[side][i] 는 i 번째 항목보다 앞에 놓인 그 쪽 줄의 수
    std::vector<int> m_before[SIDE_COUNT];

    // 그 쪽 파일만 세었을 때 n 번째 줄에 해당하는 항목 번호
    std::vector<int> m_sideItems[SIDE_COUNT];

    // 각 줄이 여러 줄 주석 안에서 시작하는지
    std::vector<bool> m_inComment[SIDE_COUNT];

    std::unordered_map<int, CachedLine> m_cache[SIDE_COUNT];
    int m_revision = -1;
    int m_longest = 0;

    float m_scroll = 0.0f;
    float m_sideScroll = 0.0f;
    int m_currentRow = 0;
    int m_currentHunk = -1;

    std::vector<CopyButton> m_buttons;
    CopyButton m_hover;
    bool m_dragMap = false;
    bool m_dragSide = false;
    bool m_overMap = false;
    float m_mouseY = 0.0f;
};
