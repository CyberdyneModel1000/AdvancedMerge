// GitShare 의 구현

#include "GitShare.h"

#include "../core/GitSetup.h"

#include <algorithm>
#include <thread>

// 첫 커밋이 이보다 크면 올리기 전에 한 번 더 묻는다
static const unsigned long long LARGE_COMMIT = 300ULL * 1024 * 1024;

// 오래 걸리는 일을 뒤에서 하는 동안 창은 계속 그리되 누르지는 못하게 한다
class CWaiting
{
public:
    CWaiting(IHost& host, const std::wstring& text) : m_window(host.GetWindow())
    {
        host.SetMessage(text);
        m_done = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        EnableWindow(m_window, FALSE);
    }

    ~CWaiting()
    {
        CloseHandle(m_done);
        EnableWindow(m_window, TRUE);
        SetForegroundWindow(m_window);
        SetFocus(m_window);
    }

    void Finish()
    {
        SetEvent(m_done);
    }

    void Wait()
    {
        while (MsgWaitForMultipleObjects(1, &m_done, FALSE, INFINITE, QS_ALLINPUT) != WAIT_OBJECT_0)
        {
            MSG message = {};
            while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
            {
                bool isInput = message.message >= WM_KEYFIRST && message.message <= WM_KEYLAST;
                if (message.message == WM_QUIT)
                {
                    // 끝내라는 신호는 일을 마친 뒤 원래 자리에서 받도록 다시 넣는다
                    WaitForSingleObject(m_done, INFINITE);
                    PostQuitMessage(static_cast<int>(message.wParam));
                    return;
                }
                if (!isInput)
                {
                    DispatchMessageW(&message);
                }
            }
        }
    }

private:
    HWND m_window;
    HANDLE m_done;
};

static bool Ask(IHost& host, const std::wstring& text, UINT icon)
{
    return MessageBoxW(host.GetWindow(), text.c_str(), L"AdvancedMerge", MB_OKCANCEL | icon) == IDOK;
}

// 주인이 다른 폴더라서 막혔으면 허락을 받아 등록한다. 등록했으면 true 이고, 하던 일을 다시 해 보면 된다.
static bool TrustFolder(IHost& host, const ProcessResult& result)
{
    std::wstring path = GetUntrustedFolder(result);

    if (path.empty())
    {
        return false;
    }
    if (!Ask(host, L"폴더의 소유자가 달라 Git 이 접근을 막았습니다. 공유폴더에서는 흔한 일입니다.\n믿을 수 있는 폴더로 등록하고 계속할까요?\n\n" + path, MB_ICONQUESTION))
    {
        return false;
    }
    return RunGit(std::wstring(), { L"config", L"--global", L"--add", L"safe.directory", path }).exitCode == 0;
}

static void InspectThread(const std::wstring* folder, GitFolder* info, CWaiting* waiting)
{
    *info = InspectFolder(*folder);
    waiting->Finish();
}

static GitFolder Inspect(IHost& host, const std::wstring& folder)
{
    GitFolder info;
    CWaiting waiting(host, L"폴더를 확인하고 있습니다");
    std::thread thread(InspectThread, &folder, &info, &waiting);

    waiting.Wait();
    thread.join();
    return info;
}

static void PrepareThread(const std::wstring* folder, bool create, ProcessResult* result, FirstCommit* first, CWaiting* waiting)
{
    result->exitCode = 0;
    if (create)
    {
        *result = CreateRepository(*folder);
    }
    if (result->exitCode == 0)
    {
        *first = MeasureFirstCommit(*folder);
    }
    waiting->Finish();
}

static ProcessResult Create(IHost& host, const std::wstring& folder, bool create, FirstCommit& first)
{
    ProcessResult result;
    CWaiting waiting(host, L"저장소를 만들고 있습니다");
    std::thread thread(PrepareThread, &folder, create, &result, &first, &waiting);

    waiting.Wait();
    thread.join();
    return result;
}

static void CommitThread(const std::wstring* folder, const FirstCommit* first, ProcessResult* result, CWaiting* waiting)
{
    *result = MakeFirstCommit(*folder, first->nested);
    waiting->Finish();
}

static ProcessResult Commit(IHost& host, const std::wstring& folder, const FirstCommit& first)
{
    ProcessResult result;
    CWaiting waiting(host, L"파일 " + std::to_wstring(first.fileCount) + L"개를 첫 커밋에 담고 있습니다");
    std::thread thread(CommitThread, &folder, &first, &result, &waiting);

    waiting.Wait();
    thread.join();
    return result;
}

