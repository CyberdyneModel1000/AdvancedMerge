// CGitPage 의 구현

#include "GitPage.h"

#include "../core/Process.h"

#include <algorithm>
#include <cmath>
#include <sstream>

static const float BRANCH_WIDTH = 210.0f;
static const float LANE_WIDTH = 13.0f;

// 한 번에 읽을 커밋 수. 이력이 아주 긴 저장소에서도 바로 뜨게 한다.
static const wchar_t* const MAX_COMMITS = L"500";

static ProcessResult RunGit(const std::wstring& folder, const std::vector<std::wstring>& arguments, const std::string& input = std::string())
{
    // 한글 파일 이름을 숫자로 바꾸지 않고 그대로 받는다
    std::vector<std::wstring> all = { L"-c", L"core.quotepath=false" };

    all.insert(all.end(), arguments.begin(), arguments.end());
    return RunProcess(L"git", all, folder, input);
}

static std::wstring GetGitError(const ProcessResult& result)
{
    if (result.exitCode == -1)
    {
        return L"git 을 실행하지 못했습니다. Git for Windows 가 설치되어 있는지 확인해 주십시오.";
    }
    std::wstring text = Utf8ToWide(result.error);
    if (text.empty())
    {
        text = Utf8ToWide(result.output);
    }
    return text;
}

static std::vector<std::string> Split(const std::string& text, char separator)
{
    std::vector<std::string> parts;
    std::string part;
    std::istringstream stream(text);

    while (std::getline(stream, part, separator))
    {
        parts.push_back(part);
    }
    return parts;
}

CGitPage::CGitPage(IHost& host) : CPage(host)
{
    // 암호를 물으려고 보이지 않는 창에서 멈춰 있지 않게 한다. 로그인 창은 Git 의 자격 증명 관리자가 띄운다.
    SetEnvironmentVariableW(L"GIT_TERMINAL_PROMPT", L"0");

    m_branchGrid.columns = { { L"브랜치", 0.0f, false }, { L"", 54.0f, false } };
    m_commitGrid.columns = { { L"", 30.0f, false }, { L"설명", 0.0f, false }, { L"작성자", 120.0f, false }, { L"날짜", 130.0f, false }, { L"커밋", 80.0f, true } };
    m_fileGrid.columns = { { L"상태", 90.0f, false }, { L"파일", 0.0f, false } };
}

CGitPage::~CGitPage()
{
    if (m_thread.joinable())
    {
        m_thread.join();
    }
    if (m_edit != nullptr)
    {
        DestroyWindow(m_edit);
    }
    DeleteObject(m_editFont);
    DeleteObject(m_editBrush);
}

bool CGitPage::Open(const std::wstring& folder)
{
    ProcessResult result = RunGit(folder, { L"rev-parse", L"--show-toplevel" });

    if (result.exitCode != 0 && result.error.find("safe.directory") != std::string::npos)
    {
        // 공유폴더처럼 주인이 다른 폴더는 Git 이 막는다. 등록은 사용자가 허락할 때만 한다.
        std::wstring text = L"이 폴더의 소유자가 달라 Git 이 접근을 막았습니다. 믿을 수 있는 폴더로 등록할까요?\n" + folder;
        if (MessageBoxW(m_host.GetWindow(), text.c_str(), L"AdvancedMerge", MB_YESNO | MB_ICONQUESTION) != IDYES)
        {
            return false;
        }
        std::wstring safe = folder;
        std::replace(safe.begin(), safe.end(), L'\\', L'/');
        RunGit(L"", { L"config", L"--global", L"--add", L"safe.directory", safe });
        result = RunGit(folder, { L"rev-parse", L"--show-toplevel" });
    }
    if (result.exitCode != 0)
    {
        m_host.ShowError(L"저장소를 열지 못했습니다.\n" + folder + L"\n\n" + GetGitError(result));
        return false;
    }

    m_root = Utf8ToWide(result.output);
    while (!m_root.empty() && (m_root.back() == L'\n' || m_root.back() == L'\r'))
    {
        m_root.pop_back();
    }
    std::replace(m_root.begin(), m_root.end(), L'/', L'\\');
    m_commitGrid.selected = 0;
    Execute(CommandList(), std::wstring());
    return true;
}

