// 복구 파일의 구현

#include "Recovery.h"

#include "Settings.h"
#include "../core/Process.h"

#include <windows.h>

static std::wstring GetFolder()
{
    return GetDataFolder() + L"\\recovery";
}

static std::wstring GetFilePath(int page, Side side)
{
    return GetFolder() + L"\\" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(page) + L"-" + std::to_wstring(side) + L".txt";
}

void WriteRecovery(int page, Side side, const std::wstring& left, const std::wstring& right, const std::wstring& text)
{
    std::string bytes = WideToUtf8(left + L"\n" + right + L"\n" + text);
    std::wstring path = GetFilePath(page, side);
    std::wstring temp = path + L".tmp";
    DWORD written = 0;

    CreateDirectoryW(GetFolder().c_str(), nullptr);
    HANDLE file = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
    {
        return;
    }

    bool ok = WriteFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr) && written == bytes.size();
    CloseHandle(file);

    // 쓰는 도중에 죽어도 앞서 적어 둔 것이 남도록 다 쓴 뒤에 바꿔 놓는다
    if (ok)
    {
        MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING);
    }
}

void ClearRecovery(int page, Side side)
{
    DeleteFileW(GetFilePath(page, side).c_str());
}

// 복구 파일을 쓴 프로세스가 아직 살아 있는지. 번호는 다른 프로세스가 다시 쓸 수 있으므로,
// 파일을 쓴 때보다 나중에 시작한 프로세스라면 주인이 아니라고 본다.
static bool IsOwnerRunning(DWORD process, const FILETIME& written)
{
    HANDLE handle = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, process);
    FILETIME created = {};
    FILETIME ended = {};
    FILETIME kernel = {};
    FILETIME user = {};

    if (handle == nullptr)
    {
        return false;
    }

    bool running = WaitForSingleObject(handle, 0) == WAIT_TIMEOUT;
    if (GetProcessTimes(handle, &created, &ended, &kernel, &user) && CompareFileTime(&created, &written) > 0)
    {
        running = false;
    }
    CloseHandle(handle);
    return running;
}

static bool ReadItem(const std::wstring& path, RecoveryItem& item)
{
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    LARGE_INTEGER size = {};
    DWORD read = 0;

    if (file == INVALID_HANDLE_VALUE)
    {
        return false;
    }
    GetFileSizeEx(file, &size);

    std::string bytes(static_cast<size_t>(size.QuadPart), '\0');
    bool ok = ReadFile(file, &bytes[0], static_cast<DWORD>(bytes.size()), &read, nullptr) && read == bytes.size();
    CloseHandle(file);

    std::wstring text = Utf8ToWide(bytes);
    size_t first = text.find(L'\n');
    if (!ok || first == std::wstring::npos)
    {
        return false;
    }
    size_t second = text.find(L'\n', first + 1);
    if (second == std::wstring::npos)
    {
        return false;
    }
    item.file = path;
    item.path[SIDE_LEFT] = text.substr(0, first);
    item.path[SIDE_RIGHT] = text.substr(first + 1, second - first - 1);
    item.text = text.substr(second + 1);
    return true;
}

std::vector<RecoveryItem> FindRecovery()
{
    std::vector<RecoveryItem> items;
    WIN32_FIND_DATAW data = {};
    HANDLE find = FindFirstFileW((GetFolder() + L"\\*.txt").c_str(), &data);

    if (find == INVALID_HANDLE_VALUE)
    {
        return items;
    }
    do
    {
        unsigned long process = 0;
        int page = 0;
        int side = 0;
        RecoveryItem item;

        if (swscanf(data.cFileName, L"%lu-%d-%d.txt", &process, &page, &side) != 3 || side < SIDE_LEFT || side >= SIDE_COUNT)
        {
            continue;
        }
        if (IsOwnerRunning(process, data.ftLastWriteTime) || !ReadItem(GetFolder() + L"\\" + data.cFileName, item))
        {
            continue;
        }
        item.side = static_cast<Side>(side);
        items.push_back(item);
    }
    while (FindNextFileW(find, &data));
    FindClose(find);
    return items;
}