static void ShareThread(const std::wstring* root, const std::wstring* target, ProcessResult* result, CWaiting* waiting)
{
    *result = CreateSharedRepository(*root, *target);
    waiting->Finish();
}

static ProcessResult Share(IHost& host, const std::wstring& root, const std::wstring& target)
{
    ProcessResult result;
    CWaiting waiting(host, L"공유폴더에 올리고 있습니다");
    std::thread thread(ShareThread, &root, &target, &result, &waiting);

    waiting.Wait();
    thread.join();
    return result;
}

// 복제는 몇 분씩 걸릴 수 있어 진행 상황과 취소 단추가 있는 창을 띄운다
struct CloneDialog
{
    std::wstring address;
    std::wstring folder;
    CProcessControl control;
    ProcessResult result;
    std::thread thread;
    HWND window = nullptr;
};

static const UINT WM_CLONE_DONE = WM_APP + 1;
static const int CLONE_TEXT = 101;
static const UINT_PTR CLONE_TIMER = 1;

static void CloneThread(CloneDialog* dialog)
{
    dialog->result = CloneTo(dialog->address, dialog->folder, &dialog->control);
    PostMessageW(dialog->window, WM_CLONE_DONE, 0, 0);
}

static INT_PTR CALLBACK CloneDialogProc(HWND window, UINT message, WPARAM wp, LPARAM lp)
{
    CloneDialog* dialog = reinterpret_cast<CloneDialog*>(GetWindowLongPtrW(window, DWLP_USER));

    switch (message)
    {
    case WM_INITDIALOG:
        dialog = reinterpret_cast<CloneDialog*>(lp);
        SetWindowLongPtrW(window, DWLP_USER, lp);
        SetWindowTextW(window, L"저장소 복제");
        SetDlgItemTextW(window, CLONE_TEXT, L"서버에 연결하고 있습니다");
        SetDlgItemTextW(window, IDCANCEL, L"그만두기");
        SetTimer(window, CLONE_TIMER, 200, nullptr);
        dialog->window = window;
        dialog->thread = std::thread(CloneThread, dialog);
        return TRUE;
    case WM_TIMER:
    {
        std::wstring text = GetProgressText(dialog->control.GetStatus());
        if (!text.empty() && !dialog->control.IsCanceled())
        {
            SetDlgItemTextW(window, CLONE_TEXT, text.c_str());
        }
        return TRUE;
    }
    case WM_COMMAND:
        if (LOWORD(wp) == IDCANCEL)
        {
            // 창은 git 이 끝나고 만들던 폴더를 지운 뒤에 닫는다
            dialog->control.Cancel();
            EnableWindow(GetDlgItem(window, IDCANCEL), FALSE);
            SetDlgItemTextW(window, CLONE_TEXT, L"정리하고 있습니다");
        }
        return TRUE;
    case WM_CLONE_DONE:
        EndDialog(window, 0);
        return TRUE;
    }
    return FALSE;
}

// 그만두었으면 canceled 가 true 이다
static ProcessResult Clone(IHost& host, const std::wstring& address, const std::wstring& folder, bool& canceled)
{
    CloneDialog dialog;

    dialog.address = address;
    dialog.folder = folder;
    DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(201), host.GetWindow(), CloneDialogProc, reinterpret_cast<LPARAM>(&dialog));
    if (dialog.thread.joinable())
    {
        dialog.thread.join();
    }
    canceled = dialog.control.IsCanceled();
    return dialog.result;
}

bool AskIdentity(IHost& host, const std::wstring& folder)
{
    std::wstring name;
    std::wstring email;

    if (HasIdentity(folder))
    {
        return true;
    }
    if (!AskText(host.GetWindow(), L"작성자 등록", L"커밋에 표시할 이름 (이 PC에서 한 번만 묻습니다)", name) || name.empty())
    {
        return false;
    }
    if (!AskText(host.GetWindow(), L"작성자 등록", L"커밋에 표시할 메일 주소", email) || email.empty())
    {
        return false;
    }
    SetIdentity(name, email);
    return true;
}

static bool IsSamePath(const std::wstring& a, const std::wstring& b)
{
    return lstrcmpiW(a.c_str(), b.c_str()) == 0;
}

