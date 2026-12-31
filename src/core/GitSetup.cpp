// GitSetup 의 구현

#include "GitSetup.h"

#include <windows.h>
#include <winnetwk.h>

#include <algorithm>
#include <map>
#include <set>

ProcessResult RunGit(const std::wstring& folder, const std::vector<std::wstring>& arguments, const std::string& input, CProcessControl* control)
{
    // 한글 파일 이름을 숫자로 바꾸지 않고 그대로 받는다
    std::vector<std::wstring> all = { L"-c", L"core.quotepath=false" };

    all.insert(all.end(), arguments.begin(), arguments.end());
    return RunProcess(L"git", all, folder, input, control);
}

std::wstring GetGitError(const ProcessResult& result)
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

bool IsPushRejected(const ProcessResult& result)
{
    return result.error.find("[rejected]") != std::string::npos && (result.error.find("fetch first") != std::string::npos || result.error.find("non-fast-forward") != std::string::npos);
}

std::wstring ExplainGitError(const ProcessResult& result)
{
    static const struct
    {
        const char* sign;
        const wchar_t* text;
    } reasons[] =
    {
        { "Host key verification failed", L"처음 접속하는 SSH 서버입니다. 명령 창에서 ssh -T git@서버주소 를 한 번 실행해 서버를 확인한 뒤 다시 하십시오." },
        { "Permission denied (publickey", L"SSH 키로 로그인하지 못했습니다. 서버에 이 PC의 공개 키를 등록했는지 확인하거나, https 주소를 쓰십시오." },
        { "Authentication failed", L"로그인하지 못했습니다. 계정과 권한을 확인하고 다시 하면 로그인 창이 뜹니다." },
        { "could not read Username", L"로그인이 필요한데 로그인 창을 띄우지 못했습니다. Git for Windows 를 최신판으로 설치하면 로그인 창이 함께 설치됩니다." },
        { "could not read Password", L"로그인이 필요한데 로그인 창을 띄우지 못했습니다. Git for Windows 를 최신판으로 설치하면 로그인 창이 함께 설치됩니다." },
        { "returned error: 403", L"이 저장소에 쓸 권한이 없습니다. 로그인한 계정이 맞는지 확인하십시오." },
        { "Repository not found", L"저장소를 찾을 수 없습니다. 주소가 틀렸거나, 비공개 저장소라 볼 권한이 없습니다." },
        { "returned error: 404", L"저장소를 찾을 수 없습니다. 주소가 틀렸거나, 비공개 저장소라 볼 권한이 없습니다." },
        { "' not found", L"저장소를 찾을 수 없습니다. 주소가 틀렸거나, 비공개 저장소라 볼 권한이 없습니다." },
        { "protected branch", L"서버가 이 브랜치에 직접 올리는 것을 막아 두었습니다. 새 브랜치로 올리십시오." },
        { "Could not resolve host", L"서버를 찾지 못했습니다. 인터넷 연결과 주소를 확인하십시오." },
        { "SSL certificate problem", L"서버의 인증서를 확인하지 못했습니다. 사내 서버라면 관리자에게 인증서 등록을 문의하십시오." },
        { "Failed to connect", L"서버에 연결하지 못했습니다. 인터넷 연결, 방화벽, 프록시 설정을 확인하십시오." },
        { "timed out", L"서버가 대답하지 않습니다. 인터넷 연결을 확인하고 잠시 뒤에 다시 하십시오." },
        { "does not appear to be a git repository", L"원격 저장소가 그 위치에 없습니다. 원격의 주소를 확인하십시오." },
        { "No configured push destination", L"연결된 원격 저장소가 없습니다. 왼쪽 목록에서 원격을 추가하십시오." },
        { "There is no tracking information", L"이 브랜치는 원격 브랜치와 연결되어 있지 않습니다. 먼저 올리기를 하면 연결됩니다." },
        { "but no such ref was fetched", L"원격에 같은 이름의 브랜치가 없습니다. 먼저 올리기를 하십시오." },
        { "would be overwritten by", L"커밋하지 않은 변경과 겹쳐서 멈췄습니다. 먼저 커밋하거나 치워 둔 뒤 다시 하십시오." },
        { "Please commit your changes or stash them", L"커밋하지 않은 변경과 겹쳐서 멈췄습니다. 먼저 커밋하거나 치워 둔 뒤 다시 하십시오." },
        { "CONFLICT", L"같은 곳을 서로 다르게 고쳐서 충돌이 났습니다. 충돌 표시가 있는 파일을 두 번 눌러 합치십시오." },
        { "unmerged files", L"아직 해결하지 않은 충돌이 있습니다. 충돌 표시가 있는 파일을 먼저 합치십시오." },
        { "index.lock", L"다른 Git 작업이 진행 중입니다. Visual Studio 나 다른 Git 프로그램이 일을 마친 뒤 다시 하십시오." },
        { "is not fully merged", L"아직 합치지 않은 커밋이 있는 브랜치입니다." },
        { "already exists", L"같은 이름이 이미 있습니다." },
        { "is not a valid", L"쓸 수 없는 이름입니다. 공백과 특수 문자를 빼 보십시오." },
        { "nothing to commit", L"커밋할 변경이 없습니다." }
    };
    std::wstring original = GetGitError(result);
    std::string all = result.error + result.output;

    if (IsPushRejected(result))
    {
        return L"다른 사람이 먼저 올린 것이 있어 거절되었습니다. 받은 뒤에 다시 올리십시오.";
    }
    for (const auto& reason : reasons)
    {
        if (all.find(reason.sign) != std::string::npos)
        {
            return std::wstring(reason.text) + L"\n\n" + original;
        }
    }
    return original;
}

