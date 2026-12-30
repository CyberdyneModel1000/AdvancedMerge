// Windows 11 의 첫 우클릭 메뉴에 항목을 넣는 DLL.
//
// Windows 11 은 레지스트리에만 적은 항목을 "추가 옵션 표시" 안으로 숨긴다. 첫 메뉴에 나오려면
// IExplorerCommand 를 구현한 DLL 과, 그것을 가리키는 서명된 패키지(installer/AppxManifest.xml)가 있어야 한다.
//
// 항목은 두 개다.
//   Compare Select      첫 파일이나 폴더를 기억한다. 하나만 골랐을 때 나온다.
//   Compare with '이름'  기억해 둔 것과 비교한다. 두 개를 함께 골랐으면 그 둘을 바로 비교한다.
//
// 탐색기가 부르는 코드라서 오래 걸리는 일은 하지 않는다. 실제 일은 같은 폴더의 AdvancedMerge.exe 를 실행해 맡긴다.

#include <windows.h>
#include <shlwapi.h>
#include <shobjidl.h>

#include <new>
#include <string>

// installer/AppxManifest.xml 에 적힌 값과 같아야 한다
static const CLSID CLSID_SELECT = { 0x5b1f6c52, 0x8d0e, 0x4b7a, { 0x9c, 0x41, 0x2e, 0x6a, 0x7d, 0x10, 0xb3, 0x01 } };
static const CLSID CLSID_COMPARE = { 0x5b1f6c52, 0x8d0e, 0x4b7a, { 0x9c, 0x41, 0x2e, 0x6a, 0x7d, 0x10, 0xb3, 0x02 } };

static HINSTANCE g_instance = nullptr;
static long g_objects = 0;

enum CommandKind
{
    COMMAND_SELECT,
    COMMAND_COMPARE
};

static std::wstring GetExePath()
{
    std::wstring path(32768, L'\0');
    DWORD length = GetModuleFileNameW(g_instance, &path[0], static_cast<DWORD>(path.size()));

    path.resize(length);
    path.resize(path.find_last_of(L'\\') + 1);
    return path + L"AdvancedMerge.exe";
}

// Compare Select 가 기억해 둔 값. ShellMenu.cpp 가 같은 자리에 적는다.
static std::wstring ReadState(const wchar_t* name)
{
    const wchar_t* key = L"Software\\AdvancedMerge\\Shell";
    DWORD size = 0;

    if (RegGetValueW(HKEY_CURRENT_USER, key, name, RRF_RT_REG_SZ, nullptr, nullptr, &size) != ERROR_SUCCESS || size < sizeof(wchar_t))
    {
        return std::wstring();
    }

    std::wstring text(size / sizeof(wchar_t), L'\0');
    if (RegGetValueW(HKEY_CURRENT_USER, key, name, RRF_RT_REG_SZ, nullptr, &text[0], &size) != ERROR_SUCCESS)
    {
        return std::wstring();
    }
    text.resize(wcslen(text.c_str()));
    return text;
}

// 기억해 둔 첫 경로. 하루가 지난 것은 잊은 것으로 본다.
static std::wstring GetFirstPath()
{
    const unsigned long long DAY = 24ULL * 60 * 60 * 10000000;
    std::wstring text = ReadState(L"Time");
    FILETIME now = {};

    GetSystemTimeAsFileTime(&now);
    unsigned long long time = (static_cast<unsigned long long>(now.dwHighDateTime) << 32) | now.dwLowDateTime;
    if (text.empty() || time > wcstoull(text.c_str(), nullptr, 10) + DAY)
    {
        return std::wstring();
    }
    return ReadState(L"First");
}

static DWORD GetCount(IShellItemArray* items)
{
    DWORD count = 0;

    if (items == nullptr || FAILED(items->GetCount(&count)))
    {
        return 0;
    }
    return count;
}

// 디스크에 있는 파일이나 폴더가 아니면 빈 문자열
static std::wstring GetItemPath(IShellItemArray* items, DWORD index)
{
    IShellItem* item = nullptr;
    wchar_t* text = nullptr;
    std::wstring path;

    if (FAILED(items->GetItemAt(index, &item)))
    {
        return path;
    }
    if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &text)))
    {
        path = text;
        CoTaskMemFree(text);
    }
    item->Release();
    return path;
}

