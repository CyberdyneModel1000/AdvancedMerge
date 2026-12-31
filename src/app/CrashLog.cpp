// 오류 기록의 구현
//
// 오류가 난 뒤에는 힙이 망가져 있을 수 있다. 그래서 기록에 쓰는 버퍼는 모두 미리 잡아 둔 것만 쓰고,
// 확실히 적을 수 있는 것부터 파일에 내보낸 다음 함수 이름처럼 실패할 수 있는 것을 적는다.

#include "CrashLog.h"

#include "Settings.h"
#include "Version.h"

#include <dbghelp.h>

#include <crtdbg.h>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <vector>

struct Note
{
    CrashNote kind = NOTE_COMMAND;
    int value = 0;
    DWORD time = 0;
};

static const int MAX_NOTES = 40;
static const int MAX_FRAMES = 48;

static Note g_notes[MAX_NOTES];
static int g_noteCount = 0;
static RescueFunction g_rescue = nullptr;
static wchar_t g_folder[MAX_PATH] = {};
static wchar_t g_path[MAX_PATH] = {};
static wchar_t g_wide[2048] = {};
static char g_bytes[8192] = {};
static volatile LONG g_writing = 0;

// 지금 기록하고 있는 스레드
static DWORD g_writer = 0;

// Debug 검사에서 이미 기록했으면 그 뒤에 따라오는 abort 는 다시 기록하지 않는다
static bool g_logged = false;

std::wstring GetCrashFolder()
{
    return GetDataFolder() + L"\\crash";
}

void SetRescue(RescueFunction rescue)
{
    g_rescue = rescue;
}

void AddCrashNote(CrashNote kind, int value)
{
    Note& note = g_notes[g_noteCount % MAX_NOTES];

    note.kind = kind;
    note.value = value;
    note.time = GetTickCount();
    ++g_noteCount;
}

// 한 줄을 UTF-8 로 적는다
static void WriteText(HANDLE file, const wchar_t* format, ...)
{
    va_list list;
    DWORD written = 0;

    va_start(list, format);
    _vsnwprintf(g_wide, ARRAYSIZE(g_wide) - 1, format, list);
    va_end(list);
    g_wide[ARRAYSIZE(g_wide) - 1] = L'\0';

    int length = WideCharToMultiByte(CP_UTF8, 0, g_wide, -1, g_bytes, sizeof(g_bytes), nullptr, nullptr);
    if (length > 1)
    {
        WriteFile(file, g_bytes, length - 1, &written, nullptr);
    }
}

// 주소를 "모듈 이름 + 떨어진 거리" 로 적는다. 프로그램이 놓이는 자리는 실행할 때마다 달라서 주소만으로는 찾을 수 없다.
static void WriteAddress(HANDLE file, int index, DWORD64 address)
{
    HMODULE module = nullptr;
    wchar_t name[MAX_PATH] = L"?";
    const wchar_t* shortName = name;

    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(address), &module) && module != nullptr)
    {
        GetModuleFileNameW(module, name, MAX_PATH);
        const wchar_t* slash = wcsrchr(name, L'\\');
        if (slash != nullptr)
        {
            shortName = slash + 1;
        }
    }
    WriteText(file, L"%2d  %ls + 0x%llx\r\n", index, shortName, static_cast<unsigned long long>(address - reinterpret_cast<DWORD64>(module)));
}

// 함수 이름과 줄 번호는 pdb 가 옆에 있을 때만 나온다
static void WriteName(HANDLE file, int index, DWORD64 address)
{
    static char memory[sizeof(SYMBOL_INFOW) + 512 * sizeof(wchar_t)];
    SYMBOL_INFOW* symbol = reinterpret_cast<SYMBOL_INFOW*>(memory);
    IMAGEHLP_LINEW64 line = {};
    DWORD64 distance = 0;
    DWORD column = 0;

    ZeroMemory(memory, sizeof(memory));
    symbol->SizeOfStruct = sizeof(SYMBOL_INFOW);
    symbol->MaxNameLen = 511;
    line.SizeOfStruct = sizeof(line);
    if (!SymFromAddrW(GetCurrentProcess(), address, &distance, symbol))
    {
        return;
    }
    if (SymGetLineFromAddrW64(GetCurrentProcess(), address, &column, &line))
    {
        // 소스 폴더의 전체 경로는 필요 없으므로 파일 이름만 적는다
        const wchar_t* name = line.FileName;
        const wchar_t* slash = wcsrchr(name, L'\\');
        if (slash != nullptr)
        {
            name = slash + 1;
        }
        WriteText(file, L"%2d  %ls  %ls:%lu\r\n", index, symbol->Name, name, line.LineNumber);
        return;
    }
    WriteText(file, L"%2d  %ls\r\n", index, symbol->Name);
}

