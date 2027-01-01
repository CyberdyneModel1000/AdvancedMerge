// CMergePage 의 구현

#include "MergePage.h"

#include "../core/Syntax.h"

#include <commctrl.h>

#include <algorithm>

static const float HEADER_HEIGHT = 26.0f;
static const float NUMBER_WIDTH = 46.0f;
static const float BAR_WIDTH = 14.0f;

CMergePage::CMergePage(IHost& host) : CPage(host)
{
}

CMergePage::~CMergePage()
{
    EndEdit(false);
}

bool CMergePage::Open(const std::wstring& left, const std::wstring& base, const std::wstring& right, const std::wstring& output)
{
    std::wstring error;

    if (!m_merge.Open(left, base, right, error))
    {
        m_host.ShowError(error);
        return false;
    }
    m_output = output;

    // 충돌이 하나도 없어도 합친 결과는 저장해야 할 새 내용이다
    m_modified = true;
    BuildRows();
    GoToConflict(1);
    return true;
}

bool CMergePage::IsResolved() const
{
    return m_saved && !m_modified && m_merge.GetOpenConflicts() == 0;
}

std::wstring CMergePage::GetTitle() const
{
    if (!m_output.empty())
    {
        return GetFileName(m_output) + L" 병합";
    }
    return GetFileName(m_merge.GetFile(SIDE_LEFT).GetPath()) + L" 병합";
}

std::wstring CMergePage::GetFolder() const
{
    return m_output;
}

IconId CMergePage::GetIcon() const
{
    return ICON_MERGE;
}

bool CMergePage::IsModified() const
{
    return m_modified;
}

void CMergePage::SetRect(const D2D1_RECT_F& rect)
{
    bool isFirst = m_rect.bottom <= m_rect.top;

    m_rect = rect;
    Limit();

    // 열 때는 아직 화면 크기를 몰라 첫 충돌의 자리를 잡을 수 없었다
    if (isFirst && m_current >= 0)
    {
        ShowChunk(m_current);
    }
}

void CMergePage::OnSettings()
{
    EndEdit(true);
    Limit();
}

void CMergePage::OnDeactivate()
{
    EndEdit(true);
}

void CMergePage::BuildRows()
{
    const std::vector<MergeChunk>& chunks = m_merge.GetChunks();

    m_rows.clear();
    m_results.clear();
    for (size_t i = 0; i < chunks.size(); ++i)
    {
        const MergeChunk& chunk = chunks[i];
        Row row;

        m_results.push_back(m_merge.GetResult(static_cast<int>(i)));
        int count = static_cast<int>(m_results.back().size());
        count = std::max(count, chunk.end[SIDE_LEFT] - chunk.begin[SIDE_LEFT]);
        count = std::max(count, chunk.end[SIDE_RIGHT] - chunk.begin[SIDE_RIGHT]);

        row.chunk = static_cast<int>(i);
        if (chunk.kind != MERGE_SAME)
        {
            row.header = true;
            m_rows.push_back(row);
            row.header = false;
        }
        for (int k = 0; k < count; ++k)
        {
            row.index = k;
            m_rows.push_back(row);
        }
    }
    Limit();
}

float CMergePage::GetMaxScroll() const
{
    float shown = m_rect.bottom - m_rect.top - HEADER_HEIGHT;
    return std::max(0.0f, m_rows.size() * m_host.GetSettings().GetLineHeight() - shown);
}

void CMergePage::Limit()
{
    m_scroll = std::clamp(m_scroll, 0.0f, GetMaxScroll());
}

void CMergePage::ShowChunk(int chunk)
{
    float lineHeight = m_host.GetSettings().GetLineHeight();

    m_current = chunk;
    for (size_t i = 0; i < m_rows.size(); ++i)
    {
        if (m_rows[i].chunk == chunk)
        {
            m_scroll = i * lineHeight - (m_rect.bottom - m_rect.top) / 4.0f;
            break;
        }
    }
    Limit();
    m_host.Redraw();
}

