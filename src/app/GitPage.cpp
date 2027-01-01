// CGitPage 의 화면 부분. Git 에 일을 시키는 부분은 GitAction.cpp 에 있다.

#include "GitPage.h"

#include "../core/GitSetup.h"

#include <algorithm>
#include <cmath>
#include <cstring>

static const float BRANCH_WIDTH = 220.0f;
static const float LANE_WIDTH = 13.0f;
static const float NOTICE_HEIGHT = 32.0f;
static const float TOOL_HEIGHT = 30.0f;
static const float COMMIT_BOX = 172.0f;
static const float MESSAGE_BOX = 104.0f;
static const float SPLIT_GRIP = 4.0f;

// 이보다 오래 걸릴 때만 읽는 중이라고 알린다. 금방 끝나는 일에 글자가 번쩍이면 어지럽다.
static const ULONGLONG SHOW_WAIT = 300;

CGitPage::CGitPage(IHost& host) : CPage(host), m_patchView(host.GetUi(), host.GetSettings())
{
    // 암호를 물으려고 보이지 않는 창에서 멈춰 있지 않게 한다. 로그인 창은 Git 의 자격 증명 관리자가 띄운다.
    SetEnvironmentVariableW(L"GIT_TERMINAL_PROMPT", L"0");

    m_branchGrid.columns = { { L"", 0.0f, false }, { L"", 62.0f, false } };
    m_commitGrid.columns = { { L"", 30.0f, false }, { L"설명", 0.0f, false }, { L"작성자", 120.0f, false }, { L"날짜", 130.0f, false }, { L"커밋", 80.0f, true } };
    m_fileGrid.columns = { { L"상태", 84.0f, false }, { L"파일", 0.0f, false } };
}

CGitPage::~CGitPage()
{
    StopPatch();
    if (m_control != nullptr)
    {
        m_control->Cancel();
    }
    if (m_thread.joinable())
    {
        m_thread.join();
    }
    if (m_edit != nullptr)
    {
        DestroyWindow(m_edit);
    }
    if (m_message != nullptr)
    {
        DestroyWindow(m_message);
    }
    DeleteObject(m_editFont);
    DeleteObject(m_editBrush);
}

void CGitPage::Open(const std::wstring& root)
{
    m_root = root;
    m_commitGrid.selected = 0;
    Execute(CommandList(), std::wstring());
}

const std::wstring& CGitPage::GetRoot() const
{
    return m_root;
}

void CGitPage::StopPatch()
{
    if (m_patchControl != nullptr)
    {
        m_patchControl->Cancel();
    }
    if (m_patchThread.joinable())
    {
        m_patchThread.join();
    }
}

void CGitPage::StartPatch()
{
    const GitCommit* commit = GetShownCommit();

    m_patchWanted.clear();
    if (commit != nullptr)
    {
        m_patchWanted = commit->hash;
    }
    if (m_patchBusy)
    {
        // 앞의 것이 끝나기를 여기서 기다리면 커밋을 빠르게 넘길 때 화면이 멈칫거린다.
        // 그만두라고만 해 두고, 끝났다는 소식이 오면 OnPatch 에서 새로 시작한다.
        m_patchControl->Cancel();
        m_patchAgain = true;
        return;
    }
    if (m_patchThread.joinable())
    {
        m_patchThread.join();
    }
    m_patchBusy = true;
    m_patchAgain = false;
    m_patchStart = GetTickCount64();
    m_patchControl = std::make_unique<CProcessControl>();
    m_patchThread = std::thread(RunPatch, this, m_patchWanted, IsStash(), m_state.files, !m_state.head.empty(), m_patchControl.get());
}

void CGitPage::RunPatch(CGitPage* self, std::string hash, bool isStash, std::vector<GitFile> files, bool hasCommit, CProcessControl* control)
{
    std::vector<PatchFile> patch;

    if (hash.empty())
    {
        patch = ReadWorkingPatch(self->m_root, files, hasCommit, control);
    }
    else
    {
        patch = ReadCommitPatch(self->m_root, hash, isStash, control);
    }
    {
        // 그만둔 경우에도 알려야 다음 것을 시작할 수 있다
        std::lock_guard<std::mutex> guard(self->m_lock);
        self->m_patchNext = patch;
        self->m_hasPatch = true;
    }
    PostMessageW(self->m_host.GetWindow(), WM_PAGE_RESULT, self->id, 0);
}

void CGitPage::OnPatch()
{
    std::vector<PatchFile> patch;

    {
        std::lock_guard<std::mutex> guard(m_lock);
        if (!m_hasPatch)
        {
            return;
        }
        patch.swap(m_patchNext);
        m_hasPatch = false;
    }
    m_patchBusy = false;
    if (m_patchAgain)
    {
        StartPatch();
        return;
    }

    // 같은 것을 새로 고쳤으면 보던 자리를 지킨다
    m_patchView.SetFiles(patch, m_hasPatchView && m_patchHash == m_patchWanted);
    m_patchHash = m_patchWanted;
    m_hasPatchView = true;
    if (!m_patchHash.empty())
    {
        m_files.clear();
        for (const PatchFile& item : patch)
        {
            GitFile file;
            file.path = item.path;
            file.oldPath = item.oldPath;
            file.staged = item.state;
            m_files.push_back(file);
        }
        FillFiles();
    }
    m_host.Redraw();
}

const GitCommit* CGitPage::GetShownCommit() const
{
    if (!m_stashHash.empty())
    {
        for (const GitCommit& stash : m_state.stashes)
        {
            if (stash.hash == m_stashHash)
            {
                return &stash;
            }
        }
        return nullptr;
    }
    if (m_commitGrid.selected <= 0 || m_commitGrid.selected > static_cast<int>(m_state.commits.size()))
    {
        return nullptr;
    }
    return &m_state.commits[m_commitGrid.selected - 1];
}