std::wstring GetProgressText(const std::string& status)
{
    static const struct
    {
        const char* sign;
        const wchar_t* text;
    } steps[] =
    {
        { "Receiving objects", L"받는 중" },
        { "Writing objects", L"보내는 중" },
        { "Resolving deltas", L"정리하는 중" },
        { "Counting objects", L"준비하는 중" },
        { "Compressing objects", L"준비하는 중" },
        { "Enumerating objects", L"준비하는 중" },
        { "Updating files", L"파일을 푸는 중" }
    };

    for (const auto& step : steps)
    {
        size_t at = status.find(step.sign);
        if (at == std::string::npos)
        {
            continue;
        }

        std::wstring text = step.text;
        size_t percent = status.find('%', at);
        if (percent != std::string::npos)
        {
            size_t begin = status.find_last_not_of("0123456789", percent - 1) + 1;
            text += L" " + Utf8ToWide(status.substr(begin, percent - begin)) + L"%";
        }
        return text;
    }
    return std::wstring();
}

std::wstring CleanAddress(const std::wstring& address)
{
    std::wstring text = address;

    text.erase(std::remove(text.begin(), text.end(), L'"'), text.end());
    while (!text.empty() && (text.back() == L' ' || text.back() == L'\r' || text.back() == L'\n' || (text.size() > 3 && (text.back() == L'\\' || text.back() == L'/'))))
    {
        text.pop_back();
    }
    text.erase(0, std::min(text.find_first_not_of(L' '), text.size()));

    // "git clone 주소" 를 통째로 복사해 오는 일이 흔하다
    const std::wstring command = L"git clone ";
    if (text.compare(0, command.size(), command) == 0)
    {
        text.erase(0, command.size());
    }
    if (text.compare(0, 2, L"\\\\") == 0 || (text.size() > 2 && text[1] == L':'))
    {
        std::replace(text.begin(), text.end(), L'\\', L'/');
    }
    return text;
}

std::wstring GetShortAddress(const std::wstring& address)
{
    std::wstring text = address;
    size_t scheme = text.find(L"://");

    if (scheme != std::wstring::npos)
    {
        text = text.substr(scheme + 3);
        size_t at = text.find(L'@');
        if (at != std::wstring::npos && at < text.find(L'/'))
        {
            text = text.substr(at + 1);
        }
    }
    if (text.size() > 4 && text.compare(text.size() - 4, 4, L".git") == 0)
    {
        text.resize(text.size() - 4);
    }
    return text;
}

