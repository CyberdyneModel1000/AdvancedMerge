// 설정 파일 읽기와 쓰기. 메모장으로도 고칠 수 있도록 ini 형식을 쓴다.

#include "Settings.h"

#include "../core/MergeLog.h"

#include <shlobj.h>

#include <cmath>
#include <cwchar>

static const wchar_t SECTION_VIEW[] = L"View";
static const wchar_t SECTION_RULE[] = L"Rule";

static const wchar_t* const COLOR_KEYS[DIFF_COLOR_COUNT] = { L"Added", L"Removed", L"Modified", L"Minor", L"Moved" };

const Theme& Settings::GetTheme() const
{
    return themes[themeIndex];
}

RowKind Settings::GetShownKind(RowKind kind) const
{
    if (newLeft && kind == ROW_ADDED)
    {
        return ROW_REMOVED;
    }
    if (newLeft && kind == ROW_REMOVED)
    {
        return ROW_ADDED;
    }
    return kind;
}

float Settings::GetFontSize() const
{
    return GetTheme().fontSize * zoom / 100.0f;
}

float Settings::GetLineHeight() const
{
    // 줄 높이가 정수가 아니면 줄 사이에 가는 틈이 보인다
    return std::round(GetTheme().lineHeight * zoom / 100.0f);
}

std::wstring GetDataFolder()
{
    wchar_t folder[MAX_PATH] = {};

    if (FAILED(SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, folder)))
    {
        return std::wstring();
    }

    std::wstring path = std::wstring(folder) + L"\\AdvancedMerge";
    CreateDirectoryW(path.c_str(), nullptr);
    return path;
}

static std::wstring GetSettingsPath()
{
    std::wstring folder = GetDataFolder();

    if (folder.empty())
    {
        return folder;
    }
    return folder + L"\\settings.ini";
}

static std::wstring ReadString(const std::wstring& path, const wchar_t* section, const std::wstring& key)
{
    std::vector<wchar_t> text(32768);

    GetPrivateProfileStringW(section, key.c_str(), L"", &text[0], static_cast<DWORD>(text.size()), path.c_str());
    return &text[0];
}

const wchar_t* GetMergeWay(bool newLeft)
{
    if (newLeft)
    {
        return L"왼쪽 → 오른쪽";
    }
    return L"오른쪽 → 왼쪽";
}

static const size_t MAX_RECENT_GIT = 8;

void AddRecent(Settings& settings, const std::wstring& left, const std::wstring& right)
{
    const size_t MAX_RECENT = 15;

    for (size_t i = settings.recent.size(); i > 0; --i)
    {
        const RecentItem& item = settings.recent[i - 1];
        if (item.left == left && item.right == right)
        {
            settings.recent.erase(settings.recent.begin() + (i - 1));
        }
    }
    settings.recent.insert(settings.recent.begin(), RecentItem{ left, right });
    if (settings.recent.size() > MAX_RECENT)
    {
        settings.recent.resize(MAX_RECENT);
    }
}

void AddRecentGit(Settings& settings, const std::wstring& folder)
{
    for (size_t i = settings.recentGits.size(); i > 0; --i)
    {
        if (lstrcmpiW(settings.recentGits[i - 1].c_str(), folder.c_str()) == 0)
        {
            settings.recentGits.erase(settings.recentGits.begin() + (i - 1));
        }
    }
    settings.recentGits.insert(settings.recentGits.begin(), folder);
    if (settings.recentGits.size() > MAX_RECENT_GIT)
    {
        settings.recentGits.resize(MAX_RECENT_GIT);
    }
}

static int ReadInt(const std::wstring& path, const wchar_t* section, const wchar_t* key, int fallback, int low, int high)
{
    int value = static_cast<int>(GetPrivateProfileIntW(section, key, fallback, path.c_str()));

    // 파일을 손으로 고치다 잘못된 값이 들어가도 프로그램이 뜨도록 기본값으로 돌린다
    if (value < low || value > high)
    {
        return fallback;
    }
    return value;
}

static bool ReadBool(const std::wstring& path, const wchar_t* section, const wchar_t* key)
{
    return ReadInt(path, section, key, 0, 0, 1) == 1;
}

static void WriteInt(const std::wstring& path, const wchar_t* section, const wchar_t* key, int value)
{
    WritePrivateProfileStringW(section, key, std::to_wstring(value).c_str(), path.c_str());
}

static UINT32 ReadColor(const std::wstring& path, const std::wstring& section, const std::wstring& key, UINT32 fallback)
{
    wchar_t text[16] = {};
    wchar_t* end = nullptr;

    GetPrivateProfileStringW(section.c_str(), key.c_str(), L"", text, 16, path.c_str());
    if (wcslen(text) != 6)
    {
        return fallback;
    }

    unsigned long value = wcstoul(text, &end, 16);
    if (*end != L'\0')
    {
        return fallback;
    }
    return static_cast<UINT32>(value);
}

