// 저장소 만들기부터 공유폴더에 올리고 다른 사람이 받아 가는 것까지 실제 git 으로 해 보는 시험.
// 사용법: GitTest.exe 빈폴더 [서버주소]
// 서버주소를 주면 tests/GitServer.py 로 띄운 서버와 실제로 주고받아 본다.

#include "../src/core/GitSetup.h"
#include "../src/core/GitState.h"

#include <windows.h>

#include <cstdio>
#include <thread>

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

static const PatchFile* FindFile(const std::vector<PatchFile>& files, const std::wstring& path)
{
    for (const PatchFile& file : files)
    {
        if (file.path == path)
        {
            return &file;
        }
    }
    return nullptr;
}

static bool HasLine(const PatchFile* file, PatchKind kind, const std::wstring& text)
{
    if (file == nullptr)
    {
        return false;
    }
    for (const PatchLine& line : file->lines)
    {
        if (line.kind == kind && line.text == text)
        {
            return true;
        }
    }
    return false;
}

// 커밋을 골랐을 때 보여 줄 내용과 저장소 상태 읽기
static void TestState(const std::wstring& base)
{
    std::wstring root = base + L"\\상태";
    std::string text;

    CreateDirectoryW(root.c_str(), nullptr);
    Git(root, { L"init", L"-b", L"main" });
    for (int i = 1; i <= 40; ++i)
    {
        text += "line " + std::to_string(i) + "\r\n";
    }
    Write(root + L"\\한글.cpp", text + "// \xC7\xD1\xB1\xDB\r\n");
    Write(root + L"\\old name.h", text);
    Write(root + L"\\gone.txt", "bye\n");
    Write(root + L"\\pic.bin", std::string("a\0b", 3));

    GitState state = ReadGitState(root);
    Check(state.ok && state.head.empty() && state.files.size() == 4, "state before first commit");
    std::vector<PatchFile> patch = ReadWorkingPatch(root, state.files, false, nullptr);
    Check(patch.size() == 4 && FindFile(patch, L"한글.cpp")->added == 41, "patch before first commit");
    Check(FindFile(patch, L"pic.bin")->isBinary, "binary new file");
    Git(root, { L"add", L"-A" });
    Git(root, { L"commit", L"-qm", L"처음" });

    // CP949 주석, 지운 줄, "-- " 로 시작해서 머리글처럼 보이는 줄
    std::string changed = text;
    changed.replace(changed.find("line 5\r"), 6, "LINE 5");
    changed.replace(changed.find("line 30\r\n"), 9, "-- sql\r\n++ plus\r\n");
    Write(root + L"\\한글.cpp", changed + "// \xC7\xD1\xB1\xDB\xC0\xBB\r\n");
    Git(root, { L"mv", L"old name.h", L"새 이름.h" });
    DeleteFileW((root + L"\\gone.txt").c_str());
    Write(root + L"\\new.txt", "n1\nn2\n");

    state = ReadGitState(root);
    Check(state.files.size() == 4 && !state.head.empty() && state.commits.size() == 1, "state files");
    for (const GitFile& file : state.files)
    {
        if (file.path == L"새 이름.h")
        {
            Check(file.oldPath == L"old name.h", "status rename");
        }
    }
    patch = ReadWorkingPatch(root, state.files, true, nullptr);
    const PatchFile* korean = FindFile(patch, L"한글.cpp");
    Check(HasLine(korean, PATCH_REMOVED, L"line 5") && HasLine(korean, PATCH_ADDED, L"LINE 5"), "patch lines");
    Check(HasLine(korean, PATCH_ADDED, L"-- sql") && HasLine(korean, PATCH_ADDED, L"++ plus"), "patch looks like header");
    Check(HasLine(korean, PATCH_REMOVED, L"// 한글") && HasLine(korean, PATCH_ADDED, L"// 한글을"), "patch cp949");
    Check(korean != nullptr && korean->added == 4 && korean->removed == 3, "patch counts");
    Check(HasLine(FindFile(patch, L"new.txt"), PATCH_ADDED, L"n2"), "patch new file");
    Check(FindFile(patch, L"gone.txt") != nullptr && FindFile(patch, L"gone.txt")->state == L'D', "patch deleted");
    Check(FindFile(patch, L"새 이름.h") != nullptr && FindFile(patch, L"새 이름.h")->state == L'R', "patch renamed");
    for (const PatchLine& line : korean->lines)
    {
        if (line.text == L"LINE 5")
        {
            Check(line.newLine == 5 && line.words.size() == 1 && line.words[0].begin == 0 && line.words[0].length == 4, "patch words");
        }
        if (line.text == L"line 31")
        {
            Check(line.oldLine == 31 && line.newLine == 32, "patch numbers");
        }
    }

    // 치워 두면 새 파일까지 함께 보여야 하고, 꺼내면 그대로 돌아와야 한다
    Check(Git(root, { L"stash", L"push", L"--include-untracked", L"-m", L"잠시" }).compare(0, 2, "0:") == 0, "stash");
    state = ReadGitState(root);
    Check(state.files.empty() && state.stashes.size() == 1 && state.commits.size() == 1, "stash state");
    patch = ReadCommitPatch(root, state.stashes[0].hash, true, nullptr);
    Check(HasLine(FindFile(patch, L"new.txt"), PATCH_ADDED, L"n2") && HasLine(FindFile(patch, L"한글.cpp"), PATCH_ADDED, L"LINE 5"), "stash patch");
    Git(root, { L"stash", L"pop" });
    Git(root, { L"add", L"-A" });
    Git(root, { L"commit", L"-qm", L"둘째" });
    Git(root, { L"tag", L"-a", L"v1", L"-m", L"설명" });
    state = ReadGitState(root);
    Check(state.tags.size() == 1 && state.tags[0].hash == state.head, "annotated tag");
    patch = ReadCommitPatch(root, state.head, false, nullptr);
    Check(patch.size() == 4 && HasLine(FindFile(patch, L"한글.cpp"), PATCH_ADDED, L"// 한글을"), "commit patch");
    Check(ReadCommitPatch(root, state.commits[1].hash, false, nullptr).size() == 4, "first commit patch");

    // 충돌로 멈춘 상태를 알아보고 취소할 수 있다
    Git(root, { L"switch", L"-c", L"other", L"HEAD~1" });
    Write(root + L"\\한글.cpp", "all new\n");
    Git(root, { L"commit", L"-qam", L"다르게" });
    Check(Git(root, { L"merge", L"--no-edit", L"main" }).compare(0, 2, "0:") != 0, "conflict");
    state = ReadGitState(root);
    Check(state.operation == OPERATION_MERGE && state.preparedMessage.find(L"Merge branch 'main'") == 0, "merge state");
    Check(ReadWorkingPatch(root, state.files, true, nullptr).size() == state.files.size(), "patch with conflict");
    Git(root, { L"merge", L"--abort" });
    Check(ReadGitState(root).operation == OPERATION_NONE, "merge aborted");

    // 브랜치 없이 커밋만 보고 있어도 그 커밋이 이력에 나온다
    Git(root, { L"switch", L"--detach", L"main" });
    Write(root + L"\\한글.cpp", "detached\n");
    Git(root, { L"commit", L"-qam", L"떨어진 커밋" });
    state = ReadGitState(root);
    Check(state.GetCurrentBranch() == nullptr && !state.commits.empty() && state.commits[0].hash == state.head, "detached");
}