// 아직 고르지 않은 충돌을 먼저 찾고, 없으면 고른 충돌이라도 보여 준다
void CMergePage::GoToConflict(int direction)
{
    const std::vector<MergeChunk>& chunks = m_merge.GetChunks();
    int count = static_cast<int>(chunks.size());
    bool openOnly = m_merge.GetOpenConflicts() > 0;

    for (int step = 1; step <= count; ++step)
    {
        int i = ((m_current + direction * step) % count + count) % count;
        if (chunks[i].kind == MERGE_CONFLICT && (!openOnly || chunks[i].choice == CHOICE_NONE))
        {
            ShowChunk(i);
            return;
        }
    }
}

void CMergePage::DrawText(int column, const std::wstring& text, const D2D1_RECT_F& rect)
{
    const Theme& theme = m_host.GetUi().GetTheme();
    CCanvas& canvas = m_host.GetCanvas();
    Side side = SIDE_LEFT;

    if (column == COLUMN_RIGHT)
    {
        side = SIDE_RIGHT;
    }

    ComRef<IDWriteTextLayout> layout = canvas.CreateLayout(text, FONT_CODE, m_host.GetSettings().GetFontSize(), rect.bottom - rect.top);
    if (layout.Get() == nullptr)
    {
        return;
    }

    // 병합 화면은 한 줄씩만 보고 문법 색을 칠한다. 여러 줄 주석의 가운데 줄은 색이 다를 수 있다.
    bool inComment = false;
    if (IsCodeFile(m_merge.GetFile(side).GetPath()))
    {
        for (const SyntaxSpan& span : ParseSyntax(text, inComment))
        {
            DWRITE_TEXT_RANGE range = { static_cast<UINT32>(span.begin), static_cast<UINT32>(span.length) };
            layout->SetDrawingEffect(canvas.GetBrush(GetSyntaxColor(theme, span.kind)), range);
        }
    }
    canvas.PushClip(rect);
    canvas.DrawLayout(layout.Get(), rect.left, rect.top, theme.text);
    canvas.PopClip();
}

