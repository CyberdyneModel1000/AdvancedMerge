// 문법 나누기의 구현. 정밀한 구문 분석기가 아니라 한 글자씩 읽어 나가는 단순한 방식이다.

#include "Syntax.h"

#include <cwctype>
#include <unordered_set>

static const std::unordered_set<std::wstring>& GetKeywords()
{
    static const std::unordered_set<std::wstring> words =
    {
        L"alignas", L"alignof", L"auto", L"bool", L"char", L"class", L"const", L"constexpr", L"const_cast", L"decltype",
        L"delete", L"double", L"dynamic_cast", L"enum", L"explicit", L"extern", L"false", L"float", L"friend", L"inline",
        L"int", L"long", L"mutable", L"namespace", L"new", L"noexcept", L"nullptr", L"operator", L"override", L"private",
        L"protected", L"public", L"reinterpret_cast", L"short", L"signed", L"sizeof", L"static", L"static_cast", L"struct",
        L"template", L"this", L"true", L"typedef", L"typename", L"union", L"unsigned", L"using", L"virtual", L"void",
        L"volatile", L"wchar_t", L"final", L"string", L"var", L"null", L"internal"
    };
    return words;
}

static const std::unordered_set<std::wstring>& GetControlWords()
{
    static const std::unordered_set<std::wstring> words =
    {
        L"if", L"else", L"for", L"while", L"do", L"switch", L"case", L"default", L"break", L"continue", L"return", L"goto",
        L"try", L"catch", L"throw", L"foreach", L"in"
    };
    return words;
}

// 이름만 보고는 알 수 없는 자료형. Windows 자료형은 전부 대문자라 매크로와 헷갈리므로 따로 적어 둔다.
static const std::unordered_set<std::wstring>& GetTypeWords()
{
    static const std::unordered_set<std::wstring> words =
    {
        L"BOOL", L"BYTE", L"WORD", L"DWORD", L"INT", L"UINT", L"LONG", L"ULONG", L"LONGLONG", L"ULONGLONG", L"FLOAT",
        L"DOUBLE", L"CHAR", L"WCHAR", L"TCHAR", L"HANDLE", L"HWND", L"HDC", L"HINSTANCE", L"HRESULT", L"LRESULT", L"WPARAM",
        L"LPARAM", L"LPVOID", L"LPCTSTR", L"LPTSTR", L"LPCSTR", L"LPCWSTR", L"COLORREF", L"POINT", L"RECT", L"SIZE", L"MSG",
        L"INT32", L"UINT32", L"INT64", L"UINT64", L"UINT_PTR", L"INT_PTR", L"DWORD_PTR", L"SOCKET", L"HMODULE", L"HBITMAP",
        L"size_t", L"int8_t", L"int16_t", L"int32_t", L"int64_t", L"uint8_t", L"uint16_t", L"uint32_t", L"uint64_t",
        L"vector", L"wstring", L"map", L"set", L"unordered_map", L"unordered_set", L"pair", L"unique_ptr", L"shared_ptr",
        L"thread", L"mutex", L"atomic", L"function", L"array", L"list", L"deque", L"queue"
    };
    return words;
}

static bool IsWordChar(wchar_t c)
{
    return c == L'_' || iswalnum(c) != 0;
}

static void AddSpan(std::vector<SyntaxSpan>& spans, size_t begin, size_t end, SyntaxKind kind)
{
    SyntaxSpan span;

    span.begin = static_cast<int>(begin);
    span.length = static_cast<int>(end - begin);
    span.kind = kind;
    spans.push_back(span);
}

// 대문자와 숫자, 밑줄로만 된 이름인지. 매크로나 상수로 본다.
static bool IsUpperName(const std::wstring& word)
{
    int upper = 0;

    for (wchar_t c : word)
    {
        if (iswlower(c))
        {
            return false;
        }
        if (iswupper(c))
        {
            ++upper;
        }
    }

    // 한 글자짜리 T 같은 이름은 템플릿 인자일 때가 많아 빼되, 자주 쓰는 _T 는 매크로로 본다
    return upper >= 2 || word == L"_T";
}

// CString, IMotor 처럼 C 나 I 뒤에 대문자와 소문자가 이어지는 이름은 클래스 이름으로 본다
static bool IsClassName(const std::wstring& word)
{
    return word.size() >= 3 && (word[0] == L'C' || word[0] == L'I') && iswupper(word[1]) && iswlower(word[2]);
}

