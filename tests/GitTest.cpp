// 저장소 만들기부터 공유폴더에 올리고 다른 사람이 받아 가는 것까지 실제 git 으로 해 보는 시험.
// 사용법: GitTest.exe 빈폴더

#include "../src/core/GitSetup.h"

#include <windows.h>

#include <cstdio>

static int g_failed = 0;

static void Check(bool ok, const char* name)
{
    if (!ok)
    {
        ++g_failed;
        printf("FAILED %s\n", name);
    }
}

static void Write(const std::wstring& path, const std::string& text)
{
    // 가운데 폴더를 모두 만든다
    for (size_t slash = path.find(L'\\', 3); slash != std::wstring::npos; slash = path.find(L'\\', slash + 1))
    {
        CreateDirectoryW(path.substr(0, slash).c_str(), nullptr);
    }

    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    DWORD written = 0;
    WriteFile(file, text.data(), static_cast<DWORD>(text.size()), &written, nullptr);
    CloseHandle(file);
}

static std::string Read(const std::wstring& path)
{
    char buffer[4096] = {};
    DWORD read = 0;
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);

    if (file == INVALID_HANDLE_VALUE)
    {
        return "(none)";
    }
    ReadFile(file, buffer, sizeof(buffer), &read, nullptr);
    CloseHandle(file);
    return std::string(buffer, read);
}