static void TestText()
{
    ProcessResult result;

    Check(GetProgressText("Receiving objects:  45% (123/271), 1.20 MiB | 2.00 MiB/s") == L"받는 중 45%", "progress");
    Check(GetProgressText("remote: Counting objects: 100% (5/5), done.") == L"준비하는 중 100%", "progress remote");
    Check(GetProgressText("Cloning into 'a'...").empty(), "progress none");
    Check(CleanAddress(L" \"https://github.com/a/b.git/\" ") == L"https://github.com/a/b.git", "clean address");
    Check(CleanAddress(L"git clone https://github.com/a/b.git\n") == L"https://github.com/a/b.git", "clean command");
    Check(CleanAddress(L"\\\\server\\git\\A.git") == L"//server/git/A.git", "clean share");
    Check(GetShortAddress(L"https://name:secret@github.com/a/b.git") == L"github.com/a/b", "short address hides password");
    Check(IsServerAddress(L"https://github.com/a/b") && IsServerAddress(L"git@github.com:a/b.git") && IsServerAddress(L"ssh://git@host/a"), "server address");
    Check(!IsServerAddress(L"//server/git/A.git") && !IsServerAddress(L"D:/git/A.git") && !IsServerAddress(L"file:///D:/a") && !IsServerAddress(L"D:\\git"), "local address");
    result.exitCode = 1;
    result.error = "! [rejected]        HEAD -> main (fetch first)";
    Check(IsPushRejected(result), "rejected");
    result.error = "! [remote rejected] HEAD -> main (protected branch hook declined)";
    Check(!IsPushRejected(result) && ExplainGitError(result).find(L"새 브랜치로") != std::wstring::npos, "protected");
}

static bool Has(const ProcessResult& result, const wchar_t* text)
{
    return result.exitCode != 0 && ExplainGitError(result).find(text) != std::wstring::npos;
}

