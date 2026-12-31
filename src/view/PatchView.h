// 여러 파일의 바뀐 코드를 위에서 아래로 이어 보여 주는 화면. 읽기만 한다.
// 지운 줄은 -, 넣은 줄은 + 로 표시하고, 파일마다 머리글을 붙인다. 머리글은 그 파일을 보는 동안 위에 붙어 있다.

#pragma once

#include "Ui.h"
#include "../core/Patch.h"

#include <unordered_map>
#include <vector>

class CPatchView
{
public:
    CPatchView(CUi& ui, const Settings& settings);

    // keepPlace 면 보던 자리와 가로 위치를 그대로 둔다
    void SetFiles(const std::vector<PatchFile>& files, bool keepPlace);
    const std::vector<PatchFile>& GetFiles() const;

    // openCommand 는 머리글의 "나란히 보기" 를 눌렀을 때의 명령. 값은 파일의 순서다.
    void Draw(const D2D1_RECT_F& rect, int openCommand, const std::wstring& emptyText);

    // 그 파일이 맨 위에 오게 한다
    void ShowFile(int index);

    // 지금 맨 위에 보이는 파일. 없으면 -1
    int GetTopFile() const;

    // 색이나 글꼴이 바뀌었을 때
    void ClearCache();

    bool Contains(float x, float y) const;
    void ScrollBy(float rows);
    void ScrollSide(float amount);
    bool OnMouseDown(float x, float y);
    bool OnMouseMove(float y, bool pressed);
    void OnMouseUp();

private:
    // 화면의 한 줄. line 이 -1 이면 파일 머리글, -2 이면 파일 아래의 안내나 빈 줄
    struct Row
    {
        int file = 0;
        int line = 0;
    };

    struct CachedLine
    {
        ComRef<IDWriteTextLayout> layout;
        std::vector<float> chars;
    };

    float GetMaxScroll() const;
    void Limit();
    void DrawHeader(int file, const D2D1_RECT_F& rect, int openCommand);
    void DrawRow(const Row& row, int index, const D2D1_RECT_F& rect);
    const CachedLine& GetCachedLine(const Row& row, int index);

    CUi& m_ui;
    const Settings& m_settings;
    D2D1_RECT_F m_rect = {};
    std::vector<PatchFile> m_files;
    std::vector<Row> m_rows;

    // 파일마다 머리글이 있는 행
    std::vector<int> m_headers;

    // 줄마다 여러 줄 주석 안에서 시작하는지
    std::vector<bool> m_inComment;
    std::unordered_map<int, CachedLine> m_cache;
    int m_deviceNumber = 0;
    int m_numberLetters = 4;
    size_t m_longest = 0;
    float m_scroll = 0.0f;
    float m_sideScroll = 0.0f;
    float m_shownScroll = 0.0f;
    CSmoothScroll m_motion;
    bool m_drag = false;
};
