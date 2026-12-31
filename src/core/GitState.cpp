// 저장소 상태 읽기의 구현

#include "GitState.h"

#include "GitSetup.h"

#include <windows.h>

#include <algorithm>
#include <map>
#include <sstream>

// 한 번에 읽을 커밋 수. 이력이 아주 긴 저장소에서도 바로 뜨게 한다.
static const wchar_t* const MAX_COMMITS = L"500";

// 칸은 0x1F, 커밋은 0x1E 로 나눈다. 커밋 설명에 들어갈 일이 없는 글자들이다.
static const wchar_t* const COMMIT_FORMAT = L"--pretty=format:%H%x1f%P%x1f%an%x1f%ad%x1f%s%x1f%D%x1f%B%x1e";

// 새 파일을 바로 보여 줄 크기와 수의 한도
static const DWORD MAX_NEW_FILE = 512 * 1024;
static const int MAX_NEW_FILES = 100;

// 아무것도 없는 상태를 뜻하는 Git 의 고정된 이름. 첫 커밋 전의 비교에 쓴다.
static const wchar_t* const EMPTY_TREE = L"4b825dc642cb6eb9a060e54bf8d69288fbee4904";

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

const GitBranch* GitState::GetCurrentBranch() const
{
    for (const GitBranch& branch : branches)
    {
        if (branch.isCurrent)
        {
            return &branch;
        }
    }
    return nullptr;
}

const GitBranch* GitState::FindBranch(const std::wstring& name) const
{
    for (const GitBranch& branch : branches)
    {
        if (branch.name == name)
        {
            return &branch;
        }
    }
    return nullptr;
}

bool IsConflict(const GitFile& file)
{
    return file.staged == L'U' || file.changed == L'U' || (file.staged == L'A' && file.changed == L'A') || (file.staged == L'D' && file.changed == L'D');
}

// 커밋마다 가지 그림의 칸을 정한다. lanes 에는 칸마다 다음에 나와야 할 커밋을 적어 둔다.
static void MakeLanes(GitState& state)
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

static std::vector<GitCommit> ReadCommits(const std::string& output)
{
    std::vector<GitCommit> commits;

    for (std::string line : Split(output, '\x1e'))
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
        if (parts.size() > 6)
        {
            commit.message = Utf8ToWide(parts[6]);
        }
        commits.push_back(commit);
    }
    return commits;
}

static std::vector<GitFile> ReadFiles(const std::string& output)
{
    std::vector<GitFile> files;

    // -z 로 받으면 항목이 널 글자로 나뉘고, 이름이 바뀐 파일은 옛 이름이 다음 항목으로 따라온다
    std::vector<std::string> items = Split(output, '\0');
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
        if ((file.staged == L'R' || file.staged == L'C') && i + 1 < items.size())
        {
            ++i;
            file.oldPath = Utf8ToWide(items[i]);
        }
        files.push_back(file);
    }
    return files;
}

static std::vector<GitRemote> ReadRemotes(const std::string& output)
{
    std::vector<GitRemote> remotes;
    const std::string prefix = "remote.";
    const std::string suffix = ".url";

    // -z 로 받은 설정은 "이름 줄바꿈 값" 모양이다
    for (const std::string& item : Split(output, '\0'))
    {
        size_t end = item.find('\n');
        if (end == std::string::npos || end <= prefix.size() + suffix.size())
        {
            continue;
        }

        GitRemote remote;
        remote.name = Utf8ToWide(item.substr(prefix.size(), end - prefix.size() - suffix.size()));
        remote.address = Utf8ToWide(item.substr(end + 1));

        // 주소를 여러 개 적은 원격은 첫 번째 것만 보여 준다
        if (remotes.empty() || remotes.back().name != remote.name)
        {
            remotes.push_back(remote);
        }
    }
    return remotes;
}

// refs/remotes/origin/기능/화면 은 원격 이름과 브랜치 이름 모두에 빗금이 들어갈 수 있어, 아는 원격의 이름으로 자른다
static std::wstring FindRemote(const std::vector<GitRemote>& remotes, const std::wstring& name)
{
    std::wstring found;

    for (const GitRemote& remote : remotes)
    {
        std::wstring prefix = remote.name + L"/";
        if (name.compare(0, prefix.size(), prefix) == 0 && remote.name.size() > found.size())
        {
            found = remote.name;
        }
    }
    if (found.empty())
    {
        found = name.substr(0, name.find(L'/'));
    }
    return found;
}

