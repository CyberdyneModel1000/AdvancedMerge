// CDiskWatch 의 구현

#include "DiskWatch.h"

#include <chrono>

static const std::chrono::milliseconds WATCH_INTERVAL(700);

CDiskWatch::~CDiskWatch()
{
    Stop();
}

void CDiskWatch::Start(HWND window, UINT message)
{
    m_window = window;
    m_message = message;
    m_thread = std::thread(&CDiskWatch::Watch, this);
}

void CDiskWatch::Stop()
{
    {
        std::lock_guard<std::mutex> guard(m_lock);
        m_stop = true;
    }
    m_wake.notify_all();
    if (m_thread.joinable())
    {
        m_thread.join();
    }
}

void CDiskWatch::SetPaths(const std::wstring& left, const std::wstring& right)
{
    std::lock_guard<std::mutex> guard(m_lock);

    m_paths[PATH_LEFT] = left;
    m_paths[PATH_RIGHT] = right;
}

void CDiskWatch::Watch()
{
    std::wstring seen[PATH_COUNT];
    FILETIME times[PATH_COUNT] = {};
    std::unique_lock<std::mutex> guard(m_lock);

    while (!m_stop)
    {
        std::wstring paths[PATH_COUNT] = { m_paths[PATH_LEFT], m_paths[PATH_RIGHT] };
        bool changed = false;

        // 파일 시간을 묻는 동안에는 잠금을 풀어 두어야 창이 기다리지 않는다
        guard.unlock();
        for (int i = PATH_LEFT; i < PATH_COUNT; ++i)
        {
            WIN32_FILE_ATTRIBUTE_DATA data = {};

            // 저장하는 방식에 따라 파일이 잠깐 없어졌다가 다시 생긴다. 그때는 다음 차례에 본다.
            if (paths[i].empty() || !GetFileAttributesExW(paths[i].c_str(), GetFileExInfoStandard, &data))
            {
                continue;
            }
            // 처음 보는 파일도 알린다. 읽은 직후 바뀌었는지는 창 쪽에서 견주어 본다.
            if (paths[i] != seen[i] || CompareFileTime(&data.ftLastWriteTime, &times[i]) != 0)
            {
                changed = true;
            }
            seen[i] = paths[i];
            times[i] = data.ftLastWriteTime;
        }
        if (changed)
        {
            PostMessageW(m_window, m_message, 0, 0);
        }
        guard.lock();
        if (!m_stop)
        {
            m_wake.wait_for(guard, WATCH_INTERVAL);
        }
    }
}
