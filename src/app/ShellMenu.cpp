// 우클릭 메뉴 등록의 구현

#include "ShellMenu.h"

#include <windows.h>
#include <shlobj.h>

// 우클릭한 대상의 종류. 별표는 모든 확장자의 파일을 뜻한다.
enum ShellTarget
{
    SHELL_FILE,
    SHELL_FOLDER,
    SHELL_TARGET_COUNT
};

static const wchar_t* const KEY_SELECT[SHELL_TARGET_COUNT] = { L"Software\\Classes\\*\\shell\\AdvancedMerge.Select", L"Software\\Classes\\Directory\\shell\\AdvancedMerge.Select" };
static const wchar_t* const KEY_COMPARE[SHELL_TARGET_COUNT] = { L"Software\\Classes\\*\\shell\\AdvancedMerge.Compare", L"Software\\Classes\\Directory\\shell\\AdvancedMerge.Compare" };
static const wchar_t KEY_STATE[] = L"Software\\AdvancedMerge\\Shell";
static const wchar_t VALUE_FIRST[] = L"First";

static std::wstring GetExePath()
{
    std::wstring path(32768, L'\0');
    DWORD length = GetModuleFileNameW(nullptr, &path[0], static_cast<DWORD>(path.size()));

    path.resize(length);
    return path;
}

static bool WriteText(const std::wstring& key, const wchar_t* name, const std::wstring& text)
{
    HKEY handle = nullptr;

    if (RegCreateKeyExW(HKEY_CURRENT_USER, key.c_str(), 0, nullptr, 0, KEY_SET_VALUE, nullptr, &handle, nullptr) != ERROR_SUCCESS)
    {
        return false;
    }

    DWORD size = static_cast<DWORD>((text.size() + 1) * sizeof(wchar_t));
    LSTATUS result = RegSetValueExW(handle, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(text.c_str()), size);
    RegCloseKey(handle);
    return result == ERROR_SUCCESS;
}

static std::wstring ReadText(const wchar_t* key, const wchar_t* name)
{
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

    // 끝에 붙은 널 글자를 떼어낸다
    text.resize(wcslen(text.c_str()));
    return text;
}

static bool WriteMenu(const wchar_t* key, const std::wstring& label, const std::wstring& option)
{
    std::wstring exe = GetExePath();
    std::wstring command = L"\"" + exe + L"\" " + option + L" \"%1\"";

    if (!WriteText(key, L"MUIVerb", label))
    {
        return false;
    }
    if (!WriteText(key, L"Icon", L"\"" + exe + L"\",0"))
    {
        return false;
    }
    return WriteText(std::wstring(key) + L"\\command", nullptr, command);
}

// 메뉴가 바뀌었음을 탐색기에 알린다
static void NotifyExplorer()
{
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
}

bool RegisterShellMenu()
{
    bool ok = true;

    for (const wchar_t* key : KEY_SELECT)
    {
        if (!WriteMenu(key, L"Compare Select", L"--shell-select"))
        {
            ok = false;
        }
    }

    NotifyExplorer();
    return ok;
}

void UnregisterShellMenu()
{
    for (int i = SHELL_FILE; i < SHELL_TARGET_COUNT; ++i)
    {
        RegDeleteTreeW(HKEY_CURRENT_USER, KEY_SELECT[i]);
        RegDeleteTreeW(HKEY_CURRENT_USER, KEY_COMPARE[i]);
    }
    RegDeleteTreeW(HKEY_CURRENT_USER, KEY_STATE);
    NotifyExplorer();
}

bool IsShellMenuRegistered()
{
    return !ReadText(KEY_SELECT[SHELL_FILE], L"MUIVerb").empty();
}

bool IsShellPackageInstalled()
{
    return ReadText(L"Software\\AdvancedMerge", L"Package") == L"1";
}

bool SelectForCompare(const std::wstring& path)
{
    std::wstring name = path;
    size_t slash = path.find_last_of(L"\\/");

    if (slash != std::wstring::npos)
    {
        name = path.substr(slash + 1);
    }

    // 메뉴에서 & 는 밑줄 표시로 쓰이므로 두 번 적어야 글자로 보인다
    std::wstring shown;
    for (wchar_t c : name)
    {
        shown.push_back(c);
        if (c == L'&')
        {
            shown.push_back(c);
        }
    }

    // 파일은 파일끼리, 폴더는 폴더끼리만 비교할 수 있으므로 고른 종류에만 두 번째 메뉴를 만든다
    ShellTarget target = SHELL_FILE;
    DWORD attributes = GetFileAttributesW(path.c_str());
    if (attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0)
    {
        target = SHELL_FOLDER;
    }

    // 종류와 시각도 적어 두면 우클릭할 때 DLL 이 디스크나 네트워크를 다시 보지 않아도 된다
    FILETIME now = {};
    GetSystemTimeAsFileTime(&now);
    unsigned long long time = (static_cast<unsigned long long>(now.dwHighDateTime) << 32) | now.dwLowDateTime;
    if (!WriteText(KEY_STATE, L"Folder", std::to_wstring(target)) || !WriteText(KEY_STATE, L"Time", std::to_wstring(time)) || !WriteText(KEY_STATE, VALUE_FIRST, path))
    {
        return false;
    }

    // Windows 11 용 DLL 은 위에 적은 경로를 직접 읽는다. 레지스트리 메뉴를 쓰지 않으면 여기서 끝난다.
    if (!IsShellMenuRegistered())
    {
        return true;
    }

    for (const wchar_t* key : KEY_COMPARE)
    {
        RegDeleteTreeW(HKEY_CURRENT_USER, key);
    }
    return WriteMenu(KEY_COMPARE[target], L"Compare with '" + shown + L"'", L"--shell-compare");
}

std::wstring TakeSelected()
{
    std::wstring path = ReadText(KEY_STATE, VALUE_FIRST);

    RegDeleteTreeW(HKEY_CURRENT_USER, KEY_STATE);
    for (const wchar_t* key : KEY_COMPARE)
    {
        RegDeleteTreeW(HKEY_CURRENT_USER, key);
    }
    return path;
}
