// 3-way 병합 화면. 왼쪽, 결과, 오른쪽을 나란히 놓고 충돌마다 어느 쪽을 쓸지 고른다.

#pragma once

#include "Page.h"
#include "../core/MergeEngine.h"

class CMergePage : public CPage
{
public:
    CMergePage(IHost& host);
    ~CMergePage();

    // output 이 비어 있으면 저장할 때 물어본다
    bool Open(const std::wstring& left, const std::wstring& base, const std::wstring& right, const std::wstring& output);

    // 저장까지 끝났고 남은 충돌이 없는지. 버전 관리 도구에 돌려줄 종료 코드를 정할 때 쓴다.
    bool IsResolved() const;

    std::wstring GetTitle() const override;
    IconId GetIcon() const override;
    std::wstring GetFolder() const override;
    bool IsModified() const override;
    void SetRect(const D2D1_RECT_F& rect) override;
    void Draw() override;
    bool OnMouseDown(float x, float y, int clicks, bool shift) override;
    bool OnMouseMove(float x, float y, bool pressed) override;
    void OnMouseUp() override;
    void OnWheel(float notches, bool sideways) override;
    bool OnKey(WPARAM key, bool control, bool shift) override;
    bool OnCommand(int command, int value) override;
    bool IsEnabled(int command) const override;
    void OnSettings() override;
    void OnDeactivate() override;
    bool CanClose() override;
    std::wstring GetIssueText() const override;
    std::wstring GetPositionText() const override;

private:
    enum Column
    {
        COLUMN_LEFT,
        COLUMN_RESULT,
        COLUMN_RIGHT,
        COLUMN_COUNT
    };

    // 화면의 한 줄. header 면 충돌의 단추가 놓이는 줄이다.
    struct Row
    {
        int chunk = 0;
        int index = 0;
        bool header = false;
    };

    void BuildRows();
    float GetMaxScroll() const;
    void Limit();
    void ShowChunk(int chunk);
    void GoToConflict(int direction);
    void DrawText(int column, const std::wstring& text, const D2D1_RECT_F& rect);
    bool Save();

    // 결과를 직접 고치는 입력 칸을 띄우고 닫는다
    void BeginEdit(int chunk);
    void EndEdit(bool keep);
    static LRESULT CALLBACK EditProc(HWND window, UINT message, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR data);

    CMergeEngine m_merge;
    std::wstring m_output;
    std::vector<Row> m_rows;
    std::vector<std::vector<std::wstring>> m_results;
    float m_scroll = 0.0f;
    CSmoothScroll m_motion;
    int m_current = -1;
    bool m_modified = false;
    bool m_saved = false;
    bool m_drag = false;
    HWND m_edit = nullptr;
    HFONT m_editFont = nullptr;
    int m_editChunk = -1;
};
