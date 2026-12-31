// CGitPage 가운데 Git 에 일을 시키는 부분. 화면을 그리는 부분은 GitPage.cpp 에 있다.

#include "GitPage.h"

#include "GitShare.h"
#include "../core/GitSetup.h"

#include <algorithm>

// 입력 칸은 CRLF 라야 줄을 바꾼다
static std::wstring ToEditText(const std::wstring& message)
{
    std::wstring text;

    for (wchar_t c : message)
    {
        if (c == L'\n')
        {
            text.push_back(L'\r');
        }
        if (c != L'\r')
        {
            text.push_back(c);
        }
    }
    return text;
}

void CGitPage::Run(CGitPage* self, CommandList commands, CProcessControl* control)
{
    std::wstring error;
    bool isRejected = false;

    for (const std::vector<std::wstring>& command : commands)
    {
        ProcessResult result = RunGit(self->m_root, command, std::string(), control);
        if (control->IsCanceled())
        {
            break;
        }
        if (result.exitCode != 0)
        {
            error = ExplainGitError(result);
            isRejected = IsPushRejected(result);
            break;
        }
    }

    GitState state = ReadGitState(self->m_root);
    {
        std::lock_guard<std::mutex> guard(self->m_lock);
        self->m_next = state;
        self->m_nextError = error;
        self->m_nextRejected = isRejected;
        self->m_hasNext = true;
    }
    PostMessageW(self->m_host.GetWindow(), WM_PAGE_RESULT, self->id, 0);
}

void CGitPage::Execute(const CommandList& commands, const std::wstring& message, bool isNetwork)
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
    m_isNetwork = isNetwork;
    m_doneMessage = message;
    m_running.clear();
    if (!commands.empty())
    {
        m_running = commands.back()[0];
        if (m_running == L"push")
        {
            m_running = L"올리는";
        }
        else if (m_running == L"pull")
        {
            m_running = L"받는";
        }
        else
        {
            m_running = L"새 이력을 가져오는";
        }
    }
    m_control = std::make_unique<CProcessControl>();
    m_thread = std::thread(Run, this, commands, m_control.get());
    m_host.Redraw();
}

void CGitPage::OnResult()
{
    const GitCommit* shown = GetShownCommit();
    std::wstring error;
    std::string hash;
    bool isRejected = false;
    bool isCanceled = false;

    OnPatch();
    if (shown != nullptr)
    {
        hash = shown->hash;
    }
    {
        std::lock_guard<std::mutex> guard(m_lock);
        if (!m_hasNext)
        {
            return;
        }
        m_hasNext = false;
        error = m_nextError;
        isRejected = m_nextRejected;
    }
    m_thread.join();
    if (m_next.operation != OPERATION_NONE && m_state.operation == OPERATION_NONE)
    {
        // 방금 충돌이 났다. 해결할 파일이 보이는 작업 중인 변경으로 데려간다.
        hash.clear();
        m_stashHash.clear();
    }
    m_state = m_next;
    isCanceled = m_control->IsCanceled();
    m_busy = false;
    FillGrids(hash);

    // 충돌을 해결한 뒤의 커밋 설명은 Git 이 준비해 둔 것을 쓴다
    if (m_state.operation != OPERATION_NONE && !m_state.preparedMessage.empty())
    {
        // 다른 탭을 보고 있을 수 있으므로 만들기만 하고 보이지는 않게 둔다
        if (m_edit == nullptr)
        {
            m_edit = CreateEdit(ES_WANTRETURN);
        }
        if (GetWindowTextLengthW(m_edit) == 0)
        {
            SetWindowTextW(m_edit, ToEditText(m_state.preparedMessage).c_str());
        }
    }
    m_host.Redraw();
    if (!m_state.ok)
    {
        m_host.ShowError(m_state.error);
    }
    else if (isCanceled)
    {
        m_host.SetMessage(L"그만두었습니다");
    }
    else if (isRejected)
    {
        if (Ask(L"다른 사람이 먼저 올린 커밋이 있어 올리지 못했습니다.\n그 커밋을 받아 합친 뒤 다시 올릴까요?", false))
        {
            Pull(true);
        }
    }
    else if (!error.empty())
    {
        m_host.ShowError(error);
    }
    else if (!m_doneMessage.empty())
    {
        m_host.SetMessage(m_doneMessage);
    }
}