// 디스크를 읽지 않고 탐색기가 이미 아는 정보로 가린다. zip 은 폴더처럼 열리지만 파일이다.
static bool IsFolder(IShellItemArray* items, DWORD index)
{
    IShellItem* item = nullptr;
    SFGAOF attributes = 0;

    if (FAILED(items->GetItemAt(index, &item)))
    {
        return false;
    }
    item->GetAttributes(SFGAO_FOLDER | SFGAO_STREAM, &attributes);
    item->Release();
    return (attributes & SFGAO_FOLDER) != 0 && (attributes & SFGAO_STREAM) == 0;
}

static HRESULT RunExe(const std::wstring& arguments)
{
    std::wstring exe = GetExePath();
    std::wstring line = L"\"" + exe + L"\" " + arguments;
    STARTUPINFOW startup = {};
    PROCESS_INFORMATION process = {};

    startup.cb = sizeof(startup);
    if (!CreateProcessW(exe.c_str(), &line[0], nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup, &process))
    {
        return HRESULT_FROM_WIN32(GetLastError());
    }

    // 새로 뜬 창이 탐색기 뒤에 숨지 않게 한다
    AllowSetForegroundWindow(process.dwProcessId);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return S_OK;
}

class CMenuCommand : public IExplorerCommand
{
public:
    explicit CMenuCommand(CommandKind kind) : m_kind(kind)
    {
        InterlockedIncrement(&g_objects);
    }

    virtual ~CMenuCommand()
    {
        InterlockedDecrement(&g_objects);
    }

    STDMETHODIMP QueryInterface(REFIID id, void** object) override
    {
        if (id == IID_IUnknown || id == __uuidof(IExplorerCommand))
        {
            *object = static_cast<IExplorerCommand*>(this);
            AddRef();
            return S_OK;
        }
        *object = nullptr;
        return E_NOINTERFACE;
    }

    STDMETHODIMP_(ULONG) AddRef() override
    {
        return InterlockedIncrement(&m_references);
    }

    STDMETHODIMP_(ULONG) Release() override
    {
        long count = InterlockedDecrement(&m_references);

        if (count == 0)
        {
            delete this;
        }
        return count;
    }

    STDMETHODIMP GetTitle(IShellItemArray* items, LPWSTR* title) override
    {
        std::wstring text = L"Compare Select";

        if (m_kind == COMMAND_COMPARE)
        {
            text = L"Compare";
            if (GetCount(items) != 2)
            {
                std::wstring first = GetFirstPath();
                text = L"Compare with '" + first.substr(first.find_last_of(L"\\/") + 1) + L"'";
            }
        }
        return SHStrDupW(text.c_str(), title);
    }

    STDMETHODIMP GetIcon(IShellItemArray*, LPWSTR* icon) override
    {
        std::wstring text = GetExePath() + L",0";

        return SHStrDupW(text.c_str(), icon);
    }

    STDMETHODIMP GetToolTip(IShellItemArray*, LPWSTR* tip) override
    {
        *tip = nullptr;
        return E_NOTIMPL;
    }

    STDMETHODIMP GetCanonicalName(GUID* name) override
    {
        *name = CLSID_SELECT;
        if (m_kind == COMMAND_COMPARE)
        {
            *name = CLSID_COMPARE;
        }
        return S_OK;
    }

    STDMETHODIMP GetState(IShellItemArray* items, BOOL, EXPCMDSTATE* state) override
    {
        DWORD count = GetCount(items);

        *state = ECS_HIDDEN;
        if (m_kind == COMMAND_SELECT)
        {
            if (count == 1 && !GetItemPath(items, 0).empty())
            {
                *state = ECS_ENABLED;
            }
            return S_OK;
        }

        // 파일은 파일끼리, 폴더는 폴더끼리만 비교한다
        bool canCompare = false;
        if (count == 1)
        {
            bool wasFolder = ReadState(L"Folder") == L"1";
            canCompare = !GetFirstPath().empty() && !GetItemPath(items, 0).empty() && wasFolder == IsFolder(items, 0);
        }
        if (count == 2)
        {
            canCompare = !GetItemPath(items, 0).empty() && !GetItemPath(items, 1).empty() && IsFolder(items, 0) == IsFolder(items, 1);
        }
        if (canCompare)
        {
            *state = ECS_ENABLED;
        }
        return S_OK;
    }

