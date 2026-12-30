// CTextFile 의 구현. 인코딩 판별 순서는 BOM, UTF-8 검사, 나머지는 CP949 이다.

#include "TextFile.h"

// 이보다 큰 파일은 줄 목록으로 만들 때 메모리를 너무 많이 쓰므로 열지 않는다
static const LONGLONG MAX_FILE_BYTES = 512LL * 1024 * 1024;

static const UINT CODE_PAGE_KOREAN = 949;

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

    if (bytes.size() >= 3 && bytes.compare(0, 3, "\xEF\xBB\xBF") == 0)
    {
        m_encoding = ENCODING_UTF8_BOM;
        text = ToWide(bytes.data() + 3, bytes.size() - 3, CP_UTF8);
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
    else if (m_forced && m_forcedEncoding == ENCODING_CP949)
    {
        m_encoding = ENCODING_CP949;
        text = ToWide(bytes.data(), bytes.size(), CODE_PAGE_KOREAN);
    }
    else if (IsValidUtf8(bytes, 0) || m_forced)
    {
        // 영문만 있는 파일도 여기로 온다. CP949 와 바이트가 같으므로 문제가 없다.
        m_encoding = ENCODING_UTF8;
        text = ToWide(bytes.data(), bytes.size(), CP_UTF8);
    }
    else
    {
        m_encoding = ENCODING_CP949;
        text = ToWide(bytes.data(), bytes.size(), CODE_PAGE_KOREAN);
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

        int length = static_cast<int>(text.size());
        int need = WideCharToMultiByte(codePage, 0, text.data(), length, nullptr, 0, nullptr, nullptr);
        std::string part(need, '\0');
        WideCharToMultiByte(codePage, 0, text.data(), length, &part[0], need, nullptr, nullptr);

        // 되돌려 본 글자가 다르면 물음표 같은 대체 글자로 바뀐 것이다. 조용히 망가뜨리지 않고 멈춘다.
        if (codePage == CODE_PAGE_KOREAN && ToWide(part.data(), part.size(), codePage) != text)
        {
            badLine = static_cast<int>(i);
            return false;
        }
        bytes += part;
    }

    return true;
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

// UTF-8 규칙에 맞는 바이트열인지 확인한다. 하나라도 어긋나면 한국어 Windows 의 CP949 로 본다.
bool CTextFile::IsValidUtf8(const std::string& bytes, size_t begin)
{
    size_t i = begin;

    while (i < bytes.size())
    {
        unsigned char c = static_cast<unsigned char>(bytes[i]);
        size_t follow = 0;

        if (c < 0x80)
        {
            ++i;
            continue;
        }
        if (c >= 0xC2 && c <= 0xDF)
        {
            follow = 1;
        }
        else if (c >= 0xE0 && c <= 0xEF)
        {
            follow = 2;
        }
        else if (c >= 0xF0 && c <= 0xF4)
        {
            follow = 3;
        }
        else
        {
            return false;
        }

        if (i + follow >= bytes.size())
        {
            return false;
        }
        for (size_t k = 1; k <= follow; ++k)
        {
            unsigned char next = static_cast<unsigned char>(bytes[i + k]);
            if (next < 0x80 || next > 0xBF)
            {
                return false;
            }
        }
        i += follow + 1;
    }

    return true;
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
