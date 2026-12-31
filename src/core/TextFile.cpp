// CTextFile 의 구현. 인코딩 판별 순서는 BOM, UTF-8 검사, 나머지는 CP949 이다.
//
// 한글이 깨지지 않게 하는 원칙
// 1. 고치지 않은 줄은 바이트 하나까지 원래대로 저장된다. 해석하지 못한 바이트도 버리지 않고 들고 있는다.
// 2. 표현할 수 없는 글자를 물음표로 바꾸지 않는다. 저장을 멈추고 줄 번호를 알린다.
// 3. 파일을 바꾸기 전에, 쓸 내용을 다시 읽어 보아 화면의 내용과 같은지 확인한다.

#include "TextFile.h"

#include <cwctype>
#include <unordered_set>

// 이보다 큰 파일은 줄 목록으로 만들 때 메모리를 너무 많이 쓰므로 열지 않는다
static const LONGLONG MAX_FILE_BYTES = 512LL * 1024 * 1024;

static const UINT CODE_PAGE_KOREAN = 949;

// 해석하지 못한 바이트를 담는 글자의 시작. 짝 없이 혼자 쓰일 수 없는 자리라 진짜 글자와 겹치지 않는다.
static const wchar_t ESCAPE_BASE = 0xDC00;

static bool IsHighSurrogate(wchar_t c)
{
    return c >= 0xD800 && c <= 0xDBFF;
}

static bool IsLowSurrogate(wchar_t c)
{
    return c >= 0xDC00 && c <= 0xDFFF;
}

// Visual Studio 가 아닌 곳에서 주로 쓰고 UTF-8 로 읽는 것이 정해진 파일인지
static bool IsUtf8Kind(const std::wstring& path)
{
    static const std::unordered_set<std::wstring> extensions =
    {
        L".js", L".ts", L".java", L".kt", L".py", L".json", L".xml", L".xaml", L".html", L".htm", L".css", L".md",
        L".yml", L".yaml", L".toml", L".cmake", L".sh", L".vcxproj", L".filters", L".props", L".csproj", L".sln", L".gitignore"
    };

    size_t dot = path.find_last_of(L'.');
    if (dot == std::wstring::npos)
    {
        return false;
    }

    std::wstring extension = path.substr(dot);
    for (wchar_t& c : extension)
    {
        c = static_cast<wchar_t>(towlower(c));
    }
    return extensions.count(extension) > 0;
}

static bool GetWriteTime(const std::wstring& path, FILETIME& time)
{
    WIN32_FILE_ATTRIBUTE_DATA data = {};

    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data))
    {
        return false;
    }

    time = data.ftLastWriteTime;
    return true;
}

bool CTextFile::Load(const std::wstring& path)
{
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
    {
        m_error = L"파일을 열 수 없습니다.\n" + path;
        return false;
    }

    // 다른 파일을 새로 열면 이전에 강제로 정한 인코딩을 잊는다
    if (path != m_path)
    {
        m_forced = false;
    }

    LARGE_INTEGER size = {};
    GetFileSizeEx(file, &size);
    if (size.QuadPart > MAX_FILE_BYTES)
    {
        CloseHandle(file);
        m_error = L"512MB가 넘는 파일은 열 수 없습니다.\n" + path;
        return false;
    }

    std::string bytes(static_cast<size_t>(size.QuadPart), '\0');
    size_t done = 0;

    while (done < bytes.size())
    {
        DWORD read = 0;
        size_t remain = bytes.size() - done;
        DWORD want = 16 * 1024 * 1024;

        if (remain < want)
        {
            want = static_cast<DWORD>(remain);
        }
        if (!ReadFile(file, &bytes[done], want, &read, nullptr))
        {
            CloseHandle(file);
            m_error = L"파일을 읽는 중 오류가 났습니다.\n" + path;
            return false;
        }
        if (read == 0)
        {
            // 읽는 도중 다른 프로그램이 파일을 줄인 경우. 읽은 만큼만 쓴다.
            bytes.resize(done);
            break;
        }
        done += read;
    }
    CloseHandle(file);

    m_path = path;
    m_isMemory = false;
    m_error.clear();
    Parse(bytes);
    RememberDiskTime();
    return true;
}

