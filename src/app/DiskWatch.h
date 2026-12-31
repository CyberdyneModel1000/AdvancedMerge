// 비교 중인 파일을 다른 프로그램이 바꿨는지 지켜본다.
//
// 네트워크 공유폴더가 끊기면 파일 시간을 묻는 데만 수십 초가 걸리기도 한다.
// 창이 멈추지 않도록 별도 스레드에서 묻고, 바뀌었을 때만 창에 메시지를 보낸다.

#pragma once

#include <windows.h>

#include <condition_variable>
#include <mutex>
#include <string>
#include <thread>

class CDiskWatch
{
public:
    ~CDiskWatch();

    // 바뀌면 window 에 message 를 보낸다
    void Start(HWND window, UINT message);

    // 지켜볼 파일을 바꾼다. 빈 문자열이면 보지 않는다.
    void SetPaths(const std::wstring& left, const std::wstring& right);
    void Stop();

private:
    enum PathId
    {
        PATH_LEFT,
        PATH_RIGHT,
        PATH_COUNT
    };

    void Watch();

    HWND m_window = nullptr;
    UINT m_message = 0;
    std::thread m_thread;
    std::mutex m_lock;
    std::condition_variable m_wake;
    std::wstring m_paths[PATH_COUNT];
    bool m_stop = false;
};