void CMergePage::Draw()
{
    static const wchar_t* const titles[COLUMN_COUNT] = { L"왼쪽", L"결과", L"오른쪽" };

    CUi& ui = m_host.GetUi();
    CCanvas& canvas = m_host.GetCanvas();
    const Theme& theme = ui.GetTheme();
    const std::vector<MergeChunk>& chunks = m_merge.GetChunks();
    float lineHeight = m_host.GetSettings().GetLineHeight();
    float width = (m_rect.right - m_rect.left - BAR_WIDTH) / static_cast<float>(COLUMN_COUNT);
    D2D1_RECT_F body = D2D1::RectF(m_rect.left, m_rect.top + HEADER_HEIGHT, m_rect.right, m_rect.bottom);
    std::wstring names[COLUMN_COUNT] = { m_merge.GetFile(SIDE_LEFT).GetPath(), m_output, m_merge.GetFile(SIDE_RIGHT).GetPath() };

    // 고치는 칸은 실제 스크롤 자리에 놓이므로, 칸이 열려 있는 동안에는 움직이지 않는다
    if (m_edit != nullptr)
    {
        m_motion.Follow();
    }
    float scroll = m_motion.Step(m_scroll, body.bottom - body.top, ui.GetMotion());
    if (m_motion.IsMoving())
    {
        canvas.RequestFrame();
    }

    canvas.FillRect(m_rect, theme.background);
    canvas.FillRect(D2D1::RectF(m_rect.left, m_rect.top, m_rect.right, body.top), theme.panel);
    for (int c = 0; c < COLUMN_COUNT; ++c)
    {
        float left = m_rect.left + width * c;
        std::wstring title = titles[c];
        if (!names[c].empty())
        {
            title += L"   " + names[c];
        }
        canvas.DrawText(title, D2D1::RectF(left + 10.0f, m_rect.top, left + width - 6.0f, body.top), FONT_UI, 12.0f, TEXT_LEFT, theme.muted);
    }

    canvas.PushClip(body);
    for (size_t i = static_cast<size_t>(std::max(0.0f, scroll) / lineHeight); i < m_rows.size(); ++i)
    {
        const Row& row = m_rows[i];
        const MergeChunk& chunk = chunks[row.chunk];
        float top = body.top + i * lineHeight - scroll;
        float bottom = top + lineHeight;
        if (top > body.bottom)
        {
            break;
        }

        if (row.header)
        {
            std::wstring state = L"한쪽만 고침";
            UINT32 mark = theme.wordColor[DIFF_COLOR_ADDED];
            if (chunk.kind == MERGE_BOTH)
            {
                state = L"양쪽이 똑같이 고침";
            }
            if (chunk.kind == MERGE_CONFLICT)
            {
                state = L"충돌";
                mark = theme.wordColor[DIFF_COLOR_MODIFIED];
                if (chunk.choice == CHOICE_NONE)
                {
                    state = L"충돌, 고르지 않음";
                    mark = theme.wordColor[DIFF_COLOR_REMOVED];
                }
            }
            canvas.FillRect(D2D1::RectF(m_rect.left, top, m_rect.right - BAR_WIDTH, bottom), theme.bar);
            canvas.FillRect(D2D1::RectF(m_rect.left, top, m_rect.left + 4.0f, bottom), mark);
            canvas.DrawText(state, D2D1::RectF(m_rect.left + 12.0f, top, m_rect.left + width, bottom), FONT_UI, 12.0f, TEXT_LEFT, theme.text);

            // 고른 것이 무엇인지 한눈에 보이도록 단추로 늘어놓는다
            static const wchar_t* const texts[] = { L"왼쪽", L"오른쪽", L"왼쪽+오른쪽", L"오른쪽+왼쪽", L"원래대로", L"직접 고치기" };
            static const wchar_t* const shortTexts[] = { L"왼쪽", L"오른쪽", L"왼+오", L"오+왼", L"원래", L"직접" };
            static const int commands[] = { CMD_MERGE_LEFT, CMD_MERGE_RIGHT, CMD_MERGE_LEFT_RIGHT, CMD_MERGE_RIGHT_LEFT, CMD_MERGE_BASE, CMD_MERGE_EDIT };
            static const MergeChoice choices[] = { CHOICE_LEFT, CHOICE_RIGHT, CHOICE_LEFT_RIGHT, CHOICE_RIGHT_LEFT, CHOICE_BASE, CHOICE_CUSTOM };
            float x = m_rect.left + width + 4.0f;
            float total = 4.0f;

            for (size_t k = 0; k < ARRAYSIZE(texts); ++k)
            {
                total += canvas.MeasureText(texts[k], FONT_UI, 12.0f) + 17.0f;
            }
            // 가운데 칸에 다 들어가지 않으면 짧은 이름으로 바꾼다
            bool isNarrow = total > width;

            for (size_t k = 0; k < ARRAYSIZE(commands); ++k)
            {
                const wchar_t* text = texts[k];
                if (isNarrow)
                {
                    text = shortTexts[k];
                }
                float wide = canvas.MeasureText(text, FONT_UI, 12.0f) + 14.0f;
                D2D1_RECT_F button = D2D1::RectF(x, top + 1.0f, x + wide, bottom - 1.0f);
                UINT32 color = theme.text;
                if (chunk.choice == choices[k])
                {
                    canvas.FillRound(button, std::min(theme.corner, 4.0f), theme.accent);
                    color = theme.accentText;
                }
                else if (ui.IsHot(button))
                {
                    canvas.FillRound(button, std::min(theme.corner, 4.0f), theme.hoverBack);
                }
                canvas.DrawText(text, button, FONT_UI, 12.0f, TEXT_CENTER, color);
                if (top >= body.top - 2.0f)
                {
                    ui.AddHit(button, commands[k], row.chunk, true, texts[k]);
                }
                x += wide + 3.0f;
            }
            continue;
        }

        for (int c = 0; c < COLUMN_COUNT; ++c)
        {
            D2D1_RECT_F cell = D2D1::RectF(m_rect.left + width * c, top, m_rect.left + width * (c + 1), bottom);
            const std::wstring* text = nullptr;
            int number = 0;
            UINT32 back = theme.background;

            if (c == COLUMN_RESULT)
            {
                if (row.index < static_cast<int>(m_results[row.chunk].size()))
                {
                    text = &m_results[row.chunk][row.index];
                }
                if (chunk.kind != MERGE_SAME)
                {
                    back = theme.lineColor[DIFF_COLOR_MODIFIED];
                    if (chunk.choice == CHOICE_NONE)
                    {
                        back = theme.lineColor[DIFF_COLOR_REMOVED];
                    }
                }
            }
            else
            {
                Side side = SIDE_LEFT;
                if (c == COLUMN_RIGHT)
                {
                    side = SIDE_RIGHT;
                }
                int line = chunk.begin[side] + row.index;
                if (line < chunk.end[side])
                {
                    text = &m_merge.GetFile(side).lines[line].text;
                    number = line + 1;
                }
                bool changed = chunk.kind == MERGE_CONFLICT || chunk.kind == MERGE_BOTH || (chunk.kind == MERGE_LEFT && side == SIDE_LEFT) || (chunk.kind == MERGE_RIGHT && side == SIDE_RIGHT);
                if (changed)
                {
                    back = theme.lineColor[DIFF_COLOR_ADDED];
                }
            }

            if (text != nullptr)
            {
                canvas.FillRect(cell, back);
                if (number > 0)
                {
                    canvas.DrawText(std::to_wstring(number), D2D1::RectF(cell.left, top, cell.left + NUMBER_WIDTH - 10.0f, bottom), FONT_CODE, m_host.GetSettings().GetFontSize() * 0.85f, TEXT_RIGHT, theme.lineNumber);
                }
                DrawText(c, *text, D2D1::RectF(cell.left + NUMBER_WIDTH, top, cell.right - 4.0f, bottom));
            }
            else
            {
                canvas.FillRect(cell, theme.panel);
            }
        }
        if (row.chunk == m_current)
        {
            canvas.FillRect(D2D1::RectF(m_rect.left, top, m_rect.left + 3.0f, bottom), theme.accent);
        }
    }
    for (int c = 1; c < COLUMN_COUNT; ++c)
    {
        float x = m_rect.left + width * c + 0.5f;
        canvas.DrawLine(x, body.top, x, body.bottom, theme.border, 1.0f);
    }
    canvas.PopClip();

    // 오른쪽 끝의 막대에 충돌이 있는 자리를 함께 표시한다
    float height = body.bottom - body.top;
    canvas.FillRect(D2D1::RectF(m_rect.right - BAR_WIDTH, body.top, m_rect.right, body.bottom), theme.panel);
    for (size_t i = 0; i < m_rows.size(); ++i)
    {
        if (m_rows[i].header && chunks[m_rows[i].chunk].kind == MERGE_CONFLICT)
        {
            UINT32 color = theme.wordColor[DIFF_COLOR_MODIFIED];
            if (chunks[m_rows[i].chunk].choice == CHOICE_NONE)
            {
                color = theme.wordColor[DIFF_COLOR_REMOVED];
            }
            float y = body.top + i * height / m_rows.size();
            canvas.FillRect(D2D1::RectF(m_rect.right - BAR_WIDTH + 3.0f, y, m_rect.right - 3.0f, y + 4.0f), color);
        }
    }
    float maxScroll = GetMaxScroll();
    if (maxScroll > 0.0f)
    {
        float bar = std::max(20.0f, height * height / (height + maxScroll));
        float y = body.top + std::clamp(scroll, 0.0f, maxScroll) / maxScroll * (height - bar);
        canvas.FrameRound(D2D1::RectF(m_rect.right - BAR_WIDTH + 1.0f, y, m_rect.right - 1.0f, y + bar), 3.0f, theme.accent, 1.5f);
    }
}

