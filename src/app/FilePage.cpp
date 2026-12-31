// CFilePage 의 구현

#include "FilePage.h"

#include "Recovery.h"

#include <thread>

#include "../core/Report.h"

#include <algorithm>

static const wchar_t ALL_FILES[] = L"모든 파일\0*.*\0";

static Side GetOther(Side side)
{
    if (side == SIDE_LEFT)
    {
        return SIDE_RIGHT;
    }
    return SIDE_LEFT;
}

// 비교가 이 시간(ms)보다 오래 걸리면 뒤쪽 스레드에 맡긴다
static const int QUICK_COMPARE = 4;

// 다른 프로그램이 파일을 바꿨을 때 코드 위에 나오는 알림 줄의 높이
static const float NOTICE_HEIGHT = 36.0f;

// 바뀐 파일을 읽지 못했을 때 0.1초 간격으로 다시 해 보는 횟수
static const int RELOAD_TRIES = 5;

CFilePage::CFilePage(IHost& host) : CPage(host), m_view(host.GetCanvas(), m_document, host.GetSettings())
{
    m_document.SetOptions(host.GetSettings().options);
}

CFilePage::~CFilePage()
{
    // 비교가 끝나기 전에 프로그램이 먼저 끝나면 스레드가 이미 사라진 것을 만지게 된다
    if (m_thread.joinable())
    {
        m_thread.join();
    }

    // 탭을 닫을 때는 저장할지 이미 물어보았으므로 복구할 것이 없다
    for (int side = SIDE_LEFT; side < SIDE_COUNT; ++side)
    {
        if (m_hasRecovery[side])
        {
            ClearRecovery(id, static_cast<Side>(side));
        }
    }
}

// 저장하지 않은 편집이 있으면 복구 파일에 적고, 없어졌으면 지운다
void CFilePage::UpdateRecovery()
{
    if (m_recoveryRevision == m_document.GetRevision())
    {
        return;
    }
    m_recoveryRevision = m_document.GetRevision();
    for (int i = SIDE_LEFT; i < SIDE_COUNT; ++i)
    {
        Side side = static_cast<Side>(i);
        const CTextFile& file = m_document.GetFile(side);
        if (m_document.IsModified(side) && !file.IsMemory() && !file.lines.empty())
        {
            TextPos end;
            end.line = static_cast<int>(file.lines.size()) - 1;
            end.column = static_cast<int>(file.lines.back().text.size());
            WriteRecovery(id, side, m_document.GetFile(SIDE_LEFT).GetPath(), m_document.GetFile(SIDE_RIGHT).GetPath(), m_document.GetText(side, TextPos(), end));
            m_hasRecovery[side] = true;
        }
        else if (m_hasRecovery[side])
        {
            ClearRecovery(id, side);
            m_hasRecovery[side] = false;
        }
    }
}

bool CFilePage::Restore(Side side, const std::wstring& text)
{
    const std::vector<TextLine>& lines = m_document.GetFile(side).lines;
    TextPos end;

    if (!m_document.IsOpen(side))
    {
        return false;
    }
    if (!lines.empty())
    {
        end.line = static_cast<int>(lines.size()) - 1;
        end.column = static_cast<int>(lines.back().text.size());
    }
    m_document.EditText(side, TextPos(), end, text, false);
    AfterChange();
    UpdateRecovery();
    return true;
}

CDocument& CFilePage::GetDocument()
{
    return m_document;
}

CCompareView& CFilePage::GetView()
{
    return m_view;
}

int CFilePage::GetRevision() const
{
    return m_document.GetRevision();
}

bool CFilePage::OpenSide(Side side, const std::wstring& path)
{
    std::wstring error;
    DWORD begin = GetTickCount();

    if (!m_document.Open(side, path, error))
    {
        m_host.ShowError(error);
        return false;
    }
    m_compareTime = static_cast<int>(GetTickCount() - begin);
    m_names[side].clear();
    m_pinLine = -1;
    m_view.SetPendingPin(SIDE_LEFT, -1);
    m_view.ResetPosition();
    AfterChange();
    return true;
}

bool CFilePage::OpenPair(const std::wstring& left, const std::wstring& right)
{
    bool ok = true;

    if (!left.empty() && !OpenSide(SIDE_LEFT, left))
    {
        ok = false;
    }
    if (!right.empty() && !OpenSide(SIDE_RIGHT, right))
    {
        ok = false;
    }
    return ok;
}

void CFilePage::OpenMemory(const std::wstring& name, const std::string& left, const std::string& right)
{
    m_document.OpenMemory(SIDE_LEFT, name, left);
    m_document.OpenMemory(SIDE_RIGHT, name, right);
    m_view.ResetPosition();
    AfterChange();
}

void CFilePage::SetNames(const std::wstring& left, const std::wstring& right)
{
    m_names[SIDE_LEFT] = left;
    m_names[SIDE_RIGHT] = right;
}

void CFilePage::GoToLine(int line)
{
    TextPos position;

    position.line = line - 1;
    m_view.SetCaret(m_view.GetFocusSide(), position, false);
    m_host.Redraw();
}

std::wstring CFilePage::GetTitle() const
{
    std::wstring names[SIDE_COUNT];

    for (int side = SIDE_LEFT; side < SIDE_COUNT; ++side)
    {
        names[side] = GetFileName(m_document.GetFile(static_cast<Side>(side)).GetPath());
    }
    if (names[SIDE_LEFT].empty() && names[SIDE_RIGHT].empty())
    {
        return L"새 비교";
    }
    if (names[SIDE_LEFT] == names[SIDE_RIGHT] || names[SIDE_RIGHT].empty())
    {
        return names[SIDE_LEFT];
    }
    if (names[SIDE_LEFT].empty())
    {
        return names[SIDE_RIGHT];
    }
    return names[SIDE_LEFT] + L" / " + names[SIDE_RIGHT];
}

IconId CFilePage::GetIcon() const
{
    return ICON_FILE;
}