// 첫 커밋이 없는 저장소는 공유할 수도, 브랜치를 만들 수도 없다
static bool AddFirstCommit(IHost& host, const std::wstring& root, const FirstCommit& first)
{
    std::wstring warning;

    if (!first.nested.empty())
    {
        warning += L"안쪽에 다른 Git 저장소가 있습니다. 아래 폴더의 내용은 올라가지 않습니다.\n";
        for (size_t i = 0; i < first.nested.size() && i < 8; ++i)
        {
            warning += L"  " + first.nested[i] + L"\n";
        }
        warning += L"\n함께 올리려면 취소하고, 그 폴더 안의 .git 을 다른 곳으로 옮긴 뒤 다시 하십시오.\n\n";
    }
    if (first.bytes > LARGE_COMMIT)
    {
        warning += L"첫 커밋이 " + std::to_wstring(first.bytes / 1024 / 1024) + L"MB 입니다. 큰 데이터 파일이 들어 있는지 확인해 주십시오.\n\n";
    }
    if (!warning.empty() && !Ask(host, warning + L"그대로 계속할까요?", MB_ICONWARNING | MB_DEFBUTTON2))
    {
        return false;
    }
    if (!AskIdentity(host, root))
    {
        return false;
    }

    ProcessResult result = Commit(host, root, first);
    if (result.exitCode != 0)
    {
        host.ShowError(L"첫 커밋을 만들지 못했습니다.\n\n" + GetGitError(result));
        return false;
    }
    return true;
}

std::wstring PrepareRepository(IHost& host, const std::wstring& folder)
{
    GitFolder info = Inspect(host, folder);
    bool create = false;

    if (!info.hasGit)
    {
        host.ShowError(GetGitError(ProcessResult()));
        return std::wstring();
    }
    if (info.problem.exitCode != -1 && TrustFolder(host, info.problem))
    {
        info = Inspect(host, folder);
    }
    if (info.problem.exitCode != -1)
    {
        host.ShowError(L"저장소를 열지 못했습니다.\n" + folder + L"\n\n" + GetGitError(info.problem));
        return std::wstring();
    }
    if (info.isBare)
    {
        if (!Ask(host, L"공유용 원본 저장소입니다. 여기서 바로 작업할 수 없으므로 내 PC에 복제합니다.", MB_ICONINFORMATION))
        {
            return std::wstring();
        }
        return CloneRepository(host, folder);
    }
    if (info.isRepository && !IsSamePath(info.root, folder))
    {
        if (!Ask(host, L"고른 폴더는 아래 저장소에 들어 있습니다. 이 저장소를 엽니다.\n" + info.root, MB_ICONINFORMATION))
        {
            return std::wstring();
        }
    }
    if (info.isRepository && info.hasCommit)
    {
        return info.root;
    }

    std::wstring root = info.root;
    if (!info.isRepository)
    {
        if (folder.size() <= 3)
        {
            host.ShowError(L"드라이브 전체는 저장소로 만들 수 없습니다. 프로젝트 폴더를 골라 주십시오.");
            return std::wstring();
        }
        if (!Ask(host, L"아직 Git 저장소가 아닙니다. 저장소로 만들고 첫 커밋까지 합니다.\n빌드 결과물은 자동으로 빠지며, 원래 파일은 바뀌지 않습니다.\n\n" + folder, MB_ICONQUESTION))
        {
            return std::wstring();
        }
        create = true;
        root = folder;
    }

    FirstCommit first;
    ProcessResult result = Create(host, root, create, first);
    if (result.exitCode != 0 && TrustFolder(host, result))
    {
        result = Create(host, root, create, first);
    }
    if (result.exitCode != 0)
    {
        host.ShowError(L"저장소를 만들지 못했습니다.\n\n" + GetGitError(result));
        return std::wstring();
    }

    // 첫 커밋을 그만두어도 저장소는 이미 있으므로 화면은 연다. 거기서 직접 골라 커밋할 수 있다.
    if (AddFirstCommit(host, root, first))
    {
        host.SetMessage(L"저장소를 만들고 파일 " + std::to_wstring(first.fileCount) + L"개를 담았습니다");
    }
    return root;
}