static std::vector<GitBranch> ReadBranches(const std::string& output, const std::vector<GitRemote>& remotes)
{
    std::vector<GitBranch> branches;
    const std::string heads = "refs/heads/";
    const std::string others = "refs/remotes/";

    for (const std::string& line : Split(output, '\n'))
    {
        std::vector<std::string> parts = Split(line, '\t');
        GitBranch branch;

        if (parts.size() < 3 || (parts[1].size() > 5 && parts[1].compare(0, others.size(), others) == 0 && parts[1].compare(parts[1].size() - 5, 5, "/HEAD") == 0))
        {
            continue;
        }
        branch.isCurrent = parts[0] == "*";
        branch.hash = parts[2];
        if (parts[1].compare(0, heads.size(), heads) == 0)
        {
            branch.name = Utf8ToWide(parts[1].substr(heads.size()));
        }
        else
        {
            branch.name = Utf8ToWide(parts[1].substr(others.size()));
            branch.remote = FindRemote(remotes, branch.name);
        }
        if (parts.size() > 4)
        {
            branch.upstream = Utf8ToWide(parts[3]);
            branch.upstreamRemote = Utf8ToWide(parts[4]);
        }
        if (parts.size() > 5)
        {
            // "ahead 2, behind 1"
            std::istringstream words(parts[5]);
            std::string word;
            int count = 0;
            while (words >> word >> count)
            {
                if (word == "ahead")
                {
                    branch.ahead = count;
                }
                if (word == "behind")
                {
                    branch.behind = count;
                }
                char comma = 0;
                words >> comma;
            }
            if (parts[5] == "gone")
            {
                // 연결해 둔 원격 브랜치가 지워졌다. 연결되지 않은 것과 같게 다룬다.
                branch.upstream.clear();
            }
        }
        branches.push_back(branch);
    }
    return branches;
}

