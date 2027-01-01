// PC 사용량 읽기의 구현

#include "SystemMonitor.h"

#include <psapi.h>

#include <algorithm>

static const size_t HISTORY_COUNT = 60;
static const double BYTES_PER_GB = 1024.0 * 1024.0 * 1024.0;
static const double BYTES_PER_MB = 1024.0 * 1024.0;

static ULONGLONG ToNumber(const FILETIME& time)
{
    return (static_cast<ULONGLONG>(time.dwHighDateTime) << 32) | time.dwLowDateTime;
}

static void Push(std::vector<float>& history, float value)
{
    history.push_back(value);
    if (history.size() > HISTORY_COUNT)
    {
        history.erase(history.begin());
    }
}

void CSystemMonitor::Update()
{
    FILETIME idleTime = {};
    FILETIME kernelTime = {};
    FILETIME userTime = {};
    MEMORYSTATUSEX memory = {};
    PROCESS_MEMORY_COUNTERS mine = {};

    // 커널 시간에는 쉰 시간도 들어 있다. 전체에서 쉰 시간을 빼면 일한 시간이 된다.
    if (GetSystemTimes(&idleTime, &kernelTime, &userTime))
    {
        ULONGLONG idle = ToNumber(idleTime);
        ULONGLONG total = ToNumber(kernelTime) + ToNumber(userTime);
        ULONGLONG busy = total - std::min(total, idle);

        if (m_idle + m_busy != 0 && total > m_idle + m_busy && busy >= m_busy)
        {
            m_cpu = static_cast<float>(100.0 * (busy - m_busy) / (total - m_idle - m_busy));
            m_cpu = std::clamp(m_cpu, 0.0f, 100.0f);
        }
        m_idle = total - busy;
        m_busy = busy;
    }

    memory.dwLength = sizeof(memory);
    if (GlobalMemoryStatusEx(&memory))
    {
        m_memory = static_cast<float>(memory.dwMemoryLoad);
        m_totalMemory = memory.ullTotalPhys / BYTES_PER_GB;
        m_usedMemory = (memory.ullTotalPhys - memory.ullAvailPhys) / BYTES_PER_GB;
    }

    mine.cb = sizeof(mine);
    if (GetProcessMemoryInfo(GetCurrentProcess(), &mine, sizeof(mine)))
    {
        m_myMemory = mine.WorkingSetSize / BYTES_PER_MB;
    }
    Push(m_cpuHistory, m_cpu);
    Push(m_memoryHistory, m_memory);
}

float CSystemMonitor::GetCpu() const
{
    return m_cpu;
}

float CSystemMonitor::GetMemory() const
{
    return m_memory;
}

double CSystemMonitor::GetUsedMemoryGB() const
{
    return m_usedMemory;
}

double CSystemMonitor::GetTotalMemoryGB() const
{
    return m_totalMemory;
}

double CSystemMonitor::GetMyMemoryMB() const
{
    return m_myMemory;
}

const std::vector<float>& CSystemMonitor::GetCpuHistory() const
{
    return m_cpuHistory;
}

const std::vector<float>& CSystemMonitor::GetMemoryHistory() const
{
    return m_memoryHistory;
}
