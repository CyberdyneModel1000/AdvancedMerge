// 파일 하나를 읽고 저장하는 클래스.
// 화면이나 비교 엔진은 인코딩과 줄바꿈을 신경 쓰지 않고 줄 목록만 다룬다.
// 원래 형식(인코딩, BOM, 줄바꿈, 마지막 빈 줄)은 여기서 기억했다가 저장할 때 그대로 돌려놓는다.

#pragma once

#include <windows.h>

#include <string>
#include <vector>

enum TextEncoding
{
    ENCODING_UTF8,
    ENCODING_UTF8_BOM,
    ENCODING_UTF16_LE,
    ENCODING_UTF16_BE,
    ENCODING_CP949
};

enum LineEnding
{
    LINE_END_CRLF,
    LINE_END_LF,
    LINE_END_CR
};

struct TextLine
{
    std::wstring text;
    LineEnding ending = LINE_END_CRLF;

    // 파일의 마지막 줄이 줄바꿈 없이 끝나면 false 가 된다
    bool hasEnding = true;
};

enum SaveResult
{
    SAVE_OK,
    SAVE_WRITE_FAILED,

    // 현재 인코딩으로 표현할 수 없는 글자가 있어 저장을 멈춘 경우
    SAVE_CANNOT_ENCODE
};

class CTextFile
{
public:
    // 읽지 못하면 false 를 돌려주고 GetError 로 이유를 알 수 있다. 이때 기존 내용은 유지된다.
    bool Load(const std::wstring& path);

    // 글자가 깨져 보일 때 인코딩을 직접 정해 다시 읽는다
    bool LoadAs(TextEncoding encoding);

    // 저장할 때 쓸 인코딩을 바꾼다
    void SetEncoding(TextEncoding encoding);

    // 파일이 아닌 내용(클립보드, Git 의 이전 판)을 넣는다. 이름은 화면 표시와 문법 판단에만 쓴다.
    void SetMemory(const std::wstring& name, const std::string& bytes);
    bool IsMemory() const;

    // 다른 이름으로 저장할 때 새 위치를 정한다. 실제로 쓰는 것은 Save 이다.
    void SetPath(const std::wstring& path);

    // 임시 파일에 다 쓴 뒤 바꿔치기한다. 도중에 실패해도 원본은 남는다.
    // SAVE_CANNOT_ENCODE 이면 badLine 에 문제가 된 줄 번호(0부터)를 넣는다.
    SaveResult Save(int& badLine);

    // 우리가 읽은 뒤에 다른 프로그램이 파일을 바꿨는지 확인한다
    bool IsChangedOnDisk() const;

    // 외부 변경을 무시하기로 했을 때 같은 질문을 반복하지 않도록 현재 시각을 다시 기억한다
    void RememberDiskTime();

    const std::wstring& GetPath() const;
    const std::wstring& GetError() const;
    std::wstring GetEncodingName() const;
    std::wstring GetEndingName() const;
    LineEnding GetMainEnding() const;

    // 바이트 배열을 줄 목록으로 바꾼다. 파일 없이 시험할 수 있도록 공개해 둔다.
    void Parse(const std::string& bytes);

    // 줄 목록을 원래 인코딩의 바이트로 되돌린다
    bool Encode(std::string& bytes, int& badLine) const;

    std::vector<TextLine> lines;

private:
    static bool IsValidUtf8(const std::string& bytes, size_t begin);
    static std::wstring ToWide(const char* data, size_t size, UINT codePage);

    void SplitLines(const std::wstring& text);

    std::wstring m_path;
    std::wstring m_error;
    TextEncoding m_encoding = ENCODING_UTF8;
    FILETIME m_diskTime = {};
    bool m_isMemory = false;
    bool m_forced = false;
    TextEncoding m_forcedEncoding = ENCODING_UTF8;
};
