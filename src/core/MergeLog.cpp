// CMergeLog 의 구현
//
// 기록 파일은 UTF-16 글자를 그대로 적는다. UTF-8 로 바꾸면 해석하지 못한 바이트를 담은 글자가 망가진다.

#include "MergeLog.h"

#include <algorithm>
#include <cwctype>

static const wchar_t HEADER[] = L"AMLOG1";
static const int NEAR_LINES = 3;

// 너무 오래된 기록까지 쌓이지 않게 한다
static const size_t MAX_RECORDS = 400;
static const size_t MAX_LETTERS = 8 * 1024 * 1024;

// 한 곳뿐이더라도 이보다 짧은 내용이면 앞뒤 줄까지 맞아야 믿는다
static const int ENOUGH_LETTERS = 8;

static std::wstring g_folder;

void CMergeLog::SetFolder(const std::wstring& folder)
{
    g_folder = folder;
}

std::wstring CMergeLog::GetPath(const std::wstring& path, const wchar_t* extension)
{
    wchar_t full[2048] = {};
    unsigned long long hash = 14695981039346656037ull;
    wchar_t name[32] = {};

    if (GetFullPathNameW(path.c_str(), 2048, full, nullptr) == 0)
    {
        return std::wstring();
    }
    for (const wchar_t* c = full; *c != L'\0'; ++c)
    {
        hash = (hash ^ static_cast<unsigned long long>(towlower(*c))) * 1099511628211ull;
    }
    swprintf(name, 32, L"\\%016llx", hash);
    return g_folder + name + extension;
}

static bool ReadBytes(const std::wstring& path, std::string& bytes)
{
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    LARGE_INTEGER size = {};
    DWORD read = 0;

    if (file == INVALID_HANDLE_VALUE)
    {
        return false;
    }
    GetFileSizeEx(file, &size);
    bytes.assign(static_cast<size_t>(size.QuadPart), '\0');

    bool ok = bytes.empty() || (ReadFile(file, &bytes[0], static_cast<DWORD>(bytes.size()), &read, nullptr) && read == bytes.size());
    CloseHandle(file);
    return ok;
}

// 앞에서부터 한 줄씩 꺼낸다. 모자라거나 숫자가 아니면 broken 이 켜지고, 부른 쪽은 기록 전체를 버린다.
struct Reader
{
    std::wstring text;
    size_t at = 0;
    bool broken = false;

    std::wstring Line()
    {
        size_t end = text.find(L'\n', at);
        if (end == std::wstring::npos)
        {
            broken = true;
            return std::wstring();
        }

        std::wstring line = text.substr(at, end - at);
        at = end + 1;
        return line;
    }

    int Number()
    {
        std::wstring line = Line();
        wchar_t* end = nullptr;
        long value = wcstol(line.c_str(), &end, 10);
        if (line.empty() || *end != L'\0')
        {
            broken = true;
        }
        return static_cast<int>(value);
    }

    std::vector<std::wstring> List()
    {
        std::vector<std::wstring> list;
        int count = Number();
        for (int i = 0; i < count && !broken; ++i)
        {
            list.push_back(Line());
        }
        return list;
    }
};

static void PutList(std::wstring& text, const std::vector<std::wstring>& list)
{
    text += std::to_wstring(list.size()) + L"\n";
    for (const std::wstring& line : list)
    {
        text += line + L"\n";
    }
}

std::vector<MergeRecord> CMergeLog::Load(const std::wstring& path)
{
    std::vector<MergeRecord> records;
    std::vector<MergeRecord> nothing;
    std::string bytes;
    Reader reader;

    if (g_folder.empty() || !ReadBytes(GetPath(path, L".log"), bytes))
    {
        return nothing;
    }
    reader.text.assign(reinterpret_cast<const wchar_t*>(bytes.data()), bytes.size() / sizeof(wchar_t));
    if (reader.Line() != HEADER)
    {
        return nothing;
    }
    reader.Line();

    int count = reader.Number();
    for (int i = 0; i < count && !reader.broken; ++i)
    {
        MergeRecord record;
        record.time = reader.Line();
        record.from = reader.Line();
        record.toRight = reader.Number() != 0;
        record.line = reader.Number();
        record.endingBefore = reader.Number() != 0;

        // 원래 있던 줄은 줄바꿈 종류까지 적는다. 되돌렸을 때 바이트까지 같아야 하기 때문이다.
        int lines = reader.Number();
        for (int k = 0; k < lines && !reader.broken; ++k)
        {
            TextLine line;
            int ending = reader.Number();
            line.ending = static_cast<LineEnding>(std::clamp(ending, static_cast<int>(LINE_END_CRLF), static_cast<int>(LINE_END_CR)));
            line.text = reader.Line();
            record.before.push_back(line);
        }
        record.after = reader.List();
        record.now = reader.List();
        record.above = reader.List();
        record.below = reader.List();
        records.push_back(record);
    }
    if (reader.broken)
    {
        return nothing;
    }
    return records;
}

