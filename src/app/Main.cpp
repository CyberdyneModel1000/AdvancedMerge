// 프로그램의 시작점. 명령줄을 읽어 할 일을 정한다.
//
//   AdvancedMerge.exe 왼쪽 오른쪽
//       두 파일 또는 두 폴더를 비교한다. 이미 떠 있는 창이 있으면 그 창의 새 탭으로 연다.
//   AdvancedMerge.exe --merge 왼쪽 원본 오른쪽 [--output 결과]
//       세 파일을 합친다
//   AdvancedMerge.exe --git 폴더
//       저장소 화면을 연다
//   AdvancedMerge.exe --report 파일.html 왼쪽 오른쪽
//       창 없이 두 파일의 비교 보고서를 만든다
//   AdvancedMerge.exe --shell-select 경로 / --shell-compare 경로
//       우클릭 메뉴가 부른다
//   AdvancedMerge.exe --register / --unregister
//       우클릭 메뉴를 등록하거나 지운다
//
// 함께 쓸 수 있는 것
//   --wait               따로 새 창을 띄우고, 닫힐 때까지 끝나지 않는다. git difftool 이 쓴다.
//   --line 번호          그 줄로 이동한다
//   --title-left 이름, --title-right 이름
//
// 종료 코드는 두 파일이 같으면 0, 다르면 1 이다. 병합은 충돌 없이 저장했으면 0, 아니면 1 이다.

#include "CrashLog.h"
#include "MainWindow.h"
#include "ShellMenu.h"
#include "../core/Report.h"

#include <commctrl.h>
#include <objbase.h>
#include <shellapi.h>

static std::vector<std::wstring> GetArguments()
{
    std::vector<std::wstring> arguments;
    int count = 0;
    LPWSTR* list = CommandLineToArgvW(GetCommandLineW(), &count);

    for (int i = 1; i < count; ++i)
    {
        arguments.push_back(list[i]);
    }
    LocalFree(list);
    return arguments;
}

// 떠 있는 창에 경로를 넘긴다. 받아 줄 창이 없으면 false
static bool SendToRunning(const OpenRequest& request)
{
    HWND window = FindWindowW(CMainWindow::GetClassName(), nullptr);
    COPYDATASTRUCT data = {};
    DWORD_PTR accepted = 0;
    DWORD process = 0;

    if (window == nullptr || request.left.empty())
    {
        return false;
    }

    // 떠 있는 창은 작업 폴더가 다르므로 전체 경로로 바꿔서 넘긴다
    std::wstring paths[] = { request.left, request.right };
    for (std::wstring& path : paths)
    {
        std::wstring full(32768, L'\0');
        if (!path.empty())
        {
            full.resize(GetFullPathNameW(path.c_str(), static_cast<DWORD>(full.size()), &full[0], nullptr));
            path = full;
        }
    }

    std::wstring text = paths[0];
    text.push_back(L'\0');
    text += paths[1];
    text.push_back(L'\0');
    data.dwData = OPEN_MARK;
    data.cbData = static_cast<DWORD>(text.size() * sizeof(wchar_t));
    data.lpData = &text[0];

    // 앞으로 나올 권한을 넘겨주지 않으면 작업 표시줄에서 깜빡이기만 한다
    GetWindowThreadProcessId(window, &process);
    AllowSetForegroundWindow(process);
    if (SendMessageTimeoutW(window, WM_COPYDATA, 0, reinterpret_cast<LPARAM>(&data), SMTO_ABORTIFHUNG, 3000, &accepted) == 0)
    {
        return false;
    }
    return accepted != 0;
}

static int MakeReport(const std::wstring& path, const OpenRequest& request)
{
    CDocument document;
    Settings settings;
    std::wstring error;

    LoadSettings(settings);
    document.SetOptions(settings.options);
    if (!document.Open(SIDE_LEFT, request.left, error) || !document.Open(SIDE_RIGHT, request.right, error))
    {
        return 3;
    }
    if (!SaveFileReport(document, path, settings.newLeft))
    {
        return 3;
    }
    return static_cast<int>(document.GetDiffCount() > 0);
}

static CMainWindow* g_window = nullptr;

static void RescueWindow()
{
    if (g_window != nullptr)
    {
        g_window->Rescue();
    }
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int show)
{
    std::vector<std::wstring> arguments = GetArguments();
    std::vector<std::wstring> paths;
    std::wstring report;
    OpenRequest request;
    bool wait = false;
    bool merge = false;

    // 무엇보다 먼저 준비해야 시작하다가 나는 오류도 기록된다
    StartCrashLog();
    if (arguments.size() >= 2 && arguments[0] == L"--test-crash")
    {
        TestCrash(_wtoi(arguments[1].c_str()));
        return 0;
    }

    if (!arguments.empty() && arguments[0] == L"--register")
    {
        return static_cast<int>(!RegisterShellMenu());
    }
    if (!arguments.empty() && arguments[0] == L"--unregister")
    {
        UnregisterShellMenu();
        return 0;
    }
    if (arguments.size() >= 2 && arguments[0] == L"--shell-select")
    {
        return static_cast<int>(!SelectForCompare(arguments[1]));
    }

    for (size_t i = 0; i < arguments.size(); ++i)
    {
        const std::wstring& argument = arguments[i];
        std::wstring next;
        if (i + 1 < arguments.size())
        {
            next = arguments[i + 1];
        }

        if (argument == L"--wait")
        {
            wait = true;
        }
        else if (argument == L"--merge")
        {
            merge = true;
        }
        else if (argument == L"--shell-compare")
        {
            paths.push_back(TakeSelected());
        }
        else if (argument == L"--output")
        {
            request.output = next;
            ++i;
        }
        else if (argument == L"--git")
        {
            request.git = next;
            ++i;
        }
        else if (argument == L"--report")
        {
            report = next;
            ++i;
        }
        else if (argument == L"--line")
        {
            request.line = _wtoi(next.c_str());
            ++i;
        }
        else if (argument == L"--title-left")
        {
            request.leftName = next;
            ++i;
        }
        else if (argument == L"--title-right")
        {
            request.rightName = next;
            ++i;
        }
        else
        {
            paths.push_back(argument);
        }
    }

    paths.resize(3);
    request.left = paths[0];
    request.right = paths[1];
    if (merge)
    {
        request.base = paths[1];
        request.right = paths[2];
    }
    request.endWithTab = wait || merge;
    if (!report.empty())
    {
        return MakeReport(report, request);
    }
    if (!wait && !merge && request.git.empty() && request.line == 0 && SendToRunning(request))
    {
        return 0;
    }

    InitCommonControls();

    // 폴더를 고르는 창은 COM 으로 만들어져 있다
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    CMainWindow window;
    if (!window.Create(show))
    {
        return 1;
    }
    g_window = &window;
    SetRescue(RescueWindow);
    window.Open(request);
    if (!wait && !merge)
    {
        window.Recover();
    }

    int result = window.Run();
    SetRescue(nullptr);
    return result;
}