bool CGitPage::IsWorking() const
{
    return GetShownCommit() == nullptr;
}

bool CGitPage::IsStash() const
{
    return !m_stashHash.empty();
}

// 그 커밋을 이력에서 골라 보이는 자리로 옮긴다. 읽어 온 이력에 없으면 그대로 둔다.
void CGitPage::ShowCommit(const std::string& hash)
{
    for (size_t i = 0; i < m_state.commits.size(); ++i)
    {
        if (m_state.commits[i].hash != hash)
        {
            continue;
        }
        m_stashHash.clear();
        m_commitGrid.selected = static_cast<int>(i) + 1;
        m_commitGrid.ShowSelected();
        ShowSelection();
        return;
    }
    m_host.SetMessage(L"너무 오래된 커밋이라 이력에 나오지 않습니다");
}

void CGitPage::AddSide(SideKind kind, int index, const std::wstring& name, const std::wstring& note, bool bold)
{
    GridRow row;
    SideItem item;

    row.cells = { name, note };
    row.bold = bold;
    row.isTitle = kind == SIDE_TITLE;
    switch (kind)
    {
    case SIDE_BRANCH:
        row.icon = ICON_BRANCH;
        break;
    case SIDE_REMOTE:
        row.icon = ICON_CLOUD;
        break;
    case SIDE_REMOTE_ADD:
        row.icon = ICON_LINK;
        break;
    case SIDE_STASH:
        row.icon = ICON_BOX;
        break;
    case SIDE_TAG:
        row.icon = ICON_TAG;
        break;
    default:
        break;
    }
    item.kind = kind;
    item.index = index;
    m_branchGrid.rows.push_back(row);
    m_side.push_back(item);
}

void CGitPage::FillSide()
{
    const std::wstring indent = L"   ";
    std::wstring selected;
    const SideItem* old = GetSelectedSide();

    // 새로 고쳐도 고른 것이 풀리지 않도록 종류와 이름으로 기억해 둔다
    if (old != nullptr)
    {
        selected = std::to_wstring(old->kind) + m_branchGrid.rows[m_branchGrid.selected].cells[0];
    }
    m_branchGrid.rows.clear();
    m_side.clear();

    AddSide(SIDE_TITLE, 0, L"브랜치", std::wstring(), false);
    for (size_t i = 0; i < m_state.branches.size(); ++i)
    {
        const GitBranch& branch = m_state.branches[i];
        std::wstring track;
        if (!branch.remote.empty())
        {
            continue;
        }
        if (branch.ahead > 0)
        {
            track += L"\x2191" + std::to_wstring(branch.ahead) + L" ";
        }
        if (branch.behind > 0)
        {
            track += L"\x2193" + std::to_wstring(branch.behind);
        }
        AddSide(SIDE_BRANCH, static_cast<int>(i), indent + branch.name, track, branch.isCurrent);
    }

    AddSide(SIDE_TITLE, 0, L"원격", std::wstring(), false);
    for (size_t r = 0; r < m_state.remotes.size(); ++r)
    {
        const GitRemote& remote = m_state.remotes[r];
        AddSide(SIDE_REMOTE, static_cast<int>(r), indent + remote.name + L"   " + GetShortAddress(remote.address), std::wstring(), false);
        for (size_t i = 0; i < m_state.branches.size(); ++i)
        {
            if (m_state.branches[i].remote == remote.name)
            {
                AddSide(SIDE_BRANCH, static_cast<int>(i), indent + indent + m_state.branches[i].name.substr(remote.name.size() + 1), std::wstring(), false);
            }
        }
    }
    if (m_state.remotes.empty())
    {
        AddSide(SIDE_REMOTE_ADD, 0, indent + L"연결하기...", std::wstring(), false);
    }
    if (!m_state.stashes.empty())
    {
        AddSide(SIDE_TITLE, 0, L"치워 둔 것", std::wstring(), false);
    }
    for (size_t i = 0; i < m_state.stashes.size(); ++i)
    {
        // Git 이 앞에 붙이는 "On 브랜치: " 는 떼고 적어 둔 이름만 보여 준다
        std::wstring name = m_state.stashes[i].subject;
        size_t colon = name.find(L": ");
        if (name.compare(0, 3, L"On ") == 0 && colon != std::wstring::npos)
        {
            name = name.substr(colon + 2);
        }
        AddSide(SIDE_STASH, static_cast<int>(i), indent + name, std::wstring(), false);
    }
    if (!m_state.tags.empty())
    {
        AddSide(SIDE_TITLE, 0, L"태그", std::wstring(), false);
    }
    for (size_t i = 0; i < m_state.tags.size(); ++i)
    {
        AddSide(SIDE_TAG, static_cast<int>(i), indent + m_state.tags[i].name, std::wstring(), false);
    }

    m_branchGrid.selected = -1;
    for (size_t i = 0; i < m_side.size(); ++i)
    {
        if (!selected.empty() && std::to_wstring(m_side[i].kind) + m_branchGrid.rows[i].cells[0] == selected)
        {
            m_branchGrid.selected = static_cast<int>(i);
        }
    }
}

