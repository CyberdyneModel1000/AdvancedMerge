// CFolderCompare 의 구현

#include "FolderCompare.h"

#include <algorithm>
#include <map>

// 파일을 한 번에 읽는 크기
static const DWORD READ_SIZE = 256 * 1024;

// 결과가 이만큼 모이거나 시간이 지나면 화면에 알린다. 파일마다 알리면 화면 갱신이 비교보다 오래 걸린다.
static const size_t NOTIFY_COUNT = 200;
static const DWORD NOTIFY_TIME = 100;

CFolderCompare::~CFolderCompare()
{
    Stop();
}

void CFolderCompare::Stop()
{
    m_cancel = true;
    if (m_thread.joinable())
    {
        m_thread.join();
    }
    m_running = false;
}

void CFolderCompare::Start(const std::wstring& left, const std::wstring& right, bool skipBuildFiles, HWND window, UINT message, WPARAM id)
{
    Stop();

    m_roots[SIDE_LEFT] = left;
    m_roots[SIDE_RIGHT] = right;
    m_skipBuildFiles = skipBuildFiles;
    m_window = window;
    m_message = message;
    m_id = id;
    m_scanned.clear();
    m_results.clear();
    m_hasScanned = false;

    m_cancel = false;
    m_running = true;
    m_thread = std::thread(&CFolderCompare::Run, this);
}

bool CFolderCompare::IsRunning() const
{
    return m_running;
}

const std::vector<FolderEntry>& CFolderCompare::GetEntries() const
{
    return m_entries;
}

bool CFolderCompare::IsBuildFile(const std::wstring& name, bool isFolder)
{
    static const wchar_t* const folders[] = { L".vs", L".git", L".svn", L"x64", L"Debug", L"Release", L"ipch" };
    static const wchar_t* const extensions[] = { L".obj", L".pdb", L".ilk", L".pch", L".idb", L".ipdb", L".iobj", L".tlog", L".sdf", L".ncb", L".aps", L".suo" };

    if (isFolder)
    {
        for (const wchar_t* folder : folders)
        {
            if (_wcsicmp(name.c_str(), folder) == 0)
            {
                return true;
            }
        }
        return false;
    }

    size_t dot = name.find_last_of(L'.');
    if (dot == std::wstring::npos)
    {
        return false;
    }
    for (const wchar_t* extension : extensions)
    {
        if (_wcsicmp(name.c_str() + dot, extension) == 0)
        {
            return true;
        }
    }
    return false;
}