static bool Exists(const std::wstring& path)
{
    return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

static std::string Git(const std::wstring& folder, const std::vector<std::wstring>& arguments)
{
    ProcessResult result = RunGit(folder, arguments);

    return std::to_string(result.exitCode) + ":" + result.output;
}

int wmain(int count, wchar_t** arguments)
{
    if (count < 2)
    {
        return 1;
    }

    std::wstring base = arguments[1];
    std::wstring project = base + L"\\내 작업\\장비 A[1]";
    std::wstring share = base + L"\\공유 폴더";
    std::wstring target = share + L"\\장비 A[1].git";
    std::wstring other = base + L"\\옆자리\\장비 A[1]";
    CreateDirectoryW(share.c_str(), nullptr);
    CreateDirectoryW((base + L"\\옆자리").c_str(), nullptr);

    // 저장소가 아닌 프로젝트. 빌드 결과물, 외부 라이브러리, 줄바꿈이 섞인 파일이 들어 있다.
    const std::string mixed = "a\r\nb\nc\r\n\xC7\xD1\xB1\xDB\r\n";
    Write(project + L"\\Main.cpp", mixed);
    Write(project + L"\\한글 파일.h", "x");
    Write(project + L"\\x64\\Debug\\Main.obj", "obj");
    Write(project + L"\\x64\\Debug\\Main.lib", "built");
    Write(project + L"\\Release\\Main.pdb", "pdb");
    Write(project + L"\\.vs\\cache.bin", "vs");
    Write(project + L"\\lib\\x64\\Vision.lib", "lib");
    Write(project + L"\\lib\\x64\\Release\\Motion[2].lib", "lib2");
    Write(project + L"\\lib\\x64\\Release\\Motion.dll", "dll");

    GitFolder info = InspectFolder(project);
    Check(info.hasGit && !info.isRepository && info.problem.exitCode == -1, "plain folder");
    Check(CreateRepository(project).exitCode == 0, "init");

    // 안쪽에 따로 있는 저장소
    Write(project + L"\\sub\\inner.cpp", "inner");
    Git(project + L"\\sub", { L"init" });
    FirstCommit first = MeasureFirstCommit(project);
    Check(first.nested.size() == 1 && first.nested[0] == L"sub", "nested");
    Check(first.fileCount == 7 && first.bytes > 0, "count");

    ProcessResult commit = MakeFirstCommit(project, first.nested);
    Check(commit.exitCode == 0, "first commit");
    std::string files = Git(project, { L"ls-files" });
    Check(files.find("lib/x64/Vision.lib") != std::string::npos, "keeps library");
    Check(files.find("Motion.dll") != std::string::npos && files.find("Motion[2].lib") != std::string::npos, "keeps nested library");
    Check(files.find(WideToUtf8(L"한글 파일.h")) != std::string::npos, "korean name");
    Check(files.find("Main.obj") == std::string::npos && files.find("Main.lib") == std::string::npos && files.find(".vs") == std::string::npos && files.find("pdb") == std::string::npos, "skips build");
    Check(files.find("sub") == std::string::npos, "skips nested");
    Check(Git(project, { L"status", L"--porcelain" }) == "0:", "clean");
    Check(Read(project + L"\\Main.cpp") == mixed, "file untouched");

    info = InspectFolder(project + L"\\lib");
    Check(info.isRepository && info.hasCommit && info.branch == L"main" && info.root == project, "inspect inside");

    // 올리다 실패하면 공유폴더에 아무것도 남지 않아야 한다
    Write(project + L"\\.git\\hooks\\pre-push", "#!/bin/sh\nexit 1\n");
    ProcessResult failed = CreateSharedRepository(project, target);
    Check(failed.exitCode != 0 && !Exists(target), "failure leaves nothing");
    Check(InspectFolder(project).origin.empty(), "failure keeps origin");
    DeleteFileW((project + L"\\.git\\hooks\\pre-push").c_str());

    // 개인 브랜치에 있을 때 공유해도 모든 브랜치가 올라가고 기본은 main 이다
    Git(project, { L"switch", L"-c", L"feature/속도" });
    Git(project, { L"tag", L"v1" });
    ProcessResult shared = CreateSharedRepository(project, target);
    Check(shared.exitCode == 0, "share");
    printf("%s", shared.exitCode == 0 ? "" : shared.error.c_str());
    Check(InspectFolder(target).isBare, "bare");
    Check(CreateSharedRepository(project, target).exitCode != 0 && Exists(target + L"\\HEAD"), "existing kept");
    Check(Git(project, { L"rev-parse", L"--abbrev-ref", L"@{u}" }) == "0:" + WideToUtf8(L"origin/feature/속도") + "\n", "upstream");

    // 옆자리에서 받는다
    ProcessResult clone = CloneTo(target, other);
    Check(clone.exitCode == 0, "clone");
    printf("%s", clone.exitCode == 0 ? "" : clone.error.c_str());
    Check(Read(other + L"\\Main.cpp") == mixed, "same bytes");
    Check(Read(other + L"\\lib\\x64\\Release\\Motion[2].lib") == "lib2", "library arrives");
    Check(InspectFolder(other).branch == L"main", "main first");
    Check(Git(other, { L"tag" }) == "0:v1\n", "tags");

    // 옆자리가 main 을 고쳐 올리면, 그 사이 내가 올리는 것은 거절되고 받은 뒤에는 올라간다
    Write(other + L"\\Other.cpp", "o");
    Git(other, { L"add", L"-A" });
    Git(other, { L"commit", L"-qm", L"other" });
    Check(Git(other, { L"push", L"-u", L"origin", L"HEAD" }).compare(0, 2, "0:") == 0, "other push");
    Git(project, { L"switch", L"main" });
    Write(project + L"\\Mine.cpp", "m");
    Git(project, { L"add", L"-A" });
    Git(project, { L"commit", L"-qm", L"mine" });
    Check(Git(project, { L"push", L"-u", L"origin", L"HEAD" }).compare(0, 2, "0:") != 0, "push refused");
    Check(Git(project, { L"pull", L"--no-rebase", L"--no-edit" }).compare(0, 2, "0:") == 0, "pull");
    Check(Git(project, { L"push", L"-u", L"origin", L"HEAD" }).compare(0, 2, "0:") == 0, "push after pull");
    Check(Exists(project + L"\\Other.cpp"), "got other file");

    // 이미 원본이 있는 저장소를 다른 곳에 다시 공유한다
    Check(CreateSharedRepository(project, share + L"\\second.git").exitCode == 0, "share again");
    Check(InspectFolder(project).origin.find(L"second.git") != std::wstring::npos, "origin moved");
    Check(Exists(target + L"\\HEAD"), "old origin kept");

    // 고장 난 .git 은 새로 만들어 덮지 않도록 문제로 알린다
    Write(base + L"\\broken\\.git\\config", "x");
    info = InspectFolder(base + L"\\broken");
    Check(!info.isRepository && info.problem.exitCode > 0, "broken");

    // 파일이 없는 폴더
    CreateDirectoryW((base + L"\\empty").c_str(), nullptr);
    CreateRepository(base + L"\\empty");
    Check(MakeFirstCommit(base + L"\\empty", {}).exitCode == 0 && InspectFolder(base + L"\\empty").hasCommit, "empty folder");

    // 접근이 막힌 폴더의 안내에서 등록할 경로를 찾아낸다
    ProcessResult blocked;
    blocked.exitCode = 128;
    blocked.error = "fatal: detected dubious ownership in repository at '//nas/git/A.git'\nTo add an exception for this directory, call:\n\n\tgit config --global --add safe.directory '%(prefix)///nas/git/A.git'\n";
    Check(GetUntrustedFolder(blocked) == L"%(prefix)///nas/git/A.git", "untrusted path");
    blocked.error = "fatal: other";
    Check(GetUntrustedFolder(blocked).empty(), "other error");

    if (g_failed == 0)
    {
        printf("git: all passed\n");
    }
    return g_failed;
}