bool CMergePage::OnMouseDown(float x, float y, int, bool)
{
    EndEdit(true);
    if (x >= m_rect.right - BAR_WIDTH)
    {
        m_drag = true;
        return OnMouseMove(x, y, true);
    }

    float lineHeight = m_host.GetSettings().GetLineHeight();
    int index = static_cast<int>((y - m_rect.top - HEADER_HEIGHT + m_scroll) / lineHeight);
    if (y > m_rect.top + HEADER_HEIGHT && index >= 0 && index < static_cast<int>(m_rows.size()))
    {
        m_current = m_rows[index].chunk;
        return true;
    }
    return false;
}

bool CMergePage::OnMouseMove(float, float y, bool pressed)
{
    if (!m_drag || !pressed)
    {
        return false;
    }
    float top = m_rect.top + HEADER_HEIGHT;
    m_scroll = (y - top) / (m_rect.bottom - top) * GetMaxScroll();
    m_motion.Follow();
    Limit();
    return true;
}

void CMergePage::OnMouseUp()
{
    m_drag = false;
}

void CMergePage::OnWheel(float notches, bool)
{
    EndEdit(true);
    float wanted = m_scroll - notches * 3.0f * m_host.GetSettings().GetLineHeight();

    m_scroll = wanted;
    Limit();
    if (GetMaxScroll() > 0.0f)
    {
        m_motion.Kick(wanted - m_scroll);
    }
}