// hash 는 새로 고치기 전에 보고 있던 커밋. 작업 중인 변경을 보고 있었으면 비어 있다.
void CGitPage::FillGrids(const std::string& hash)
{
    FillSide();

    // 맨 윗줄은 아직 커밋하지 않은 변경이다
    m_commitGrid.columns[0].width = std::min(160.0f, m_state.laneCount * LANE_WIDTH + 14.0f);
    m_commitGrid.rows.clear();
    m_commitGrid.selected = 0;
    GridRow working;
    working.cells = { L"", L"작업 중인 변경 " + std::to_wstring(m_state.files.size()) + L"개" };
    working.bold = !m_state.files.empty();
    m_commitGrid.rows.push_back(working);
    for (const GitCommit& commit : m_state.commits)
    {
        GridRow row;
        std::wstring subject = commit.subject;
        if (!commit.refs.empty())
        {
            subject = L"[" + commit.refs + L"]  " + subject;
        }
        row.cells = { L"", subject, commit.author, commit.date, Utf8ToWide(commit.hash.substr(0, 8)) };
        if (commit.hash == hash)
        {
            m_commitGrid.selected = static_cast<int>(m_commitGrid.rows.size());
        }
        m_commitGrid.rows.push_back(row);
    }

    // 치워 둔 것을 보고 있었는데 꺼냈거나 지웠으면 작업 중인 변경으로 돌아간다
    if (IsStash())
    {
        if (GetShownCommit() == nullptr)
        {
            m_stashHash.clear();
        }
        else
        {
            m_commitGrid.selected = -1;
        }
    }
    ShowSelection();
}

// 고른 커밋에 맞게 파일 목록과 코드 화면을 채운다
void CGitPage::ShowSelection()
{
    const GitCommit* commit = GetShownCommit();

    if (commit == nullptr)
    {
        // 작업 폴더의 파일은 언제든 바뀔 수 있으므로 매번 다시 읽는다
        m_files = m_state.files;
        FillFiles();
        StartPatch();
        return;
    }
    if (m_patchWanted == commit->hash && (m_hasPatchView || m_patchBusy))
    {
        // 한 번 만든 커밋은 바뀌지 않는다. 이미 보여 주고 있거나 읽는 중이면 다시 읽지 않는다.
        return;
    }
    m_files.clear();
    FillFiles();
    StartPatch();
}

static std::wstring GetStateName(wchar_t state)
{
    switch (state)
    {
    case L'A':
        return L"추가";
    case L'D':
        return L"삭제";
    case L'R':
        return L"이름 변경";
    case L'?':
        return L"새 파일";
    case L'U':
        return L"충돌";
    default:
        return L"수정";
    }
}

void CGitPage::FillFiles()
{
    const Theme& theme = m_host.GetUi().GetTheme();
    std::wstring selected;

    // 새로 고쳐도 고른 파일이 풀리지 않도록 경로로 기억해 둔다
    if (m_fileGrid.selected >= 0 && m_fileGrid.selected < static_cast<int>(m_fileGrid.rows.size()))
    {
        selected = m_fileGrid.rows[m_fileGrid.selected].cells[1];
    }
    m_fileGrid.rows.clear();
    m_fileGrid.selected = -1;
    for (const GitFile& file : m_files)
    {
        GridRow row;
        std::wstring state = GetStateName(file.staged);
        row.mark = theme.wordColor[DIFF_COLOR_ADDED];
        if (file.staged == L'D')
        {
            row.mark = theme.wordColor[DIFF_COLOR_REMOVED];
        }
        if (IsWorking())
        {
            // 커밋할 목록에 올렸는지가 한눈에 보여야 한다
            if (IsConflict(file))
            {
                state = L"충돌";
                row.mark = theme.wordColor[DIFF_COLOR_REMOVED];
            }
            else if (file.staged == L' ' || file.staged == L'?')
            {
                state = GetStateName(file.changed);
                row.mark = NO_COLOR;
            }
            else
            {
                state = L"\x2713 " + state;
                if (file.changed != L' ')
                {
                    state += L"+";
                }
            }
        }
        row.cells = { state, file.path };
        if (file.path == selected)
        {
            m_fileGrid.selected = static_cast<int>(m_fileGrid.rows.size());
        }
        m_fileGrid.rows.push_back(row);
    }
}

void CGitPage::ShowFilePatch(int row)
{
    const std::vector<PatchFile>& files = m_patchView.GetFiles();

    for (size_t i = 0; i < files.size(); ++i)
    {
        if (files[i].path == m_files[row].path)
        {
            m_patchView.ShowFile(static_cast<int>(i));
        }
    }
}

std::wstring CGitPage::GetTitle() const
{
    return GetFileName(m_root);
}

std::wstring CGitPage::GetFolder() const
{
    return m_root;
}

IconId CGitPage::GetIcon() const
{
    return ICON_BRANCH;
}

void CGitPage::DrawTools(float& x, float y)
{
    CUi& ui = m_host.GetUi();
    const GitBranch* branch = m_state.GetCurrentBranch();
    std::wstring pull = L"받기";
    std::wstring push = L"올리기";

    // 받을 것과 올릴 것이 몇 개인지 단추에서 바로 보이게 한다
    if (branch != nullptr && branch->behind > 0)
    {
        pull += L" " + std::to_wstring(branch->behind);
    }
    if (branch != nullptr && branch->ahead > 0)
    {
        push += L" " + std::to_wstring(branch->ahead);
    }
    ui.ToolSeparator(x, y);
    ui.ToolButton(x, y, ICON_REFRESH, L"가져오기", CMD_GIT_FETCH, L"원격 저장소의 새 이력만 읽어 온다. 내 파일은 바뀌지 않는다", IsEnabled(CMD_GIT_FETCH));
    ui.ToolButton(x, y, ICON_PULL, pull, CMD_GIT_PULL, L"원격 저장소의 변경을 내 브랜치에 합친다", IsEnabled(CMD_GIT_PULL));
    ui.ToolButton(x, y, ICON_PUSH, push, CMD_GIT_PUSH, L"내 커밋을 원격 저장소로 보낸다", IsEnabled(CMD_GIT_PUSH));
    ui.ToolSeparator(x, y);
    ui.ToolButton(x, y, ICON_BRANCH, L"새 브랜치", CMD_GIT_NEW_BRANCH, L"지금 커밋에서 새 브랜치를 만들고 옮겨 간다", IsEnabled(CMD_GIT_NEW_BRANCH));
    ui.ToolButton(x, y, ICON_MERGE, L"병합", CMD_GIT_MERGE, L"왼쪽에서 고른 브랜치를 지금 브랜치에 합친다", IsEnabled(CMD_GIT_MERGE));
    ui.ToolButton(x, y, ICON_BOX, L"치워 두기", CMD_GIT_STASH, L"고친 내용을 잠시 보관하고 마지막 커밋 상태로 돌아간다. 왼쪽 목록에서 다시 꺼낸다", IsEnabled(CMD_GIT_STASH));
}