bool CGitPage::Ask(const std::wstring& text, bool isDangerous) const
{
    UINT style = MB_OKCANCEL | MB_ICONQUESTION;

    if (isDangerous)
    {
        style = MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2;
    }
    return MessageBoxW(m_host.GetWindow(), text.c_str(), L"AdvancedMerge", style) == IDOK;
}

const GitBranch* CGitPage::GetSelectedBranch() const
{
    const SideItem* item = GetSelectedSide();

    if (item == nullptr || item->kind != SIDE_BRANCH)
    {
        return nullptr;
    }
    return &m_state.branches[item->index];
}

const GitRemote* CGitPage::GetSelectedRemote() const
{
    const SideItem* item = GetSelectedSide();

    if (item == nullptr || item->kind != SIDE_REMOTE)
    {
        return nullptr;
    }
    return &m_state.remotes[item->index];
}

const GitTag* CGitPage::GetSelectedTag() const
{
    const SideItem* item = GetSelectedSide();

    if (item == nullptr || item->kind != SIDE_TAG)
    {
        return nullptr;
    }
    return &m_state.tags[item->index];
}

// 최신본이 설정에서 고른 쪽에 오도록 연다
void CGitPage::OpenVersions(const std::wstring& name, const std::string& older, const std::string& newer)
{
    if (m_host.GetSettings().newLeft)
    {
        m_host.OpenMemoryPair(name, newer, older);
        return;
    }
    m_host.OpenMemoryPair(name, older, newer);
}

void CGitPage::OpenFile(int row)
{
    if (row < 0 || row >= static_cast<int>(m_files.size()))
    {
        return;
    }

    const GitFile file = m_files[row];
    std::wstring oldPath = file.path;

    // 이름이 바뀐 파일은 앞의 커밋에서 옛 이름으로 찾아야 한다
    if (!file.oldPath.empty())
    {
        oldPath = file.oldPath;
    }
    if (IsWorking())
    {
        if (IsConflict(file))
        {
            OpenConflict(file);
            return;
        }

        // 한쪽은 마지막 커밋의 내용, 다른 쪽은 고칠 수 있는 실제 파일이다
        ProcessResult old = RunGit(m_root, { L"show", L"HEAD:" + oldPath });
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
            OpenVersions(file.path, old.output, std::string());
            return;
        }
        if (m_host.GetSettings().newLeft)
        {
            std::swap(before, path);
        }
        m_host.OpenPair(before, path);
        return;
    }

    const std::wstring hash = Utf8ToWide(GetShownCommit()->hash);
    ProcessResult before = RunGit(m_root, { L"show", hash + L"^:" + oldPath });
    ProcessResult after = RunGit(m_root, { L"show", hash + L":" + file.path });
    if (after.exitCode != 0 && IsStash())
    {
        // 치워 둘 때 새로 만든 파일이었던 것은 셋째 부모에 따로 담겨 있다
        after = RunGit(m_root, { L"show", hash + L"^3:" + file.path });
    }
    OpenVersions(file.path, before.output, after.output);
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

// 어느 원격으로 올릴지. 여러 개면 메뉴로 묻는다. 그만두면 빈 문자열
std::wstring CGitPage::ChooseRemote()
{
    const GitBranch* branch = m_state.GetCurrentBranch();

    if (branch != nullptr && !branch->upstream.empty() && !branch->upstreamRemote.empty())
    {
        return branch->upstreamRemote;
    }
    if (m_state.remotes.empty())
    {
        AddRemote();
        return std::wstring();
    }
    if (m_state.remotes.size() == 1)
    {
        return m_state.remotes[0].name;
    }

    HMENU menu = CreatePopupMenu();
    for (size_t i = 0; i < m_state.remotes.size(); ++i)
    {
        std::wstring text = m_state.remotes[i].name + L"   " + GetShortAddress(m_state.remotes[i].address);
        AppendMenuW(menu, MF_STRING, i + 1, text.c_str());
    }
    int chosen = m_host.ShowMenu(menu);
    if (chosen <= 0 || chosen > static_cast<int>(m_state.remotes.size()))
    {
        return std::wstring();
    }
    return m_state.remotes[chosen - 1].name;
}