bool CMergePage::OnKey(WPARAM key, bool, bool)
{
    float lineHeight = m_host.GetSettings().GetLineHeight();
    float page = m_rect.bottom - m_rect.top - HEADER_HEIGHT - lineHeight;

    switch (key)
    {
    case VK_UP:
        m_scroll -= lineHeight;
        break;
    case VK_DOWN:
        m_scroll += lineHeight;
        break;
    case VK_PRIOR:
        m_scroll -= page;
        break;
    case VK_NEXT:
        m_scroll += page;
        break;
    case VK_HOME:
        m_scroll = 0.0f;
        break;
    case VK_END:
        m_scroll = GetMaxScroll();
        break;
    default:
        return false;
    }
    Limit();
    return true;
}

bool CMergePage::IsEnabled(int command) const
{
    switch (command)
    {
    case CMD_SAVE:
        return m_modified;
    case CMD_PREVIOUS:
    case CMD_NEXT:
        return m_merge.GetConflicts() > 0;
    case CMD_COPY_LEFT:
    case CMD_COPY_RIGHT:
        return m_current >= 0;
    case CMD_MERGE_LEFT:
    case CMD_MERGE_RIGHT:
    case CMD_MERGE_LEFT_RIGHT:
    case CMD_MERGE_RIGHT_LEFT:
    case CMD_MERGE_BASE:
    case CMD_MERGE_EDIT:
        return true;
    default:
        return false;
    }
}

bool CMergePage::OnCommand(int command, int value)
{
    MergeChoice choice = CHOICE_NONE;

    if (!IsEnabled(command))
    {
        return false;
    }
    EndEdit(true);
    switch (command)
    {
    case CMD_SAVE:
        Save();
        return true;
    case CMD_PREVIOUS:
        GoToConflict(-1);
        return true;
    case CMD_NEXT:
        GoToConflict(1);
        return true;

    // 도구 모음의 화살표는 "이쪽에서 가져오기" 가 된다. 오른쪽 화살표는 왼쪽 내용을 쓰는 것이다.
    case CMD_COPY_RIGHT:
        value = m_current;
        choice = CHOICE_LEFT;
        break;
    case CMD_COPY_LEFT:
        value = m_current;
        choice = CHOICE_RIGHT;
        break;
    case CMD_MERGE_LEFT:
        choice = CHOICE_LEFT;
        break;
    case CMD_MERGE_RIGHT:
        choice = CHOICE_RIGHT;
        break;
    case CMD_MERGE_LEFT_RIGHT:
        choice = CHOICE_LEFT_RIGHT;
        break;
    case CMD_MERGE_RIGHT_LEFT:
        choice = CHOICE_RIGHT_LEFT;
        break;
    case CMD_MERGE_BASE:
        choice = CHOICE_BASE;
        break;
    case CMD_MERGE_EDIT:
        break;
    }
    if (value < 0 || value >= static_cast<int>(m_merge.GetChunks().size()))
    {
        return false;
    }
    if (command == CMD_MERGE_EDIT)
    {
        m_current = value;
        BeginEdit(value);
        return true;
    }
    if (m_merge.GetChunks()[value].kind != MERGE_SAME)
    {
        m_merge.SetChoice(value, choice);
        m_modified = true;
        m_current = value;
        BuildRows();
    }
    m_host.Redraw();
    return true;
}