void CTextFile::Parse(const std::string& bytes)
{
    std::wstring text;

    m_escapes = 0;
    m_empty = bytes.empty();
    m_plain = false;
    m_tail.clear();
    if (bytes.size() >= 3 && bytes.compare(0, 3, "\xEF\xBB\xBF") == 0)
    {
        m_encoding = ENCODING_UTF8_BOM;
        text = Decode(bytes.data() + 3, bytes.size() - 3, CP_UTF8, m_escapes);
    }
    else if (bytes.size() >= 2 && bytes.compare(0, 2, "\xFF\xFE") == 0)
    {
        m_encoding = ENCODING_UTF16_LE;
        for (size_t i = 2; i + 1 < bytes.size(); i += 2)
        {
            unsigned char low = static_cast<unsigned char>(bytes[i]);
            unsigned char high = static_cast<unsigned char>(bytes[i + 1]);
            text.push_back(static_cast<wchar_t>(low | (high << 8)));
        }
    }
    else if (bytes.size() >= 2 && bytes.compare(0, 2, "\xFE\xFF") == 0)
    {
        m_encoding = ENCODING_UTF16_BE;
        for (size_t i = 2; i + 1 < bytes.size(); i += 2)
        {
            unsigned char high = static_cast<unsigned char>(bytes[i]);
            unsigned char low = static_cast<unsigned char>(bytes[i + 1]);
            text.push_back(static_cast<wchar_t>(low | (high << 8)));
        }
    }
    else if ((m_forced && m_forcedEncoding == ENCODING_CP949) || (!m_forced && !IsMostlyUtf8(bytes)))
    {
        m_encoding = ENCODING_CP949;
        text = Decode(bytes.data(), bytes.size(), CODE_PAGE_KOREAN, m_escapes);
    }
    else
    {
        // 영문만 있는 파일도 여기로 온다. 아직 인코딩을 알 수 없으므로 표시해 두고, 한글이 들어오면 저장할 때 정한다.
        m_encoding = ENCODING_UTF8;
        text = Decode(bytes.data(), bytes.size(), CP_UTF8, m_escapes);
        m_plain = !m_forced;
        for (char c : bytes)
        {
            if (static_cast<unsigned char>(c) >= 0x80)
            {
                m_plain = false;
                break;
            }
        }
    }
    if ((m_encoding == ENCODING_UTF16_LE || m_encoding == ENCODING_UTF16_BE) && bytes.size() % 2 != 0)
    {
        m_tail = bytes.substr(bytes.size() - 1);
    }

    SplitLines(text);
}

void CTextFile::SplitLines(const std::wstring& text)
{
    size_t begin = 0;
    size_t i = 0;

    lines.clear();

    while (i < text.size())
    {
        wchar_t c = text[i];
        if (c != L'\r' && c != L'\n')
        {
            ++i;
            continue;
        }

        TextLine line;
        line.text.assign(text, begin, i - begin);
        line.ending = LINE_END_LF;
        if (c == L'\r')
        {
            line.ending = LINE_END_CR;
            if (i + 1 < text.size() && text[i + 1] == L'\n')
            {
                line.ending = LINE_END_CRLF;
                ++i;
            }
        }

        lines.push_back(line);
        ++i;
        begin = i;
    }

    // 줄바꿈 없이 끝난 마지막 조각
    if (begin < text.size())
    {
        TextLine line;
        line.text.assign(text, begin, text.size() - begin);
        line.ending = GetMainEnding();
        line.hasEnding = false;
        lines.push_back(line);
    }
}