void CMergeLog::Save(const std::wstring& path, const std::vector<MergeRecord>& records)
{
    std::wstring file = GetPath(path, L".log");
    std::wstring temp = file + L".tmp";
    std::vector<std::wstring> parts;
    std::wstring text;
    size_t letters = 0;
    DWORD written = 0;

    if (g_folder.empty() || file.empty())
    {
        return;
    }

    // 새 것부터 담다가 한도를 넘으면 그보다 오래된 것은 버린다
    for (size_t i = records.size(); i > 0 && parts.size() < MAX_RECORDS; --i)
    {
        const MergeRecord& record = records[i - 1];
        std::wstring part = record.time + L"\n" + record.from + L"\n";
        part += std::to_wstring(static_cast<int>(record.toRight)) + L"\n" + std::to_wstring(record.line) + L"\n" + std::to_wstring(static_cast<int>(record.endingBefore)) + L"\n";
        part += std::to_wstring(record.before.size()) + L"\n";
        for (const TextLine& line : record.before)
        {
            part += std::to_wstring(line.ending) + L"\n" + line.text + L"\n";
        }
        PutList(part, record.after);
        PutList(part, record.now);
        PutList(part, record.above);
        PutList(part, record.below);
        letters += part.size();
        if (letters > MAX_LETTERS)
        {
            break;
        }
        parts.push_back(part);
    }
    if (parts.empty())
    {
        DeleteFileW(file.c_str());
        DeleteFileW(GetPath(path, L".base").c_str());
        return;
    }

    text = std::wstring(HEADER) + L"\n" + path + L"\n" + std::to_wstring(parts.size()) + L"\n";
    for (size_t i = parts.size(); i > 0; --i)
    {
        text += parts[i - 1];
    }

    CreateDirectoryW(g_folder.c_str(), nullptr);
    HANDLE handle = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE)
    {
        return;
    }

    DWORD size = static_cast<DWORD>(text.size() * sizeof(wchar_t));
    bool ok = WriteFile(handle, text.data(), size, &written, nullptr) && written == size;
    CloseHandle(handle);

    // 쓰다가 실패하면 앞의 기록을 그대로 둔다
    if (ok)
    {
        MoveFileExW(temp.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING);
    }
    else
    {
        DeleteFileW(temp.c_str());
    }
}

void CMergeLog::Remove(const std::wstring& path, const MergeRecord& record)
{
    std::vector<MergeRecord> records = Load(path);

    for (size_t i = 0; i < records.size(); ++i)
    {
        const MergeRecord& saved = records[i];
        bool same = saved.time == record.time && saved.from == record.from && saved.after == record.after && saved.before.size() == record.before.size();
        for (size_t k = 0; k < record.before.size() && same; ++k)
        {
            same = saved.before[k].text == record.before[k].text;
        }
        if (same)
        {
            records.erase(records.begin() + i);
            Save(path, records);
            return;
        }
    }
}