void CGitPage::Pull(bool thenPush)
{
    const GitBranch* branch = m_state.GetCurrentBranch();
    CommandList commands;
    std::wstring message = L"받았습니다";

    if (branch == nullptr)
    {
        m_host.SetMessage(L"브랜치로 옮긴 뒤에 받을 수 있습니다");
        return;
    }

    const std::wstring name = branch->name;
    if (branch->upstream.empty())
    {
        // 같은 이름의 원격 브랜치가 있으면 연결한 뒤 받는다
        std::wstring remote = ChooseRemote();
        if (remote.empty())
        {
            return;
        }
        if (m_state.FindBranch(remote + L"/" + name) == nullptr)
        {
            m_host.ShowError(L"원격에 " + name + L" 브랜치가 없습니다.\n가져오기를 한 번 해 보고, 그래도 없으면 먼저 올리기를 하십시오.");
            return;
        }
        commands.push_back({ L"branch", L"--set-upstream-to=" + remote + L"/" + name });
    }
    commands.push_back({ L"pull", L"--no-rebase", L"--no-edit", L"--progress" });
    if (thenPush)
    {
        // 받다가 충돌이 나면 여기까지 오지 않는다
        commands.push_back({ L"push", L"--progress" });
        message = L"받아서 합친 뒤 올렸습니다";

        std::wstring remote = ChooseRemote();
        if (remote.empty())
        {
            return;
        }
        commands.back().insert(commands.back().end(), { L"-u", remote, L"HEAD" });
    }
    Execute(commands, message, true);
}

void CGitPage::Push()
{
    const GitBranch* branch = m_state.GetCurrentBranch();
    bool isKnown = false;

    if (branch == nullptr)
    {
        m_host.SetMessage(L"브랜치로 옮긴 뒤에 올릴 수 있습니다");
        return;
    }

    const std::wstring name = branch->name;
    std::wstring remote = ChooseRemote();
    if (remote.empty())
    {
        return;
    }

    // 한 번도 주고받지 않은 서버에 처음 올릴 때만 주소를 확인받는다
    for (const GitBranch& other : m_state.branches)
    {
        if (other.remote == remote)
        {
            isKnown = true;
        }
    }
    for (const GitRemote& item : m_state.remotes)
    {
        if (item.name == remote && !isKnown && IsServerAddress(item.address) && !Ask(L"이 서버에 처음 올립니다. 주소가 맞습니까?\n\n" + GetShortAddress(item.address), false))
        {
            return;
        }
    }

    // 처음 올리는 브랜치도 같은 이름으로 연결되도록 -u 를 붙인다. 이미 연결된 브랜치에는 영향이 없다.
    Execute({ { L"push", L"--progress", L"-u", remote, L"HEAD" } }, name + L" 브랜치를 올렸습니다", true);
}

void CGitPage::AddRemote()
{
    std::wstring address;
    std::wstring name = L"origin";

    if (!AskText(m_host.GetWindow(), L"원격 저장소 연결", L"주소 (https 주소, SSH 주소, 공유폴더 경로)", address))
    {
        return;
    }
    address = CleanAddress(address);
    if (address.empty())
    {
        return;
    }
    for (const GitRemote& remote : m_state.remotes)
    {
        if (remote.name == name)
        {
            name.clear();
            break;
        }
    }
    if (name.empty() && (!AskText(m_host.GetWindow(), L"원격 저장소 연결", L"구분할 이름 (예: backup)", name) || name.empty()))
    {
        return;
    }
    Execute({ { L"remote", L"add", name, address }, { L"fetch", L"--progress", name } }, L"연결했습니다", true);
}

static std::wstring GetSiteName(const std::wstring& address)
{
    std::wstring site = GetShortAddress(address);

    return site.substr(0, site.find(L'/'));
}