bool CFilePage::IsModified() const
{
    return m_document.IsModified(SIDE_LEFT) || m_document.IsModified(SIDE_RIGHT);
}

bool CFilePage::GetPaths(std::wstring& left, std::wstring& right) const
{
    left = m_document.GetFile(SIDE_LEFT).GetPath();
    right = m_document.GetFile(SIDE_RIGHT).GetPath();
    if (!m_names[SIDE_LEFT].empty())
    {
        left = m_names[SIDE_LEFT];
    }
    if (!m_names[SIDE_RIGHT].empty())
    {
        right = m_names[SIDE_RIGHT];
    }
    return true;
}

void CFilePage::SetRect(const D2D1_RECT_F& rect)
{
    D2D1_RECT_F view = rect;

    m_rect = rect;
    if (m_changed[SIDE_LEFT] || m_changed[SIDE_RIGHT])
    {
        view.top += NOTICE_HEIGHT;
    }
    m_view.SetRect(view);
}

void CFilePage::Draw()
{
    m_view.Draw();
    if (m_changed[SIDE_LEFT] || m_changed[SIDE_RIGHT])
    {
        DrawNotice();
    }
}

// 질문 창 대신 알림 줄을 쓴다. Visual Studio 에서 고치는 동안 창이 튀어나와 입력을 가로채면 안 되기 때문이다.
void CFilePage::DrawNotice()
{
    CUi& ui = m_host.GetUi();
    CCanvas& canvas = m_host.GetCanvas();
    const Theme& theme = ui.GetTheme();
    D2D1_RECT_F bar = D2D1::RectF(m_rect.left, m_rect.top, m_rect.right, m_rect.top + NOTICE_HEIGHT);
    std::wstring text = L"다른 프로그램이 두 파일을 바꿨습니다.";

    if (!m_changed[SIDE_RIGHT])
    {
        text = L"다른 프로그램이 왼쪽 파일을 바꿨습니다.";
    }
    if (!m_changed[SIDE_LEFT])
    {
        text = L"다른 프로그램이 오른쪽 파일을 바꿨습니다.";
    }
    if (IsModified())
    {
        text += L" 다시 읽으면 저장하지 않은 편집이 사라집니다.";
    }

    canvas.FillRect(bar, theme.background);
    canvas.PushClip(bar);
    if (m_noticeAnim.IsRunning())
    {
        // 위에서 내려온다
        float move = m_noticeAnim.Get();
        bar.top += move;
        bar.bottom += move;
        canvas.RequestFrame();
    }
    canvas.FillRect(bar, theme.lineColor[DIFF_COLOR_MODIFIED]);
    canvas.FillRect(D2D1::RectF(bar.left, bar.top, bar.left + 4.0f, bar.bottom), theme.accent);
    canvas.DrawLine(bar.left, bar.bottom - 0.5f, bar.right, bar.bottom - 0.5f, theme.border, 1.0f);
    ui.Icon(ICON_REFRESH, bar.left + 14.0f, bar.top + 10.0f, theme.text);
    canvas.DrawText(text, D2D1::RectF(bar.left + 38.0f, bar.top, bar.right - 310.0f, bar.bottom), FONT_UI, 12.5f, TEXT_LEFT, theme.text);

    float right = bar.right - 10.0f;
    if (!IsModified())
    {
        ui.TextButton(D2D1::RectF(right - 116.0f, bar.top + 5.0f, right, bar.bottom - 5.0f), L"앞으로 자동으로", CMD_DISK_AUTO, 0);
        right -= 122.0f;
    }
    ui.TextButton(D2D1::RectF(right - 88.0f, bar.top + 5.0f, right, bar.bottom - 5.0f), L"그대로 두기", CMD_DISK_KEEP, 0);
    right -= 94.0f;
    ui.TextButton(D2D1::RectF(right - 80.0f, bar.top + 5.0f, right, bar.bottom - 5.0f), L"다시 읽기", CMD_DISK_RELOAD, 0, true, true);
    canvas.PopClip();
}

void CFilePage::DrawLine()
{
    m_view.DrawCurrentLine();
}

CFilePage::EditState CFilePage::GetEditState() const
{
    EditState state;

    state.shape = m_view.GetShape();
    state.modified = IsModified();
    state.canUndo = m_document.CanUndo();
    state.canRedo = m_document.CanRedo();
    return state;
}

// 줄 안의 글자만 바뀌었으면 그 줄만 그린다. 창 전체를 그리면 글자를 칠 때마다 밀린다.
void CFilePage::RedrawAfter(const EditState& before)
{
    EditState after = GetEditState();

    if (before.modified == after.modified && before.canUndo == after.canUndo && before.canRedo == after.canRedo && CCompareView::IsSameShape(before.shape, after.shape))
    {
        m_host.RedrawLine();
        return;
    }
    m_host.Redraw();
}

void CFilePage::OnSettings()
{
    m_document.SetOptions(m_host.GetSettings().options);
    m_view.ClearCache();
    m_view.Update();
}

// 내용이 바뀐 뒤 화면과 찾기 결과를 맞춘다
void CFilePage::AfterChange()
{
    m_view.Update();
    if (!m_findText.empty())
    {
        m_hits = m_document.Find(m_findText, m_findOptions);
    }
    m_hitRevision = m_document.GetRevision();
    m_view.SetHits(&m_hits);

    // 복구 파일은 손을 뗀 뒤 OnRest 에서 적는다. 디스크에 쓰는 동안 입력이 막히지 않게 하기 위해서다.
    m_host.StartRest();
    m_host.Redraw();
}

// 화살표를 Ctrl 과 함께 누르면 받는 쪽 줄을 지우지 않고 뒤에 덧붙인다
static int IsAppend()
{
    return static_cast<int>(GetKeyState(VK_CONTROL) < 0);
}