bool CTextFile::Encode(std::string& bytes, int& badLine) const
{
    UINT codePage = CP_UTF8;
    std::wstring whole;

    bytes.clear();
    badLine = -1;

    if (m_encoding == ENCODING_UTF8_BOM)
    {
        bytes = "\xEF\xBB\xBF";
    }
    if (m_encoding == ENCODING_UTF16_LE)
    {
        bytes = "\xFF\xFE";
    }
    if (m_encoding == ENCODING_UTF16_BE)
    {
        bytes = "\xFE\xFF";
    }
    if (m_encoding == ENCODING_CP949)
    {
        codePage = CODE_PAGE_KOREAN;
    }

    for (size_t i = 0; i < lines.size(); ++i)
    {
        std::wstring text = lines[i].text;

        if (lines[i].hasEnding)
        {
            if (lines[i].ending == LINE_END_CRLF)
            {
                text += L"\r\n";
            }
            else if (lines[i].ending == LINE_END_LF)
            {
                text += L"\n";
            }
            else
            {
                text += L"\r";
            }
        }
        if (text.empty())
        {
            continue;
        }

        if (m_encoding == ENCODING_UTF16_LE || m_encoding == ENCODING_UTF16_BE)
        {
            for (wchar_t c : text)
            {
                char low = static_cast<char>(c & 0xFF);
                char high = static_cast<char>((c >> 8) & 0xFF);

                if (m_encoding == ENCODING_UTF16_LE)
                {
                    bytes.push_back(low);
                    bytes.push_back(high);
                }
                else
                {
                    bytes.push_back(high);
                    bytes.push_back(low);
                }
            }
            continue;
        }

        if (!EncodeLine(text, codePage, bytes))
        {
            badLine = static_cast<int>(i);
            return false;
        }
        whole += text;
    }
    bytes += m_tail;

    // 다 만든 것을 처음부터 다시 읽어 본다. 줄마다 확인했어도 이어 붙인 자리에서 달라질 수 있다.
    if (m_encoding != ENCODING_UTF16_LE && m_encoding != ENCODING_UTF16_BE)
    {
        size_t skip = 0;
        int escapes = 0;
        if (m_encoding == ENCODING_UTF8_BOM)
        {
            skip = 3;
        }
        if (Decode(bytes.data() + skip, bytes.size() - skip, codePage, escapes) != whole)
        {
            badLine = 0;
            return false;
        }
    }
    return true;
}

// 한 줄을 바이트로 바꾼다. 하나라도 다른 글자로 바뀌게 되면 false
bool CTextFile::EncodeLine(const std::wstring& text, UINT codePage, std::string& bytes) const
{
    size_t begin = 0;

    for (size_t i = 0; i <= text.size(); ++i)
    {
        bool lone = false;
        if (i < text.size() && IsHighSurrogate(text[i]) && i + 1 < text.size() && IsLowSurrogate(text[i + 1]))
        {
            // 이모지처럼 두 칸을 쓰는 글자
            ++i;
            continue;
        }
        if (i < text.size())
        {
            lone = IsHighSurrogate(text[i]) || IsLowSurrogate(text[i]);
        }
        if (i < text.size() && !lone)
        {
            continue;
        }

        if (i > begin)
        {
            std::string part = FromWide(text.data() + begin, i - begin, codePage);
            if (ToWide(part.data(), part.size(), codePage).compare(0, std::wstring::npos, text, begin, i - begin) != 0)
            {
                return false;
            }
            bytes += part;
        }
        begin = i + 1;
        if (lone)
        {
            // 이 파일에서 읽을 때 남겨 둔 바이트만 되돌린다. 다른 파일에서 복사해 온 것은 뜻을 알 수 없어 쓰지 않는다.
            if (m_escapes == 0 || text[i] < ESCAPE_BASE + 0x80 || text[i] > ESCAPE_BASE + 0xFF)
            {
                return false;
            }
            bytes.push_back(static_cast<char>(text[i] - ESCAPE_BASE));
        }
    }
    return true;
}

bool CTextFile::IsPlainText() const
{
    for (const TextLine& line : lines)
    {
        for (wchar_t c : line.text)
        {
            if (c >= 0x80)
            {
                return false;
            }
        }
    }
    return true;
}

void CTextFile::ResolveEncoding(const CTextFile& other)
{
    std::string bytes;
    int badLine = 0;

    // 새로 만든 빈 파일은 반대쪽 형식을 통째로 따른다
    if (m_plain && m_empty && !other.m_empty)
    {
        m_encoding = other.m_encoding;
        m_plain = other.m_plain;
    }
    if (!m_plain || IsPlainText())
    {
        return;
    }

    // 영문만 있던 파일을 BOM 없는 UTF-8 로 저장하면 한국어 Windows 의 Visual Studio 가 CP949 로 읽어 주석이 깨진다
    m_plain = false;
    m_encoding = ENCODING_CP949;
    if (IsUtf8Kind(m_path))
    {
        m_encoding = ENCODING_UTF8;
    }
    if (!other.m_plain)
    {
        m_encoding = other.m_encoding;
    }
    if (m_encoding == ENCODING_UTF16_LE || m_encoding == ENCODING_UTF16_BE)
    {
        m_encoding = ENCODING_UTF8_BOM;
    }

    // CP949 에 없는 글자가 있으면 어디서나 바르게 읽히는 BOM 있는 UTF-8 로 한다
    if (!Encode(bytes, badLine))
    {
        m_encoding = ENCODING_UTF8_BOM;
    }
}