GitState CGitPage::ReadState(const std::wstring& root)
{
    GitState state;
    ProcessResult status = RunGit(root, { L"status", L"--porcelain=v1", L"-z", L"--untracked-files=all" });
    ProcessResult branches = RunGit(root, { L"for-each-ref", L"--format=%(HEAD)%09%(refname)%09%(upstream:track,nobracket)", L"refs/heads", L"refs/remotes" });

    if (status.exitCode != 0)
    {
        state.error = GetGitError(status);
        return state;
    }

    // -z 로 받으면 항목이 널 글자로 나뉘고, 이름이 바뀐 파일은 옛 이름이 다음 항목으로 따라온다
    std::vector<std::string> items = Split(status.output, '\0');
    for (size_t i = 0; i < items.size(); ++i)
    {
        if (items[i].size() < 4)
        {
            continue;
        }
        GitFile file;
        file.staged = static_cast<wchar_t>(items[i][0]);
        file.changed = static_cast<wchar_t>(items[i][1]);
        file.path = Utf8ToWide(items[i].substr(3));
        state.files.push_back(file);
        if (file.staged == L'R' || file.staged == L'C')
        {
            ++i;
        }
    }

    for (const std::string& line : Split(branches.output, '\n'))
    {
        std::vector<std::string> parts = Split(line, '\t');
        const std::string heads = "refs/heads/";
        const std::string remotes = "refs/remotes/";
        GitBranch branch;

        if (parts.size() < 2 || parts[1].find("/HEAD") != std::string::npos)
        {
            continue;
        }
        branch.isCurrent = parts[0] == "*";
        if (parts[1].compare(0, heads.size(), heads) == 0)
        {
            branch.name = Utf8ToWide(parts[1].substr(heads.size()));
        }
        else
        {
            branch.isRemote = true;
            branch.name = Utf8ToWide(parts[1].substr(remotes.size()));
        }
        if (parts.size() > 2)
        {
            // "ahead 2, behind 1" 을 화살표로 줄여 적는다
            std::istringstream words(parts[2]);
            std::string word;
            int count = 0;
            while (words >> word >> count)
            {
                if (word == "ahead")
                {
                    branch.track += L"\x2191" + std::to_wstring(count) + L" ";
                }
                if (word == "behind")
                {
                    branch.track += L"\x2193" + std::to_wstring(count) + L" ";
                }
                char comma = 0;
                words >> comma;
            }
        }
        state.branches.push_back(branch);
    }

    // 칸은 0x1F, 커밋은 0x1E 로 나눈다. 커밋 설명에 들어갈 일이 없는 글자들이다.
    ProcessResult log = RunGit(root, { L"log", L"--all", L"--topo-order", L"-n", MAX_COMMITS, L"--date=format:%Y-%m-%d %H:%M", L"--pretty=format:%H%x1f%P%x1f%an%x1f%ad%x1f%s%x1f%D%x1e" });
    for (std::string line : Split(log.output, '\x1e'))
    {
        if (!line.empty() && line[0] == '\n')
        {
            line.erase(0, 1);
        }
        std::vector<std::string> parts = Split(line, '\x1f');
        if (parts.size() < 5)
        {
            continue;
        }

        GitCommit commit;
        commit.hash = parts[0];
        commit.parents = Split(parts[1], ' ');
        commit.author = Utf8ToWide(parts[2]);
        commit.date = Utf8ToWide(parts[3]);
        commit.subject = Utf8ToWide(parts[4]);
        if (parts.size() > 5)
        {
            commit.refs = Utf8ToWide(parts[5]);
        }
        state.commits.push_back(commit);
    }
    MakeLanes(state);
    state.ok = true;
    return state;
}

// 커밋마다 가지 그림의 칸을 정한다. lanes 에는 칸마다 다음에 나와야 할 커밋을 적어 둔다.
void CGitPage::MakeLanes(GitState& state)
{
    std::vector<std::string> lanes;
    GitCommit* above = nullptr;

    for (GitCommit& commit : state.commits)
    {
        std::vector<std::string> before;
        size_t lane = std::find(lanes.begin(), lanes.end(), commit.hash) - lanes.begin();

        if (lane == lanes.size())
        {
            // 아무도 기다리지 않던 커밋은 가지의 끝이다. 빈칸이 있으면 거기에 놓는다.
            lane = std::find(lanes.begin(), lanes.end(), std::string()) - lanes.begin();
            if (lane == lanes.size())
            {
                lanes.push_back(std::string());
            }
        }
        commit.lane = static_cast<int>(lane);
        before = lanes;
        before[lane] = commit.hash;

        // 여러 가지가 이 커밋에서 만나면, 윗줄에서 내려오는 선을 모두 이 커밋의 칸으로 모은다
        for (size_t i = 0; i < lanes.size(); ++i)
        {
            if (lanes[i] != commit.hash)
            {
                continue;
            }
            lanes[i].clear();
            for (size_t k = 0; above != nullptr && k < above->links.size(); ++k)
            {
                if (above->links[k].second == static_cast<int>(i))
                {
                    above->links[k].second = commit.lane;
                }
            }
        }
        above = &commit;

        std::vector<int> parentLanes;
        for (size_t i = 0; i < commit.parents.size(); ++i)
        {
            size_t target = std::find(lanes.begin(), lanes.end(), commit.parents[i]) - lanes.begin();
            if (target == lanes.size())
            {
                target = lane;
                if (i > 0 || !lanes[lane].empty())
                {
                    target = std::find(lanes.begin(), lanes.end(), std::string()) - lanes.begin();
                }
                if (target == lanes.size())
                {
                    lanes.push_back(std::string());
                }
                lanes[target] = commit.parents[i];
            }
            parentLanes.push_back(static_cast<int>(target));
        }

        // 이 줄에서 다음 줄로 내려가는 선. 다른 가지는 제자리로, 이 커밋은 부모가 있는 칸으로 간다.
        for (size_t i = 0; i < before.size(); ++i)
        {
            if (i != lane && !before[i].empty() && before[i] != commit.hash)
            {
                commit.links.push_back({ static_cast<int>(i), static_cast<int>(i) });
            }
        }
        for (int target : parentLanes)
        {
            commit.links.push_back({ static_cast<int>(lane), target });
        }
        while (!lanes.empty() && lanes.back().empty())
        {
            lanes.pop_back();
        }
        state.laneCount = std::max(state.laneCount, static_cast<int>(before.size()));
    }
}

