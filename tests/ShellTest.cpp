// 우클릭 DLL 을 탐색기 없이 불러 보는 시험.
// 사용법: ShellTest.exe 파일1 파일2 폴더

#include <windows.h>
#include <shlobj.h>
#include <shobjidl.h>

#include <cstdio>
#include <string>

static const CLSID CLSID_SELECT = { 0x5b1f6c52, 0x8d0e, 0x4b7a, { 0x9c, 0x41, 0x2e, 0x6a, 0x7d, 0x10, 0xb3, 0x01 } };
static const CLSID CLSID_COMPARE = { 0x5b1f6c52, 0x8d0e, 0x4b7a, { 0x9c, 0x41, 0x2e, 0x6a, 0x7d, 0x10, 0xb3, 0x02 } };

typedef HRESULT (WINAPI* GetClassObject)(REFCLSID, REFIID, void**);

static IExplorerCommand* Create(GetClassObject function, REFCLSID clsid)
{
    IClassFactory* factory = nullptr;
    IExplorerCommand* command = nullptr;

    if (FAILED(function(clsid, IID_IClassFactory, reinterpret_cast<void**>(&factory))))
    {
        return nullptr;
    }
    factory->CreateInstance(nullptr, __uuidof(IExplorerCommand), reinterpret_cast<void**>(&command));
    factory->Release();
    return command;
}

static IShellItemArray* MakeItems(const wchar_t* first, const wchar_t* second)
{
    PCIDLIST_ABSOLUTE lists[2] = {};
    UINT count = 1;
    IShellItemArray* items = nullptr;

    lists[0] = ILCreateFromPathW(first);
    if (second != nullptr)
    {
        lists[1] = ILCreateFromPathW(second);
        count = 2;
    }
    SHCreateShellItemArrayFromIDLists(count, lists, &items);
    return items;
}

static void Show(const char* name, IExplorerCommand* command, IShellItemArray* items)
{
    EXPCMDSTATE state = 0;
    wchar_t* title = nullptr;

    command->GetState(items, TRUE, &state);
    command->GetTitle(items, &title);
    printf("%s: state=%d title=%ls\n", name, static_cast<int>(state), title);
    CoTaskMemFree(title);
}

int wmain(int count, wchar_t** arguments)
{
    HRESULT ready = CoInitialize(nullptr);
    HMODULE library = LoadLibraryW(L"AdvancedMergeShell.dll");

    if (FAILED(ready) || library == nullptr || count < 4)
    {
        printf("load failed\n");
        return 1;
    }

    GetClassObject function = reinterpret_cast<GetClassObject>(reinterpret_cast<void*>(GetProcAddress(library, "DllGetClassObject")));
    IExplorerCommand* select = Create(function, CLSID_SELECT);
    IExplorerCommand* compare = Create(function, CLSID_COMPARE);
    IShellItemArray* first = MakeItems(arguments[1], nullptr);
    IShellItemArray* second = MakeItems(arguments[2], nullptr);
    IShellItemArray* folder = MakeItems(arguments[3], nullptr);
    IShellItemArray* both = MakeItems(arguments[1], arguments[2]);

    Show("select one", select, first);
    Show("compare before", compare, second);
    printf("invoke=%lx\n", select->Invoke(first, nullptr));
    Sleep(3000);
    Show("compare after", compare, second);
    Show("compare folder", compare, folder);
    Show("select two", select, both);
    Show("compare two", compare, both);
    printf("invoke=%lx\n", compare->Invoke(second, nullptr));
    return 0;
}
