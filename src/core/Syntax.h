// C/C++ 계열 코드의 글자를 종류별로 나눈다.
// 화면의 문법 색과, 주석 차이를 무시하는 비교 규칙에서 함께 쓴다.

#pragma once

#include <string>
#include <vector>

enum SyntaxKind
{
    SYNTAX_TEXT,
    SYNTAX_KEYWORD,

    // if, for, return 처럼 흐름을 바꾸는 예약어
    SYNTAX_CONTROL,
    SYNTAX_TYPE,
    SYNTAX_FUNCTION,

    // #include, #define 같은 전처리문
    SYNTAX_PREPROCESSOR,
    SYNTAX_MACRO,
    SYNTAX_STRING,
    SYNTAX_COMMENT,
    SYNTAX_NUMBER
};

struct SyntaxSpan
{
    int begin = 0;
    int length = 0;
    SyntaxKind kind = SYNTAX_TEXT;
};

// 한 줄을 나눈다. inComment 는 이전 줄에서 시작된 여러 줄 주석 안인지를 뜻하고,
// 함수가 끝나면 다음 줄에 넘길 값으로 바뀐다. 일반 글자는 결과에 넣지 않는다.
std::vector<SyntaxSpan> ParseSyntax(const std::wstring& text, bool& inComment);

// 확장자를 보고 C 계열로 취급할지 정한다. 모르는 확장자는 색을 입히지 않는다.
bool IsCodeFile(const std::wstring& path);
