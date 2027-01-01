// 이 PC 의 CPU 와 메모리 사용량을 읽는다.
//
// CPU 사용률은 지금 순간의 값이 따로 없고, 앞뒤로 두 번 잰 차이로만 알 수 있다.
// 그래서 객체 하나를 계속 두고 Update 를 1초쯤마다 불러야 한다. 처음 한 번은 0 이 나온다.

#pragma once

#include <windows.h>

#include <vector>

class CSystemMonitor
{
public:
    void Update();

    // 0 에서 100 사이
    float GetCpu() const;
    float GetMemory() const;
    double GetUsedMemoryGB() const;
    double GetTotalMemoryGB() const;

    // 이 프로그램이 쓰는 메모리
    double GetMyMemoryMB() const;

    // 최근 1분의 기록. 맨 뒤가 가장 새 값이다.
    const std::vector<float>& GetCpuHistory() const;
    const std::vector<float>& GetMemoryHistory() const;

private:
    ULONGLONG m_idle = 0;
    ULONGLONG m_busy = 0;
    float m_cpu = 0.0f;
    float m_memory = 0.0f;
    double m_usedMemory = 0.0;
    double m_totalMemory = 0.0;
    double m_myMemory = 0.0;
    std::vector<float> m_cpuHistory;
    std::vector<float> m_memoryHistory;
};