    STDMETHODIMP Invoke(IShellItemArray* items, IBindCtx*) override
    {
        DWORD count = GetCount(items);

        if (count == 0)
        {
            return E_INVALIDARG;
        }

        std::wstring first = GetItemPath(items, 0);
        if (m_kind == COMMAND_SELECT)
        {
            return RunExe(L"--shell-select \"" + first + L"\"");
        }
        if (count == 2)
        {
            return RunExe(L"\"" + first + L"\" \"" + GetItemPath(items, 1) + L"\"");
        }
        return RunExe(L"--shell-compare \"" + first + L"\"");
    }

    STDMETHODIMP GetFlags(EXPCMDFLAGS* flags) override
    {
        *flags = ECF_DEFAULT;
        return S_OK;
    }

    STDMETHODIMP EnumSubCommands(IEnumExplorerCommand** commands) override
    {
        *commands = nullptr;
        return E_NOTIMPL;
    }

private:
    long m_references = 1;
    CommandKind m_kind;
};

class CCommandFactory : public IClassFactory
{
public:
    explicit CCommandFactory(CommandKind kind) : m_kind(kind)
    {
        InterlockedIncrement(&g_objects);
    }

    virtual ~CCommandFactory()
    {
        InterlockedDecrement(&g_objects);
    }

    STDMETHODIMP QueryInterface(REFIID id, void** object) override
    {
        if (id == IID_IUnknown || id == IID_IClassFactory)
        {
            *object = static_cast<IClassFactory*>(this);
            AddRef();
            return S_OK;
        }
        *object = nullptr;
        return E_NOINTERFACE;
    }

    STDMETHODIMP_(ULONG) AddRef() override
    {
        return InterlockedIncrement(&m_references);
    }

    STDMETHODIMP_(ULONG) Release() override
    {
        long count = InterlockedDecrement(&m_references);

        if (count == 0)
        {
            delete this;
        }
        return count;
    }

    STDMETHODIMP CreateInstance(IUnknown* outer, REFIID id, void** object) override
    {
        *object = nullptr;
        if (outer != nullptr)
        {
            return CLASS_E_NOAGGREGATION;
        }

        CMenuCommand* command = new (std::nothrow) CMenuCommand(m_kind);
        if (command == nullptr)
        {
            return E_OUTOFMEMORY;
        }

        HRESULT result = command->QueryInterface(id, object);
        command->Release();
        return result;
    }

    STDMETHODIMP LockServer(BOOL lock) override
    {
        if (lock)
        {
            InterlockedIncrement(&g_objects);
        }
        else
        {
            InterlockedDecrement(&g_objects);
        }
        return S_OK;
    }

private:
    long m_references = 1;
    CommandKind m_kind;
};

STDAPI DllGetClassObject(REFCLSID clsid, REFIID id, void** object)
{
    CommandKind kind = COMMAND_SELECT;

    *object = nullptr;
    if (clsid == CLSID_COMPARE)
    {
        kind = COMMAND_COMPARE;
    }
    else if (clsid != CLSID_SELECT)
    {
        return CLASS_E_CLASSNOTAVAILABLE;
    }

    CCommandFactory* factory = new (std::nothrow) CCommandFactory(kind);
    if (factory == nullptr)
    {
        return E_OUTOFMEMORY;
    }

    HRESULT result = factory->QueryInterface(id, object);
    factory->Release();
    return result;
}

STDAPI DllCanUnloadNow()
{
    if (g_objects == 0)
    {
        return S_OK;
    }
    return S_FALSE;
}

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, void*)
{
    if (reason == DLL_PROCESS_ATTACH)
    {
        g_instance = instance;
        DisableThreadLibraryCalls(instance);
    }
    return TRUE;
}
