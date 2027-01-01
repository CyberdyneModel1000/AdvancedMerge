// 움직임의 구현

#include "Motion.h"

#include <windows.h>

#include <algorithm>
#include <cmath>

// 스크롤을 당기는 용수철의 세기. 클수록 빨리 따라온다.
static const float SPRING_RATE = 24.0f;

// 1 이면 넘치지 않고 멈추고, 작을수록 많이 출렁인다. 글을 읽는 화면이라 살짝만 넘치게 한다.
static const float DAMP_FULL = 0.78f;
static const float DAMP_SIMPLE = 1.0f;

// 끝에서 튕길 때 1만큼 더 돌린 것이 만드는 빠르기와 그 한도
static const float KICK_RATE = 26.0f;
static const float KICK_LIMIT = 4200.0f;

// 창이 멈춰 있다가 다시 그려질 때 한꺼번에 건너뛰지 않도록 한 번에 나아가는 시간을 제한한다(초)
static const float MAX_STEP = 0.05f;
static const float SMALL_STEP = 0.004f;
static const float FIRST_STEP = 0.008f;

double GetMotionTime()
{
    static LARGE_INTEGER frequency = {};
    LARGE_INTEGER now = {};

    if (frequency.QuadPart == 0)
    {
        QueryPerformanceFrequency(&frequency);
    }
    QueryPerformanceCounter(&now);
    return now.QuadPart * 1000.0 / frequency.QuadPart;
}

float GetEase(EaseKind ease, float ratio)
{
    const float BACK = 0.6f;
    float rest = ratio - 1.0f;

    if (ratio <= 0.0f)
    {
        return 0.0f;
    }
    if (ratio >= 1.0f)
    {
        return 1.0f;
    }
    switch (ease)
    {
    case EASE_LINEAR:
        return ratio;
    case EASE_SPRING:
        return 1.0f + (BACK + 1.0f) * rest * rest * rest + BACK * rest * rest;
    case EASE_ELASTIC:
        return 1.0f - std::exp(-7.0f * ratio) * std::cos(9.0f * ratio);
    default:
        return 1.0f - std::pow(2.0f, -10.0f * ratio);
    }
}

void CAnim::Start(float from, float to, float duration, EaseKind ease)
{
    m_from = from;
    m_to = to;
    m_duration = duration;
    m_ease = ease;
    m_start = GetMotionTime();
}

void CAnim::Stop()
{
    m_duration = 0.0f;
}

bool CAnim::IsRunning() const
{
    return m_duration > 0.0f && GetMotionTime() < m_start + m_duration;
}

float CAnim::Get() const
{
    if (!IsRunning())
    {
        return m_to;
    }
    return m_from + (m_to - m_from) * GetEase(m_ease, static_cast<float>((GetMotionTime() - m_start) / m_duration));
}

void CSmoothScroll::Follow()
{
    m_follow = true;
}

void CSmoothScroll::Stop()
{
    m_offset = 0.0f;
    m_speed = 0.0f;
    m_kick = 0.0f;
    m_follow = true;
}

float CSmoothScroll::GetOffset() const
{
    return m_offset;
}

bool CSmoothScroll::IsMoving() const
{
    return m_offset != 0.0f || m_speed != 0.0f;
}

void CSmoothScroll::Kick(float distance)
{
    m_kick += distance;
}

float CSmoothScroll::Step(float scroll, float viewHeight, MotionLevel level)
{
    double now = GetMotionTime();
    bool moving = IsMoving();
    float seconds = std::min(MAX_STEP, static_cast<float>((now - m_time) / 1000.0));
    float damp = DAMP_FULL;

    m_time = now;
    if (level == MOTION_OFF || m_follow)
    {
        Stop();
        m_follow = false;
        m_last = scroll;
        return scroll;
    }

    // 실제 값이 뛴 만큼 반대로 밀어 두면 보이는 자리는 그대로이고, 거기서부터 용수철이 당긴다.
    // 아주 멀리 갈 때는 한 화면 남짓한 거리만 보여 준다. 지나가는 줄을 모두 그리면 느려진다.
    if (scroll != m_last)
    {
        // 창을 아주 작게 줄이면 높이가 0 보다 작게 들어올 수 있다
        float farthest = std::max(0.0f, viewHeight * 1.2f);
        m_offset = std::clamp(m_offset + m_last - scroll, -farthest, farthest);
        m_last = scroll;
    }
    if (level == MOTION_FULL)
    {
        m_speed = std::clamp(m_speed + m_kick * KICK_RATE, -KICK_LIMIT, KICK_LIMIT);
    }
    m_kick = 0.0f;
    if (!moving)
    {
        seconds = FIRST_STEP;
    }
    if (level == MOTION_SIMPLE)
    {
        damp = DAMP_SIMPLE;
    }

    // 잘게 나누어 계산해야 화면이 느린 컴퓨터에서도 튀지 않는다
    while (seconds > 0.0f)
    {
        float step = std::min(seconds, SMALL_STEP);
        float pull = -SPRING_RATE * SPRING_RATE * m_offset - 2.0f * damp * SPRING_RATE * m_speed;
        m_speed += pull * step;
        m_offset += m_speed * step;
        seconds -= step;
    }
    if (std::abs(m_offset) < 0.3f && std::abs(m_speed) < 10.0f)
    {
        m_offset = 0.0f;
        m_speed = 0.0f;
    }
    return scroll + m_offset;
}