void CMergeLog::Clean(int days)
{
    const unsigned long long DAY = 24ull * 60 * 60 * 10000000;
    WIN32_FIND_DATAW data = {};
    ULARGE_INTEGER now = {};
    FILETIME time = {};

    if (g_folder.empty())
    {
        return;
    }

    // 폴더 전체가 아니라 우리가 만든 두 종류의 파일만 지운다
    GetSystemTimeAsFileTime(&time);
    now.LowPart = time.dwLowDateTime;
    now.HighPart = time.dwHighDateTime;
    for (const wchar_t* pattern : { L"\\*.log", L"\\*.base" })
    {
        HANDLE find = FindFirstFileW((g_folder + pattern).c_str(), &data);
        if (find == INVALID_HANDLE_VALUE)
        {
            continue;
        }
        do
        {
            // 원본은 처음 한 번만 적으므로 기록 파일의 시각을 따른다
            std::wstring name = data.cFileName;
            std::wstring log = g_folder + L"\\" + name.substr(0, name.find_last_of(L'.')) + L".log";
            WIN32_FILE_ATTRIBUTE_DATA info = {};
            ULARGE_INTEGER written = {};
            if (GetFileAttributesExW(log.c_str(), GetFileExInfoStandard, &info))
            {
                written.LowPart = info.ftLastWriteTime.dwLowDateTime;
                written.HighPart = info.ftLastWriteTime.dwHighDateTime;
            }
            if (days == 0 || now.QuadPart > written.QuadPart + days * DAY)
            {
                DeleteFileW((g_folder + L"\\" + name).c_str());
            }
        }
        while (FindNextFileW(find, &data));
        FindClose(find);
    }
}

void CMergeLog::KeepBase(const std::wstring& path)
{
    if (g_folder.empty() || GetFileAttributesW(GetPath(path, L".log").c_str()) != INVALID_FILE_ATTRIBUTES)
    {
        return;
    }
    CreateDirectoryW(g_folder.c_str(), nullptr);
    CopyFileW(path.c_str(), GetPath(path, L".base").c_str(), FALSE);
}

bool CMergeLog::ReadBase(const std::wstring& path, std::string& bytes)
{
    return !g_folder.empty() && GetFileAttributesW(GetPath(path, L".log").c_str()) != INVALID_FILE_ATTRIBUTES && ReadBytes(GetPath(path, L".base"), bytes);
}

void CMergeLog::Remember(MergeRecord& record, const std::vector<TextLine>& lines, int begin, int end)
{
    record.line = begin;
    record.now.clear();
    record.above.clear();
    record.below.clear();
    for (int i = begin; i < end; ++i)
    {
        record.now.push_back(lines[i].text);
    }
    for (int i = std::max(0, begin - NEAR_LINES); i < begin; ++i)
    {
        record.above.push_back(lines[i].text);
    }
    for (int i = end; i < end + NEAR_LINES && i < static_cast<int>(lines.size()); ++i)
    {
        record.below.push_back(lines[i].text);
    }
}

static int CountLetters(const std::vector<std::wstring>& texts)
{
    int count = 0;

    for (const std::wstring& text : texts)
    {
        for (wchar_t c : text)
        {
            if (iswalnum(c))
            {
                ++count;
            }
        }
    }
    return count;
}

int CMergeLog::Locate(const MergeRecord& record, const std::vector<TextLine>& lines)
{
    int total = static_cast<int>(lines.size());
    int length = static_cast<int>(record.now.size());
    int full = static_cast<int>(record.above.size() + record.below.size());
    int found = -1;
    int count = 0;
    int fullFound = -1;
    int fullCount = 0;
    int foundScore = 0;

    // 지운 기록은 지워진 자리의 앞뒤 줄만으로 찾아야 한다
    bool isCut = length == 0;
    if (isCut && !record.after.empty())
    {
        return -1;
    }
    for (int at = 0; at + length <= total; ++at)
    {
        bool same = true;
        for (int i = 0; i < length && same; ++i)
        {
            same = lines[at + i].text == record.now[i];
        }
        if (!same)
        {
            continue;
        }

        // 바로 옆에서부터 이어서 맞는 줄 수
        int score = 0;
        int aboveCount = static_cast<int>(record.above.size());
        for (int i = 1; i <= aboveCount && at - i >= 0 && lines[at - i].text == record.above[aboveCount - i]; ++i)
        {
            ++score;
        }
        for (int i = 0; i < static_cast<int>(record.below.size()) && at + length + i < total && lines[at + length + i].text == record.below[i]; ++i)
        {
            ++score;
        }
        if (score == full)
        {
            ++fullCount;
            fullFound = at;
        }
        ++count;
        found = at;
        foundScore = score;
    }

    // 앞뒤 줄까지 모두 맞는 곳이 하나면 그곳이다
    if (full > 0 && fullCount == 1 && (length > 0 || CountLetters(record.above) + CountLetters(record.below) >= ENOUGH_LETTERS))
    {
        return fullFound;
    }
    if (!isCut && count == 1 && (CountLetters(record.now) >= ENOUGH_LETTERS || foundScore > 1))
    {
        return found;
    }
    return -1;
}