// 오류가 난 자리에서부터 거슬러 올라간다. context 가 없으면 지금 자리에서 시작한다.
static int GetFrames(const CONTEXT* context, DWORD64* frames)
{
    int count = 0;

    if (context == nullptr)
    {
        void* found[MAX_FRAMES] = {};
        count = CaptureStackBackTrace(0, MAX_FRAMES, found, nullptr);
        for (int i = 0; i < count; ++i)
        {
            frames[i] = reinterpret_cast<DWORD64>(found[i]);
        }
        return count;
    }

#if defined(_M_X64) || defined(__x86_64__)
    // 실행 파일에 든 되감기 정보만 쓰므로 pdb 가 없어도 된다
    CONTEXT copy = *context;

    // 없는 함수를 부르면 첫 자리가 0 이다. 그때는 부른 쪽부터 알아내야 하므로 멈추지 않는다.
    while (count < MAX_FRAMES && (count == 0 || copy.Rip != 0))
    {
        DWORD64 base = 0;
        void* data = nullptr;
        DWORD64 establisher = 0;

        frames[count] = copy.Rip;
        ++count;

        PRUNTIME_FUNCTION function = RtlLookupFunctionEntry(copy.Rip, &base, nullptr);
        if (function == nullptr)
        {
            // 다른 함수를 부르지 않는 함수라 되감기 정보가 없다. 돌아갈 주소가 스택 맨 위에 있다.
            MEMORY_BASIC_INFORMATION info = {};
            if (VirtualQuery(reinterpret_cast<void*>(copy.Rsp), &info, sizeof(info)) == 0 || info.State != MEM_COMMIT)
            {
                break;
            }
            copy.Rip = *reinterpret_cast<DWORD64*>(copy.Rsp);
            copy.Rsp += sizeof(DWORD64);
            continue;
        }
        RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, copy.Rip, function, &copy, &data, &establisher, nullptr);
    }
#endif
    return count;
}