void CGitPage::Layout()
{
    float top = DrawNotice(m_rect.top);
    float left = m_rect.left + BRANCH_WIDTH + 1.0f;
    float middle = std::floor(top + (m_rect.bottom - top) * m_commitRatio);
    float width = std::clamp((m_rect.right - left) * m_fileRatio, 280.0f, std::max(280.0f, m_rect.right - left - 280.0f));

    m_branchRect = D2D1::RectF(m_rect.left, top, left - 1.0f, m_rect.bottom);
    m_commitRect = D2D1::RectF(left, top, m_rect.right, middle);
    m_fileRect = D2D1::RectF(left, middle + 1.0f, std::floor(left + width), m_rect.bottom);
    m_patchRect = D2D1::RectF(m_fileRect.right + 1.0f, middle + 1.0f, m_rect.right, m_rect.bottom);
}

// 진행 중인 일이나 끝내지 못한 병합을 맨 위에 알린다. 돌려주는 값은 그 아래의 위치다.
float CGitPage::DrawNotice(float top)
{
    CUi& ui = m_host.GetUi();
    CCanvas& canvas = m_host.GetCanvas();
    const Theme& theme = ui.GetTheme();
    D2D1_RECT_F rect = D2D1::RectF(m_rect.left, top, m_rect.right, top + NOTICE_HEIGHT);
    D2D1_RECT_F button = D2D1::RectF(rect.right - 112.0f, top + 4.0f, rect.right - 8.0f, rect.bottom - 4.0f);
    std::wstring text;

    if (m_busy && m_isNetwork)
    {
        std::string status = m_control->GetStatus();
        text = m_running + L" 중입니다";
        std::wstring progress = GetProgressText(status);
        if (!progress.empty())
        {
            text += L"   " + progress;
        }
        canvas.FillRect(rect, theme.bar);

        // 전체 가운데 얼마나 왔는지를 바탕의 색으로 보여 준다
        size_t percent = progress.find(L'%');
        if (percent != std::wstring::npos)
        {
            int value = _wtoi(progress.c_str() + progress.find_last_of(L' ', percent) + 1);
            canvas.FillAlpha(D2D1::RectF(rect.left, rect.bottom - 3.0f, rect.left + (rect.right - rect.left) * std::clamp(value, 0, 100) / 100.0f, rect.bottom), 0.0f, theme.accent, 0.9f);
        }
        ui.TextButton(button, L"그만두기", CMD_GIT_CANCEL, 0, !m_control->IsCanceled());
    }
    else if (m_state.operation != OPERATION_NONE)
    {
        int conflicts = 0;
        for (const GitFile& file : m_state.files)
        {
            if (IsConflict(file))
            {
                ++conflicts;
            }
        }
        text = L"합치는 중입니다. 충돌을 모두 해결했으니 커밋하면 끝납니다";
        if (conflicts > 0)
        {
            text = L"충돌이 난 파일이 " + std::to_wstring(conflicts) + L"개 있습니다. 파일을 두 번 눌러 합친 뒤 저장하고, 우클릭해서 해결한 것으로 표시하십시오";
        }
        canvas.FillRect(rect, theme.lineColor[DIFF_COLOR_MODIFIED]);
        ui.TextButton(button, L"합치기 취소", CMD_GIT_ABORT, 0, !m_busy);
    }
    else
    {
        return top;
    }
    canvas.DrawText(text, D2D1::RectF(rect.left + 14.0f, rect.top, button.left - 8.0f, rect.bottom), FONT_UI, 12.5f, TEXT_LEFT, theme.text);
    canvas.DrawLine(rect.left, rect.bottom - 0.5f, rect.right, rect.bottom - 0.5f, theme.border, 1.0f);
    return rect.bottom;
}

void CGitPage::Draw()
{
    CUi& ui = m_host.GetUi();
    CCanvas& canvas = m_host.GetCanvas();
    const Theme& theme = ui.GetTheme();
    const GitCommit* commit = GetShownCommit();
    std::string hash;
    std::wstring empty = L"바뀐 것이 없습니다";

    canvas.FillRect(m_rect, theme.panel);
    Layout();
    m_branchGrid.Draw(ui, m_branchRect, CMD_GIT_BRANCH_ROW);
    m_commitGrid.Draw(ui, m_commitRect, CMD_GIT_COMMIT_ROW);
    DrawGraph();

    if (commit != nullptr)
    {
        hash = commit->hash;
        ShowEdit(false);
        ShowMessage(D2D1::RectF(m_fileRect.left + 10.0f, m_fileRect.top + 8.0f, m_fileRect.right - 6.0f, m_fileRect.top + MESSAGE_BOX - 4.0f));
        m_fileGrid.Draw(ui, D2D1::RectF(m_fileRect.left, m_fileRect.top + MESSAGE_BOX, m_fileRect.right, m_fileRect.bottom), CMD_GIT_FILE_ROW);
        canvas.DrawLine(m_fileRect.left, m_fileRect.top + MESSAGE_BOX - 0.5f, m_fileRect.right, m_fileRect.top + MESSAGE_BOX - 0.5f, theme.border, 1.0f);
    }
    else
    {
        HideMessage();
        DrawCommitBox();
    }

    // 다른 커밋을 읽는 데 오래 걸리면 앞의 내용을 치운다. 앞의 것을 지금 고른 커밋의 것으로 오해할 수 있다.
    if (m_patchBusy && m_patchHash != hash && GetTickCount64() - m_patchStart > SHOW_WAIT)
    {
        m_patchView.SetFiles(std::vector<PatchFile>(), false);
    }
    if (m_patchBusy || !m_hasPatchView)
    {
        empty = L"바뀐 내용을 읽고 있습니다";
    }
    else if (commit != nullptr && commit->parents.size() > 1)
    {
        empty = L"브랜치를 합친 커밋입니다. 따로 고친 내용은 없습니다";
    }
    m_patchView.Draw(m_patchRect, CMD_GIT_PATCH_OPEN, empty);

    canvas.DrawLine(m_branchRect.right + 0.5f, m_branchRect.top, m_branchRect.right + 0.5f, m_rect.bottom, theme.border, 1.0f);
    canvas.DrawLine(m_commitRect.left, m_commitRect.bottom + 0.5f, m_rect.right, m_commitRect.bottom + 0.5f, theme.border, 1.0f);
    canvas.DrawLine(m_fileRect.right + 0.5f, m_fileRect.top, m_fileRect.right + 0.5f, m_rect.bottom, theme.border, 1.0f);
}