void CGitPage::RunOnRemote(int command)
{
    const GitRemote remote = *GetSelectedRemote();
    std::wstring address = remote.address;

    switch (command)
    {
    case CMD_GIT_REMOTE_COPY:
        SetClipboardText(m_host.GetWindow(), address);
        m_host.SetMessage(L"주소를 복사했습니다");
        break;
    case CMD_GIT_REMOTE_EDIT:
        if (AskText(m_host.GetWindow(), L"주소 바꾸기", remote.name + L" 의 새 주소", address) && !CleanAddress(address).empty())
        {
            Execute({ { L"remote", L"set-url", remote.name, CleanAddress(address) }, { L"fetch", L"--progress", L"--prune", remote.name } }, L"주소를 바꿨습니다", true);
        }
        break;
    case CMD_GIT_REMOTE_REMOVE:
        if (Ask(remote.name + L" 와의 연결을 끊습니다. 원격 저장소와 내 커밋은 지워지지 않습니다.", false))
        {
            Execute({ { L"remote", L"remove", remote.name } }, L"연결을 끊었습니다");
        }
        break;
    case CMD_GIT_REMOTE_LOGOUT:
        if (Ask(L"이 PC에 저장된 " + GetSiteName(address) + L" 로그인을 지웁니다. 같은 서버를 쓰는 다른 저장소에도 적용됩니다.\n다음에 가져오거나 올릴 때 로그인 창이 다시 뜹니다.", false))
        {
            // 비밀번호는 Git 의 자격 증명 관리자가 보관한다. 이 프로그램은 지워 달라고 부탁만 한다.
            RunGit(m_root, { L"credential", L"reject" }, WideToUtf8(L"protocol=https\nhost=" + GetSiteName(address) + L"\n\n"));
            m_host.SetMessage(L"저장된 로그인을 지웠습니다");
        }
        break;
    }
}

void CGitPage::DeleteBranch()
{
    const GitBranch branch = *GetSelectedBranch();

    if (!branch.remote.empty())
    {
        std::wstring name = branch.name.substr(branch.remote.size() + 1);
        if (Ask(L"원격 저장소 " + branch.remote + L" 에서 " + name + L" 브랜치를 지웁니다. 함께 쓰는 사람에게도 없어집니다.", true))
        {
            Execute({ { L"push", L"--progress", branch.remote, L"--delete", name } }, L"원격 브랜치를 지웠습니다", true);
        }
        return;
    }

    std::wstring text = branch.name + L" 브랜치를 지웁니다. 커밋은 이미 다른 브랜치에 합쳐져 있습니다.";
    bool isMerged = RunGit(m_root, { L"merge-base", L"--is-ancestor", branch.name, L"HEAD" }).exitCode == 0;
    if (!isMerged)
    {
        text = branch.name + L" 브랜치에는 지금 브랜치에 합치지 않은 커밋이 있습니다.\n다른 곳에 올려 두지 않았다면 지운 뒤에는 되찾기 어렵습니다. 그래도 지울까요?";
    }
    if (Ask(text, !isMerged))
    {
        Execute({ { L"branch", L"-D", L"--", branch.name } }, L"브랜치를 지웠습니다");
    }
}

void CGitPage::RunOnStash(int command)
{
    const int index = GetSelectedSide()->index;
    const std::string hash = m_state.stashes[index].hash;
    const std::wstring name = L"stash@{" + std::to_wstring(index) + L"}";

    // 다른 프로그램에서 치워 두거나 꺼냈으면 번호가 밀려 엉뚱한 것을 지울 수 있다
    ProcessResult now = RunGit(m_root, { L"rev-parse", L"-q", L"--verify", name });
    if (now.output.compare(0, hash.size(), hash) != 0)
    {
        m_host.SetMessage(L"목록이 바뀌어 새로 고쳤습니다. 다시 골라 주십시오");
        Execute(CommandList(), std::wstring());
        return;
    }
    switch (command)
    {
    case CMD_GIT_STASH_POP:
        Execute({ { L"stash", L"pop", name } }, L"꺼냈습니다");
        break;
    case CMD_GIT_STASH_APPLY:
        Execute({ { L"stash", L"apply", name } }, L"꺼냈습니다. 보관한 것도 남아 있습니다");
        break;
    case CMD_GIT_STASH_DROP:
        if (Ask(L"치워 둔 내용을 지웁니다. 되살릴 수 없습니다.\n\n" + m_state.stashes[index].subject, true))
        {
            Execute({ { L"stash", L"drop", name } }, L"지웠습니다");
        }
        break;
    }
}