static void WriteLog(const wchar_t* reason, const CONTEXT* context)
{
    static const wchar_t* const kinds[NOTE_COUNT] = { L"명령", L"키", L"마우스", L"작업 결과", L"탭" };
    static DWORD64 frames[MAX_FRAMES];
    SYSTEMTIME now = {};

    GetLocalTime(&now);
    CreateDirectoryW(g_folder, nullptr);
    _snwprintf(g_path, MAX_PATH - 1, L"%ls\\error_%04d%02d%02d_%02d%02d%02d_%03d.txt", g_folder, now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond, now.wMilliseconds);

    HANDLE file = CreateFileW(g_path, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
    {
        g_path[0] = L'\0';
        return;
    }

    WriteText(file, L"\xFEFF" L"AdvancedMerge " APP_VERSION_TEXT "\r\n");
#ifdef _DEBUG
    WriteText(file, L"Debug 빌드\r\n");
#endif
    WriteText(file, L"%04d-%02d-%02d %02d:%02d:%02d\r\n\r\n", now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond);
    WriteText(file, L"원인\r\n%ls\r\n\r\n", reason);

    WriteText(file, L"최근 동작 (오류가 나기 몇 ms 전인지, 종류, 번호)\r\n");
    DWORD tick = GetTickCount();
    int first = g_noteCount - MAX_NOTES;
    if (first < 0)
    {
        first = 0;
    }
    for (int i = first; i < g_noteCount; ++i)
    {
        const Note& note = g_notes[i % MAX_NOTES];
        WriteText(file, L"%8lu  %ls  %d\r\n", tick - note.time, kinds[note.kind], note.value);
    }

    int count = GetFrames(context, frames);
    WriteText(file, L"\r\n호출 순서 (위가 오류가 난 자리)\r\n");
    for (int i = 0; i < count; ++i)
    {
        WriteAddress(file, i, frames[i]);
    }

    // 여기부터는 dbghelp 를 쓰므로 실패할 수 있다. 앞에서 적은 것은 남도록 먼저 내보낸다.
    FlushFileBuffers(file);
    SymSetOptions(SYMOPT_LOAD_LINES | SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS | SYMOPT_FAIL_CRITICAL_ERRORS);
    SymInitializeW(GetCurrentProcess(), nullptr, TRUE);
    WriteText(file, L"\r\n함수 이름 (pdb 가 있을 때만)\r\n");
    for (int i = 0; i < count; ++i)
    {
        WriteName(file, i, frames[i]);
    }
    SymCleanup(GetCurrentProcess());
    CloseHandle(file);
}

static DWORD WINAPI ShowNotice(void*)
{
    static wchar_t text[1024];

    _snwprintf(text, ARRAYSIZE(text) - 1, L"오류가 나서 프로그램을 닫습니다.\n저장하지 않은 편집은 다시 실행하면 되살릴 수 있습니다.\n\n오류 기록\n%ls", g_path);
    MessageBoxW(nullptr, text, L"AdvancedMerge", MB_ICONERROR | MB_SETFOREGROUND | MB_TOPMOST);
    return 0;
}

// 기록하고, 편집을 구하고, 알린 뒤 끝낸다. 돌아오지 않는다.
static void Die(const wchar_t* reason, const CONTEXT* context)
{
    if (InterlockedExchange(&g_writing, 1) != 0)
    {
        if (g_writer != GetCurrentThreadId())
        {
            // 다른 스레드가 이미 기록하고 있다. 그 스레드가 프로그램을 끝낼 때까지 기다린다.
            Sleep(INFINITE);
        }
        // 기록하는 도중에 또 났다
        TerminateProcess(GetCurrentProcess(), 3);
    }
    g_writer = GetCurrentThreadId();
    if (g_logged)
    {
        TerminateProcess(GetCurrentProcess(), 3);
    }
    WriteLog(reason, context);
    if (g_rescue != nullptr)
    {
        g_rescue();
    }

    // 이 스레드에서 창을 띄우면 망가진 화면이 다시 그려지면서 또 오류가 난다. 다른 스레드에서 띄우고 기다린다.
    HANDLE thread = CreateThread(nullptr, 0, ShowNotice, nullptr, 0, nullptr);
    if (thread != nullptr)
    {
        WaitForSingleObject(thread, INFINITE);
    }
    TerminateProcess(GetCurrentProcess(), 3);
}

static LONG WINAPI OnException(EXCEPTION_POINTERS* pointers)
{
    static wchar_t reason[128];
    const wchar_t* name = L"처리하지 못한 예외";

    switch (pointers->ExceptionRecord->ExceptionCode)
    {
    case EXCEPTION_ACCESS_VIOLATION:
        name = L"잘못된 메모리 접근";
        break;
    case EXCEPTION_STACK_OVERFLOW:
        name = L"스택 넘침";
        break;
    case 0xE06D7363:
        name = L"받지 않은 C++ 예외";
        break;
    }
    _snwprintf(reason, ARRAYSIZE(reason) - 1, L"%ls (0x%08lX)", name, pointers->ExceptionRecord->ExceptionCode);
    Die(reason, pointers->ContextRecord);
    return EXCEPTION_EXECUTE_HANDLER;
}

static void OnAbort(int)
{
    Die(L"abort 가 불렸습니다 (받지 않은 예외이거나 실행 라이브러리의 검사에 걸림)", nullptr);
}

#ifdef _MSC_VER
static void OnInvalidParameter(const wchar_t*, const wchar_t*, const wchar_t*, unsigned int, uintptr_t)
{
    Die(L"실행 라이브러리 함수에 잘못된 값을 넘겼습니다", nullptr);
}
#endif

#if defined(_MSC_VER) && defined(_DEBUG)
// Assertion Failed 창이 뜨기 직전에 불린다. 기록만 남기고 창은 평소처럼 뜨게 둔다.
static int OnDebugReport(int type, wchar_t* message, int* result)
{
    static wchar_t reason[1024];

    if (result != nullptr)
    {
        *result = 0;
    }
    if (type == _CRT_WARN || InterlockedExchange(&g_writing, 1) != 0)
    {
        return FALSE;
    }
    g_writer = GetCurrentThreadId();
    _snwprintf(reason, ARRAYSIZE(reason) - 1, L"Debug 검사: %ls", message);
    WriteLog(reason, nullptr);
    if (g_rescue != nullptr)
    {
        g_rescue();
    }
    g_logged = true;
    InterlockedExchange(&g_writing, 0);
    return FALSE;
}
#endif

void StartCrashLog()
{
    // 오류가 난 뒤에는 std::wstring 을 새로 만들 수 없을지도 모르므로 폴더 이름을 미리 적어 둔다
    lstrcpynW(g_folder, GetCrashFolder().c_str(), MAX_PATH);

    // 스택이 넘쳤을 때도 기록할 자리가 남도록 미리 떼어 둔다
    ULONG guarantee = 64 * 1024;
    SetThreadStackGuarantee(&guarantee);

    SetUnhandledExceptionFilter(OnException);
    signal(SIGABRT, OnAbort);
#ifdef _MSC_VER
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
    _set_invalid_parameter_handler(OnInvalidParameter);
#endif
#if defined(_MSC_VER) && defined(_DEBUG)
    _CrtSetReportHookW2(_CRT_RPTHOOK_INSTALL, OnDebugReport);
#endif
}

void TestCrash(int kind)
{
    if (kind == 1)
    {
        volatile int* nowhere = nullptr;
        *nowhere = 1;
    }
    if (kind == 2)
    {
        throw 1;
    }
    if (kind == 3)
    {
        abort();
    }
    if (kind == 4)
    {
        // Debug 빌드에서만 걸린다
        std::vector<int> empty;
        volatile size_t index = 1;
        empty[index] = 1;
    }
}