// 작업 중인 변경을 볼 때의 왼쪽 아래. 위에서 커밋할 파일을 고르고 아래에 설명을 적는다.
void CGitPage::DrawCommitBox()
{
    CUi& ui = m_host.GetUi();
    CCanvas& canvas = m_host.GetCanvas();
    const Theme& theme = ui.GetTheme();
    float x = m_fileRect.left + 6.0f;
    float left = m_fileRect.left + 10.0f;
    float right = m_fileRect.right - 10.0f;
    float box = std::max(m_fileRect.top + TOOL_HEIGHT + 24.0f, m_fileRect.bottom - COMMIT_BOX);
    int stagedCount = 0;
    bool hasConflict = false;

    for (const GitFile& file : m_state.files)
    {
        if (IsConflict(file))
        {
            hasConflict = true;
        }
        else if (file.staged != L' ' && file.staged != L'?')
        {
            ++stagedCount;
        }
    }
    ui.ToolButton(x, m_fileRect.top + 2.0f, ICON_CHECK, L"모두 올림", CMD_GIT_STAGE_ALL, L"바뀐 파일을 모두 커밋할 목록에 올린다", !m_state.files.empty() && !m_busy);
    ui.ToolButton(x, m_fileRect.top + 2.0f, ICON_PLUS, L"올림", CMD_GIT_STAGE, L"고른 파일을 커밋할 목록에 올린다", IsEnabled(CMD_GIT_STAGE));
    ui.ToolButton(x, m_fileRect.top + 2.0f, ICON_NONE, L"내림", CMD_GIT_UNSTAGE, L"고른 파일을 커밋할 목록에서 뺀다", IsEnabled(CMD_GIT_UNSTAGE));
    m_fileGrid.Draw(ui, D2D1::RectF(m_fileRect.left, m_fileRect.top + TOOL_HEIGHT, m_fileRect.right, box), CMD_GIT_FILE_ROW);

    canvas.DrawLine(m_fileRect.left, box + 0.5f, m_fileRect.right, box + 0.5f, theme.border, 1.0f);
    ui.Label(L"커밋 설명", left, box + 5.0f, theme.muted, 12.0f);

    // 입력 칸은 Windows 의 창이라 위치가 바뀔 때만 옮긴다. 매번 옮기면 깜빡인다.
    D2D1_RECT_F edit = D2D1::RectF(left, box + 28.0f, right, m_fileRect.bottom - 66.0f);
    canvas.FillRect(edit, theme.background);
    canvas.FrameRound(edit, std::min(theme.corner, 4.0f), theme.border, 1.0f);
    ShowEdit(edit.bottom - edit.top > 20.0f);
    if (memcmp(&edit, &m_editRect, sizeof(edit)) != 0 && m_edit != nullptr)
    {
        RECT place = canvas.ToPixels(D2D1::RectF(edit.left + 6.0f, edit.top + 5.0f, edit.right - 6.0f, std::max(edit.top + 15.0f, edit.bottom - 5.0f)));
        m_editRect = edit;
        MoveWindow(m_edit, place.left, place.top, place.right - place.left, place.bottom - place.top, TRUE);
    }

    float bottom = m_fileRect.bottom;
    ui.CheckBox(left, bottom - 60.0f, L"마지막 커밋 고치기", m_amend, CMD_GIT_AMEND, 0);
    ui.CheckBox(left, bottom - 34.0f, L"커밋하고 바로 올리기", m_pushAfter, CMD_GIT_PUSH_AFTER, 0);

    bool canCommit = stagedCount > 0 || m_amend || m_state.operation != OPERATION_NONE;
    ui.TextButton(D2D1::RectF(right - 104.0f, bottom - 36.0f, right, bottom - 8.0f), L"커밋 (" + std::to_wstring(stagedCount) + L"개)", CMD_GIT_COMMIT, 0, canCommit && !hasConflict && !m_busy, true);
}

void CGitPage::DrawGraph()
{
    static const UINT32 colors[] = { 0x3794FF, 0xD16969, 0x4EC9B0, 0xC586C0, 0xD7BA7D, 0x6A9955, 0xCE9178 };

    CCanvas& canvas = m_host.GetCanvas();
    float left = m_commitRect.left + 11.0f;
    float height = CGrid::GetRowHeight();
    float top = m_commitRect.top + 24.0f;
    float bottom = m_commitRect.bottom;

    canvas.PushClip(D2D1::RectF(left - 8.0f, top, left - 8.0f + m_commitGrid.columns[0].width, bottom));
    for (size_t i = 0; i < m_state.commits.size(); ++i)
    {
        const GitCommit& commit = m_state.commits[i];
        float y = m_commitGrid.GetRowTop(static_cast<int>(i) + 1) + height / 2.0f;

        if (y + height < top)
        {
            continue;
        }
        if (y - height > bottom)
        {
            break;
        }
        if (i + 1 < m_state.commits.size())
        {
            for (const std::pair<int, int>& link : commit.links)
            {
                int colorLane = std::max(link.first, link.second);
                canvas.DrawLine(left + link.first * LANE_WIDTH, y, left + link.second * LANE_WIDTH, y + height, colors[colorLane % ARRAYSIZE(colors)], 1.6f);
            }
        }
        float x = left + commit.lane * LANE_WIDTH;
        canvas.FillRound(D2D1::RectF(x - 4.0f, y - 4.0f, x + 4.0f, y + 4.0f), 4.0f, colors[commit.lane % ARRAYSIZE(colors)]);
    }
    canvas.PopClip();
}

