// 프로그램의 시작점. 명령줄을 읽어 할 일을 정한다.
//
//   AdvancedMerge.exe 왼쪽 오른쪽              두 파일 또는 두 폴더를 비교한다
//   AdvancedMerge.exe --shell-select 파일     우클릭 메뉴에서 첫 파일로 고른다 (창 없음)
//   AdvancedMerge.exe --shell-compare 파일    첫 파일과 이 파일을 비교한다
//   AdvancedMerge.exe --register             우클릭 메뉴를 등록한다 (창 없음)
//   AdvancedMerge.exe --unregister           우클릭 메뉴를 지운다 (창 없음)
//
// 창을 닫을 때 종료 코드는 두 파일이 같으면 0, 다르면 1 이다.

#include "MainWindow.h"
#include "ShellMenu.h"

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

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int show)
{
    std::vector<std::wstring> arguments = GetArguments();
    std::wstring left;
    std::wstring right;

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
    if (arguments.size() >= 2 && arguments[0] == L"--shell-compare")
    {
        left = TakeSelected();
        right = arguments[1];
    }
    else
    {
        if (arguments.size() >= 1)
        {
            left = arguments[0];
        }
        if (arguments.size() >= 2)
        {
            right = arguments[1];
        }
    }

    InitCommonControls();

    // 폴더를 고르는 창은 COM 으로 만들어져 있다
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    CMainWindow window;
    if (!window.Create(show))
    {
        return 1;
    }
    window.OpenFiles(left, right);
    return window.Run();
}