bool CFilePage::OnMouseDown(float x, float y, int clicks, bool shift)
{
    ViewAction action = m_view.OnMouseDown(x, y, clicks, shift);

    if (action == VIEW_ACTION_COPY_TO_LEFT)
    {
        OnCommand(CMD_COPY_LEFT, IsAppend());
        return true;
    }
    if (action == VIEW_ACTION_COPY_TO_RIGHT)
    {
        OnCommand(CMD_COPY_RIGHT, IsAppend());
        return true;
    }
    return action == VIEW_ACTION_REDRAW;
}

bool CFilePage::OnMouseMove(float x, float y, bool pressed)
{
    return m_view.OnMouseMove(x, y, pressed) != VIEW_ACTION_NONE;
}

void CFilePage::OnMouseUp()
{
    m_view.OnMouseUp();
}

void CFilePage::OnWheel(float notches, bool sideways)
{
    if (sideways)
    {
        m_view.ScrollSide(-notches * 60.0f);
        return;
    }
    m_view.ScrollBy(-notches * 3.0f);
}

static void AddItem(HMENU menu, int command, const wchar_t* text, bool enabled)
{
    UINT flags = MF_STRING;

    if (!enabled)
    {
        flags |= MF_GRAYED;
    }
    AppendMenuW(menu, flags, command, text);
}

void CFilePage::OnContextMenu(float x, float y)
{
    Side side = SIDE_LEFT;

    if (!m_view.SelectAt(x, y, side))
    {
        return;
    }
    m_host.Redraw();

    HMENU menu = CreatePopupMenu();
    AddItem(menu, CMD_COPY_RIGHT, L"이 차이를 오른쪽으로 복사\tAlt+→", IsEnabled(CMD_COPY_RIGHT));
    AddItem(menu, CMD_COPY_LEFT, L"이 차이를 왼쪽으로 복사\tAlt+←", IsEnabled(CMD_COPY_LEFT));

    int begin = 0;
    int end = 0;
    std::wstring lines = L"이 줄만";
    m_view.GetSelectedRows(begin, end);
    if (m_view.HasSelection() && end - begin > 1)
    {
        lines = L"고른 " + std::to_wstring(end - begin) + L"줄만";
    }
    AddItem(menu, CMD_COPY_ROWS_RIGHT, (lines + L" 오른쪽으로 복사\tAlt+Shift+→").c_str(), IsEnabled(CMD_COPY_ROWS_RIGHT));
    AddItem(menu, CMD_COPY_ROWS_LEFT, (lines + L" 왼쪽으로 복사\tAlt+Shift+←").c_str(), IsEnabled(CMD_COPY_ROWS_LEFT));
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AddItem(menu, CMD_CUT, L"잘라내기\tCtrl+X", IsEnabled(CMD_CUT));
    AddItem(menu, CMD_COPY, L"복사\tCtrl+C", true);
    AddItem(menu, CMD_PASTE, L"붙여넣기\tCtrl+V", IsEnabled(CMD_PASTE));
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    if (m_pinLine >= 0 && side != m_pinSide)
    {
        AddItem(menu, CMD_PIN_LINE, L"먼저 고른 줄과 맞추기\tCtrl+M", true);
    }
    else
    {
        AddItem(menu, CMD_PIN_LINE, L"맞출 줄로 고르기\tCtrl+M", true);
    }
    AddItem(menu, CMD_CLEAR_PINS, L"줄 맞춤 모두 풀기", true);
    if (GetMergeAtCaret() != 0)
    {
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AddItem(menu, CMD_LOG_REVERT, L"여기 합친 것만 되돌리기", true);
        AddItem(menu, CMD_LOG_CONFIRM, L"여기 합친 것 확인함", true);
    }
    OnCommand(m_host.ShowMenu(menu), 0);
}

bool CFilePage::IsLocked()
{
    if (m_host.GetSettings().editLock)
    {
        m_host.SetMessage(L"편집이 잠겨 있습니다. 자물쇠를 눌러 풀 수 있습니다 (Ctrl+L)");
        return true;
    }
    return false;
}

bool CFilePage::OnKey(WPARAM key, bool control, bool shift)
{
    EditState before = GetEditState();

    int revision = m_document.GetRevision();
    if (!HandleKey(key, control, shift))
    {
        return false;
    }
    m_caretMoved = revision == m_document.GetRevision();
    RedrawAfter(before);
    return true;
}

bool CFilePage::HandleKey(WPARAM key, bool control, bool shift)
{
    if (m_view.OnKey(key, control, shift))
    {
        return true;
    }
    if (key == VK_ESCAPE && m_view.HasSelection())
    {
        m_view.SetCaret(m_view.GetFocusSide(), m_view.GetCaret(), false);
        return true;
    }
    if (key == VK_BACK || key == VK_DELETE)
    {
        if (!IsLocked() && m_document.IsOpen(m_view.GetFocusSide()))
        {
            m_view.DeleteText(key == VK_DELETE, control);
        }
        return true;
    }
    return false;
}

void CFilePage::OnChar(wchar_t c)
{
    m_caretMoved = false;
    if (c < L' ' && c != L'\r' && c != L'\t')
    {
        return;
    }
    if (!m_document.IsOpen(m_view.GetFocusSide()) || IsLocked())
    {
        return;
    }
    if (c != L'\r')
    {
        EditState before = GetEditState();
        m_view.InsertText(std::wstring(1, c), true);
        RedrawAfter(before);
        return;
    }

    // 새 줄은 윗줄의 들여쓰기를 이어받는다
    std::wstring text = L"\n";
    TextPos caret = m_view.GetCaret();
    const std::vector<TextLine>& lines = m_document.GetFile(m_view.GetFocusSide()).lines;
    if (caret.line >= 0 && caret.line < static_cast<int>(lines.size()))
    {
        const std::wstring& line = lines[caret.line].text;
        int count = std::min(caret.column, static_cast<int>(line.size()));
        for (int i = 0; i < count && (line[i] == L' ' || line[i] == L'\t'); ++i)
        {
            text.push_back(line[i]);
        }
    }
    m_view.InsertText(text, false);
    m_host.Redraw();
}

void CFilePage::OnFocus(bool focused)
{
    m_view.SetFocused(focused);
}