HWND CGitPage::CreateEdit(DWORD style)
{
    HWND edit = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_MULTILINE | ES_AUTOVSCROLL | style, 0, 0, 10, 10, m_host.GetWindow(), nullptr, nullptr, nullptr);

    if (m_editFont == nullptr)
    {
        m_editFont = CreateFontW(-static_cast<int>(13.0f * m_host.GetCanvas().GetScale()), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"맑은 고딕");
    }
    SendMessageW(edit, WM_SETFONT, reinterpret_cast<WPARAM>(m_editFont), TRUE);
    return edit;
}

void CGitPage::ShowMessage(const D2D1_RECT_F& rect)
{
    const GitCommit& commit = *GetShownCommit();

    if (m_message == nullptr)
    {
        m_message = CreateEdit(ES_READONLY);
    }
    if (m_messageHash != commit.hash)
    {
        // 입력 칸은 CRLF 라야 줄을 바꾼다
        std::wstring text;
        for (wchar_t c : commit.message)
        {
            if (c == L'\r')
            {
                continue;
            }
            if (c == L'\n')
            {
                text.push_back(L'\r');
            }
            text.push_back(c);
        }
        text += L"\r\n" + commit.author + L"   " + commit.date + L"\r\n" + Utf8ToWide(commit.hash);
        SetWindowTextW(m_message, text.c_str());
        m_messageHash = commit.hash;
    }
    if (memcmp(&rect, &m_messageRect, sizeof(rect)) != 0)
    {
        RECT place = m_host.GetCanvas().ToPixels(rect);
        m_messageRect = rect;
        MoveWindow(m_message, place.left, place.top, place.right - place.left, std::max(10L, place.bottom - place.top), TRUE);
    }
    if (m_host.IsCovered())
    {
        HideMessage();
        return;
    }
    if (!IsWindowVisible(m_message))
    {
        ShowWindow(m_message, SW_SHOWNA);
    }
}

void CGitPage::HideMessage()
{
    if (m_message != nullptr && IsWindowVisible(m_message))
    {
        ShowWindow(m_message, SW_HIDE);
    }
}

void CGitPage::ShowEdit(bool show)
{
    if (!show || m_host.IsCovered())
    {
        if (m_edit != nullptr)
        {
            ShowWindow(m_edit, SW_HIDE);
        }
        return;
    }
    if (m_edit == nullptr)
    {
        m_edit = CreateEdit(ES_WANTRETURN);
    }
    if (!IsWindowVisible(m_edit))
    {
        ShowWindow(m_edit, SW_SHOWNA);
    }
}

void CGitPage::OnActivate()
{
    // 다른 프로그램에서 커밋하거나 파일을 고쳤을 수 있다
    if (!m_busy)
    {
        Execute(CommandList(), std::wstring());
    }
}

void CGitPage::OnDeactivate()
{
    ShowEdit(false);
    HideMessage();
}

void CGitPage::OnSettings()
{
    m_editRect = D2D1::RectF(0.0f, 0.0f, 0.0f, 0.0f);
    m_messageRect = m_editRect;
    if (m_message != nullptr)
    {
        InvalidateRect(m_message, nullptr, TRUE);
    }
    m_patchView.ClearCache();
    FillFiles();
}

bool CGitPage::CanClose()
{
    if (m_busy)
    {
        m_host.SetMessage(L"Git 작업이 끝난 뒤에 닫을 수 있습니다");
        return false;
    }
    return true;
}

bool CGitPage::OnTick()
{
    return (m_busy && m_isNetwork) || m_patchBusy;
}

CGitPage::SplitKind CGitPage::GetSplit(float x, float y) const
{
    if (x > m_commitRect.left && std::abs(y - m_commitRect.bottom) < SPLIT_GRIP)
    {
        return SPLIT_COMMITS;
    }
    if (y > m_fileRect.top && std::abs(x - m_fileRect.right) < SPLIT_GRIP)
    {
        return SPLIT_FILES;
    }
    return SPLIT_NONE;
}

LPCWSTR CGitPage::GetCursorShape(float x, float y) const
{
    SplitKind split = m_split;

    if (split == SPLIT_NONE)
    {
        split = GetSplit(x, y);
    }
    if (split == SPLIT_COMMITS)
    {
        return IDC_SIZENS;
    }
    if (split == SPLIT_FILES)
    {
        return IDC_SIZEWE;
    }
    return IDC_ARROW;
}

const CGitPage::SideItem* CGitPage::GetSelectedSide() const
{
    if (m_branchGrid.selected < 0 || m_branchGrid.selected >= static_cast<int>(m_side.size()))
    {
        return nullptr;
    }
    return &m_side[m_branchGrid.selected];
}

// 왼쪽에서 고르면 그것이 가리키는 커밋을 보여 준다
void CGitPage::SelectSide(int row)
{
    m_branchGrid.selected = row;
    const SideItem item = m_side[row];

    if (item.kind == SIDE_BRANCH)
    {
        ShowCommit(m_state.branches[item.index].hash);
    }
    if (item.kind == SIDE_TAG)
    {
        ShowCommit(m_state.tags[item.index].hash);
    }
    if (item.kind == SIDE_STASH)
    {
        m_stashHash = m_state.stashes[item.index].hash;
        m_commitGrid.selected = -1;
        ShowSelection();
    }
}