// 이름의 종류를 정한다. 컴파일러처럼 정의를 찾아보지는 않으므로 앞뒤 글자와 이름 모양으로 짐작한다.
static SyntaxKind GetWordKind(const std::wstring& text, size_t end, const std::wstring& word, const std::wstring& previous)
{
    if (GetControlWords().count(word) > 0)
    {
        return SYNTAX_CONTROL;
    }
    if (GetKeywords().count(word) > 0)
    {
        return SYNTAX_KEYWORD;
    }
    if (GetTypeWords().count(word) > 0 || previous == L"class" || previous == L"struct" || previous == L"enum")
    {
        return SYNTAX_TYPE;
    }

    size_t next = text.find_first_not_of(L" \t", end);
    wchar_t follow = L'\0';
    if (next != std::wstring::npos)
    {
        follow = text[next];
    }

    if (IsUpperName(word))
    {
        return SYNTAX_MACRO;
    }
    if (IsClassName(word))
    {
        return SYNTAX_TYPE;
    }
    if (follow == L'(')
    {
        return SYNTAX_FUNCTION;
    }
    return SYNTAX_TEXT;
}

std::vector<SyntaxSpan> ParseSyntax(const std::wstring& text, bool& inComment)
{
    std::vector<SyntaxSpan> spans;
    std::wstring previous;
    size_t i = 0;

    while (i < text.size())
    {
        if (inComment)
        {
            size_t end = text.find(L"*/", i);
            if (end == std::wstring::npos)
            {
                AddSpan(spans, i, text.size(), SYNTAX_COMMENT);
                return spans;
            }
            AddSpan(spans, i, end + 2, SYNTAX_COMMENT);
            i = end + 2;
            inComment = false;
            continue;
        }

        wchar_t c = text[i];
        wchar_t next = L'\0';
        if (i + 1 < text.size())
        {
            next = text[i + 1];
        }

        if (c == L'/' && next == L'/')
        {
            AddSpan(spans, i, text.size(), SYNTAX_COMMENT);
            return spans;
        }
        if (c == L'/' && next == L'*')
        {
            size_t end = text.find(L"*/", i + 2);
            if (end == std::wstring::npos)
            {
                AddSpan(spans, i, text.size(), SYNTAX_COMMENT);
                inComment = true;
                return spans;
            }
            AddSpan(spans, i, end + 2, SYNTAX_COMMENT);
            i = end + 2;
            continue;
        }
        if (c == L'"' || c == L'\'')
        {
            size_t end = i + 1;
            while (end < text.size() && text[end] != c)
            {
                // 역슬래시 다음 글자는 따옴표여도 문자열의 끝이 아니다
                if (text[end] == L'\\')
                {
                    ++end;
                }
                ++end;
            }
            ++end;
            if (end > text.size())
            {
                end = text.size();
            }
            AddSpan(spans, i, end, SYNTAX_STRING);
            i = end;
            continue;
        }
        if (c == L'#')
        {
            size_t end = i + 1;
            while (end < text.size() && IsWordChar(text[end]))
            {
                ++end;
            }
            AddSpan(spans, i, end, SYNTAX_PREPROCESSOR);

            // #include <파일> 의 꺾쇠 안은 문자열처럼 칠한다
            size_t open = text.find(L'<', end);
            size_t close = text.find(L'>', end);
            if (text.compare(i, 8, L"#include") == 0 && open != std::wstring::npos && close != std::wstring::npos)
            {
                AddSpan(spans, open, close + 1, SYNTAX_STRING);
                end = close + 1;
            }
            i = end;
            continue;
        }
        if (IsWordChar(c))
        {
            size_t end = i + 1;
            while (end < text.size() && IsWordChar(text[end]))
            {
                ++end;
            }
            if (iswdigit(c))
            {
                AddSpan(spans, i, end, SYNTAX_NUMBER);
            }
            else
            {
                std::wstring word = text.substr(i, end - i);
                SyntaxKind kind = GetWordKind(text, end, word, previous);
                if (kind != SYNTAX_TEXT)
                {
                    AddSpan(spans, i, end, kind);
                }
                previous = word;
            }
            i = end;
            continue;
        }
        ++i;
    }

    return spans;
}

bool IsCodeFile(const std::wstring& path)
{
    static const std::unordered_set<std::wstring> extensions =
    {
        L".c", L".cc", L".cpp", L".cxx", L".h", L".hh", L".hpp", L".hxx", L".inl", L".cs", L".java", L".js", L".ts", L".rc", L".idl"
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