bool IsServerAddress(const std::wstring& address)
{
    size_t scheme = address.find(L"://");
    size_t colon = address.find(L':');

    if (scheme != std::wstring::npos)
    {
        return address.compare(0, 4, L"file") != 0;
    }

    // git@서버:이름 모양. 콜론 앞이 한 글자면 드라이브 문자다.
    return colon != std::wstring::npos && colon > 1 && address.find(L'/') != 0 && address.compare(0, 2, L"\\\\") != 0 && address.find(L'/') > colon;
}

std::wstring GetUntrustedFolder(const ProcessResult& result)
{
    const std::string command = "--add safe.directory ";
    size_t begin = result.error.find(command);

    // Git 이 등록할 경로를 명령으로 알려 준다. 공유폴더는 적는 모양이 특별해서 그대로 가져다 쓴다.
    if (result.exitCode == 0 || begin == std::string::npos)
    {
        return std::wstring();
    }
    begin += command.size();

    std::string path = result.error.substr(begin, result.error.find('\n', begin) - begin);
    while (!path.empty() && (path.back() == '\r' || path.back() == ' ' || path.back() == '\''))
    {
        path.pop_back();
    }
    if (!path.empty() && path[0] == '\'')
    {
        path.erase(0, 1);
    }
    return Utf8ToWide(path);
}

static std::wstring GetLine(const ProcessResult& result)
{
    std::string text = result.output;

    if (result.exitCode != 0)
    {
        return std::wstring();
    }
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r'))
    {
        text.pop_back();
    }
    return Utf8ToWide(text);
}

static std::vector<std::wstring> GetNames(const ProcessResult& result, char separator)
{
    std::vector<std::wstring> names;
    std::string name;

    for (char c : result.output)
    {
        if (c != separator)
        {
            name.push_back(c);
            continue;
        }
        if (!name.empty())
        {
            names.push_back(Utf8ToWide(name));
        }
        name.clear();
    }
    if (!name.empty())
    {
        names.push_back(Utf8ToWide(name));
    }
    return names;
}

// Git 에 넘기는 경로는 빗금으로 적는다. 역슬래시로 시작하는 공유폴더 주소를 잘못 읽는 일을 막는다.
static std::wstring ToGitPath(std::wstring path)
{
    std::replace(path.begin(), path.end(), L'\\', L'/');
    return path;
}

