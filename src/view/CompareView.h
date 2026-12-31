// 비교 화면의 본체. 위치 막대, 좌우 코드, 가운데 연결 부분, 아래쪽 상세 줄을 그리고 마우스를 처리한다.
// 창과 메뉴는 MainWindow 가 맡고, 이 클래스는 정해 준 네모 안에서만 움직인다.

#pragma once

#include "Canvas.h"
#include "Ui.h"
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
    void GoToHunk(int hunk);
    int GetCurrentHunk() const;
    int GetCurrentLine(Side side) const;
    std::wstring GetCurrentText(Side side) const;

    void ScrollBy(float rows);
    void ScrollPage(int direction);
    void ScrollToEnd(bool bottom);
    void ScrollSide(float amount);
    void MoveCurrentRow(int amount);

    // 글자 커서. 편집 잠금 중에도 선택과 복사를 위해 움직인다.
    Side GetFocusSide() const;
    TextPos GetCaret() const;
    void SetCaret(Side side, TextPos position, bool extend);
    bool HasSelection() const;
    void GetSelection(TextPos& begin, TextPos& end) const;
    void SelectAll();

    // 선택한 부분을 바꾸거나 커서 자리에 넣는다
    void InsertText(const std::wstring& text, bool typing);
    void DeleteText(bool forward, bool word);

    // 커서를 움직이는 키면 처리하고 true
    bool OnKey(WPARAM key, bool control, bool shift);
    void SetFocused(bool focused);
    void BlinkCaret();

    // 고치기 전과 후의 모양. 같으면 커서가 있는 줄만 다시 그려도 된다.
    struct Shape
    {
        Side focus = SIDE_LEFT;
        int row = 0;
        int hunk = 0;
        int kind = 0;
        size_t hunkCount = 0;
        int rebuilds = 0;
        float scroll = 0.0f;
        float sideScroll = 0.0f;
        std::wstring symbol;
        bool selected = false;
        bool covered = false;
    };

    Shape GetShape() const;
    static bool IsSameShape(const Shape& a, const Shape& b);

    // 커서가 있는 줄과 아래의 상세 줄만 그린다
    void DrawCurrentLine();

    // 커서의 화면 위치. 한글 입력 창을 띄울 자리를 정할 때 쓴다.
    bool GetCaretRect(D2D1_RECT_F& rect) const;

    // 선택한 글자가 걸친 행의 범위. 선택이 없으면 현재 행 하나
    void GetSelectedRows(int& begin, int& end) const;

    // 줄 단위로 복사할 것이 있는지. 고른 글자가 없으면 현재 줄이 다른 줄이어야 한다.
    bool CanCopyRows() const;

    // row 나 그 뒤에서 처음 나오는 다른 줄로 간다. 없으면 그대로 둔다.
    void GoToDifferentRow(int row);

    // 찾은 곳을 옅은 테두리로 표시한다. nullptr 이면 지운다.
    void SetHits(const std::vector<FindHit>* hits);

    // 커서가 놓인 이름과 같은 이름을 양쪽에서 네모로 표시한다. 이름이 아닌 곳이면 표시를 지운다.
    void MarkSymbol();
    void ClearSymbol();
    const std::wstring& GetSymbol() const;
    int GetSymbolCount(Side side) const;

    // 커서가 놓인 이름이 함수 호출이나 정의처럼 괄호로 이어지는지
    bool IsFunctionSymbol() const;

    // 방금 side 쪽에 들어온 줄이 반대쪽에서 미끄러져 온 것처럼 보여 준다. 내용은 이미 바뀌어 있다.
    // begin 과 end 가 같으면 그 자리의 줄이 지워진 것이다.
    void StartCopy(Side side, int begin, int end);

    // 좌우를 바꾼 직후에 부른다. 양쪽 코드가 서로 자리를 바꾸며 미끄러진다.
    void StartSwap();

    // 수동 맞춤에서 먼저 고른 줄. line 이 -1 이면 없음
    void SetPendingPin(Side side, int line);

    ViewAction OnMouseDown(float x, float y, int clicks, bool shift);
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

        // 각 글자가 시작하는 가로 위치. 끝 위치까지 있어 글자 수보다 하나 많다.
        std::vector<float> chars;

        // 주석과 문자열의 자리. 같은 이름을 표시할 때 건너뛴다.
        std::vector<SyntaxSpan> quiet;
    };

    // 같은 이름이 나온 줄
    struct SymbolLine
    {
        Side side = SIDE_LEFT;
        int line = 0;
    };

    // 마우스 아래에 있는 복사 단추
    struct CopyButton
    {
        int hunk = -1;
        ViewAction action = VIEW_ACTION_NONE;
        D2D1_RECT_F rect = {};
    };

    void BuildItems();
    void EnsureUpdated();
    void BuildCommentStates();
    void UpdateCommentStates(int row);
    void LimitScroll();
    float GetViewHeight() const;
    float GetDetailHeight() const;
    float GetNumberWidth() const;
    float GetSymbolWidth() const;
    float GetMaxScroll() const;
    float GetMaxSideScroll() const;
    D2D1_RECT_F GetPaneRect(Side side) const;
    D2D1_RECT_F GetMiddleRect() const;
    float GetMapWidth() const;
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
    int GetMapRow(float y) const;
    void ScrollToMap(float y);
    void GetShownRows(int& begin, int& end) const;

    void KeepUnfolded();
    void Unfold(int row);
    float GetTextLeft(Side side) const;
    float GetColumnX(Side side, int row, int column);
    TextPos GetTextAt(Side side, int row, float x);
    void ShowCaret();
    void MoveCaretRow(int amount, bool extend);
    void SelectWord();
    void DrawSelection(Side side, int row, int line, const D2D1_RECT_F& text);

    // 보이는 자리와 실제 스크롤을 맞춘다. 마우스로 짚은 곳은 화면에 보이던 자리여야 한다.
    void SettleScroll();
    void DrawScene();
    void DrawMovingPane(Side side);
    void DrawCopying();
    void DrawLight(const D2D1_RECT_F& rect, float ratio);
    void DrawMergeMark(const TextLine& line, const D2D1_RECT_F& rect, float x, float grow);
    bool IsCopying(Side side, int line) const;
    void DrawSymbols(Side side, int row, int line, const D2D1_RECT_F& text);
    std::vector<int> FindSymbol(const std::wstring& text, const std::vector<SyntaxSpan>& quiet) const;

    void DrawMap();
    void DrawCodeMap(const D2D1_RECT_F& map);
    void DrawPane(Side side);
    void DrawPane(Side side, const D2D1_RECT_F& pane);
    void DrawItem(Side side, int item, const D2D1_RECT_F& pane, float top);
    void DrawMiddle();
    void DrawCopyButtons(int hunk, float center);
    void DrawDetail();
    void DrawSideScroll();
    void DrawMapTip();

    const CachedLine& GetCachedLine(Side side, int row);
    void DropOldLines();
    void BuildMapPicture(const D2D1_RECT_F& map, int width, int height);
    CachedLine MakeLine(Side side, int row, float fontSize, float lineHeight);

    CCanvas& m_canvas;
    CDocument& m_document;
    const Settings& m_settings;
    D2D1_RECT_F m_rect = {};

    std::vector<Item> m_items;

    // 사용자가 펼친 행
    std::vector<bool> m_unfolded;

    // 같은 내용을 왼쪽 줄 번호로 적어 둔 것. 다시 비교해 행이 바뀌었을 때 되살리는 데 쓴다.
    std::vector<bool> m_unfoldedLines;

    // m_before[side][i] 는 i 번째 항목보다 앞에 놓인 그 쪽 줄의 수
    std::vector<int> m_before[SIDE_COUNT];

    // 그 쪽 파일만 세었을 때 n 번째 줄에 해당하는 항목 번호
    std::vector<int> m_sideItems[SIDE_COUNT];

    // 각 줄이 여러 줄 주석 안에서 시작하는지
    std::vector<bool> m_inComment[SIDE_COUNT];

    std::unordered_map<int, CachedLine> m_cache[SIDE_COUNT];

    // 위의 글자 배치를 만들 때 쓴 그래픽 장치
    int m_deviceNumber = 0;

    // 아래 상세 줄에 보이는 현재 줄
    CachedLine m_detail[SIDE_COUNT];
    int m_detailRow = -1;

    // 줄 배치를 통째로 버리거나 다른 줄의 색까지 바뀐 횟수
    int m_rebuilds = 0;

    // 전체 코드 요약을 그려 둔 그림과 그때의 상태
    ComRef<ID2D1Bitmap> m_mapPicture;
    int m_mapRevision = -1;
    int m_mapWidth = 0;
    int m_mapHeight = 0;
    UINT32 m_mapColor = 0;
    int m_detailRevision = -1;

    int m_revision = -1;
    int m_longest = 0;

    float m_scroll = 0.0f;
    CSmoothScroll m_motion;

    // 좌우를 바꿀 때 남은 거리의 비율(1 에서 0 으로)과, 확대할 때 옛 크기에서 새 크기로 가는 비율
    CAnim m_swapAnim;
    CAnim m_zoomAnim;
    CAnim m_buttonAnim;

    // 미끄러져 들어오고 있는 줄
    CAnim m_copyAnim;
    Side m_copySide = SIDE_LEFT;
    int m_copyBegin = 0;
    int m_copyEnd = 0;

    std::wstring m_symbol;
    bool m_symbolIsFunction = false;
    std::vector<SymbolLine> m_symbolLines;
    int m_symbolCount[SIDE_COUNT] = { 0, 0 };
    float m_sideScroll = 0.0f;
    int m_currentRow = 0;
    int m_currentHunk = -1;

    Side m_focus = SIDE_LEFT;
    TextPos m_caret;

    // 선택의 다른 쪽 끝. 커서와 같으면 선택이 없는 것이다.
    TextPos m_anchor;

    // 위아래로 움직일 때 지키려는 가로 위치. 짧은 줄을 지나도 원래 열로 돌아온다.
    float m_wantedX = -1.0f;
    bool m_focused = true;
    bool m_caretVisible = true;
    bool m_dragText = false;
    const std::vector<FindHit>* m_hits = nullptr;
    Side m_pinSide = SIDE_LEFT;
    int m_pinLine = -1;

    std::vector<CopyButton> m_buttons;
    CopyButton m_hover;
    bool m_dragMap = false;
    bool m_dragSide = false;
    bool m_overMap = false;
    float m_mouseY = 0.0f;
};
