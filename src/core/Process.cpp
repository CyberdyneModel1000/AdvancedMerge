// RunProcess 의 구현

#include "Process.h"

#include <windows.h>

#include <mutex>
#include <thread>

std::wstring Utf8ToWide(const std::string& text)
{
    int length = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    std::wstring wide(length, L'\0');

    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), &wide[0], length);
    return wide;
}

std::string WideToUtf8(const std::wstring& text)
{
    int length = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
    std::string bytes(length, '\0');

    WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), &bytes[0], length, nullptr, nullptr);
    return bytes;
}

// Windows 의 명령줄 규칙에 맞게 따옴표를 붙인다. 따옴표 앞의 역슬래시는 두 배로 적어야 한다.
static std::wstring Quote(const std::wstring& text)
{
    std::wstring quoted = L"\"";
    size_t slashes = 0;

    if (!text.empty() && text.find_first_of(L" \t\"") == std::wstring::npos)
    {
        return text;
    }
    for (wchar_t c : text)
    {
        if (c == L'\\')
        {
            ++slashes;
        }
        else
        {
            if (c == L'"')
            {
                quoted.append(slashes + 1, L'\\');
            }
            slashes = 0;
        }
        quoted.push_back(c);
    }
    quoted.append(slashes, L'\\');
    quoted.push_back(L'"');
    return quoted;
}

static void ReadAll(HANDLE pipe, std::string* text)
{
    char buffer[16384];
    DWORD read = 0;

    while (ReadFile(pipe, buffer, sizeof(buffer), &read, nullptr) && read > 0)
    {
        text->append(buffer, read);
    }
    CloseHandle(pipe);
}

ProcessResult RunProcess(const std::wstring& program, const std::vector<std::wstring>& arguments, const std::wstring& folder, const std::string& input)
{
    ProcessResult result;
    SECURITY_ATTRIBUTES security = { sizeof(security), nullptr, TRUE };
    HANDLE inRead = nullptr;
    HANDLE inWrite = nullptr;
    HANDLE outRead = nullptr;
    HANDLE outWrite = nullptr;
    HANDLE errorRead = nullptr;
    HANDLE errorWrite = nullptr;

    // 두 스레드가 동시에 실행하면 자식이 남의 파이프까지 물려받아 상대가 끝날 때까지 닫히지 않는다.
    // 파이프를 만들고 자식을 띄울 때까지는 한 번에 하나씩만 한다.
    static std::mutex lock;
    std::unique_lock<std::mutex> guard(lock);

    CreatePipe(&inRead, &inWrite, &security, 0);
    CreatePipe(&outRead, &outWrite, &security, 0);
    CreatePipe(&errorRead, &errorWrite, &security, 0);

    // 우리가 쓰는 쪽 끝을 자식이 물려받으면 자식이 끝나도 파이프가 닫히지 않는다
    SetHandleInformation(inWrite, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(outRead, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(errorRead, HANDLE_FLAG_INHERIT, 0);

    std::wstring command = Quote(program);
    for (const std::wstring& argument : arguments)
    {
        command += L" " + Quote(argument);
    }

    STARTUPINFOW startup = {};
    PROCESS_INFORMATION process = {};
    const wchar_t* directory = nullptr;
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdInput = inRead;
    startup.hStdOutput = outWrite;
    startup.hStdError = errorWrite;
    if (!folder.empty())
    {
        directory = folder.c_str();
    }

    BOOL started = CreateProcessW(nullptr, &command[0], nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, directory, &startup, &process);
    CloseHandle(inRead);
    CloseHandle(outWrite);
    CloseHandle(errorWrite);
    guard.unlock();
    if (!started)
    {
        CloseHandle(inWrite);
        CloseHandle(outRead);
        CloseHandle(errorRead);
        return result;
    }

    // 두 출력을 한 스레드에서 차례로 읽으면 다른 쪽이 가득 찼을 때 서로 기다리며 멈춘다
    std::thread reader(ReadAll, errorRead, &result.error);
    DWORD written = 0;
    if (!input.empty())
    {
        WriteFile(inWrite, input.data(), static_cast<DWORD>(input.size()), &written, nullptr);
    }
    CloseHandle(inWrite);
    ReadAll(outRead, &result.output);
    reader.join();

    DWORD code = 0;
    WaitForSingleObject(process.hProcess, INFINITE);
    GetExitCodeProcess(process.hProcess, &code);
    CloseHandle(process.hProcess);
    CloseHandle(process.hThread);
    result.exitCode = static_cast<int>(code);
    return result;
}