void CGitPage::Run(CGitPage* self, CommandList commands)
{
    std::wstring error;

    for (const std::vector<std::wstring>& command : commands)
    {
        ProcessResult result = RunGit(self->m_root, command);
        if (result.exitCode != 0)
        {
            error = GetGitError(result);
            break;
        }
    }

    GitState state = ReadState(self->m_root);
    {
        std::lock_guard<std::mutex> guard(self->m_lock);
        self->m_next = state;
        self->m_nextError = error;
        self->m_hasNext = true;
    }
    PostMessageW(self->m_host.GetWindow(), WM_PAGE_RESULT, self->id, 0);
}

void CGitPage::Execute(const CommandList& commands, const std::wstring& message)
{
    if (m_busy)
    {
        m_host.SetMessage(L"앞의 작업이 끝나기를 기다리고 있습니다");
        return;
    }
    if (m_thread.joinable())
    {
        m_thread.join();
    }
    m_busy = true;
    m_doneMessage = message;
    m_running.clear();
    if (!commands.empty())
    {
        m_running = L"git " + commands[0][0];
    }
    m_thread = std::thread(Run, this, commands);
    m_host.Redraw();
}

void CGitPage::OnResult()
{
    std::wstring error;

    {
        std::lock_guard<std::mutex> guard(m_lock);
        if (!m_hasNext)
        {
            return;
        }
        m_state = m_next;
        error = m_nextError;
        m_hasNext = false;
    }
    m_busy = false;
    FillGrids();
    m_host.Redraw();
    if (!m_state.ok)
    {
        m_host.ShowError(m_state.error);
    }
    else if (!error.empty())
    {
        m_host.ShowError(L"Git 이 다음과 같이 답했습니다.\n\n" + error);
    }
    else if (!m_doneMessage.empty())
    {
        m_host.SetMessage(m_doneMessage);
    }
}

bool CGitPage::IsWorking() const
{
    return m_commitGrid.selected <= 0;
}

void CGitPage::FillGrids()
{
    int selected = std::max(0, m_commitGrid.selected);

    m_branchGrid.rows.clear();
    for (const GitBranch& branch : m_state.branches)
    {
        GridRow row;
        row.cells = { branch.name, branch.track };
        row.bold = branch.isCurrent;
        m_branchGrid.rows.push_back(row);
    }

    // 맨 윗줄은 아직 커밋하지 않은 변경이다
    m_commitGrid.columns[0].width = std::min(160.0f, m_state.laneCount * LANE_WIDTH + 14.0f);
    m_commitGrid.rows.clear();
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
        m_commitGrid.rows.push_back(row);
    }
    m_commitGrid.selected = std::min(selected, static_cast<int>(m_commitGrid.rows.size()) - 1);
    FillFiles();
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

static bool IsConflict(const GitFile& file)
{
    return file.staged == L'U' || file.changed == L'U' || (file.staged == L'A' && file.changed == L'A') || (file.staged == L'D' && file.changed == L'D');
}

void CGitPage::FillFiles()
{
    const Theme& theme = m_host.GetUi().GetTheme();

    m_files.clear();
    if (IsWorking())
    {
        m_files = m_state.files;
    }
    else
    {
        const GitCommit& commit = m_state.commits[m_commitGrid.selected - 1];
        ProcessResult result = RunGit(m_root, { L"show", L"--name-status", L"--format=", L"-m", L"--first-parent", L"-z", Utf8ToWide(commit.hash) });
        std::vector<std::string> items = Split(result.output, '\0');
        for (size_t i = 0; i + 1 < items.size(); i += 2)
        {
            GitFile file;
            file.staged = static_cast<wchar_t>(items[i][0]);
            if (file.staged == L'R' || file.staged == L'C')
            {
                ++i;
            }
            if (i + 1 < items.size())
            {
                file.path = Utf8ToWide(items[i + 1]);
                m_files.push_back(file);
            }
        }
    }

    m_fileGrid.rows.clear();
    m_fileGrid.selected = -1;
    for (const GitFile& file : m_files)
    {
        GridRow row;
        std::wstring state = GetStateName(file.staged);
        row.mark = theme.wordColor[DIFF_COLOR_ADDED];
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
        m_fileGrid.rows.push_back(row);
    }
}