std::wstring ShareRepository(IHost& host, const std::wstring& start)
{
    std::wstring folder = start;

    if (folder.empty())
    {
        folder = AskFolder(host.GetWindow(), L"공유할 프로젝트 폴더");
    }
    if (folder.empty())
    {
        return std::wstring();
    }

    std::wstring root = PrepareRepository(host, folder);
    if (root.empty())
    {
        return std::wstring();
    }

    GitFolder info = Inspect(host, root);
    if (!info.hasCommit)
    {
        host.SetMessage(L"첫 커밋이 없어 공유하지 않았습니다");
        return root;
    }
    if (!info.origin.empty())
    {
        std::wstring text = L"이미 다른 원본에 연결되어 있습니다. 새 공유폴더로 바꿀까요?\n예전 원본은 지우지 않습니다.\n\n" + info.origin;
        if (!Ask(host, text, MB_ICONQUESTION | MB_DEFBUTTON2))
        {
            return root;
        }
    }

    std::wstring parent = AskFolder(host.GetWindow(), L"원본 저장소를 둘 공유폴더");
    if (parent.empty())
    {
        return root;
    }
    while (parent.size() > 3 && parent.back() == L'\\')
    {
        parent.pop_back();
    }

    std::wstring inside = root + L"\\";
    if (IsSamePath(parent, root) || IsSamePath(parent.substr(0, inside.size()), inside))
    {
        host.ShowError(L"프로젝트 폴더 안에는 원본 저장소를 둘 수 없습니다. 공유폴더를 골라 주십시오.");
        return root;
    }

    parent = GetNetworkPath(parent);
    std::wstring target = parent + L"\\" + GetFileName(root) + L".git";
    if (parent.back() == L'\\')
    {
        target = parent + GetFileName(root) + L".git";
    }

    ProcessResult result = Share(host, root, target);
    if (result.exitCode != 0 && TrustFolder(host, result))
    {
        result = Share(host, root, target);
    }
    if (result.exitCode != 0)
    {
        host.ShowError(L"공유폴더에 올리지 못했습니다.\n\n" + GetGitError(result));
        return root;
    }

    std::wstring text = L"공유폴더에 원본 저장소를 만들고 올렸습니다.\n\n다른 PC에서는 저장소 메뉴의 \"저장소 복제\"에 아래 주소를 넣으면 됩니다.\n" + target;
    ProcessResult changed = RunGit(root, { L"status", L"--porcelain" });
    if (!changed.output.empty())
    {
        text += L"\n\n커밋하지 않은 변경은 올라가지 않았습니다. 커밋한 뒤 올리기를 누르십시오.";
    }
    host.SetMessage(L"공유폴더에 올렸습니다");
    MessageBoxW(host.GetWindow(), text.c_str(), L"AdvancedMerge", MB_ICONINFORMATION);
    return root;
}

std::wstring CloneRepository(IHost& host, const std::wstring& start)
{
    std::wstring address = start;

    if (address.empty() && !AskText(host.GetWindow(), L"저장소 복제", L"원본 저장소의 위치 (https 주소, SSH 주소, 공유폴더 경로)", address))
    {
        return std::wstring();
    }

    address = CleanAddress(address);
    if (address.empty())
    {
        return std::wstring();
    }

    std::wstring parent = AskFolder(host.GetWindow(), L"작업 폴더를 만들 위치 (내 PC)");
    if (parent.empty())
    {
        return std::wstring();
    }

    std::wstring name = address.substr(address.find_last_of(L"\\/:") + 1);
    if (name.size() > 4 && name.compare(name.size() - 4, 4, L".git") == 0)
    {
        name.resize(name.size() - 4);
    }

    std::wstring folder = parent + L"\\" + name;
    if (parent.back() == L'\\')
    {
        folder = parent + name;
    }
    if (GetFileAttributesW(folder.c_str()) != INVALID_FILE_ATTRIBUTES)
    {
        host.ShowError(L"같은 이름의 폴더가 이미 있습니다. 다른 위치를 골라 주십시오.\n" + folder);
        return std::wstring();
    }

    bool canceled = false;
    ProcessResult result = Clone(host, address, folder, canceled);
    if (result.exitCode != 0 && !canceled && TrustFolder(host, result))
    {
        result = Clone(host, address, folder, canceled);
    }
    if (canceled)
    {
        host.SetMessage(L"복제를 그만두었습니다");
        return std::wstring();
    }
    if (result.exitCode != 0)
    {
        host.ShowError(L"복제하지 못했습니다.\n\n" + ExplainGitError(result));
        return std::wstring();
    }
    return folder;
}