// 기본값과 같은 색은 파일에서 지운다. 나중에 기본 테마 색을 고쳤을 때 옛 색이 남지 않게 하기 위해서다.
static void WriteColor(const std::wstring& path, const std::wstring& section, const std::wstring& key, UINT32 value, UINT32 standard)
{
    if (value == standard)
    {
        WritePrivateProfileStringW(section.c_str(), key.c_str(), nullptr, path.c_str());
        return;
    }

    wchar_t text[16] = {};
    swprintf(text, 16, L"%06X", value);
    WritePrivateProfileStringW(section.c_str(), key.c_str(), text, path.c_str());
}

void UpdateMergeFolder(const Settings& settings)
{
    std::wstring folder;

    if (settings.mergeLog)
    {
        folder = GetDataFolder() + L"\\merges";
    }
    CMergeLog::SetFolder(folder);
}

void LoadSettings(Settings& settings)
{
    std::wstring path = GetSettingsPath();
    int themeCount = static_cast<int>(GetThemes().size());

    settings.themes = GetThemes();
    settings.style = static_cast<CompareStyle>(ReadInt(path, SECTION_VIEW, L"Style", STYLE_NORMAL, STYLE_NORMAL, STYLE_RIBBON));
    settings.viewMode = static_cast<ViewMode>(ReadInt(path, SECTION_VIEW, L"Mode", VIEW_ALL, VIEW_ALL, VIEW_DIFF_CONTEXT));

    // 테마는 순서가 바뀌어도 그대로 남도록 번호가 아니라 이름으로 기억한다
    wchar_t themeName[64] = {};
    GetPrivateProfileStringW(SECTION_VIEW, L"ThemeName", L"", themeName, 64, path.c_str());
    settings.themeIndex = 0;

    // 1.2 에서 Windows 95 로 바뀐 테마
    if (wcscmp(themeName, L"고전 데스크톱") == 0)
    {
        wcscpy(themeName, L"Windows 95");
    }
    for (int i = 0; i < themeCount; ++i)
    {
        if (settings.themes[i].name == themeName)
        {
            settings.themeIndex = i;
        }
    }

    settings.windowWidth = ReadInt(path, SECTION_VIEW, L"Width", 0, 480, 10000);
    settings.windowHeight = ReadInt(path, SECTION_VIEW, L"Height", 0, 320, 10000);
    settings.zoom = ReadInt(path, SECTION_VIEW, L"Zoom", 100, MIN_ZOOM, MAX_ZOOM);
    settings.skipBuildFiles = ReadInt(path, SECTION_RULE, L"SkipBuildFiles", 1, 0, 1) == 1;

    wchar_t font[LF_FACESIZE] = {};
    GetPrivateProfileStringW(SECTION_VIEW, L"Font", L"", font, LF_FACESIZE, path.c_str());
    settings.codeFont = font;
    settings.editLock = ReadInt(path, SECTION_VIEW, L"EditLock", 1, 0, 1) == 1;
    settings.makeBackup = ReadInt(path, SECTION_VIEW, L"Backup", 1, 0, 1) == 1;
    settings.codeMap = ReadBool(path, SECTION_VIEW, L"CodeMap");
    settings.newLeft = ReadBool(path, SECTION_VIEW, L"NewLeft");
    settings.autoReload = ReadBool(path, SECTION_VIEW, L"AutoReload");
    settings.mergeLog = ReadBool(path, SECTION_VIEW, L"MergeLog");

    // 1.4.0 까지는 Windows 의 애니메이션 효과가 꺼져 있으면 "끄기" 로 저장되었다.
    // 그때 저장된 값을 물려받지 않도록 이름을 바꿔 읽는다. 처음 값은 언제나 "탄성 있게" 이다.
    settings.motion = static_cast<MotionLevel>(ReadInt(path, SECTION_VIEW, L"MotionLevel", MOTION_FULL, MOTION_OFF, MOTION_FULL));
    settings.themeFrame = ReadInt(path, SECTION_VIEW, L"ThemeFrame", 1, 0, 1) == 1;
    settings.showSide = ReadInt(path, SECTION_VIEW, L"ShowSide", 1, 0, 1) == 1;
    settings.showBottom = ReadInt(path, SECTION_VIEW, L"ShowBottom", 1, 0, 1) == 1;
    settings.sideWidth = static_cast<float>(ReadInt(path, SECTION_VIEW, L"SideWidth", 250, 120, 1000));
    settings.bottomHeight = static_cast<float>(ReadInt(path, SECTION_VIEW, L"BottomHeight", 180, 80, 1000));
    settings.options.findMoves = ReadInt(path, SECTION_RULE, L"FindMoves", 1, 0, 1) == 1;

    settings.options.ignorePatterns.clear();
    for (int i = 0; i < ReadInt(path, SECTION_RULE, L"PatternCount", 0, 0, 100); ++i)
    {
        // 앞뒤 공백도 정규식의 일부일 수 있어 따옴표로 감싸 저장한다. 읽을 때 Windows 가 떼어 준다.
        settings.options.ignorePatterns.push_back(ReadString(path, SECTION_RULE, L"Pattern" + std::to_wstring(i)));
    }
    settings.options.renames.clear();
    for (int i = 0; i < ReadInt(path, SECTION_RULE, L"RenameCount", 0, 0, 100); ++i)
    {
        RenamePair rename;
        rename.from = ReadString(path, SECTION_RULE, L"RenameFrom" + std::to_wstring(i));
        rename.to = ReadString(path, SECTION_RULE, L"RenameTo" + std::to_wstring(i));
        settings.options.renames.push_back(rename);
    }
    settings.recent.clear();
    for (int i = 0; i < 15; ++i)
    {
        RecentItem item;
        item.left = ReadString(path, L"Recent", L"Left" + std::to_wstring(i));
        item.right = ReadString(path, L"Recent", L"Right" + std::to_wstring(i));
        if (!item.left.empty() && !item.right.empty())
        {
            settings.recent.push_back(item);
        }
    }
    settings.recentGits.clear();
    for (size_t i = 0; i < MAX_RECENT_GIT; ++i)
    {
        std::wstring folder = ReadString(path, L"Recent", L"Git" + std::to_wstring(i));
        if (!folder.empty())
        {
            settings.recentGits.push_back(folder);
        }
    }
    settings.maximized = ReadBool(path, SECTION_VIEW, L"Maximized");
    settings.options.ignoreSpace = ReadBool(path, SECTION_RULE, L"IgnoreSpace");
    settings.options.ignoreCase = ReadBool(path, SECTION_RULE, L"IgnoreCase");
    settings.options.ignoreComment = ReadBool(path, SECTION_RULE, L"IgnoreComment");

    for (Theme& theme : settings.themes)
    {
        std::wstring section = L"Color " + theme.name;
        for (int i = 0; i < DIFF_COLOR_COUNT; ++i)
        {
            std::wstring key = COLOR_KEYS[i];
            theme.lineColor[i] = ReadColor(path, section, key + L"Line", theme.lineColor[i]);
            theme.wordColor[i] = ReadColor(path, section, key + L"Word", theme.wordColor[i]);
        }
    }
}