bool CGitPage::OnMouseDown(float x, float y, int clicks, bool)
{
    m_split = GetSplit(x, y);
    if (m_split != SPLIT_NONE)
    {
        return true;
    }
    if (m_branchGrid.OnMouseDown(x, y) || m_commitGrid.OnMouseDown(x, y) || m_fileGrid.OnMouseDown(x, y) || m_patchView.OnMouseDown(x, y))
    {
        return true;
    }

    const UiHit* hit = m_host.GetUi().Find(x, y);
    if (hit == nullptr)
    {
        return false;
    }
    // 줄 번호는 마지막으로 그린 화면의 것이다. 그 뒤에 새로 고쳐져 목록이 짧아졌을 수 있다.
    int row = hit->value;
    if (hit->command == CMD_GIT_BRANCH_ROW)
    {
        if (row >= static_cast<int>(m_side.size()))
        {
            return true;
        }
        SelectSide(row);
        if (m_side[row].kind == SIDE_REMOTE_ADD)
        {
            m_branchGrid.selected = -1;
            OnCommand(CMD_GIT_REMOTE_ADD, 0);
        }
        else if (clicks == 2 && m_side[row].kind == SIDE_BRANCH)
        {
            OnCommand(CMD_GIT_SWITCH, 0);
        }
        return true;
    }
    if (hit->command == CMD_GIT_COMMIT_ROW)
    {
        if (row <= static_cast<int>(m_state.commits.size()) && (m_commitGrid.selected != row || IsStash()))
        {
            m_stashHash.clear();
            m_commitGrid.selected = row;
            ShowSelection();
        }
        return true;
    }
    if (hit->command == CMD_GIT_FILE_ROW)
    {
        if (row >= static_cast<int>(m_files.size()))
        {
            return true;
        }
        m_fileGrid.selected = row;
        if (clicks == 2)
        {
            OpenFile(row);
            return true;
        }
        ShowFilePatch(row);
        return true;
    }
    return false;
}

bool CGitPage::OnMouseMove(float x, float y, bool pressed)
{
    if (pressed && m_split == SPLIT_COMMITS)
    {
        m_commitRatio = std::clamp((y - m_commitRect.top) / std::max(1.0f, m_rect.bottom - m_commitRect.top), 0.12f, 0.75f);
        return true;
    }
    if (pressed && m_split == SPLIT_FILES)
    {
        m_fileRatio = std::clamp((x - m_fileRect.left) / std::max(1.0f, m_rect.right - m_fileRect.left), 0.1f, 0.8f);
        return true;
    }
    return m_branchGrid.OnMouseMove(y, pressed) || m_commitGrid.OnMouseMove(y, pressed) || m_fileGrid.OnMouseMove(y, pressed) || m_patchView.OnMouseMove(y, pressed);
}

void CGitPage::OnMouseUp()
{
    m_split = SPLIT_NONE;
    m_branchGrid.OnMouseUp();
    m_commitGrid.OnMouseUp();
    m_fileGrid.OnMouseUp();
    m_patchView.OnMouseUp();
}

void CGitPage::OnWheel(float notches, bool sideways)
{
    POINT point = {};

    GetCursorPos(&point);
    ScreenToClient(m_host.GetWindow(), &point);
    D2D1_POINT_2F mouse = m_host.GetCanvas().FromPixel(point.x, point.y);
    for (CGrid* grid : { &m_branchGrid, &m_commitGrid, &m_fileGrid })
    {
        if (grid->Contains(mouse.x, mouse.y))
        {
            grid->Scroll(-notches * 3.0f);
        }
    }
    if (!m_patchView.Contains(mouse.x, mouse.y))
    {
        return;
    }
    if (sideways)
    {
        m_patchView.ScrollSide(-notches * 60.0f);
        return;
    }
    m_patchView.ScrollBy(-notches * 3.0f);

    // 코드를 내려 보는 동안 어느 파일을 보고 있는지 목록에서도 따라간다.
    // 작업 중인 변경에서는 고른 파일이 올리기와 버리기의 대상이므로 건드리지 않는다.
    int top = m_patchView.GetTopFile();
    if (!IsWorking() && top >= 0 && top < static_cast<int>(m_fileGrid.rows.size()))
    {
        m_fileGrid.selected = top;
        m_fileGrid.ShowSelected();
    }
}

bool CGitPage::OnKey(WPARAM key, bool, bool)
{
    int move = 0;

    switch (key)
    {
    case VK_UP:
        move = -1;
        break;
    case VK_DOWN:
        move = 1;
        break;
    case VK_PRIOR:
        m_patchView.ScrollBy(-20.0f);
        return true;
    case VK_NEXT:
    case VK_SPACE:
        m_patchView.ScrollBy(20.0f);
        return true;
    default:
        return false;
    }

    int row = std::clamp(m_commitGrid.selected + move, 0, std::max(0, static_cast<int>(m_commitGrid.rows.size()) - 1));
    if (row != m_commitGrid.selected)
    {
        m_stashHash.clear();
        m_commitGrid.selected = row;
        m_commitGrid.ShowSelected();
        ShowSelection();
    }
    return true;
}

static void AddItem(HMENU menu, int command, const wchar_t* text)
{
    if (text == nullptr)
    {
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        return;
    }
    AppendMenuW(menu, MF_STRING, command, text);
}

