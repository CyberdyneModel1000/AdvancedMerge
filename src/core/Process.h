// 다른 프로그램을 창 없이 실행하고 출력을 받아 온다. Git 화면에서 쓴다.

#pragma once

#include <windows.h>

#include <mutex>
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

// 실행 중인 프로그램을 다른 스레드에서 멈추거나, 지금 무엇을 하는지 들여다볼 때 쓴다
class CProcessControl
{
public:
    CProcessControl();
    ~CProcessControl();

    // 실행 중이면 그 프로그램이 띄운 것까지 모두 끝낸다. 아직 시작하지 않았으면 시작하지 못하게 한다.
    void Cancel();
    bool IsCanceled() const;

    // 오류 출력의 마지막 줄. Git 은 진행 상황을 여기에 적는다.
    std::string GetStatus() const;

private:
    friend ProcessResult RunProcess(const std::wstring& program, const std::vector<std::wstring>& arguments, const std::wstring& folder, const std::string& input, CProcessControl* control);
    friend void ReadAll(HANDLE pipe, std::string* text, CProcessControl* control);

    CProcessControl(const CProcessControl&) = delete;
    CProcessControl& operator=(const CProcessControl&) = delete;

    mutable std::mutex m_lock;
    HANDLE m_job = nullptr;
    bool m_canceled = false;
    std::string m_status;
};

// input 이 비어 있지 않으면 표준 입력으로 넣어 준다
ProcessResult RunProcess(const std::wstring& program, const std::vector<std::wstring>& arguments, const std::wstring& folder, const std::string& input = std::string(), CProcessControl* control = nullptr);

std::wstring Utf8ToWide(const std::string& text);
std::string WideToUtf8(const std::wstring& text);