void CGitPage::RunOnTag(int command)
{
    const std::wstring name = GetSelectedTag()->name;

    if (command == CMD_GIT_TAG_PUSH)
    {
        std::wstring remote = ChooseRemote();
        if (!remote.empty())
        {
            Execute({ { L"push", L"--progress", remote, L"refs/tags/" + name } }, name + L" 태그를 올렸습니다", true);
        }
        return;
    }
    if (Ask(name + L" 태그를 내 저장소에서 지웁니다. 커밋은 그대로 있습니다.", false))
    {
        Execute({ { L"tag", L"-d", name } }, L"태그를 지웠습니다");
    }
}

void CGitPage::ResetTo(bool hard)
{
    const GitCommit commit = *GetShownCommit();
    std::wstring hash = Utf8ToWide(commit.hash);
    std::wstring text = L"지금 브랜치를 아래 커밋으로 되돌립니다. 그 뒤의 커밋은 이력에서 빠지고, 고친 내용은 작업 폴더에 남습니다.\n\n" + commit.subject;
    std::wstring mode = L"--mixed";

    if (hard)
    {
        text = L"지금 브랜치를 아래 커밋으로 되돌리고, 그 뒤의 커밋과 커밋하지 않은 변경을 모두 버립니다.\n커밋하지 않은 변경은 되살릴 수 없습니다.\n\n" + commit.subject;
        mode = L"--hard";
    }
    text += L"\n\n이미 올린 커밋을 물릴 때는 \"이 커밋을 취소하는 새 커밋 만들기\" 가 안전합니다.";
    if (Ask(text, true))
    {
        Execute({ { L"reset", mode, hash } }, L"되돌렸습니다");
    }
}

void CGitPage::RunOnCommit(int command)
{
    std::wstring hash;
    std::vector<std::wstring> arguments;
    std::wstring name;

    // 태그를 고른 채 태그의 메뉴에서 부른 것이면 그 태그가 가리키는 커밋이 대상이다
    if (GetShownCommit() == nullptr)
    {
        return;
    }
    const GitCommit commit = *GetShownCommit();
    hash = Utf8ToWide(commit.hash);
    switch (command)
    {
    case CMD_GIT_COMMIT_COPY:
        SetClipboardText(m_host.GetWindow(), hash);
        m_host.SetMessage(L"커밋 번호를 복사했습니다");
        return;
    case CMD_GIT_COMMIT_BRANCH:
        if (AskText(m_host.GetWindow(), L"새 브랜치", L"브랜치 이름", name) && !name.empty())
        {
            Execute({ { L"switch", L"-c", name, hash } }, name + L" 브랜치로 옮겼습니다");
        }
        return;
    case CMD_GIT_COMMIT_TAG:
        if (AskText(m_host.GetWindow(), L"태그 붙이기", L"태그 이름 (예: v1.0.0)", name) && !name.empty())
        {
            Execute({ { L"tag", L"--", name, hash } }, name + L" 태그를 붙였습니다. 올리려면 왼쪽 목록에서 우클릭하십시오");
        }
        return;
    case CMD_GIT_COMMIT_RESET:
        ResetTo(false);
        return;
    case CMD_GIT_COMMIT_RESET_HARD:
        ResetTo(true);
        return;
    }

    // 남은 둘은 새 커밋을 만든다
    if (command == CMD_GIT_COMMIT_REVERT && !Ask(L"아래 커밋에서 고친 것을 거꾸로 되돌리는 새 커밋을 만듭니다. 이력은 지워지지 않습니다.\n\n" + commit.subject, false))
    {
        return;
    }
    if (!AskIdentity(m_host, m_root))
    {
        return;
    }
    if (command == CMD_GIT_COMMIT_REVERT)
    {
        arguments = { L"revert", L"--no-edit" };
    }
    else
    {
        arguments = { L"cherry-pick" };
    }
    if (commit.parents.size() > 1)
    {
        // 합친 커밋은 어느 쪽을 바탕으로 볼지 알려 주어야 한다. 첫째 부모가 합치기 전의 내 브랜치다.
        arguments.insert(arguments.end(), { L"-m", L"1" });
    }
    arguments.push_back(hash);
    Execute({ arguments }, L"새 커밋을 만들었습니다");
}