void CGitPage::OnContextMenu(float x, float y)
{
    HMENU menu = CreatePopupMenu();
    bool hasFile = false;

    OnMouseDown(x, y, 1, false);
    OnMouseUp();
    m_host.Redraw();
    hasFile = m_fileGrid.selected >= 0 && m_fileGrid.selected < static_cast<int>(m_files.size());

    const SideItem* side = GetSelectedSide();
    if (m_branchGrid.Contains(x, y) && side != nullptr)
    {
        switch (side->kind)
        {
        case SIDE_BRANCH:
            AddItem(menu, CMD_GIT_SWITCH, L"이 브랜치로 옮겨 가기");
            AddItem(menu, CMD_GIT_MERGE, L"지금 브랜치에 합치기...");
            AddItem(menu, 0, nullptr);
            if (m_state.branches[side->index].remote.empty())
            {
                AddItem(menu, CMD_GIT_BRANCH_RENAME, L"이름 바꾸기...");
                AddItem(menu, CMD_GIT_BRANCH_DELETE, L"브랜치 지우기...");
            }
            else
            {
                AddItem(menu, CMD_GIT_BRANCH_DELETE, L"원격에서 브랜치 지우기...");
            }
            break;
        case SIDE_REMOTE:
            AddItem(menu, CMD_GIT_REMOTE_COPY, L"주소 복사");
            AddItem(menu, CMD_GIT_REMOTE_EDIT, L"주소 바꾸기...");
            AddItem(menu, CMD_GIT_REMOTE_LOGOUT, L"다른 계정으로 로그인...");
            AddItem(menu, 0, nullptr);
            AddItem(menu, CMD_GIT_REMOTE_ADD, L"원격 저장소 더 연결하기...");
            AddItem(menu, CMD_GIT_REMOTE_REMOVE, L"연결 끊기...");
            break;
        case SIDE_STASH:
            AddItem(menu, CMD_GIT_STASH_POP, L"꺼내기");
            AddItem(menu, CMD_GIT_STASH_APPLY, L"꺼내되 보관도 해 두기");
            AddItem(menu, 0, nullptr);
            AddItem(menu, CMD_GIT_STASH_DROP, L"지우기...");
            break;
        case SIDE_TAG:
            AddItem(menu, CMD_GIT_TAG_PUSH, L"태그 올리기");
            AddItem(menu, CMD_GIT_COMMIT_BRANCH, L"여기서 새 브랜치 만들기...");
            AddItem(menu, 0, nullptr);
            AddItem(menu, CMD_GIT_TAG_DELETE, L"태그 지우기...");
            break;
        default:
            break;
        }
    }
    else if (m_commitGrid.Contains(x, y) && !IsWorking())
    {
        AddItem(menu, CMD_GIT_COMMIT_BRANCH, L"여기서 새 브랜치 만들기...");
        AddItem(menu, CMD_GIT_COMMIT_TAG, L"태그 붙이기...");
        AddItem(menu, 0, nullptr);
        AddItem(menu, CMD_GIT_COMMIT_PICK, L"이 커밋만 지금 브랜치로 가져오기");
        AddItem(menu, CMD_GIT_COMMIT_REVERT, L"이 커밋을 취소하는 새 커밋 만들기...");
        AddItem(menu, 0, nullptr);
        AddItem(menu, CMD_GIT_COMMIT_RESET, L"브랜치를 여기로 되돌리기 (고친 내용은 남김)...");
        AddItem(menu, CMD_GIT_COMMIT_RESET_HARD, L"브랜치를 여기로 되돌리기 (모두 버림)...");
        AddItem(menu, 0, nullptr);
        AddItem(menu, CMD_GIT_COMMIT_COPY, L"커밋 번호 복사");
    }
    else if (m_fileGrid.Contains(x, y) && hasFile)
    {
        AddItem(menu, CMD_FOLDER_OPEN, L"나란히 보기");
        if (IsWorking())
        {
            AddItem(menu, 0, nullptr);
            if (IsConflict(m_files[m_fileGrid.selected]))
            {
                AddItem(menu, CMD_GIT_RESOLVE, L"충돌을 해결한 것으로 표시");
            }
            AddItem(menu, CMD_GIT_STAGE, L"커밋할 목록에 올리기");
            AddItem(menu, CMD_GIT_UNSTAGE, L"커밋할 목록에서 내리기");
            AddItem(menu, 0, nullptr);
            AddItem(menu, CMD_GIT_DISCARD, L"고친 내용 버리기...");
        }
    }
    else
    {
        AddItem(menu, CMD_GIT_REFRESH, L"새로 고침");
        if (IsWorking() && !m_state.files.empty())
        {
            AddItem(menu, CMD_GIT_STASH, L"고친 내용 치워 두기...");
        }
    }

    // 할 수 없는 것은 흐리게 보여 준다
    for (int i = 0; i < GetMenuItemCount(menu); ++i)
    {
        int command = static_cast<int>(GetMenuItemID(menu, i));
        if (command > 0 && !IsEnabled(command))
        {
            EnableMenuItem(menu, i, MF_BYPOSITION | MF_GRAYED);
        }
    }
    OnCommand(m_host.ShowMenu(menu), 0);
}

std::wstring CGitPage::GetIssueText() const
{
    const GitBranch* branch = m_state.GetCurrentBranch();

    if (branch == nullptr)
    {
        if (m_state.head.empty())
        {
            return std::wstring();
        }
        return L"브랜치 없이 커밋 " + Utf8ToWide(m_state.head.substr(0, 8)) + L" 을 보고 있습니다";
    }

    std::wstring text = branch->name;
    if (!branch->upstream.empty())
    {
        text += L" → " + branch->upstream;
    }
    if (branch->ahead > 0)
    {
        text += L"   올릴 커밋 " + std::to_wstring(branch->ahead) + L"개";
    }
    if (branch->behind > 0)
    {
        text += L"   받을 커밋 " + std::to_wstring(branch->behind) + L"개";
    }
    return text;
}

std::wstring CGitPage::GetPositionText() const
{
    return m_root;
}

bool CGitPage::IsBusy() const
{
    return m_busy;
}