static bool Exists(const std::wstring& path)
{
    return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

GitFolder InspectFolder(const std::wstring& folder)
{
    GitFolder info;

    info.hasGit = RunGit(std::wstring(), { L"--version" }).exitCode == 0;
    if (!info.hasGit)
    {
        return info;
    }

    ProcessResult bare = RunGit(folder, { L"rev-parse", L"--is-bare-repository" });
    if (bare.exitCode != 0)
    {
        // .git 이 있는데 열리지 않으면 고장 났거나 접근이 막힌 것이다. 새로 만들어 덮으면 안 된다.
        if (Exists(folder + L"\\.git") || !GetUntrustedFolder(bare).empty())
        {
            info.problem = bare;
        }
        return info;
    }

    info.isBare = GetLine(bare) == L"true";
    if (info.isBare)
    {
        info.root = folder;
        return info;
    }

    ProcessResult top = RunGit(folder, { L"rev-parse", L"--show-toplevel" });
    if (top.exitCode != 0)
    {
        info.problem = top;
        return info;
    }
    info.isRepository = true;
    info.root = GetLine(top);
    std::replace(info.root.begin(), info.root.end(), L'/', L'\\');
    info.hasCommit = RunGit(info.root, { L"rev-parse", L"--verify", L"-q", L"HEAD" }).exitCode == 0;
    info.branch = GetLine(RunGit(info.root, { L"symbolic-ref", L"--short", L"-q", L"HEAD" }));
    info.origin = GetLine(RunGit(info.root, { L"remote", L"get-url", L"origin" }));
    return info;
}

std::string GetIgnoreText()
{
    return ".vs/\nx64/\nDebug/\nRelease/\nipch/\n*.obj\n*.pdb\n*.ilk\n*.pch\n*.idb\n*.ipdb\n*.iobj\n*.tlog\n*.sdf\n*.ncb\n*.aps\n*.suo\n*.user\n*.opensdf\n*.VC.db\n*.VC.opendb\n";
}

// 이미 있는 파일은 덮어쓰지 않는다
static bool WriteNewFile(const std::wstring& path, const std::string& text)
{
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    DWORD written = 0;

    if (file == INVALID_HANDLE_VALUE)
    {
        return false;
    }

    bool ok = WriteFile(file, text.data(), static_cast<DWORD>(text.size()), &written, nullptr) && written == text.size();
    CloseHandle(file);
    return ok;
}

static bool AppendText(const std::wstring& path, const std::string& text)
{
    HANDLE file = CreateFileW(path.c_str(), FILE_APPEND_DATA, 0, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    DWORD written = 0;

    if (file == INVALID_HANDLE_VALUE)
    {
        return false;
    }

    bool ok = WriteFile(file, text.data(), static_cast<DWORD>(text.size()), &written, nullptr) && written == text.size();
    CloseHandle(file);
    return ok;
}

static std::wstring GetExtension(const std::wstring& name)
{
    size_t dot = name.find_last_of(L"./");
    std::wstring extension;

    if (dot != std::wstring::npos && name[dot] == L'.')
    {
        extension = name.substr(dot);
    }
    for (wchar_t& c : extension)
    {
        c = static_cast<wchar_t>(towlower(c));
    }
    return extension;
}

// 폴더 이름이 x64 나 Release 라는 이유로 외부 라이브러리까지 빠지면 다른 PC 에서 빌드되지 않는다.
// 라이브러리나 소스가 있고 빌드 흔적은 없는 폴더를 찾아 제외 목록에서 되살린다.
static void KeepLibraries(const std::wstring& root)
{
    static const std::set<std::wstring> sources = { L".lib", L".h", L".hpp", L".c", L".cpp", L".rc" };
    static const std::set<std::wstring> traces = { L".obj", L".pdb", L".ilk", L".tlog", L".iobj", L".ipdb", L".exp", L".log", L".recipe", L".pch", L".idb" };
    std::set<std::wstring> wanted;
    std::set<std::wstring> built;
    std::string text;

    ProcessResult ignored = RunGit(root, { L"ls-files", L"-o", L"-i", L"--exclude-standard", L"-z" });
    for (const std::wstring& name : GetNames(ignored, '\0'))
    {
        size_t slash = name.find_last_of(L'/');
        std::wstring extension = GetExtension(name);
        if (slash == std::wstring::npos || name.compare(0, 4, L".vs/") == 0)
        {
            continue;
        }
        if (sources.count(extension) > 0)
        {
            wanted.insert(name.substr(0, slash));
        }
        if (traces.count(extension) > 0)
        {
            built.insert(name.substr(0, slash));
        }
    }

    std::set<std::wstring> lines;
    for (const std::wstring& folder : wanted)
    {
        std::vector<std::wstring> levels;
        bool isBuilt = false;
        size_t end = 0;

        // 위쪽 폴더가 하나라도 제외되어 있으면 안쪽을 되살릴 수 없으므로 위에서부터 차례로 적는다
        while (end != std::wstring::npos)
        {
            end = folder.find(L'/', end + 1);
            std::wstring level = folder.substr(0, end);
            isBuilt = isBuilt || built.count(level) > 0;
            levels.push_back(level);
        }
        if (!isBuilt)
        {
            lines.insert(levels.begin(), levels.end());
        }
    }
    if (lines.empty())
    {
        return;
    }

    for (const std::wstring& line : lines)
    {
        text += "!/";

        // 대괄호 같은 글자는 무늬로 읽히므로 역슬래시를 붙인다
        for (char c : WideToUtf8(line))
        {
            if (c == '[' || c == ']' || c == '*' || c == '?' || c == '\\')
            {
                text.push_back('\\');
            }
            text.push_back(c);
        }
        text += "/\n";
    }
    AppendText(root + L"\\.gitignore", text);
}

ProcessResult CreateRepository(const std::wstring& folder)
{
    ProcessResult result = RunGit(folder, { L"init", L"-b", L"main" });

    if (result.exitCode != 0)
    {
        return result;
    }

    // Visual Studio 프로젝트는 폴더가 깊어 260자를 넘기 쉽다
    RunGit(folder, { L"config", L"core.longpaths", L"true" });

    // PC 마다 Git 의 줄바꿈 설정이 달라도 파일이 한 글자도 바뀌지 않게 한다
    WriteNewFile(folder + L"\\.gitattributes", "* -text\n");
    if (WriteNewFile(folder + L"\\.gitignore", GetIgnoreText()))
    {
        KeepLibraries(folder);
    }
    return result;
}

FirstCommit MeasureFirstCommit(const std::wstring& root)
{
    FirstCommit first;
    ProcessResult result = RunGit(root, { L"ls-files", L"-o", L"-c", L"--exclude-standard", L"-z" });

    for (const std::wstring& name : GetNames(result, '\0'))
    {
        WIN32_FILE_ATTRIBUTE_DATA data = {};
        if (name.back() == L'/')
        {
            first.nested.push_back(name.substr(0, name.size() - 1));
            continue;
        }
        ++first.fileCount;
        if (GetFileAttributesExW((root + L"\\" + name).c_str(), GetFileExInfoStandard, &data))
        {
            first.bytes += (static_cast<unsigned long long>(data.nFileSizeHigh) << 32) | data.nFileSizeLow;
        }
    }
    return first;
}

ProcessResult MakeFirstCommit(const std::wstring& root, const std::vector<std::wstring>& nested)
{
    // 안쪽 저장소를 그냥 담으면 다른 PC 에서는 빈 폴더로 나온다. 아예 빼 두는 편이 덜 헷갈린다.
    std::string text;
    for (const std::wstring& name : nested)
    {
        text += "/" + WideToUtf8(name) + "/\n";
    }
    if (!text.empty())
    {
        AppendText(root + L"\\.gitignore", text);
    }

    ProcessResult result = RunGit(root, { L"add", L"-A" });
    if (result.exitCode != 0)
    {
        return result;
    }
    return RunGit(root, { L"commit", L"-q", L"--allow-empty", L"-F", L"-" }, WideToUtf8(L"첫 커밋"));
}

bool HasIdentity(const std::wstring& folder)
{
    return !GetLine(RunGit(folder, { L"config", L"user.name" })).empty() && !GetLine(RunGit(folder, { L"config", L"user.email" })).empty();
}

void SetIdentity(const std::wstring& name, const std::wstring& email)
{
    RunGit(std::wstring(), { L"config", L"--global", L"user.name", name });
    RunGit(std::wstring(), { L"config", L"--global", L"user.email", email });
}

// 폴더를 안쪽까지 지운다. Git 이 만든 파일은 읽기 전용이라 속성을 먼저 푼다.
static void DeleteFolder(const std::wstring& folder)
{
    WIN32_FIND_DATAW data = {};
    HANDLE find = FindFirstFileW((folder + L"\\*").c_str(), &data);

    if (find != INVALID_HANDLE_VALUE)
    {
        do
        {
            std::wstring name = data.cFileName;
            std::wstring path = folder + L"\\" + name;
            if (name == L"." || name == L"..")
            {
                continue;
            }
            if ((data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0 && (data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) == 0)
            {
                DeleteFolder(path);
                continue;
            }
            SetFileAttributesW(path.c_str(), FILE_ATTRIBUTE_NORMAL);
            DeleteFileW(path.c_str());
        }
        while (FindNextFileW(find, &data));
        FindClose(find);
    }
    RemoveDirectoryW(folder.c_str());
}

// 다른 PC 에서 복제하면 처음 보이는 브랜치. 작업 중인 개인 브랜치보다 main 을 먼저 고른다.
static std::wstring GetMainBranch(const std::vector<std::wstring>& branches, const std::wstring& current)
{
    for (const wchar_t* name : { L"main", L"master" })
    {
        if (std::find(branches.begin(), branches.end(), name) != branches.end())
        {
            return name;
        }
    }
    if (!current.empty())
    {
        return current;
    }
    return L"main";
}

ProcessResult CreateSharedRepository(const std::wstring& root, const std::wstring& target)
{
    std::wstring address = ToGitPath(target);
    GitFolder info = InspectFolder(root);
    std::vector<std::wstring> branches = GetNames(RunGit(root, { L"for-each-ref", L"--format=%(refname:short)", L"refs/heads" }), '\n');
    ProcessResult result;

    // 폴더를 직접 만들어 본다. 이미 있으면 실패하므로, 뒤에서 지우는 것은 반드시 여기서 만든 폴더다.
    if (!CreateDirectoryW(target.c_str(), nullptr))
    {
        DWORD code = GetLastError();
        result.exitCode = 1;
        result.error = WideToUtf8(L"폴더를 만들지 못했습니다. 쓰기 권한이 있는지 확인해 주십시오. (오류 " + std::to_wstring(code) + L")\n" + target);
        if (code == ERROR_ALREADY_EXISTS)
        {
            result.error = WideToUtf8(L"같은 이름이 이미 있습니다.\n" + target);
        }
        return result;
    }

    result = RunGit(root, { L"init", L"--bare", L"-b", GetMainBranch(branches, info.branch), address });
    if (result.exitCode == 0)
    {
        result = RunGit(root, { L"push", address, L"--all" });
    }
    if (result.exitCode == 0)
    {
        result = RunGit(root, { L"push", address, L"--tags" });
    }
    if (result.exitCode != 0)
    {
        DeleteFolder(target);
        return result;
    }

    // 다 올라간 뒤에 연결을 바꾼다. 앞에서 실패하면 예전 원본과의 연결이 그대로 남는다.
    if (info.origin.empty())
    {
        result = RunGit(root, { L"remote", L"add", L"origin", address });
    }
    else
    {
        result = RunGit(root, { L"remote", L"set-url", L"origin", address });
    }
    if (result.exitCode != 0)
    {
        return result;
    }
    for (const std::wstring& branch : branches)
    {
        RunGit(root, { L"config", L"branch." + branch + L".remote", L"origin" });
        RunGit(root, { L"config", L"branch." + branch + L".merge", L"refs/heads/" + branch });
    }
    return RunGit(root, { L"fetch", L"--prune", L"origin" });
}

ProcessResult CloneTo(const std::wstring& address, const std::wstring& folder, CProcessControl* control)
{
    std::wstring from = CleanAddress(address);

    // 빈 폴더를 먼저 만들어 둔다. 이미 있으면 실패하므로, 실패했을 때 지우는 것은 반드시 여기서 만든 폴더다.
    if (!CreateDirectoryW(folder.c_str(), nullptr))
    {
        ProcessResult failed;
        failed.exitCode = 1;
        failed.error = WideToUtf8(L"폴더를 만들지 못했습니다.\n" + folder);
        return failed;
    }

    ProcessResult result = RunGit(std::wstring(), { L"clone", L"--progress", L"-c", L"core.longpaths=true", from, ToGitPath(folder) }, std::string(), control);
    if (result.exitCode != 0)
    {
        DeleteFolder(folder);
    }
    return result;
}

std::wstring GetNetworkPath(const std::wstring& path)
{
    wchar_t server[1024] = {};
    DWORD length = 1024;

    if (path.size() < 2 || path[1] != L':')
    {
        return path;
    }
    if (WNetGetConnectionW(path.substr(0, 2).c_str(), server, &length) != NO_ERROR)
    {
        return path;
    }
    return server + path.substr(2);
}