LRESULT CALLBACK CMergePage::EditProc(HWND window, UINT message, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR data)
{
    CMergePage* self = reinterpret_cast<CMergePage*>(data);

    if (message == WM_KEYDOWN && wp == VK_ESCAPE)
    {
        HWND owner = GetParent(window);
        self->EndEdit(false);
        SetFocus(owner);
        return 0;
    }
    if (message == WM_KEYDOWN && wp == VK_RETURN && GetKeyState(VK_CONTROL) < 0)
    {
        HWND owner = GetParent(window);
        self->EndEdit(true);
        SetFocus(owner);
        return 0;
    }
    if (message == WM_KEYDOWN && wp == 'A' && GetKeyState(VK_CONTROL) < 0)
    {
        SendMessageW(window, EM_SETSEL, 0, -1);
        return 0;
    }
    return DefSubclassProc(window, message, wp, lp);
}

void CMergePage::BeginEdit(int chunk)
{
    float lineHeight = m_host.GetSettings().GetLineHeight();
    float scale = m_host.GetCanvas().GetScale();
    float width = (m_rect.right - m_rect.left - BAR_WIDTH) / static_cast<float>(COLUMN_COUNT);
    std::vector<std::wstring> lines = m_merge.GetResult(chunk);
    std::wstring text;
    float top = m_rect.top;

    // 아직 고르지 않은 충돌은 양쪽을 모두 펼쳐 놓고 고치기 시작하는 편이 빠르다
    if (m_merge.GetChunks()[chunk].choice == CHOICE_NONE)
    {
        m_merge.SetChoice(chunk, CHOICE_LEFT_RIGHT);
        lines = m_merge.GetResult(chunk);
        BuildRows();
    }
    for (const std::wstring& line : lines)
    {
        text += line + L"\r\n";
    }

    for (size_t i = 0; i < m_rows.size(); ++i)
    {
        if (m_rows[i].chunk == chunk && !m_rows[i].header)
        {
            top = m_rect.top + HEADER_HEIGHT + i * lineHeight - m_scroll;
            break;
        }
    }

    float height = std::max(6.0f, static_cast<float>(lines.size()) + 2.0f) * lineHeight;
    top = std::max(m_rect.top + HEADER_HEIGHT, std::min(top, m_rect.bottom - height));
    height = std::min(height, m_rect.bottom - top);

    RECT place = m_host.GetCanvas().ToPixels(D2D1::RectF(m_rect.left + width, top, m_rect.left + width * 2.0f, top + height));
    m_editChunk = chunk;
    m_edit = CreateWindowExW(0, L"EDIT", text.c_str(), WS_CHILD | WS_VISIBLE | WS_BORDER | WS_VSCROLL | WS_HSCROLL | ES_MULTILINE | ES_AUTOHSCROLL | ES_AUTOVSCROLL | ES_WANTRETURN,
        place.left, place.top, place.right - place.left, place.bottom - place.top, m_host.GetWindow(), nullptr, nullptr, nullptr);
    m_editFont = CreateFontW(-static_cast<int>(m_host.GetSettings().GetFontSize() * scale), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, FIXED_PITCH, L"Consolas");
    SendMessageW(m_edit, WM_SETFONT, reinterpret_cast<WPARAM>(m_editFont), TRUE);
    SetWindowSubclass(m_edit, EditProc, 1, reinterpret_cast<DWORD_PTR>(this));
    SetFocus(m_edit);
    m_host.SetMessage(L"Ctrl+Enter 로 마치고 Esc 로 취소합니다");
    m_host.Redraw();
}