void CGitPage::ToggleAmend()
{
    m_amend = !m_amend;
    if (m_amend && m_edit != nullptr && GetWindowTextLengthW(m_edit) == 0)
    {
        std::wstring message = Utf8ToWide(RunGit(m_root, { L"log", L"-1", L"--format=%B" }).output);
        while (!message.empty() && message.back() == L'\n')
        {
            message.pop_back();
        }
        SetWindowTextW(m_edit, ToEditText(message).c_str());
    }
}

void CGitPage::Commit()
{
    const GitBranch* branch = m_state.GetCurrentBranch();
    std::vector<std::wstring> arguments = { L"commit", L"-F", L"-" };
    std::wstring message(GetWindowTextLengthW(m_edit) + 1, L'\0');

    GetWindowTextW(m_edit, &message[0], static_cast<int>(message.size()));
    message.resize(wcslen(message.c_str()));
    if (message.find_first_not_of(L" \t\r\n") == std::wstring::npos)
    {
        m_host.SetMessage(L"커밋 설명을 적어 주십시오");
        SetFocus(m_edit);
        return;
    }
    if (m_amend)
    {
        // 이미 올린 커밋을 고치면 다른 사람의 이력과 어긋나 올리기가 거절된다
        if (branch != nullptr && !branch->upstream.empty() && branch->ahead == 0 && !Ask(L"마지막 커밋은 이미 올린 것입니다. 고치면 다른 사람의 이력과 어긋나서 다시 합쳐야 합니다.\n그래도 고칠까요?", true))
        {
            return;
        }
        arguments.push_back(L"--amend");
    }
    if (!AskIdentity(m_host, m_root))
    {
        return;
    }

    // 명령줄 인자는 줄바꿈과 따옴표 처리가 까다로워 표준 입력으로 넘긴다
    message.erase(std::remove(message.begin(), message.end(), L'\r'), message.end());
    ProcessResult result = RunGit(m_root, arguments, WideToUtf8(message));
    if (result.exitCode != 0)
    {
        m_host.ShowError(L"커밋하지 못했습니다.\n\n" + ExplainGitError(result));
        return;
    }
    SetWindowTextW(m_edit, L"");
    m_amend = false;
    if (m_pushAfter)
    {
        Push();
        if (m_busy)
        {
            return;
        }
    }
    Execute(CommandList(), L"커밋했습니다. 올리기를 눌러야 다른 사람에게 보입니다");
}