// 폴더 하나의 내용을 양쪽에서 읽어 이름순으로 넣고, 하위 폴더는 바로 뒤에 이어서 넣는다.
// 그래서 목록을 앞에서부터 그리기만 하면 트리 모양이 된다.
void CFolderCompare::Scan(std::vector<FolderEntry>& entries, const std::wstring& path, int parent, int depth, const bool* exists)
{
    // 폴더와 파일을 나눠 담아 폴더가 먼저 오게 한다. 열쇠는 대소문자를 없앤 이름이다.
    std::map<std::wstring, FolderEntry> folders;
    std::map<std::wstring, FolderEntry> files;

    for (int side = SIDE_LEFT; side < SIDE_COUNT; ++side)
    {
        if (!exists[side])
        {
            continue;
        }

        WIN32_FIND_DATAW data = {};
        std::wstring pattern = m_roots[side] + L"\\" + path + L"*";
        HANDLE find = FindFirstFileExW(pattern.c_str(), FindExInfoBasic, &data, FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
        if (find == INVALID_HANDLE_VALUE)
        {
            continue;
        }

        do
        {
            std::wstring name = data.cFileName;
            bool isFolder = (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;

            if (name == L"." || name == L"..")
            {
                continue;
            }
            if (m_skipBuildFiles && IsBuildFile(name, isFolder))
            {
                continue;
            }

            // 다른 폴더를 가리키는 연결을 따라가면 끝없이 돌 수 있다
            if (isFolder && (data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0)
            {
                continue;
            }

            std::wstring key = name;
            CharLowerBuffW(&key[0], static_cast<DWORD>(key.size()));

            std::map<std::wstring, FolderEntry>* target = &files;
            if (isFolder)
            {
                target = &folders;
            }

            FolderEntry& entry = (*target)[key];
            if (entry.name.empty())
            {
                entry.name = name;
            }
            entry.isFolder = isFolder;
            entry.exists[side] = true;
            entry.size[side] = (static_cast<unsigned long long>(data.nFileSizeHigh) << 32) | data.nFileSizeLow;
            entry.time[side] = data.ftLastWriteTime;
        }
        while (!m_cancel && FindNextFileW(find, &data));
        FindClose(find);
    }

    for (int kind = 0; kind < 2; ++kind)
    {
        std::map<std::wstring, FolderEntry>* source = &folders;
        if (kind == 1)
        {
            source = &files;
        }

        for (auto& item : *source)
        {
            FolderEntry entry = item.second;
            int index = static_cast<int>(entries.size());

            entry.path = path + entry.name;
            entry.parent = parent;
            entry.depth = depth;
            if (!entry.exists[SIDE_RIGHT])
            {
                entry.state = FOLDER_LEFT_ONLY;
            }
            if (!entry.exists[SIDE_LEFT])
            {
                entry.state = FOLDER_RIGHT_ONLY;
            }

            entries.push_back(entry);
            if (entry.isFolder && !m_cancel)
            {
                Scan(entries, entry.path + L"\\", index, depth + 1, entry.exists);
            }
        }
    }
}

// 크기가 다르면 읽지 않고 다르다고 본다. 크기가 같으면 시각이 같아도 내용을 끝까지 확인한다.
FolderState CFolderCompare::CompareFile(const FolderEntry& entry) const
{
    if (entry.size[SIDE_LEFT] != entry.size[SIDE_RIGHT])
    {
        return FOLDER_DIFFERENT;
    }

    HANDLE files[SIDE_COUNT] = { INVALID_HANDLE_VALUE, INVALID_HANDLE_VALUE };
    std::vector<char> buffers[SIDE_COUNT];
    FolderState state = FOLDER_SAME;

    for (int side = SIDE_LEFT; side < SIDE_COUNT; ++side)
    {
        std::wstring path = m_roots[side] + L"\\" + entry.path;
        DWORD share = FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE;

        files[side] = CreateFileW(path.c_str(), GENERIC_READ, share, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
        buffers[side].resize(READ_SIZE);
        if (files[side] == INVALID_HANDLE_VALUE)
        {
            state = FOLDER_ERROR;
        }
    }

    while (state == FOLDER_SAME && !m_cancel)
    {
        DWORD read[SIDE_COUNT] = { 0, 0 };

        for (int side = SIDE_LEFT; side < SIDE_COUNT; ++side)
        {
            if (!ReadFile(files[side], &buffers[side][0], READ_SIZE, &read[side], nullptr))
            {
                state = FOLDER_ERROR;
            }
        }
        if (state == FOLDER_ERROR)
        {
            break;
        }
        if (read[SIDE_LEFT] != read[SIDE_RIGHT] || memcmp(&buffers[SIDE_LEFT][0], &buffers[SIDE_RIGHT][0], read[SIDE_LEFT]) != 0)
        {
            state = FOLDER_DIFFERENT;
        }
        if (read[SIDE_LEFT] == 0)
        {
            break;
        }
    }

    for (HANDLE file : files)
    {
        if (file != INVALID_HANDLE_VALUE)
        {
            CloseHandle(file);
        }
    }
    return state;
}

// 뒤쪽 스레드의 본체
void CFolderCompare::Run()
{
    const bool exists[SIDE_COUNT] = { true, true };
    std::vector<FolderEntry> entries;
    std::vector<Result> results;

    Scan(entries, L"", -1, 0, exists);
    {
        std::lock_guard<std::mutex> guard(m_lock);
        m_scanned = entries;
        m_hasScanned = true;
    }
    PostMessageW(m_window, m_message, m_id, 0);

    DWORD notified = GetTickCount();
    for (size_t i = 0; i < entries.size() && !m_cancel; ++i)
    {
        if (entries[i].isFolder || entries[i].state != FOLDER_PENDING)
        {
            continue;
        }

        Result result;
        result.index = static_cast<int>(i);
        result.state = CompareFile(entries[i]);
        results.push_back(result);

        if (results.size() >= NOTIFY_COUNT || GetTickCount() - notified >= NOTIFY_TIME)
        {
            {
                std::lock_guard<std::mutex> guard(m_lock);
                m_results.insert(m_results.end(), results.begin(), results.end());
            }
            results.clear();
            notified = GetTickCount();
            PostMessageW(m_window, m_message, m_id, 0);
        }
    }

    // 멈추라는 요청으로 끝났으면 도중까지 읽은 결과가 섞여 있으므로 버린다
    if (!m_cancel)
    {
        std::lock_guard<std::mutex> guard(m_lock);
        m_results.insert(m_results.end(), results.begin(), results.end());
    }
    m_running = false;
    PostMessageW(m_window, m_message, m_id, 0);
}

bool CFolderCompare::Update()
{
    std::vector<Result> results;
    bool rebuilt = false;

    {
        std::lock_guard<std::mutex> guard(m_lock);
        if (m_hasScanned)
        {
            m_entries.swap(m_scanned);
            m_scanned.clear();
            m_hasScanned = false;
            rebuilt = true;
        }
        results.swap(m_results);
    }

    for (const Result& result : results)
    {
        if (result.index < static_cast<int>(m_entries.size()))
        {
            m_entries[result.index].state = result.state;
        }
    }
    UpdateFolderStates();
    return rebuilt;
}

// 폴더의 상태는 안에 든 것으로 정한다. 하위 항목이 항상 뒤에 있으므로 거꾸로 한 번만 훑으면 된다.
void CFolderCompare::UpdateFolderStates()
{
    std::vector<bool> hasDifferent(m_entries.size(), false);
    std::vector<bool> hasPending(m_entries.size(), false);

    for (size_t i = m_entries.size(); i > 0; --i)
    {
        size_t index = i - 1;
        FolderEntry& entry = m_entries[index];

        if (entry.isFolder && entry.exists[SIDE_LEFT] && entry.exists[SIDE_RIGHT])
        {
            entry.state = FOLDER_SAME;
            if (hasPending[index])
            {
                entry.state = FOLDER_PENDING;
            }
            if (hasDifferent[index])
            {
                entry.state = FOLDER_DIFFERENT;
            }
        }
        if (entry.parent < 0)
        {
            continue;
        }
        if (entry.state == FOLDER_PENDING)
        {
            hasPending[entry.parent] = true;
        }
        else if (entry.state != FOLDER_SAME)
        {
            hasDifferent[entry.parent] = true;
        }
    }
}