void CMergePage::EndEdit(bool keep)
{
    if (m_edit == nullptr)
    {
        return;
    }

    HWND edit = m_edit;
    std::wstring text(GetWindowTextLengthW(edit) + 1, L'\0');
    GetWindowTextW(edit, &text[0], static_cast<int>(text.size()));
    text.resize(wcslen(text.c_str()));

    // 창을 없애는 동안 포커스가 옮겨가며 이 함수가 다시 불릴 수 있으므로 먼저 비워 둔다
    m_edit = nullptr;
    DestroyWindow(edit);
    DeleteObject(m_editFont);
    m_editFont = nullptr;
    if (!keep)
    {
        m_host.Redraw();
        return;
    }

    std::vector<std::wstring> lines;
    std::wstring line;
    for (wchar_t c : text)
    {
        if (c == L'\n')
        {
            lines.push_back(line);
            line.clear();
        }
        else if (c != L'\r')
        {
            line.push_back(c);
        }
    }
    if (!line.empty())
    {
        lines.push_back(line);
    }
    m_merge.SetCustom(m_editChunk, lines);
    m_modified = true;
    BuildRows();
    m_host.Redraw();
}

bool CMergePage::Save()
{
    int badLine = 0;

    if (m_output.empty())
    {
        m_output = AskSaveFile(m_host.GetWindow(), m_merge.GetFile(SIDE_LEFT).GetPath(), L"모든 파일\0*.*\0");
        if (m_output.empty())
        {
            return false;
        }
    }
    if (m_merge.GetOpenConflicts() > 0)
    {
        std::wstring text = L"고르지 않은 충돌이 " + std::to_wstring(m_merge.GetOpenConflicts()) + L"곳 있습니다. 충돌 표시를 남긴 채 저장하시겠습니까?";
        if (MessageBoxW(m_host.GetWindow(), text.c_str(), L"AdvancedMerge", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES)
        {
            return false;
        }
    }

    SaveResult result = m_merge.Save(m_output, badLine);
    if (result == SAVE_CANNOT_ENCODE)
    {
        m_host.ShowError(L"결과의 " + std::to_wstring(badLine + 1) + L"번째 줄에 왼쪽 파일의 인코딩으로 저장할 수 없는 글자가 있습니다.");
        return false;
    }
    if (result != SAVE_OK)
    {
        m_host.ShowError(L"저장하지 못했습니다.\n" + m_output);
        return false;
    }
    m_modified = false;
    m_saved = true;
    m_host.SetMessage(L"저장했습니다  " + m_output);
    m_host.Redraw();
    return true;
}

bool CMergePage::CanClose()
{
    EndEdit(true);
    if (!m_modified)
    {
        return true;
    }

    std::wstring text = L"병합 결과를 저장하지 않았습니다. 저장하시겠습니까?\n" + GetTitle();
    int answer = MessageBoxW(m_host.GetWindow(), text.c_str(), L"AdvancedMerge", MB_YESNOCANCEL | MB_ICONQUESTION);
    if (answer == IDYES)
    {
        return Save();
    }
    return answer == IDNO;
}

std::wstring CMergePage::GetIssueText() const
{
    int open = m_merge.GetOpenConflicts();

    if (open > 0)
    {
        return L"충돌 " + std::to_wstring(m_merge.GetConflicts()) + L"곳 중 " + std::to_wstring(open) + L"곳 남음";
    }
    if (m_merge.GetConflicts() > 0)
    {
        return L"충돌 " + std::to_wstring(m_merge.GetConflicts()) + L"곳을 모두 골랐습니다";
    }
    return L"충돌이 없습니다";
}

std::wstring CMergePage::GetPositionText() const
{
    return L"원본  " + m_merge.GetBase().GetPath();
}