bool CGitPage::IsEnabled(int command) const
{
    bool hasSelected = m_fileGrid.selected >= 0 && m_fileGrid.selected < static_cast<int>(m_files.size());
    bool hasFile = IsWorking() && hasSelected;
    const GitBranch* branch = GetSelectedBranch();
    const SideItem* side = GetSelectedSide();

    switch (command)
    {
    case CMD_GIT_CANCEL:
        return m_busy && m_isNetwork;
    case CMD_GIT_PATCH_OPEN:
    case CMD_GIT_AMEND:
    case CMD_GIT_PUSH_AFTER:
        return true;
    case CMD_GIT_FETCH:
        return !m_busy && !m_state.remotes.empty();
    case CMD_GIT_PULL:
    case CMD_GIT_PUSH:
    case CMD_GIT_NEW_BRANCH:
    case CMD_GIT_STAGE_ALL:
    case CMD_GIT_COMMIT:
    case CMD_GIT_REFRESH:
    case CMD_GIT_IGNORE:
    case CMD_GIT_REMOTE_ADD:
    case CMD_RELOAD:
        return !m_busy;
    case CMD_GIT_ABORT:
        return !m_busy && m_state.operation != OPERATION_NONE;
    case CMD_GIT_STASH:
        return !m_busy && !m_state.files.empty() && !m_state.head.empty() && m_state.operation == OPERATION_NONE;
    case CMD_GIT_SWITCH:
    case CMD_GIT_MERGE:
    case CMD_GIT_BRANCH_DELETE:
        return !m_busy && branch != nullptr && !branch->isCurrent;
    case CMD_GIT_BRANCH_RENAME:
        return !m_busy && branch != nullptr && branch->remote.empty();
    case CMD_GIT_REMOTE_EDIT:
    case CMD_GIT_REMOTE_REMOVE:
        return !m_busy && GetSelectedRemote() != nullptr;
    case CMD_GIT_REMOTE_COPY:
        return GetSelectedRemote() != nullptr;
    case CMD_GIT_REMOTE_LOGOUT:
        return !m_busy && GetSelectedRemote() != nullptr && GetSelectedRemote()->address.compare(0, 8, L"https://") == 0;
    case CMD_GIT_STASH_POP:
    case CMD_GIT_STASH_APPLY:
    case CMD_GIT_STASH_DROP:
        return !m_busy && side != nullptr && side->kind == SIDE_STASH;
    case CMD_GIT_TAG_PUSH:
    case CMD_GIT_TAG_DELETE:
        return !m_busy && GetSelectedTag() != nullptr;
    case CMD_GIT_COMMIT_BRANCH:
    case CMD_GIT_COMMIT_TAG:
    case CMD_GIT_COMMIT_PICK:
    case CMD_GIT_COMMIT_REVERT:
        return !m_busy && !IsWorking() && !IsStash();
    case CMD_GIT_COMMIT_RESET:
    case CMD_GIT_COMMIT_RESET_HARD:
        return !m_busy && !IsWorking() && !IsStash() && m_state.GetCurrentBranch() != nullptr;
    case CMD_GIT_COMMIT_COPY:
        return !IsWorking();
    case CMD_GIT_STAGE:
    case CMD_GIT_UNSTAGE:
    case CMD_GIT_DISCARD:
    case CMD_GIT_RESOLVE:
        return !m_busy && hasFile;
    case CMD_FOLDER_OPEN:
        return hasSelected;
    default:
        return false;
    }
}