std::wstring CGitPage::GetTitle() const
{
    return GetFileName(m_root);
}

IconId CGitPage::GetIcon() const
{
    return ICON_BRANCH;
}

void CGitPage::DrawTools(float& x, float y)
{
    CUi& ui = m_host.GetUi();

    ui.ToolSeparator(x, y);
    ui.ToolButton(x, y, ICON_REFRESH, L"가져오기", CMD_GIT_FETCH, L"원본 저장소의 새 이력만 읽어 온다", !m_busy);
    ui.ToolButton(x, y, ICON_PULL, L"받기", CMD_GIT_PULL, L"원본 저장소의 변경을 내 브랜치에 합친다", !m_busy);
    ui.ToolButton(x, y, ICON_PUSH, L"올리기", CMD_GIT_PUSH, L"내 커밋을 원본 저장소로 보낸다", !m_busy);
    ui.ToolSeparator(x, y);
    ui.ToolButton(x, y, ICON_BRANCH, L"새 브랜치", CMD_GIT_NEW_BRANCH, L"지금 커밋에서 새 브랜치를 만들고 옮겨 간다", !m_busy);
    ui.ToolButton(x, y, ICON_MERGE, L"병합", CMD_GIT_MERGE, L"왼쪽에서 고른 브랜치를 지금 브랜치에 합친다", IsEnabled(CMD_GIT_MERGE));
}

void CGitPage::Draw()
{
    CUi& ui = m_host.GetUi();
    CCanvas& canvas = m_host.GetCanvas();
    const Theme& theme = ui.GetTheme();
    float right = m_rect.left + BRANCH_WIDTH;
    float middle = std::floor(m_rect.top + (m_rect.bottom - m_rect.top) * 0.55f);

    canvas.FillRect(m_rect, theme.panel);
    m_branchGrid.Draw(ui, D2D1::RectF(m_rect.left, m_rect.top, right, m_rect.bottom), CMD_GIT_BRANCH_ROW);
    m_commitGrid.Draw(ui, D2D1::RectF(right + 1.0f, m_rect.top, m_rect.right, middle), CMD_GIT_COMMIT_ROW);
    DrawGraph();
    canvas.DrawLine(right + 0.5f, m_rect.top, right + 0.5f, m_rect.bottom, theme.border, 1.0f);
    canvas.DrawLine(right, middle + 0.5f, m_rect.right, middle + 0.5f, theme.border, 1.0f);

    float filesRight = m_rect.right;
    if (IsWorking())
    {
        filesRight = std::floor(right + (m_rect.right - right) * 0.58f);
    }

    // 커밋할 파일을 고르는 단추 줄
    float top = middle + 1.0f;
    if (IsWorking())
    {
        float x = right + 6.0f;
        ui.ToolButton(x, top + 2.0f, ICON_CHECK, L"모두 올림", CMD_GIT_STAGE_ALL, L"바뀐 파일을 모두 커밋할 목록에 올린다", !m_state.files.empty() && !m_busy);
        ui.ToolButton(x, top + 2.0f, ICON_PLUS, L"올림", CMD_GIT_STAGE, L"고른 파일을 커밋할 목록에 올린다", IsEnabled(CMD_GIT_STAGE));
        ui.ToolButton(x, top + 2.0f, ICON_NONE, L"내림", CMD_GIT_UNSTAGE, L"고른 파일을 커밋할 목록에서 뺀다", IsEnabled(CMD_GIT_UNSTAGE));
        top += 30.0f;
    }
    m_fileGrid.Draw(ui, D2D1::RectF(right + 1.0f, top, filesRight, m_rect.bottom), CMD_GIT_FILE_ROW);
    if (!IsWorking())
    {
        ShowEdit(false);
        return;
    }

    int stagedCount = 0;
    for (const GitFile& file : m_state.files)
    {
        if (file.staged != L' ' && file.staged != L'?')
        {
            ++stagedCount;
        }
    }
    canvas.DrawLine(filesRight + 0.5f, middle, filesRight + 0.5f, m_rect.bottom, theme.border, 1.0f);
    ui.Label(L"커밋 설명", filesRight + 12.0f, middle + 6.0f, theme.muted, 12.0f);

    // 입력 칸은 Windows 의 창이라 위치가 바뀔 때만 옮긴다. 매번 옮기면 깜빡인다.
    D2D1_RECT_F edit = D2D1::RectF(filesRight + 12.0f, middle + 30.0f, m_rect.right - 12.0f, m_rect.bottom - 44.0f);
    canvas.FrameRound(edit, std::min(theme.corner, 4.0f), theme.border, 1.0f);
    ShowEdit(true);
    if (memcmp(&edit, &m_editRect, sizeof(edit)) != 0)
    {
        float scale = canvas.GetScale();
        m_editRect = edit;
        MoveWindow(m_edit, static_cast<int>((edit.left + 6.0f) * scale), static_cast<int>((edit.top + 5.0f) * scale), static_cast<int>((edit.right - edit.left - 12.0f) * scale), static_cast<int>(std::max(10.0f, edit.bottom - edit.top - 10.0f) * scale), TRUE);
    }
    ui.TextButton(D2D1::RectF(m_rect.right - 132.0f, m_rect.bottom - 36.0f, m_rect.right - 12.0f, m_rect.bottom - 8.0f), L"커밋 (" + std::to_wstring(stagedCount) + L"개)", CMD_GIT_COMMIT, 0, stagedCount > 0 && !m_busy, true);
}