bool CFilePage::OnBlink()
{
    m_view.BlinkCaret();
    if (m_view.GetShape().covered)
    {
        m_host.Redraw();
        return false;
    }
    return true;
}

// 글자를 치는 동안에는 그 줄만 갱신하고, 잠깐 멈추면 전체를 다시 맞춘다
void CFilePage::OnIdle()
{
    if (m_document.NeedsCompare() && m_document.GetCompareTime() > QUICK_COMPARE)
    {
        StartCompare();
        return;
    }
    if (m_document.NeedsCompare() || m_hitRevision != m_document.GetRevision())
    {
        m_document.CompareNow();
        m_compareTime = m_document.GetCompareTime();
        AfterChange();
    }
    if (m_caretMoved)
    {
        std::wstring before = m_view.GetSymbol();
        m_caretMoved = false;
        m_view.MarkSymbol();
        if (before != m_view.GetSymbol())
        {
            m_host.Redraw();
        }
    }
}

// 뒤쪽 스레드에서 비교한다. 화면은 그동안에도 입력을 받는다.
void CFilePage::StartCompare()
{
    if (m_job != nullptr)
    {
        return;
    }
    if (m_thread.joinable())
    {
        // 앞의 비교는 결과를 이미 받았으므로 바로 끝난다
        m_thread.join();
    }
    m_job = m_document.BeginCompare();
    m_thread = std::thread(RunCompareThread, m_job, m_host.GetWindow(), id);
}

void CFilePage::RunCompareThread(std::shared_ptr<CompareJob> job, HWND window, int page)
{
    // 화면이 먼저 닫혀도 되도록 복사해 온 내용만 만지고, 끝나면 메시지로 알린다
    CDocument::RunCompare(*job);
    PostMessageW(window, WM_PAGE_RESULT, page, 0);
}

void CFilePage::OnResult()
{
    std::shared_ptr<CompareJob> job = m_job;

    if (job == nullptr)
    {
        return;
    }
    m_job.reset();
    if (m_document.FinishCompare(*job))
    {
        m_compareTime = job->time;
        AfterChange();
    }
    else if (m_document.NeedsCompare())
    {
        // 비교하는 동안 또 고쳤다
        StartCompare();
    }
}

void CFilePage::OnRest()
{
    UpdateRecovery();
}

bool CFilePage::GetCaretRect(D2D1_RECT_F& rect) const
{
    return m_view.GetCaretRect(rect);
}

void CFilePage::CopyToClipboard()
{
    std::wstring text;
    TextPos begin;
    TextPos end;

    m_view.GetSelection(begin, end);
    if (!m_view.HasSelection())
    {
        // 고른 글자가 없으면 줄 전체를 복사한다
        begin.column = 0;
        end.column = 1000000;
    }
    text = m_document.GetText(m_view.GetFocusSide(), begin, end);
    if (!m_view.HasSelection())
    {
        text += L"\r\n";
    }

    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, (text.size() + 1) * sizeof(wchar_t));
    if (memory == nullptr)
    {
        return;
    }
    memcpy(GlobalLock(memory), text.c_str(), (text.size() + 1) * sizeof(wchar_t));
    GlobalUnlock(memory);
    if (!OpenClipboard(m_host.GetWindow()))
    {
        GlobalFree(memory);
        return;
    }
    EmptyClipboard();
    SetClipboardData(CF_UNICODETEXT, memory);
    CloseClipboard();
}

void CFilePage::Paste()
{
    std::wstring text;

    if (!OpenClipboard(m_host.GetWindow()))
    {
        return;
    }
    HANDLE data = GetClipboardData(CF_UNICODETEXT);
    if (data != nullptr)
    {
        // 다른 프로그램이 넣은 것이라 잠그지 못하거나 끝에 널 글자가 없을 수 있다
        const wchar_t* locked = static_cast<const wchar_t*>(GlobalLock(data));
        if (locked != nullptr)
        {
            text.assign(locked, wcsnlen(locked, GlobalSize(data) / sizeof(wchar_t)));
            GlobalUnlock(data);
        }
    }
    CloseClipboard();
    if (!text.empty())
    {
        m_view.InsertText(text, false);
    }
}

// 방금 복사가 일어났으면 그 줄이 날아가는 모습을 보여 준다
void CFilePage::ShowCopy(int revisionBefore)
{
    Side side = SIDE_LEFT;
    int begin = 0;
    int end = 0;

    m_view.Update();
    if (m_document.GetRevision() != revisionBefore && m_document.GetLastMerge(side, begin, end))
    {
        m_view.StartCopy(side, begin, end);
    }
}

// 커서가 있는 줄에 달린 기록의 번호. 없으면 0
int CFilePage::GetMergeAtCaret() const
{
    const std::vector<TextLine>& lines = m_document.GetFile(m_view.GetFocusSide()).lines;
    int line = m_view.GetCaret().line;

    if (!m_host.GetSettings().mergeLog || line < 0 || line >= static_cast<int>(lines.size()))
    {
        return 0;
    }
    if (m_document.IsMergeShown(lines[line].mark))
    {
        return lines[line].mark;
    }
    if (m_document.IsMergeShown(std::abs(lines[line].cut)))
    {
        return std::abs(lines[line].cut);
    }
    return 0;
}

// 합치기 전의 파일과 지금 내용을 새 탭에서 나란히 본다
void CFilePage::CompareWithBefore(Side side)
{
    std::string before;
    std::string now;
    int badLine = 0;

    if (!m_document.ReadBeforeMerge(side, before) || !m_document.GetFile(side).Encode(now, badLine))
    {
        m_host.ShowError(L"합치기 전의 내용을 읽지 못했습니다.");
        return;
    }

    std::wstring name = GetFileName(m_document.GetFile(side).GetPath());
    std::wstring beforeName = L"merge 전  " + name;
    std::wstring nowName = L"지금  " + name;
    if (m_host.GetSettings().newLeft)
    {
        std::swap(before, now);
        std::swap(beforeName, nowName);
    }
    m_host.OpenMemoryPair(m_document.GetFile(side).GetPath(), before, now, beforeName, nowName);
}