TextEncoding CTextFile::GetEncoding() const
{
    return m_encoding;
}

int CTextFile::GetEscapeCount() const
{
    return m_escapes;
}

void CTextFile::SetMemory(const std::wstring& name, const std::string& bytes)
{
    m_path = name;
    m_isMemory = true;
    m_forced = false;
    Parse(bytes);
}

bool CTextFile::IsMemory() const
{
    return m_isMemory;
}

void CTextFile::SetPath(const std::wstring& path)
{
    m_path = path;
    m_isMemory = false;
}

bool CTextFile::LoadAs(TextEncoding encoding)
{
    std::wstring path = m_path;

    m_forced = true;
    m_forcedEncoding = encoding;
    return Load(path);
}

void CTextFile::SetEncoding(TextEncoding encoding)
{
    m_encoding = encoding;
    m_plain = false;
}

SaveResult CTextFile::Save(int& badLine)
{
    std::string bytes;
    if (!Encode(bytes, badLine))
    {
        return SAVE_CANNOT_ENCODE;
    }

    std::wstring temp = m_path + L".amtmp";
    HANDLE file = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
    {
        return SAVE_WRITE_FAILED;
    }

    size_t done = 0;
    bool ok = true;

    while (ok && done < bytes.size())
    {
        DWORD written = 0;
        size_t remain = bytes.size() - done;
        DWORD want = 16 * 1024 * 1024;

        if (remain < want)
        {
            want = static_cast<DWORD>(remain);
        }
        if (!WriteFile(file, bytes.data() + done, want, &written, nullptr) || written == 0)
        {
            ok = false;
        }
        done += written;
    }
    if (!FlushFileBuffers(file))
    {
        ok = false;
    }
    CloseHandle(file);

    // ReplaceFile 은 원본의 권한과 속성을 물려준다. 공유폴더처럼 지원하지 않는 곳에서는 이동으로 대신한다.
    if (ok && !ReplaceFileW(m_path.c_str(), temp.c_str(), nullptr, REPLACEFILE_IGNORE_MERGE_ERRORS, nullptr, nullptr))
    {
        if (!MoveFileExW(temp.c_str(), m_path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        {
            ok = false;
        }
    }
    if (!ok)
    {
        DeleteFileW(temp.c_str());
        return SAVE_WRITE_FAILED;
    }

    RememberDiskTime();
    return SAVE_OK;
}

bool CTextFile::IsChangedOnDisk() const
{
    if (m_isMemory)
    {
        return false;
    }

    FILETIME now = {};

    if (m_path.empty() || !GetWriteTime(m_path, now))
    {
        return false;
    }
    return CompareFileTime(&now, &m_diskTime) != 0;
}

void CTextFile::RememberDiskTime()
{
    GetWriteTime(m_path, m_diskTime);
}

const std::wstring& CTextFile::GetPath() const
{
    return m_path;
}

const std::wstring& CTextFile::GetError() const
{
    return m_error;
}

std::wstring CTextFile::GetEncodingName() const
{
    if (m_plain)
    {
        return L"ASCII";
    }
    switch (m_encoding)
    {
    case ENCODING_UTF8_BOM:
        return L"UTF-8 BOM";
    case ENCODING_UTF16_LE:
        return L"UTF-16 LE";
    case ENCODING_UTF16_BE:
        return L"UTF-16 BE";
    case ENCODING_CP949:
        return L"CP949";
    default:
        return L"UTF-8";
    }
}

LineEnding CTextFile::GetMainEnding() const
{
    if (lines.empty())
    {
        return LINE_END_CRLF;
    }
    return lines[0].ending;
}

std::wstring CTextFile::GetEndingName() const
{
    LineEnding first = GetMainEnding();

    for (const TextLine& line : lines)
    {
        if (line.hasEnding && line.ending != first)
        {
            return L"줄바꿈 섞임";
        }
    }

    if (first == LINE_END_CRLF)
    {
        return L"CRLF";
    }
    if (first == LINE_END_LF)
    {
        return L"LF";
    }
    return L"CR";
}

// 이 자리에서 시작하는 UTF-8 글자의 바이트 수. 규칙에 어긋나면 0
static size_t GetUtf8Length(const char* data, size_t size)
{
    unsigned char first = static_cast<unsigned char>(data[0]);
    unsigned char low = 0x80;
    unsigned char high = 0xBF;
    size_t length = 0;

    if (first < 0x80)
    {
        return 1;
    }
    if (first >= 0xC2 && first <= 0xDF)
    {
        length = 2;
    }
    if (first >= 0xE0 && first <= 0xEF)
    {
        length = 3;
    }
    if (first >= 0xF0 && first <= 0xF4)
    {
        length = 4;
    }
    if (length == 0 || length > size)
    {
        return 0;
    }

    // 같은 글자를 더 길게 적은 것과, 글자가 없는 번호는 둘째 바이트에서 걸러진다
    if (first == 0xE0)
    {
        low = 0xA0;
    }
    if (first == 0xED)
    {
        high = 0x9F;
    }
    if (first == 0xF0)
    {
        low = 0x90;
    }
    if (first == 0xF4)
    {
        high = 0x8F;
    }
    for (size_t i = 1; i < length; ++i)
    {
        unsigned char next = static_cast<unsigned char>(data[i]);
        if (next < low || next > high)
        {
            return 0;
        }
        low = 0x80;
        high = 0xBF;
    }
    return length;
}

// UTF-8 로 볼지 CP949 로 볼지 정한다. 잘못된 바이트가 몇 개 섞였다고 파일 전체를 CP949 로 읽으면 한글이 모두 깨져 보인다.
bool CTextFile::IsMostlyUtf8(const std::string& bytes)
{
    size_t good = 0;
    size_t bad = 0;

    for (size_t i = 0; i < bytes.size(); )
    {
        size_t length = GetUtf8Length(bytes.data() + i, bytes.size() - i);
        if (length == 0)
        {
            ++bad;
            ++i;
            continue;
        }
        if (length > 1)
        {
            ++good;
        }
        i += length;
    }
    return bad == 0 || (good >= 3 && good > bad * 2);
}

std::wstring CTextFile::ToWide(const char* data, size_t size, UINT codePage)
{
    if (size == 0)
    {
        return std::wstring();
    }

    int length = static_cast<int>(size);
    int need = MultiByteToWideChar(codePage, 0, data, length, nullptr, 0);
    std::wstring result(need, L'\0');
    MultiByteToWideChar(codePage, 0, data, length, &result[0], need);
    return result;
}

std::string CTextFile::FromWide(const wchar_t* data, size_t size, UINT codePage)
{
    if (size == 0)
    {
        return std::string();
    }

    int length = static_cast<int>(size);
    int need = WideCharToMultiByte(codePage, 0, data, length, nullptr, 0, nullptr, nullptr);
    std::string result(need, '\0');
    WideCharToMultiByte(codePage, 0, data, length, &result[0], need, nullptr, nullptr);
    return result;
}

std::wstring CTextFile::Decode(const char* data, size_t size, UINT codePage, int& escapes)
{
    std::wstring text = ToWide(data, size, codePage);

    // 거의 모든 파일은 되돌렸을 때 바이트가 똑같다. 다를 때만 한 글자씩 따진다.
    if (FromWide(text.data(), text.size(), codePage).compare(0, std::string::npos, data, size) == 0)
    {
        return text;
    }

    text.clear();
    for (size_t i = 0; i < size; )
    {
        unsigned char c = static_cast<unsigned char>(data[i]);
        size_t length = 0;
        std::wstring letter;

        if (c < 0x80)
        {
            text.push_back(static_cast<wchar_t>(c));
            ++i;
            continue;
        }
        if (codePage == CP_UTF8)
        {
            length = GetUtf8Length(data + i, size - i);
        }
        else if (i + 1 < size && static_cast<unsigned char>(data[i + 1]) >= 0x41)
        {
            length = 2;
        }

        // 되돌려서 같은 바이트가 나오는 것만 글자로 인정한다
        if (length > 0)
        {
            letter = ToWide(data + i, length, codePage);
            if (FromWide(letter.data(), letter.size(), codePage).compare(0, std::string::npos, data + i, length) != 0)
            {
                length = 0;
            }
        }
        if (length == 0)
        {
            text.push_back(static_cast<wchar_t>(ESCAPE_BASE + c));
            ++escapes;
            ++i;
            continue;
        }
        text += letter;
        i += length;
    }
    return text;
}