void SaveSettings(const Settings& settings)
{
    std::wstring path = GetSettingsPath();

    // UTF-16 표시를 먼저 써 두어야 한글로 된 테마 이름이 깨지지 않는다
    if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES)
    {
        HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file != INVALID_HANDLE_VALUE)
        {
            const wchar_t mark = 0xFEFF;
            DWORD written = 0;
            WriteFile(file, &mark, sizeof(mark), &written, nullptr);
            CloseHandle(file);
        }
    }

    WriteInt(path, SECTION_VIEW, L"Style", settings.style);
    WriteInt(path, SECTION_VIEW, L"Mode", settings.viewMode);
    WritePrivateProfileStringW(SECTION_VIEW, L"ThemeName", settings.GetTheme().name.c_str(), path.c_str());
    WriteInt(path, SECTION_VIEW, L"Zoom", settings.zoom);
    WriteInt(path, SECTION_VIEW, L"EditLock", static_cast<int>(settings.editLock));
    WriteInt(path, SECTION_VIEW, L"Backup", static_cast<int>(settings.makeBackup));
    WriteInt(path, SECTION_VIEW, L"CodeMap", static_cast<int>(settings.codeMap));
    WriteInt(path, SECTION_VIEW, L"NewLeft", static_cast<int>(settings.newLeft));
    WriteInt(path, SECTION_VIEW, L"AutoReload", static_cast<int>(settings.autoReload));
    WriteInt(path, SECTION_VIEW, L"MotionLevel", settings.motion);
    WriteInt(path, SECTION_VIEW, L"ThemeFrame", settings.themeFrame);
    WriteInt(path, SECTION_VIEW, L"MergeLog", static_cast<int>(settings.mergeLog));
    WriteInt(path, SECTION_VIEW, L"ShowSide", static_cast<int>(settings.showSide));
    WriteInt(path, SECTION_VIEW, L"ShowBottom", static_cast<int>(settings.showBottom));
    WriteInt(path, SECTION_VIEW, L"SideWidth", static_cast<int>(settings.sideWidth));
    WriteInt(path, SECTION_VIEW, L"BottomHeight", static_cast<int>(settings.bottomHeight));
    WriteInt(path, SECTION_RULE, L"FindMoves", static_cast<int>(settings.options.findMoves));
    WriteInt(path, SECTION_RULE, L"PatternCount", static_cast<int>(settings.options.ignorePatterns.size()));
    for (size_t i = 0; i < settings.options.ignorePatterns.size(); ++i)
    {
        std::wstring key = L"Pattern" + std::to_wstring(i);
        std::wstring value = L"\"" + settings.options.ignorePatterns[i] + L"\"";
        WritePrivateProfileStringW(SECTION_RULE, key.c_str(), value.c_str(), path.c_str());
    }
    WriteInt(path, SECTION_RULE, L"RenameCount", static_cast<int>(settings.options.renames.size()));
    for (size_t i = 0; i < settings.options.renames.size(); ++i)
    {
        const RenamePair& rename = settings.options.renames[i];
        WritePrivateProfileStringW(SECTION_RULE, (L"RenameFrom" + std::to_wstring(i)).c_str(), rename.from.c_str(), path.c_str());
        WritePrivateProfileStringW(SECTION_RULE, (L"RenameTo" + std::to_wstring(i)).c_str(), rename.to.c_str(), path.c_str());
    }
    WritePrivateProfileStringW(L"Recent", nullptr, nullptr, path.c_str());
    for (size_t i = 0; i < settings.recent.size(); ++i)
    {
        std::wstring number = std::to_wstring(i);
        WritePrivateProfileStringW(L"Recent", (L"Left" + number).c_str(), settings.recent[i].left.c_str(), path.c_str());
        WritePrivateProfileStringW(L"Recent", (L"Right" + number).c_str(), settings.recent[i].right.c_str(), path.c_str());
    }
    for (size_t i = 0; i < settings.recentGits.size(); ++i)
    {
        WritePrivateProfileStringW(L"Recent", (L"Git" + std::to_wstring(i)).c_str(), settings.recentGits[i].c_str(), path.c_str());
    }
    WriteInt(path, SECTION_RULE, L"SkipBuildFiles", static_cast<int>(settings.skipBuildFiles));
    WritePrivateProfileStringW(SECTION_VIEW, L"Font", settings.codeFont.c_str(), path.c_str());
    WriteInt(path, SECTION_VIEW, L"Width", settings.windowWidth);
    WriteInt(path, SECTION_VIEW, L"Height", settings.windowHeight);
    WriteInt(path, SECTION_VIEW, L"Maximized", static_cast<int>(settings.maximized));
    WriteInt(path, SECTION_RULE, L"IgnoreSpace", static_cast<int>(settings.options.ignoreSpace));
    WriteInt(path, SECTION_RULE, L"IgnoreCase", static_cast<int>(settings.options.ignoreCase));
    WriteInt(path, SECTION_RULE, L"IgnoreComment", static_cast<int>(settings.options.ignoreComment));

    const std::vector<Theme>& standard = GetThemes();
    for (size_t k = 0; k < settings.themes.size(); ++k)
    {
        const Theme& theme = settings.themes[k];
        std::wstring section = L"Color " + theme.name;

        for (int i = 0; i < DIFF_COLOR_COUNT; ++i)
        {
            std::wstring key = COLOR_KEYS[i];
            WriteColor(path, section, key + L"Line", theme.lineColor[i], standard[k].lineColor[i]);
            WriteColor(path, section, key + L"Word", theme.wordColor[i], standard[k].wordColor[i]);
        }
    }
}

bool ExportColors(const std::wstring& path, const Theme& theme)
{
    DeleteFileW(path.c_str());
    for (int i = 0; i < DIFF_COLOR_COUNT; ++i)
    {
        std::wstring key = COLOR_KEYS[i];

        // 기본값과 같은 색도 적어야 다른 PC 에서 똑같이 보인다
        WriteColor(path, L"Colors", key + L"Line", theme.lineColor[i], ~theme.lineColor[i]);
        WriteColor(path, L"Colors", key + L"Word", theme.wordColor[i], ~theme.wordColor[i]);
    }
    return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

bool ImportColors(const std::wstring& path, Theme& theme)
{
    wchar_t names[1024] = {};

    if (GetPrivateProfileSectionW(L"Colors", names, 1024, path.c_str()) == 0)
    {
        return false;
    }
    for (int i = 0; i < DIFF_COLOR_COUNT; ++i)
    {
        std::wstring key = COLOR_KEYS[i];
        theme.lineColor[i] = ReadColor(path, L"Colors", key + L"Line", theme.lineColor[i]);
        theme.wordColor[i] = ReadColor(path, L"Colors", key + L"Word", theme.wordColor[i]);
    }
    return true;
}