void CGitPage::DrawGraph()
{
    static const UINT32 colors[] = { 0x3794FF, 0xD16969, 0x4EC9B0, 0xC586C0, 0xD7BA7D, 0x6A9955, 0xCE9178 };

    CCanvas& canvas = m_host.GetCanvas();
    float left = m_rect.left + BRANCH_WIDTH + 12.0f;
    float height = CGrid::GetRowHeight();
    float top = m_rect.top + 24.0f;
    float bottom = std::floor(m_rect.top + (m_rect.bottom - m_rect.top) * 0.55f);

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

void CGitPage::ShowEdit(bool show)
{
    if (!show)
    {
        if (m_edit != nullptr)
        {
            ShowWindow(m_edit, SW_HIDE);
        }
        return;
    }
    if (m_edit == nullptr)
    {
        m_edit = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN, 0, 0, 10, 10, m_host.GetWindow(), nullptr, nullptr, nullptr);
        m_editFont = CreateFontW(-static_cast<int>(13.0f * m_host.GetCanvas().GetScale()), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"맑은 고딕");
        SendMessageW(m_edit, WM_SETFONT, reinterpret_cast<WPARAM>(m_editFont), TRUE);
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
}

void CGitPage::OnSettings()
{
    m_editRect = D2D1::RectF(0.0f, 0.0f, 0.0f, 0.0f);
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

bool CGitPage::OnMouseDown(float x, float y, int clicks, bool)
{
    if (m_branchGrid.OnMouseDown(x, y) || m_commitGrid.OnMouseDown(x, y) || m_fileGrid.OnMouseDown(x, y))
    {
        return true;
    }

    const UiHit* hit = m_host.GetUi().Find(x, y);
    if (hit == nullptr)
    {
        return false;
    }
    if (hit->command == CMD_GIT_BRANCH_ROW)
    {
        m_branchGrid.selected = hit->value;
        if (clicks == 2)
        {
            OnCommand(CMD_GIT_SWITCH, 0);
        }
        return true;
    }
    if (hit->command == CMD_GIT_COMMIT_ROW)
    {
        if (m_commitGrid.selected != hit->value)
        {
            m_commitGrid.selected = hit->value;
            FillFiles();
        }
        return true;
    }
    if (hit->command == CMD_GIT_FILE_ROW)
    {
        m_fileGrid.selected = hit->value;
        if (clicks == 2)
        {
            OpenFile(hit->value);
        }
        return true;
    }
    return false;
}

bool CGitPage::OnMouseMove(float, float y, bool pressed)
{
    return m_branchGrid.OnMouseMove(y, pressed) || m_commitGrid.OnMouseMove(y, pressed) || m_fileGrid.OnMouseMove(y, pressed);
}

void CGitPage::OnMouseUp()
{
    m_branchGrid.OnMouseUp();
    m_commitGrid.OnMouseUp();
    m_fileGrid.OnMouseUp();
}

void CGitPage::OnWheel(float notches, bool)
{
    POINT point = {};
    float scale = m_host.GetCanvas().GetScale();

    GetCursorPos(&point);
    ScreenToClient(m_host.GetWindow(), &point);
    for (CGrid* grid : { &m_branchGrid, &m_commitGrid, &m_fileGrid })
    {
        if (grid->Contains(point.x / scale, point.y / scale))
        {
            grid->Scroll(-notches * 3.0f);
        }
    }
}

bool CGitPage::OnKey(WPARAM key, bool, bool)
{
    int move = 0;

    if (key == VK_UP)
    {
        move = -1;
    }
    if (key == VK_DOWN)
    {
        move = 1;
    }
    if (move == 0)
    {
        return false;
    }
    m_commitGrid.selected = std::clamp(m_commitGrid.selected + move, 0, std::max(0, static_cast<int>(m_commitGrid.rows.size()) - 1));
    m_commitGrid.ShowSelected();
    FillFiles();
    return true;
}

void CGitPage::OnContextMenu(float x, float y)
{
    HMENU menu = CreatePopupMenu();

    OnMouseDown(x, y, 1, false);
    m_host.Redraw();
    if (m_branchGrid.Contains(x, y) && GetSelectedBranch() != nullptr)
    {
        AppendMenuW(menu, MF_STRING, CMD_GIT_SWITCH, L"이 브랜치로 옮겨 가기");
        AppendMenuW(menu, MF_STRING, CMD_GIT_MERGE, L"지금 브랜치에 합치기");
    }
    else if (m_fileGrid.Contains(x, y) && m_fileGrid.selected >= 0 && m_fileGrid.selected < static_cast<int>(m_files.size()))
    {
        AppendMenuW(menu, MF_STRING, CMD_FOLDER_OPEN, L"비교하기");
        if (IsWorking())
        {
            if (IsConflict(m_files[m_fileGrid.selected]))
            {
                AppendMenuW(menu, MF_STRING, CMD_GIT_RESOLVE, L"충돌을 해결한 것으로 표시");
            }
            AppendMenuW(menu, MF_STRING, CMD_GIT_STAGE, L"커밋할 목록에 올리기");
            AppendMenuW(menu, MF_STRING, CMD_GIT_UNSTAGE, L"커밋할 목록에서 내리기");
            AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
            AppendMenuW(menu, MF_STRING, CMD_GIT_DISCARD, L"고친 내용 버리기");
        }
    }
    else
    {
        AppendMenuW(menu, MF_STRING, CMD_GIT_REFRESH, L"새로 고침");
    }
    OnCommand(m_host.ShowMenu(menu), 0);
}

const GitBranch* CGitPage::GetSelectedBranch() const
{
    if (m_branchGrid.selected < 0 || m_branchGrid.selected >= static_cast<int>(m_state.branches.size()))
    {
        return nullptr;
    }
    return &m_state.branches[m_branchGrid.selected];
}

void CGitPage::OpenFile(int row)
{
    const GitFile file = m_files[row];
    std::wstring slashPath = file.path;

    std::replace(slashPath.begin(), slashPath.end(), L'\\', L'/');
    if (IsWorking())
    {
        if (IsConflict(file))
        {
            OpenConflict(file);
            return;
        }

        // 왼쪽은 마지막 커밋의 내용, 오른쪽은 고칠 수 있는 실제 파일이다
        ProcessResult old = RunGit(m_root, { L"show", L"HEAD:" + slashPath });
        std::wstring path = m_root + L"\\" + file.path;
        std::replace(path.begin(), path.end(), L'/', L'\\');

        wchar_t temp[MAX_PATH] = {};
        GetTempPathW(MAX_PATH, temp);
        std::wstring before = std::wstring(temp) + L"HEAD_" + GetFileName(path);
        HANDLE handle = CreateFileW(before.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        DWORD written = 0;
        if (handle != INVALID_HANDLE_VALUE)
        {
            WriteFile(handle, old.output.data(), static_cast<DWORD>(old.output.size()), &written, nullptr);
            CloseHandle(handle);
        }
        if (file.changed == L'D' || GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES)
        {
            m_host.OpenMemoryPair(file.path, old.output, std::string());
            return;
        }
        m_host.OpenPair(before, path);
        return;
    }

    const std::wstring hash = Utf8ToWide(m_state.commits[m_commitGrid.selected - 1].hash);
    ProcessResult before = RunGit(m_root, { L"show", hash + L"^:" + slashPath });
    ProcessResult after = RunGit(m_root, { L"show", hash + L":" + slashPath });
    m_host.OpenMemoryPair(file.path, before.output, after.output);
}

// 충돌한 파일의 세 판을 꺼내 병합 화면으로 연다. Git 은 1번이 원본, 2번이 내 것, 3번이 상대 것이다.
void CGitPage::OpenConflict(const GitFile& file)
{
    static const wchar_t* const names[] = { L"BASE_", L"MINE_", L"THEIRS_" };
    std::wstring paths[3];
    wchar_t temp[MAX_PATH] = {};
    std::wstring output = m_root + L"\\" + file.path;

    std::replace(output.begin(), output.end(), L'/', L'\\');
    GetTempPathW(MAX_PATH, temp);
    for (int i = 0; i < 3; ++i)
    {
        ProcessResult result = RunGit(m_root, { L"show", L":" + std::to_wstring(i + 1) + L":" + file.path });
        DWORD written = 0;

        paths[i] = std::wstring(temp) + names[i] + GetFileName(output);
        HANDLE handle = CreateFileW(paths[i].c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (handle != INVALID_HANDLE_VALUE)
        {
            WriteFile(handle, result.output.data(), static_cast<DWORD>(result.output.size()), &written, nullptr);
            CloseHandle(handle);
        }
    }
    m_host.OpenMerge(paths[1], paths[0], paths[2], output);
    m_host.SetMessage(L"저장한 뒤 저장소 화면에서 \"충돌을 해결한 것으로 표시\" 를 누르십시오");
}

void CGitPage::Commit()
{
    std::wstring message(GetWindowTextLengthW(m_edit) + 1, L'\0');

    GetWindowTextW(m_edit, &message[0], static_cast<int>(message.size()));
    message.resize(wcslen(message.c_str()));
    if (message.find_first_not_of(L" \t\r\n") == std::wstring::npos)
    {
        m_host.SetMessage(L"커밋 설명을 적어 주십시오");
        SetFocus(m_edit);
        return;
    }

    // 명령줄 인자는 줄바꿈과 따옴표 처리가 까다로워 표준 입력으로 넘긴다
    ProcessResult result = RunGit(m_root, { L"commit", L"-F", L"-" }, WideToUtf8(message));
    if (result.exitCode != 0)
    {
        m_host.ShowError(L"커밋하지 못했습니다.\n\n" + GetGitError(result));
        return;
    }
    SetWindowTextW(m_edit, L"");
    Execute(CommandList(), L"커밋했습니다. 올리기를 눌러야 다른 사람에게 보입니다");
}

bool CGitPage::IsEnabled(int command) const
{
    bool hasFile = IsWorking() && m_fileGrid.selected >= 0 && m_fileGrid.selected < static_cast<int>(m_files.size());

    switch (command)
    {
    case CMD_GIT_FETCH:
    case CMD_GIT_PULL:
    case CMD_GIT_PUSH:
    case CMD_GIT_NEW_BRANCH:
    case CMD_GIT_STAGE_ALL:
    case CMD_GIT_COMMIT:
    case CMD_GIT_REFRESH:
    case CMD_GIT_IGNORE:
    case CMD_GIT_SHARE:
    case CMD_RELOAD:
        return !m_busy;
    case CMD_GIT_SWITCH:
    case CMD_GIT_MERGE:
        return !m_busy && GetSelectedBranch() != nullptr && !GetSelectedBranch()->isCurrent;
    case CMD_GIT_STAGE:
    case CMD_GIT_UNSTAGE:
    case CMD_GIT_DISCARD:
    case CMD_GIT_RESOLVE:
        return !m_busy && hasFile;
    case CMD_FOLDER_OPEN:
        return m_fileGrid.selected >= 0 && m_fileGrid.selected < static_cast<int>(m_files.size());
    default:
        return false;
    }
}

bool CGitPage::OnCommand(int command, int)
{
    if (!IsEnabled(command))
    {
        return false;
    }

    std::wstring path;
    if (m_fileGrid.selected >= 0 && m_fileGrid.selected < static_cast<int>(m_files.size()))
    {
        path = m_files[m_fileGrid.selected].path;
    }
    switch (command)
    {
    case CMD_RELOAD:
    case CMD_GIT_REFRESH:
        Execute(CommandList(), std::wstring());
        break;
    case CMD_GIT_FETCH:
        Execute({ { L"fetch", L"--all", L"--prune" } }, L"새 이력을 가져왔습니다");
        break;
    case CMD_GIT_PULL:
        Execute({ { L"pull", L"--no-rebase", L"--no-edit" } }, L"받았습니다");
        break;
    case CMD_GIT_PUSH:
        // 처음 올리는 브랜치도 같은 이름으로 연결되도록 -u 를 붙인다. 이미 연결된 브랜치에는 영향이 없다.
        Execute({ { L"push", L"-u", L"origin", L"HEAD" } }, L"올렸습니다");
        break;
    case CMD_GIT_NEW_BRANCH:
    {
        std::wstring name;
        if (AskText(m_host.GetWindow(), L"새 브랜치", L"브랜치 이름", name) && !name.empty())
        {
            Execute({ { L"switch", L"-c", name } }, name + L" 브랜치로 옮겼습니다");
        }
        break;
    }
    case CMD_GIT_SWITCH:
    {
        const GitBranch* branch = GetSelectedBranch();
        std::wstring name = branch->name;
        if (branch->isRemote)
        {
            // origin/기능 을 고르면 같은 이름의 내 브랜치를 만들어 옮겨 간다
            name = name.substr(name.find(L'/') + 1);
        }
        Execute({ { L"switch", name } }, name + L" 브랜치로 옮겼습니다");
        break;
    }
    case CMD_GIT_MERGE:
    {
        std::wstring name = GetSelectedBranch()->name;
        std::wstring text = name + L" 브랜치를 지금 브랜치에 합칩니다.";
        if (MessageBoxW(m_host.GetWindow(), text.c_str(), L"AdvancedMerge", MB_OKCANCEL | MB_ICONQUESTION) == IDOK)
        {
            Execute({ { L"merge", L"--no-edit", name } }, name + L" 을 합쳤습니다");
        }
        break;
    }
    case CMD_GIT_STAGE_ALL:
        Execute({ { L"add", L"-A" } }, std::wstring());
        break;
    case CMD_GIT_STAGE:
    case CMD_GIT_RESOLVE:
        Execute({ { L"add", L"-A", L"--", path } }, std::wstring());
        break;
    case CMD_GIT_UNSTAGE:
        // 첫 커밋 전에는 HEAD 가 없어 reset 이 실패하므로 목록에서만 지운다
        if (m_state.commits.empty())
        {
            Execute({ { L"rm", L"--cached", L"-q", L"--", path } }, std::wstring());
        }
        else
        {
            Execute({ { L"reset", L"-q", L"HEAD", L"--", path } }, std::wstring());
        }
        break;
    case CMD_GIT_DISCARD:
    {
        std::wstring text = L"고친 내용을 버리고 마지막 커밋으로 되돌립니다. 되살릴 수 없습니다.\n" + path;
        if (MessageBoxW(m_host.GetWindow(), text.c_str(), L"AdvancedMerge", MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2) != IDOK)
        {
            break;
        }
        if (m_files[m_fileGrid.selected].staged == L'?')
        {
            m_host.ShowError(L"아직 Git 이 관리하지 않는 새 파일입니다. 탐색기에서 직접 지워 주십시오.");
            break;
        }
        Execute({ { L"checkout", L"HEAD", L"--", path } }, L"되돌렸습니다");
        break;
    }
    case CMD_GIT_COMMIT:
        Commit();
        break;
    case CMD_GIT_SHARE:
        ShareRepository(m_host, m_root);
        Execute(CommandList(), std::wstring());
        break;
    case CMD_GIT_IGNORE:
    {
        // 이미 있으면 덮어쓰지 않는다
        std::wstring file = m_root + L"\\.gitignore";
        const std::string content = ".vs/\nx64/\nDebug/\nRelease/\nipch/\n*.obj\n*.pdb\n*.ilk\n*.pch\n*.idb\n*.ipdb\n*.iobj\n*.tlog\n*.sdf\n*.ncb\n*.aps\n*.suo\n*.user\n*.opensdf\n*.VC.db\n*.VC.opendb\n";
        HANDLE handle = CreateFileW(file.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        DWORD written = 0;
        if (handle == INVALID_HANDLE_VALUE)
        {
            m_host.SetMessage(L".gitignore 가 이미 있습니다");
            break;
        }
        WriteFile(handle, content.data(), static_cast<DWORD>(content.size()), &written, nullptr);
        CloseHandle(handle);
        Execute(CommandList(), L".gitignore 를 만들었습니다");
        break;
    }
    case CMD_FOLDER_OPEN:
        OpenFile(m_fileGrid.selected);
        break;
    }
    m_host.Redraw();
    return true;
}

std::wstring CGitPage::GetIssueText() const
{
    for (const GitBranch& branch : m_state.branches)
    {
        if (branch.isCurrent)
        {
            return branch.name + L"   " + branch.track;
        }
    }
    return std::wstring();
}

std::wstring CGitPage::GetPositionText() const
{
    if (m_busy && !m_running.empty())
    {
        return m_running + L" 실행 중";
    }
    return m_root;
}

bool CGitPage::IsBusy() const
{
    return m_busy;
}

std::wstring CloneRepository(IHost& host)
{
    std::wstring address;

    if (!AskText(host.GetWindow(), L"저장소 복제", L"원본 저장소의 위치 (공유폴더 경로 또는 주소)", address) || address.empty())
    {
        return std::wstring();
    }

    std::wstring parent = AskFolder(host.GetWindow(), L"작업 폴더를 만들 위치");
    if (parent.empty())
    {
        return std::wstring();
    }

    std::wstring name = GetFileName(address);
    if (name.size() > 4 && name.compare(name.size() - 4, 4, L".git") == 0)
    {
        name.resize(name.size() - 4);
    }
    SetCursor(LoadCursorW(nullptr, IDC_WAIT));
    ProcessResult result = RunGit(parent, { L"clone", address, name });
    if (result.exitCode != 0)
    {
        host.ShowError(L"복제하지 못했습니다.\n\n" + GetGitError(result));
        return std::wstring();
    }
    return parent + L"\\" + name;
}

void ShareRepository(IHost& host, const std::wstring& folder)
{
    std::wstring parent = AskFolder(host.GetWindow(), L"원본 저장소를 둘 공유폴더");
    if (parent.empty())
    {
        return;
    }

    std::wstring target = parent + L"\\" + GetFileName(folder) + L".git";
    std::wstring text = L"공유폴더에 원본 저장소를 만들고 지금 브랜치를 올립니다.\n" + target;
    if (GetFileAttributesW(target.c_str()) != INVALID_FILE_ATTRIBUTES)
    {
        host.ShowError(L"같은 이름이 이미 있습니다.\n" + target);
        return;
    }
    if (MessageBoxW(host.GetWindow(), text.c_str(), L"AdvancedMerge", MB_OKCANCEL | MB_ICONQUESTION) != IDOK)
    {
        return;
    }

    ProcessResult result = RunGit(folder, { L"init", L"--bare", L"-b", L"main", target });
    if (result.exitCode == 0)
    {
        result = RunGit(folder, { L"remote", L"add", L"origin", target });
    }
    if (result.exitCode == 0)
    {
        result = RunGit(folder, { L"push", L"-u", L"origin", L"HEAD" });
    }
    if (result.exitCode != 0)
    {
        host.ShowError(L"원본 저장소를 만드는 중 오류가 났습니다.\n\n" + GetGitError(result));
        return;
    }
    host.SetMessage(L"원본 저장소를 만들고 올렸습니다. 다른 PC에서는 저장소 복제로 받으면 됩니다");
}