void CFilePage::CopyRows(Side from)
{
    int begin = 0;
    int end = 0;

    m_document.CompareNow();
    m_view.Update();
    m_view.GetSelectedRows(begin, end);

    bool single = !m_view.HasSelection();
    int revision = m_document.GetRevision();
    m_document.CopyRows(begin, end, from);
    ShowCopy(revision);
    if (single)
    {
        // 다음 다른 줄로 옮겨 두면 같은 단추를 이어 눌러 한 줄씩 합칠 수 있다
        m_view.GoToDifferentRow(begin);
    }
}

// 한쪽 줄을 고른 뒤 반대쪽 줄에서 다시 부르면 둘을 맞춘다
void CFilePage::PinLine()
{
    Side side = m_view.GetFocusSide();
    int line = m_view.GetCaret().line;

    if (m_pinLine < 0 || m_pinSide == side)
    {
        m_pinSide = side;
        m_pinLine = line;
        m_view.SetPendingPin(side, line);
        m_host.SetMessage(L"반대쪽에서 맞출 줄에 커서를 두고 Ctrl+M 을 누르십시오");
        return;
    }

    if (side == SIDE_RIGHT)
    {
        m_document.TogglePin(m_pinLine, line);
    }
    else
    {
        m_document.TogglePin(line, m_pinLine);
    }
    m_pinLine = -1;
    m_view.SetPendingPin(SIDE_LEFT, -1);
    m_host.SetMessage(L"두 줄을 맞췄습니다. 같은 줄에서 다시 하면 풀립니다");
}

void CFilePage::ChooseEncoding(Side side)
{
    static const wchar_t* const names[] = { L"UTF-8", L"UTF-8 BOM", L"UTF-16 LE", L"UTF-16 BE", L"CP949" };
    const int READ_AS = 100;
    HMENU menu = CreatePopupMenu();
    std::wstring error;

    AppendMenuW(menu, MF_STRING, READ_AS + ENCODING_UTF8, L"UTF-8로 다시 읽기");
    AppendMenuW(menu, MF_STRING, READ_AS + ENCODING_CP949, L"CP949로 다시 읽기");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    for (int i = ENCODING_UTF8; i <= ENCODING_CP949; ++i)
    {
        std::wstring text = std::wstring(names[i]) + L"로 저장하기";
        AppendMenuW(menu, MF_STRING, i + 1, text.c_str());
    }

    int choice = m_host.ShowMenu(menu);
    if (choice >= READ_AS)
    {
        if (m_document.IsModified(side) && !CanClose())
        {
            return;
        }
        if (!m_document.ReloadAs(side, static_cast<TextEncoding>(choice - READ_AS), error))
        {
            m_host.ShowError(error);
        }
        AfterChange();
        return;
    }
    if (choice > 0)
    {
        // 저장하지 못했으면 원래 인코딩으로 되돌린다. 그대로 두면 다음 저장이 다른 형식이 된다.
        TextEncoding before = m_document.GetFile(side).GetEncoding();
        m_document.GetFile(side).SetEncoding(static_cast<TextEncoding>(choice - 1));
        if (!SaveSide(side))
        {
            m_document.GetFile(side).SetEncoding(before);
        }
        AfterChange();
    }
}

// 덮어쓰기 전의 파일을 남긴다. 같은 파일은 최근 것 몇 개만 둔다.
void CFilePage::BackUp(const std::wstring& path) const
{
    const size_t MAX_BACKUPS = 10;
    std::wstring folder = GetDataFolder() + L"\\backup";
    std::wstring name = GetFileName(path);
    SYSTEMTIME now = {};
    wchar_t stamp[32] = {};
    std::vector<std::wstring> old;
    WIN32_FIND_DATAW data = {};

    CreateDirectoryW(folder.c_str(), nullptr);
    GetLocalTime(&now);
    swprintf(stamp, 32, L".%04d%02d%02d-%02d%02d%02d", now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond);
    CopyFileW(path.c_str(), (folder + L"\\" + name + stamp).c_str(), FALSE);

    HANDLE find = FindFirstFileW((folder + L"\\" + name + L".*-*").c_str(), &data);
    if (find == INVALID_HANDLE_VALUE)
    {
        return;
    }
    do
    {
        old.push_back(data.cFileName);
    }
    while (FindNextFileW(find, &data));
    FindClose(find);

    std::sort(old.begin(), old.end());
    for (size_t i = 0; i + MAX_BACKUPS < old.size(); ++i)
    {
        DeleteFileW((folder + L"\\" + old[i]).c_str());
    }
}