static bool Exists(const std::wstring& path)
{
    return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

static std::string ReadBytes(const std::wstring& path, DWORD limit)
{
    std::string bytes;
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    DWORD read = 0;

    if (file == INVALID_HANDLE_VALUE)
    {
        return bytes;
    }
    bytes.resize(limit);
    ReadFile(file, &bytes[0], limit, &read, nullptr);
    bytes.resize(read);
    CloseHandle(file);
    return bytes;
}

static void ReadOperation(GitState& state, const std::wstring& root)
{
    ProcessResult result = RunGit(root, { L"rev-parse", L"--absolute-git-dir" });
    std::wstring folder = Utf8ToWide(result.output);

    while (!folder.empty() && (folder.back() == L'\n' || folder.back() == L'\r'))
    {
        folder.pop_back();
    }
    std::replace(folder.begin(), folder.end(), L'/', L'\\');
    if (result.exitCode != 0 || folder.empty())
    {
        return;
    }
    if (Exists(folder + L"\\rebase-merge") || Exists(folder + L"\\rebase-apply"))
    {
        state.operation = OPERATION_REBASE;
    }
    else if (Exists(folder + L"\\MERGE_HEAD"))
    {
        state.operation = OPERATION_MERGE;
    }
    else if (Exists(folder + L"\\CHERRY_PICK_HEAD"))
    {
        state.operation = OPERATION_CHERRY_PICK;
    }
    else if (Exists(folder + L"\\REVERT_HEAD"))
    {
        state.operation = OPERATION_REVERT;
    }
    if (state.operation == OPERATION_NONE)
    {
        return;
    }

    // # 으로 시작하는 줄은 Git 이 붙인 안내라 뺀다
    for (std::string line : Split(ReadBytes(folder + L"\\MERGE_MSG", 65536), '\n'))
    {
        if (!line.empty() && line.back() == '\r')
        {
            line.pop_back();
        }
        if (line.empty() || line[0] != '#')
        {
            state.preparedMessage += Utf8ToWide(line) + L"\n";
        }
    }
}

GitState ReadGitState(const std::wstring& root)
{
    GitState state;
    ProcessResult status = RunGit(root, { L"status", L"--porcelain=v1", L"-z", L"--untracked-files=all" });

    if (status.exitCode != 0)
    {
        state.error = GetGitError(status);
        return state;
    }
    state.files = ReadFiles(status.output);
    state.remotes = ReadRemotes(RunGit(root, { L"config", L"-z", L"--get-regexp", L"^remote\\..*\\.url$" }).output);
    state.branches = ReadBranches(RunGit(root, { L"for-each-ref", L"--format=%(HEAD)%09%(refname)%09%(objectname)%09%(upstream:short)%09%(upstream:remotename)%09%(upstream:track,nobracket)", L"refs/heads", L"refs/remotes" }).output, state.remotes);

    // 설명이 붙은 태그는 태그 자체의 이름과 가리키는 커밋이 다르다. 뒤 칸이 있으면 그것이 커밋이다.
    for (const std::string& line : Split(RunGit(root, { L"for-each-ref", L"--sort=-creatordate", L"--count=200", L"--format=%(refname:strip=2)%09%(objectname)%09%(*objectname)", L"refs/tags" }).output, '\n'))
    {
        std::vector<std::string> parts = Split(line, '\t');
        GitTag tag;
        if (parts.size() < 2)
        {
            continue;
        }
        tag.name = Utf8ToWide(parts[0]);
        tag.hash = parts[1];
        if (parts.size() > 2 && !parts[2].empty())
        {
            tag.hash = parts[2];
        }
        state.tags.push_back(tag);
    }

    std::vector<std::string> head = Split(RunGit(root, { L"rev-parse", L"-q", L"--verify", L"HEAD" }).output, '\n');
    if (!head.empty())
    {
        state.head = head[0];
        state.stashes = ReadCommits(RunGit(root, { L"stash", L"list", L"--date=format:%Y-%m-%d %H:%M", COMMIT_FORMAT }).output);
    }

    // 치워 둔 것은 왼쪽 목록에 따로 보여 주므로 이력에서는 뺀다. HEAD 는 브랜치 없이 커밋만 보고 있을 때를 위해 넣는다.
    std::vector<std::wstring> log = { L"log", L"--exclude=refs/stash", L"--all" };
    if (!state.head.empty())
    {
        log.push_back(L"HEAD");
    }
    log.insert(log.end(), { L"--topo-order", L"-n", MAX_COMMITS, L"--date=format:%Y-%m-%d %H:%M", COMMIT_FORMAT });
    state.commits = ReadCommits(RunGit(root, log).output);
    MakeLanes(state);
    ReadOperation(state, root);
    state.ok = true;
    return state;
}

// 사용자의 설정에 따라 색이나 바깥 비교 도구가 끼어들면 해석할 수 없으므로 모두 끈다.
// 아주 큰 파일은 글이 아닌 것으로 보게 해서 메모리를 다 쓰지 않게 한다.
static std::vector<std::wstring> GetPatchCommand(const std::vector<std::wstring>& command, const std::vector<std::wstring>& rest)
{
    std::vector<std::wstring> all = { L"-c", L"core.bigFileThreshold=10m", L"-c", L"diff.noprefix=false", L"-c", L"diff.mnemonicPrefix=false", L"--no-optional-locks" };

    all.insert(all.end(), command.begin(), command.end());
    all.insert(all.end(), { L"--patch", L"--no-color", L"--no-ext-diff", L"--no-textconv", L"--unified=3", L"--find-renames", L"--submodule=short" });
    all.insert(all.end(), rest.begin(), rest.end());
    return all;
}

std::vector<PatchFile> ReadCommitPatch(const std::wstring& root, const std::string& hash, bool isStash, CProcessControl* control)
{
    if (isStash)
    {
        // 예전 Git 은 새 파일까지 보여 주는 기능이 없다. 그때는 아래의 보통 방법으로 읽는다.
        ProcessResult stash = RunGit(root, GetPatchCommand({ L"stash", L"show", L"--include-untracked" }, { Utf8ToWide(hash) }), std::string(), control);
        if (stash.exitCode == 0)
        {
            return ParsePatch(stash.output);
        }
    }
    return ParsePatch(RunGit(root, GetPatchCommand({ L"show", L"--format=", L"-m", L"--first-parent" }, { Utf8ToWide(hash) }), std::string(), control).output);
}

std::vector<PatchFile> ReadWorkingPatch(const std::wstring& root, const std::vector<GitFile>& files, bool hasCommit, CProcessControl* control)
{
    std::wstring base = L"HEAD";
    std::map<std::wstring, PatchFile> found;
    std::vector<PatchFile> all;
    int newFiles = 0;

    if (!hasCommit)
    {
        base = EMPTY_TREE;
    }

    // 상태를 읽은 뒤에 바뀐 파일도 있을 수 있으므로 넘겨받은 목록의 순서대로 짝을 맞춘다
    for (const PatchFile& file : ParsePatch(RunGit(root, GetPatchCommand({ L"diff" }, { base, L"--" }), std::string(), control).output))
    {
        found[file.path] = file;
    }
    for (const GitFile& file : files)
    {
        std::map<std::wstring, PatchFile>::const_iterator it = found.find(file.path);
        if (it != found.end())
        {
            all.push_back(it->second);
            continue;
        }
        if (file.staged != L'?')
        {
            PatchFile empty;
            empty.path = file.path;
            all.push_back(empty);
            continue;
        }

        std::wstring path = root + L"\\" + file.path;
        std::replace(path.begin(), path.end(), L'/', L'\\');
        WIN32_FILE_ATTRIBUTE_DATA data = {};
        ++newFiles;
        if (GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data) && data.nFileSizeHigh == 0 && data.nFileSizeLow <= MAX_NEW_FILE && newFiles <= MAX_NEW_FILES)
        {
            all.push_back(MakeNewFile(file.path, ReadBytes(path, data.nFileSizeLow)));
            continue;
        }

        PatchFile large;
        large.path = file.path;
        large.state = L'A';
        large.isCut = true;
        all.push_back(large);
    }
    return all;
}