bool CGitPage::OnCommand(int command, int value)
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
    case CMD_GIT_CANCEL:
        m_control->Cancel();
        break;
    case CMD_GIT_FETCH:
        Execute({ { L"fetch", L"--all", L"--prune", L"--progress" } }, L"새 이력을 가져왔습니다", true);
        break;
    case CMD_GIT_PULL:
        Pull(false);
        break;
    case CMD_GIT_PUSH:
        Push();
        break;
    case CMD_GIT_PATCH_OPEN:
    {
        const std::vector<PatchFile>& files = m_patchView.GetFiles();
        for (size_t i = 0; i < m_files.size() && value < static_cast<int>(files.size()); ++i)
        {
            if (m_files[i].path == files[value].path)
            {
                m_fileGrid.selected = static_cast<int>(i);
                OpenFile(static_cast<int>(i));
                break;
            }
        }
        break;
    }
    case CMD_GIT_AMEND:
        ToggleAmend();
        break;
    case CMD_GIT_PUSH_AFTER:
        m_pushAfter = !m_pushAfter;
        break;
    case CMD_GIT_ABORT:
    {
        static const wchar_t* const names[] = { L"", L"merge", L"cherry-pick", L"revert", L"rebase" };
        if (Ask(L"합치기를 취소하고 시작하기 전으로 돌아갑니다. 충돌을 해결한 내용은 버려집니다.", true))
        {
            Execute({ { names[m_state.operation], L"--abort" } }, L"합치기를 취소했습니다");
            SetWindowTextW(m_edit, L"");
        }
        break;
    }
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
        const GitBranch branch = *GetSelectedBranch();
        std::wstring name = branch.name;
        if (branch.remote.empty())
        {
            Execute({ { L"switch", name } }, name + L" 브랜치로 옮겼습니다");
            break;
        }

        // origin/기능 을 고르면 같은 이름의 내 브랜치로 간다. 없으면 만들어 연결한다.
        name = name.substr(branch.remote.size() + 1);
        if (m_state.FindBranch(name) != nullptr)
        {
            Execute({ { L"switch", name } }, name + L" 브랜치로 옮겼습니다");
        }
        else
        {
            Execute({ { L"switch", L"-c", name, L"--track", branch.name } }, name + L" 브랜치를 만들고 옮겼습니다");
        }
        break;
    }
    case CMD_GIT_MERGE:
    {
        std::wstring name = GetSelectedBranch()->name;
        if (Ask(name + L" 브랜치를 지금 브랜치에 합칩니다.", false) && AskIdentity(m_host, m_root))
        {
            Execute({ { L"merge", L"--no-edit", name } }, name + L" 을 합쳤습니다");
        }
        break;
    }
    case CMD_GIT_BRANCH_RENAME:
    {
        std::wstring old = GetSelectedBranch()->name;
        std::wstring name = old;
        if (AskText(m_host.GetWindow(), L"브랜치 이름 바꾸기", L"새 이름", name) && !name.empty() && name != old)
        {
            Execute({ { L"branch", L"-m", old, name } }, L"이름을 바꿨습니다");
        }
        break;
    }
    case CMD_GIT_BRANCH_DELETE:
        DeleteBranch();
        break;
    case CMD_GIT_REMOTE_ADD:
        AddRemote();
        break;
    case CMD_GIT_REMOTE_EDIT:
    case CMD_GIT_REMOTE_REMOVE:
    case CMD_GIT_REMOTE_COPY:
    case CMD_GIT_REMOTE_LOGOUT:
        RunOnRemote(command);
        break;
    case CMD_GIT_STASH:
    {
        std::wstring name;
        if (AskText(m_host.GetWindow(), L"치워 두기", L"알아보기 쉬운 이름 (비워 두어도 됩니다)", name) && AskIdentity(m_host, m_root))
        {
            std::vector<std::wstring> arguments = { L"stash", L"push", L"--include-untracked" };
            if (!name.empty())
            {
                arguments.insert(arguments.end(), { L"-m", name });
            }
            Execute({ arguments }, L"치워 두었습니다. 왼쪽 목록의 \"치워 둔 것\" 에서 꺼낼 수 있습니다");
        }
        break;
    }
    case CMD_GIT_STASH_POP:
    case CMD_GIT_STASH_APPLY:
    case CMD_GIT_STASH_DROP:
        RunOnStash(command);
        break;
    case CMD_GIT_TAG_PUSH:
    case CMD_GIT_TAG_DELETE:
        RunOnTag(command);
        break;
    case CMD_GIT_COMMIT_BRANCH:
    case CMD_GIT_COMMIT_TAG:
    case CMD_GIT_COMMIT_PICK:
    case CMD_GIT_COMMIT_REVERT:
    case CMD_GIT_COMMIT_RESET:
    case CMD_GIT_COMMIT_RESET_HARD:
    case CMD_GIT_COMMIT_COPY:
        RunOnCommit(command);
        break;
    case CMD_GIT_STAGE_ALL:
        // 충돌 표시가 남은 파일을 올리면 Git 은 해결한 것으로 안다
        for (const GitFile& file : m_state.files)
        {
            if (IsConflict(file))
            {
                m_host.ShowError(L"아직 합치지 않은 충돌이 있습니다. 충돌 표시가 있는 파일을 먼저 합치십시오.");
                return true;
            }
        }
        Execute({ { L"add", L"-A" } }, std::wstring());
        break;
    case CMD_GIT_STAGE:
    case CMD_GIT_RESOLVE:
        Execute({ { L"add", L"-A", L"--", path } }, std::wstring());
        break;
    case CMD_GIT_UNSTAGE:
        // 첫 커밋 전에는 HEAD 가 없어 reset 이 실패하므로 목록에서만 지운다
        if (m_state.head.empty())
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
        // 물어보는 동안 목록이 새로 고쳐질 수 있으므로 필요한 것을 먼저 읽어 둔다
        bool isNew = m_files[m_fileGrid.selected].staged == L'?';
        std::wstring text = L"고친 내용을 버리고 마지막 커밋으로 되돌립니다. 되살릴 수 없습니다.\n" + path;
        if (MessageBoxW(m_host.GetWindow(), text.c_str(), L"AdvancedMerge", MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2) != IDOK)
        {
            break;
        }
        if (isNew)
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
    case CMD_GIT_IGNORE:
    {
        // 이미 있으면 덮어쓰지 않는다
        std::wstring file = m_root + L"\\.gitignore";
        const std::string content = GetIgnoreText();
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
