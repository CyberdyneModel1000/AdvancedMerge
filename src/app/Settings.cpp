// 설정 파일 읽기와 쓰기. 메모장으로도 고칠 수 있도록 ini 형식을 쓴다.

#include "Settings.h"

#include <shlobj.h>

#include <cmath>
#include <cwchar>

static const wchar_t SECTION_VIEW[] = L"View";
static const wchar_t SECTION_RULE[] = L"Rule";

static const wchar_t* const COLOR_KEYS[DIFF_COLOR_COUNT] = { L"Added", L"Removed", L"Modified", L"Minor" };

const Theme& Settings::GetTheme() const
{
    return themes[themeIndex];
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

static std::wstring GetSettingsPath()
{
    wchar_t folder[MAX_PATH] = {};

    if (FAILED(SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, folder)))
    {
        return std::wstring();
    }

    std::wstring path = std::wstring(folder) + L"\\AdvancedMerge";
    CreateDirectoryW(path.c_str(), nullptr);
    return path + L"\\settings.ini";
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
