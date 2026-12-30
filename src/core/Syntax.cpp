// 문법 나누기의 구현. 정밀한 구문 분석기가 아니라 한 글자씩 읽어 나가는 단순한 방식이다.

#include "Syntax.h"

#include <cwctype>
#include <unordered_set>

static const std::unordered_set<std::wstring>& GetKeywords()
{
    static const std::unordered_set<std::wstring> words =
    {
        L"alignas", L"alignof", L"auto", L"bool", L"break", L"case", L"catch", L"char", L"class", L"const", L"constexpr",
        L"const_cast", L"continue", L"decltype", L"default", L"delete", L"do", L"double", L"dynamic_cast", L"else", L"enum",
        L"explicit", L"extern", L"false", L"float", L"for", L"friend", L"goto", L"if", L"inline", L"int", L"long", L"mutable",
        L"namespace", L"new", L"noexcept", L"nullptr", L"operator", L"override", L"private", L"protected", L"public",
        L"reinterpret_cast", L"return", L"short", L"signed", L"sizeof", L"static", L"static_cast", L"struct", L"switch",
        L"template", L"this", L"throw", L"true", L"try", L"typedef", L"typename", L"union", L"unsigned", L"using", L"virtual",
        L"void", L"volatile", L"wchar_t", L"while", L"final", L"string", L"var", L"foreach", L"in", L"null", L"internal",
        L"BOOL", L"BYTE", L"WORD", L"DWORD", L"UINT", L"TRUE", L"FALSE", L"CString", L"size_t"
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

std::vector<SyntaxSpan> ParseSyntax(const std::wstring& text, bool& inComment)
{
    std::vector<SyntaxSpan> spans;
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
            AddSpan(spans, i, end, SYNTAX_KEYWORD);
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
            else if (GetKeywords().count(text.substr(i, end - i)) > 0)
            {
                AddSpan(spans, i, end, SYNTAX_KEYWORD);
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