static void CancelLater(CProcessControl* control)
{
    Sleep(1500);
    control->Cancel();
}

// 로그인이 필요한 웹 서버. 이름과 암호는 시험 서버에만 있는 것이다.
static void TestServer(const std::wstring& base, const std::wstring& server)
{
    std::wstring address = L"http://" + server + L"/team/app.git";
    std::wstring writer = L"http://writer:test@" + server + L"/team/app.git";
    std::wstring reader = L"http://reader:test@" + server + L"/team/app.git";
    std::wstring a = base + L"\\web a";
    std::wstring b = base + L"\\web b";
    std::wstring c = base + L"\\web c";

    SetEnvironmentVariableW(L"GIT_TERMINAL_PROMPT", L"0");
    SetEnvironmentVariableW(L"GCM_INTERACTIVE", L"never");
    ProcessResult result = CloneTo(address, a);
    Check(result.exitCode != 0 && !Exists(a), "web needs login");
    Check(Has(result, L"로그인"), "web login message");
    result = CloneTo(L"http://writer:wrong@" + server + L"/team/app.git", a);
    Check(Has(result, L"로그인하지 못했습니다") && !Exists(a), "web wrong password");
    result = CloneTo(L"http://writer:test@" + server + L"/team/none.git", a);
    Check(Has(result, L"찾을 수 없습니다"), "web missing");
    result = CloneTo(L"http://127.0.0.1:1/x.git", a);
    Check(Has(result, L"연결하지 못했습니다"), "web no server");

    CProcessControl control;
    result = CloneTo(writer, a, &control);
    Check(result.exitCode == 0 && Exists(a + L"\\readme.txt"), "web clone");
    printf("status: %s\n", control.GetStatus().c_str());
    Check(CloneTo(reader, b).exitCode == 0, "web clone reader");

    Write(a + L"\\한글 파일.cpp", "int a;\n");
    Git(a, { L"add", L"-A" });
    Git(a, { L"commit", L"-qm", L"웹으로 올림" });
    GitState state = ReadGitState(a);
    Check(state.remotes.size() == 1 && state.GetCurrentBranch()->ahead == 1 && state.GetCurrentBranch()->upstreamRemote == L"origin", "web ahead");
    Check(Git(a, { L"push", L"--progress", L"-u", L"origin", L"HEAD" }).compare(0, 2, "0:") == 0, "web push");

    Write(b + L"\\b.cpp", "int b;\n");
    Git(b, { L"add", L"-A" });
    Git(b, { L"commit", L"-qm", L"읽기만 되는 사람" });
    Check(Has(RunGit(b, { L"push", L"-u", L"origin", L"HEAD" }), L"권한이 없습니다"), "web no permission");
    Git(b, { L"remote", L"set-url", L"origin", writer });
    Check(IsPushRejected(RunGit(b, { L"push", L"-u", L"origin", L"HEAD" })), "web rejected");
    Check(Git(b, { L"fetch", L"--all", L"--prune", L"--progress" }).compare(0, 2, "0:") == 0, "web fetch");
    state = ReadGitState(b);
    Check(state.GetCurrentBranch()->ahead == 1 && state.GetCurrentBranch()->behind == 1, "web diverged");
    Check(Git(b, { L"pull", L"--no-rebase", L"--no-edit", L"--progress" }).compare(0, 2, "0:") == 0, "web pull");
    Check(Git(b, { L"push", L"--progress", L"-u", L"origin", L"HEAD" }).compare(0, 2, "0:") == 0, "web push after pull");
    Check(Git(b, { L"push", L"origin", L"HEAD:refs/heads/topic/a" }).compare(0, 2, "0:") == 0, "web branch");
    Check(Git(b, { L"push", L"--progress", L"origin", L"--delete", L"topic/a" }).compare(0, 2, "0:") == 0, "web branch delete");

    // 대답을 미루는 서버에서 그만두면 바로 돌아오고 만들던 폴더도 없어야 한다
    CProcessControl slow;
    std::thread stopper(CancelLater, &slow);
    ULONGLONG start = GetTickCount64();
    result = CloneTo(L"http://writer:test@" + server + L"/slow/app.git", c, &slow);
    ULONGLONG spent = GetTickCount64() - start;
    stopper.join();
    printf("canceled after %d ms\n", static_cast<int>(spent));
    Check(result.exitCode != 0 && slow.IsCanceled() && spent < 8000 && !Exists(c), "web cancel");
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

    TestText();
    TestState(base);
    if (count > 2)
    {
        TestServer(base, arguments[2]);
    }

    if (g_failed == 0)
    {
        printf("git: all passed\n");
    }
    return g_failed;
}
