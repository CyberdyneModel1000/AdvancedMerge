// 다른 프로그램을 창 없이 실행하고 출력을 받아 온다. Git 화면에서 쓴다.

#pragma once

#include <string>
#include <vector>

struct ProcessResult
{
    // 실행조차 하지 못했으면 -1
    int exitCode = -1;

    // 표준 출력과 오류 출력. Git 은 UTF-8 로 내보낸다.
    std::string output;
    std::string error;
};

// input 이 비어 있지 않으면 표준 입력으로 넣어 준다
ProcessResult RunProcess(const std::wstring& program, const std::vector<std::wstring>& arguments, const std::wstring& folder, const std::string& input = std::string());

std::wstring Utf8ToWide(const std::string& text);
std::string WideToUtf8(const std::wstring& text);