bool CFilePage::SaveSide(Side side)
{
    CTextFile& file = m_document.GetFile(side);
    int badLine = 0;

    if (file.IsMemory())
    {
        std::wstring path = AskSaveFile(m_host.GetWindow(), GetFileName(file.GetPath()), ALL_FILES);
        if (path.empty())
        {
            return false;
        }
        file.SetPath(path);
        m_names[side].clear();
    }
    else if (file.IsChangedOnDisk())
    {
        std::wstring text = L"다른 프로그램이 이 파일을 바꿨습니다. 덮어쓰시겠습니까?\n" + file.GetPath();
        if (MessageBoxW(m_host.GetWindow(), text.c_str(), L"AdvancedMerge", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES)
        {
            return false;
        }
    }
    if (m_host.GetSettings().makeBackup)
    {
        BackUp(file.GetPath());
    }

    SaveResult result = m_document.Save(side, badLine);
    if (result == SAVE_CANNOT_ENCODE)
    {
        TextPos position;
        position.line = badLine;
        m_view.SetCaret(side, position, false);
        m_host.ShowError(std::to_wstring(badLine + 1) + L"번째 줄에 " + file.GetEncodingName() + L"로 저장할 수 없는 글자가 있습니다.\n파일은 바뀌지 않았습니다.\n" + file.GetPath());
        return false;
    }
    if (result == SAVE_WRITE_FAILED)
    {
        m_host.ShowError(L"저장하지 못했습니다. 읽기 전용이거나 다른 프로그램이 쓰고 있는지 확인해 주십시오.\n" + file.GetPath());
        return false;
    }
    m_recoveryRevision = -1;
    UpdateRecovery();
    UpdateDiskState();
    m_host.SetMessage(L"저장했습니다 (" + file.GetEncodingName() + L")  " + file.GetPath());
    return true;
}

void CFilePage::SaveAs(Side side)
{
    CTextFile& file = m_document.GetFile(side);
    std::wstring old = file.GetPath();
    std::wstring path = AskSaveFile(m_host.GetWindow(), old, ALL_FILES);

    if (path.empty())
    {
        return;
    }
    file.SetPath(path);
    file.RememberDiskTime();
    if (!SaveSide(side))
    {
        file.SetPath(old);
        file.RememberDiskTime();
    }
    m_names[side].clear();
}

bool CFilePage::CanClose()
{
    if (!IsModified())
    {
        return true;
    }

    std::wstring text = L"저장하지 않은 변경이 있습니다. 저장하시겠습니까?\n" + GetTitle();
    int answer = MessageBoxW(m_host.GetWindow(), text.c_str(), L"AdvancedMerge", MB_YESNOCANCEL | MB_ICONQUESTION);
    if (answer == IDYES)
    {
        for (int side = SIDE_LEFT; side < SIDE_COUNT; ++side)
        {
            if (m_document.IsModified(static_cast<Side>(side)) && !SaveSide(static_cast<Side>(side)))
            {
                return false;
            }
        }
        return true;
    }
    return answer == IDNO;
}

// 디스크의 파일이 읽어 둔 것과 다른지 다시 확인하고, 알림 줄이 나오거나 사라지면 자리를 맞춘다
void CFilePage::UpdateDiskState()
{
    bool before = m_changed[SIDE_LEFT] || m_changed[SIDE_RIGHT];

    for (int i = SIDE_LEFT; i < SIDE_COUNT; ++i)
    {
        Side side = static_cast<Side>(i);
        m_changed[side] = m_document.IsOpen(side) && m_document.GetFile(side).IsChangedOnDisk();
    }

    bool after = m_changed[SIDE_LEFT] || m_changed[SIDE_RIGHT];
    if (after && !before && m_host.GetSettings().motion != MOTION_OFF)
    {
        m_noticeAnim.Start(-NOTICE_HEIGHT, 0.0f, 360.0f, EASE_SPRING);
    }
    if (after != before)
    {
        SetRect(m_rect);
    }
    if (after || before)
    {
        m_host.Redraw();
    }
}

// 다른 프로그램이 아직 저장하는 중이면 잠깐 읽을 수 없다. 조금 기다리며 다시 해 본다.
bool CFilePage::ReloadChanged()
{
    std::wstring error;
    bool loaded = m_document.Reload(error);

    for (int i = 0; i < RELOAD_TRIES && !loaded; ++i)
    {
        Sleep(100);
        loaded = m_document.Reload(error);
    }
    if (loaded)
    {
        m_host.SetMessage(L"다른 프로그램이 저장한 내용을 다시 읽었습니다");
        AfterChange();
    }
    else
    {
        m_host.SetMessage(L"바뀐 파일을 아직 읽을 수 없습니다. 앞서 읽은 내용을 그대로 보여 줍니다");
    }
    UpdateDiskState();
    return loaded;
}

// 창으로 돌아왔거나, 옆에 띄워 둔 동안 다른 프로그램이 파일을 바꿨을 때 불린다
void CFilePage::OnActivate()
{
    UpdateDiskState();
    if ((m_changed[SIDE_LEFT] || m_changed[SIDE_RIGHT]) && m_host.GetSettings().autoReload && !IsModified())
    {
        ReloadChanged();
    }
}

void CFilePage::SetFind(const std::wstring& text, const FindOptions& options)
{
    m_findText = text;
    m_findOptions = options;
    m_hits.clear();
    if (!text.empty())
    {
        m_hits = m_document.Find(text, options);
    }
    m_hitRevision = m_document.GetRevision();
    m_view.SetHits(&m_hits);
    m_host.Redraw();
}

const std::vector<FindHit>& CFilePage::GetHits() const
{
    return m_hits;
}

void CFilePage::GoToHit(int index)
{
    if (index < 0 || index >= static_cast<int>(m_hits.size()))
    {
        return;
    }

    const FindHit hit = m_hits[index];
    m_view.SetCaret(hit.side, { hit.line, hit.column }, false);
    m_view.SetCaret(hit.side, { hit.line, hit.column + hit.length }, true);
    m_host.Redraw();
}

void CFilePage::ReplaceOne(const std::wstring& to)
{
    TextPos begin;
    TextPos end;

    if (IsLocked())
    {
        return;
    }
    m_view.GetSelection(begin, end);
    for (const FindHit& hit : m_hits)
    {
        if (hit.side == m_view.GetFocusSide() && hit.line == begin.line && hit.column == begin.column && begin.line == end.line && hit.column + hit.length == end.column)
        {
            m_view.InsertText(to, false);
            break;
        }
    }
    AfterChange();
    OnCommand(CMD_FIND_NEXT, 0);
}

int CFilePage::ReplaceAll(const std::wstring& to)
{
    if (IsLocked())
    {
        return 0;
    }

    int count = m_document.ReplaceAll(m_view.GetFocusSide(), m_findText, to, m_findOptions);
    AfterChange();
    return count;
}

bool CFilePage::IsEnabled(int command) const
{
    bool both = m_document.IsOpen(SIDE_LEFT) && m_document.IsOpen(SIDE_RIGHT);
    bool unlocked = !m_host.GetSettings().editLock;

    switch (command)
    {
    case CMD_SAVE:
        return IsModified();
    case CMD_UNDO:
        return m_document.CanUndo();
    case CMD_REDO:
        return m_document.CanRedo();
    case CMD_CUT:
    case CMD_PASTE:
    case CMD_REPLACE_ONE:
    case CMD_REPLACE_ALL:
        return unlocked && m_document.IsOpen(m_view.GetFocusSide());
    case CMD_PREVIOUS:
    case CMD_NEXT:
        return m_document.GetDiffCount() > 0;
    case CMD_COPY_LEFT:
    case CMD_COPY_RIGHT:
        return m_view.GetCurrentHunk() >= 0;
    case CMD_COPY_ALL_LEFT:
    case CMD_COPY_ALL_RIGHT:
    case CMD_COPY_MINOR_LEFT:
    case CMD_COPY_MINOR_RIGHT:
        return both && !m_document.GetHunks().empty();
    case CMD_COPY_ROWS_LEFT:
    case CMD_COPY_ROWS_RIGHT:
        return both && m_view.CanCopyRows();
    case CMD_REPORT:
    case CMD_PIN_LINE:
    case CMD_CLEAR_PINS:
        return both;
    case CMD_SAVE_AS_LEFT:
        return m_document.IsOpen(SIDE_LEFT);
    case CMD_SAVE_AS_RIGHT:
        return m_document.IsOpen(SIDE_RIGHT);
    case CMD_COPY:
    case CMD_SELECT_ALL:
    case CMD_FIND_NEXT:
    case CMD_FIND_PREVIOUS:
    case CMD_GOTO_LINE:
    case CMD_SWAP:
    case CMD_RELOAD:
    case CMD_ENCODING:
    case CMD_DISK_RELOAD:
    case CMD_DISK_KEEP:
    case CMD_DISK_AUTO:
    case CMD_LOG_CONFIRM_ALL:
    case CMD_LOG_REVERT:
    case CMD_LOG_CONFIRM:
    case CMD_LOG_COMPARE:
        return true;
    default:
        return false;
    }
}

bool CFilePage::OnCommand(int command, int value)
{
    Side side = m_view.GetFocusSide();
    TextPos caret;
    std::wstring error;
    int revision = 0;

    if (!IsEnabled(command))
    {
        return false;
    }
    switch (command)
    {
    case CMD_SAVE:
        for (int i = SIDE_LEFT; i < SIDE_COUNT; ++i)
        {
            if (m_document.IsModified(static_cast<Side>(i)) && !SaveSide(static_cast<Side>(i)))
            {
                break;
            }
        }
        break;
    case CMD_SAVE_AS_LEFT:
        SaveAs(SIDE_LEFT);
        break;
    case CMD_SAVE_AS_RIGHT:
        SaveAs(SIDE_RIGHT);
        break;
    case CMD_REPORT:
    {
        std::wstring path = AskSaveFile(m_host.GetWindow(), L"비교 보고서.html", L"HTML 파일\0*.html\0");
        if (!path.empty() && !SaveFileReport(m_document, path, m_host.GetSettings().newLeft))
        {
            m_host.ShowError(L"보고서를 저장하지 못했습니다.\n" + path);
        }
        break;
    }
    case CMD_UNDO:
        if (m_document.Undo(side, caret))
        {
            m_view.Update();
            m_view.SetCaret(side, caret, false);
        }
        break;
    case CMD_REDO:
        if (m_document.Redo(side, caret))
        {
            m_view.Update();
            m_view.SetCaret(side, caret, false);
        }
        break;
    case CMD_CUT:
        CopyToClipboard();
        m_view.DeleteText(true, false);
        break;
    case CMD_COPY:
        CopyToClipboard();
        return true;
    case CMD_PASTE:
        Paste();
        break;
    case CMD_SELECT_ALL:
        m_view.SelectAll();
        break;
    case CMD_FIND_NEXT:
    case CMD_FIND_PREVIOUS:
    {
        // 커서가 있는 쪽을 먼저 돌고, 끝까지 가면 반대쪽으로 넘어간다
        TextPos begin;
        TextPos end;
        int count = static_cast<int>(m_hits.size());
        int target = -1;

        m_view.GetSelection(begin, end);
        for (int i = 0; i < count; ++i)
        {
            const FindHit& hit = m_hits[i];
            bool isAfter = hit.side > side || (hit.side == side && (hit.line > begin.line || (hit.line == begin.line && hit.column > begin.column)));
            bool isBefore = hit.side < side || (hit.side == side && (hit.line < begin.line || (hit.line == begin.line && hit.column < begin.column)));

            if (command == CMD_FIND_NEXT && isAfter && target < 0)
            {
                target = i;
            }
            if (command == CMD_FIND_PREVIOUS && isBefore)
            {
                target = i;
            }
        }
        if (target < 0 && count > 0)
        {
            target = 0;
            if (command == CMD_FIND_PREVIOUS)
            {
                target = count - 1;
            }
        }
        if (target < 0)
        {
            m_host.SetMessage(L"찾는 글자가 없습니다");
            return true;
        }
        GoToHit(target);
        m_host.SetMessage(L"찾은 곳 " + std::to_wstring(count) + L"개 중 " + std::to_wstring(target + 1) + L"번째");
        return true;
    }
    case CMD_GOTO_LINE:
    {
        std::wstring text = std::to_wstring(m_view.GetCaret().line + 1);
        if (AskText(m_host.GetWindow(), L"줄로 이동", L"줄 번호", text))
        {
            GoToLine(_wtoi(text.c_str()));
        }
        return true;
    }
    case CMD_PREVIOUS:
        m_document.CompareNow();
        m_view.Update();
        m_view.GoToPrevious();
        break;
    case CMD_NEXT:
        m_document.CompareNow();
        m_view.Update();
        m_view.GoToNext();
        break;
    case CMD_COPY_LEFT:
        revision = m_document.GetRevision();
        m_document.CopyHunk(m_view.GetCurrentHunk(), SIDE_RIGHT, value != 0);
        ShowCopy(revision);
        break;
    case CMD_COPY_RIGHT:
        revision = m_document.GetRevision();
        m_document.CopyHunk(m_view.GetCurrentHunk(), SIDE_LEFT, value != 0);
        ShowCopy(revision);
        break;
    case CMD_COPY_ROWS_LEFT:
        CopyRows(SIDE_RIGHT);
        break;
    case CMD_COPY_ROWS_RIGHT:
        CopyRows(SIDE_LEFT);
        break;
    case CMD_COPY_ALL_LEFT:
    case CMD_COPY_ALL_RIGHT:
    {
        std::wstring text = L"차이 " + std::to_wstring(m_document.GetHunks().size()) + L"곳을 모두 복사합니다. 되돌리기 한 번으로 취소할 수 있습니다.";
        if (MessageBoxW(m_host.GetWindow(), text.c_str(), L"AdvancedMerge", MB_OKCANCEL | MB_ICONQUESTION) != IDOK)
        {
            return true;
        }
        Side from = SIDE_LEFT;
        if (command == CMD_COPY_ALL_LEFT)
        {
            from = SIDE_RIGHT;
        }
        m_document.CopyAll(from, false);
        break;
    }
    case CMD_COPY_MINOR_LEFT:
        m_document.CopyAll(SIDE_RIGHT, true);
        break;
    case CMD_COPY_MINOR_RIGHT:
        m_document.CopyAll(SIDE_LEFT, true);
        break;
    case CMD_PIN_LINE:
        PinLine();
        break;
    case CMD_CLEAR_PINS:
        m_pinLine = -1;
        m_view.SetPendingPin(SIDE_LEFT, -1);
        m_document.ClearPins();
        break;
    case CMD_SWAP:
        m_document.SwapSides();
        std::swap(m_names[SIDE_LEFT], m_names[SIDE_RIGHT]);
        m_view.Update();
        m_view.SetCaret(GetOther(side), m_view.GetCaret(), false);
        std::swap(m_changed[SIDE_LEFT], m_changed[SIDE_RIGHT]);
        m_view.StartSwap();
        break;
    case CMD_LOG_REVERT:
        if (value == 0)
        {
            value = GetMergeAtCaret();
        }
        if (!m_document.RevertMerge(value))
        {
            m_host.SetMessage(L"넣은 뒤에 고쳤거나 찾을 수 없어 되돌리지 않았습니다. merge 전과 비교에서 직접 옮기십시오");
            return true;
        }
        m_host.SetMessage(L"합친 것 하나를 되돌렸습니다. Ctrl+Z 로 취소할 수 있습니다");
        break;
    case CMD_LOG_CONFIRM:
        if (value == 0)
        {
            value = GetMergeAtCaret();
        }
        m_document.ConfirmMerge(value);
        m_host.Redraw();
        return true;
    case CMD_LOG_CONFIRM_ALL:
        m_document.ConfirmAllMerges();
        m_host.Redraw();
        return true;
    case CMD_LOG_COMPARE:
        CompareWithBefore(static_cast<Side>(value));
        return true;
    case CMD_DISK_AUTO:
        m_host.GetSettings().autoReload = true;
        ReloadChanged();
        return true;
    case CMD_DISK_RELOAD:
        ReloadChanged();
        return true;
    case CMD_DISK_KEEP:
        m_document.GetFile(SIDE_LEFT).RememberDiskTime();
        m_document.GetFile(SIDE_RIGHT).RememberDiskTime();
        UpdateDiskState();
        return true;
    case CMD_RELOAD:
        if (!CanClose())
        {
            return true;
        }
        if (!m_document.GetFile(SIDE_LEFT).IsMemory() && !m_document.GetFile(SIDE_RIGHT).IsMemory() && !m_document.Reload(error))
        {
            m_host.ShowError(error);
        }
        UpdateDiskState();
        break;
    case CMD_ENCODING:
        ChooseEncoding(static_cast<Side>(value));
        break;
    }
    AfterChange();
    return true;
}

std::wstring CFilePage::GetIssueText() const
{
    if (!m_document.IsOpen(SIDE_LEFT) || !m_document.IsOpen(SIDE_RIGHT))
    {
        return L"반대쪽 파일을 여십시오";
    }

    int count = m_document.GetDiffCount();
    int ignored = static_cast<int>(m_document.GetHunks().size()) - count;
    std::wstring text;

    if (count > 0)
    {
        text = L"차이 " + std::to_wstring(count) + L"곳";
    }
    else
    {
        const CTextFile& a = m_document.GetFile(SIDE_LEFT);
        const CTextFile& b = m_document.GetFile(SIDE_RIGHT);

        // 글자는 같고 인코딩이나 줄바꿈만 다른 경우를 놓치지 않게 알린다
        text = L"두 파일이 같습니다";
        if (a.GetEncodingName() != b.GetEncodingName() || a.GetEndingName() != b.GetEndingName())
        {
            text = L"글자는 같고 인코딩 또는 줄바꿈 형식이 다릅니다";
        }
    }
    if (ignored > 0)
    {
        text += L"   무시한 차이 " + std::to_wstring(ignored) + L"곳";
    }
    int broken = m_document.GetFile(SIDE_LEFT).GetEscapeCount() + m_document.GetFile(SIDE_RIGHT).GetEscapeCount();
    if (broken > 0)
    {
        text += L"   읽을 수 없는 글자 " + std::to_wstring(broken) + L"개(원래대로 저장)";
    }
    if (!m_view.GetSymbol().empty())
    {
        std::wstring name = m_view.GetSymbol();
        if (m_view.IsFunctionSymbol())
        {
            name += L"()";
        }
        text += L"   " + name + L"  왼쪽 " + std::to_wstring(m_view.GetSymbolCount(SIDE_LEFT)) + L", 오른쪽 " + std::to_wstring(m_view.GetSymbolCount(SIDE_RIGHT));
    }
    return text;
}

std::wstring CFilePage::GetPositionText() const
{
    TextPos caret = m_view.GetCaret();

    return L"줄 " + std::to_wstring(caret.line + 1) + L"   열 " + std::to_wstring(caret.column + 1) + L"   비교 " + std::to_wstring(m_compareTime) + L"ms";
}
