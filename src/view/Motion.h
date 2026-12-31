// 화면의 움직임. 시간에 따라 변하는 값 하나(CAnim)와, 탄성 있게 따라오는 스크롤(CSmoothScroll)이 있다.
//
// 움직임은 보이는 자리만 바꾼다. 실제 스크롤 값이나 커서는 즉시 새 값이 되므로,
// 움직이는 도중에 키를 눌러도 기다리지 않는다.

#pragma once

// 설정에서 고르는 움직임의 정도
enum MotionLevel
{
    MOTION_OFF,

    // 부드럽게만 움직인다. 넘쳤다가 돌아오는 탄성과 물결은 없다.
    MOTION_SIMPLE,
    MOTION_FULL
};

enum EaseKind
{
    EASE_LINEAR,

    // 빠르게 시작해 천천히 멈춘다
    EASE_OUT,

    // 끝에서 아주 조금 넘쳤다가 돌아온다
    EASE_SPRING,

    // 눈에 띄게 넘쳤다가 돌아온다
    EASE_ELASTIC
};

// 1ms 보다 잘게 재는 시계(ms)
double GetMotionTime();

// 진행 정도(0~1)를 곡선에 태운다
float GetEase(EaseKind ease, float ratio);

class CAnim
{
public:
    void Start(float from, float to, float duration, EaseKind ease);
    void Stop();
    float Get() const;
    bool IsRunning() const;

private:
    float m_from = 0.0f;
    float m_to = 0.0f;
    float m_duration = 0.0f;
    double m_start = 0.0;
    EaseKind m_ease = EASE_OUT;
};

class CSmoothScroll
{
public:
    // 그릴 때마다 한 번 부른다. scroll 은 실제 스크롤 값이고, 지금 보여 줄 값을 돌려준다.
    float Step(float scroll, float viewHeight, MotionLevel level);

    // 끝에 닿은 뒤에도 더 돌린 거리. 그만큼 밀렸다가 튕겨 돌아온다.
    void Kick(float distance);

    // 막대를 직접 끌거나 내용이 바뀐 때처럼, 다음 변화는 움직임 없이 바로 보여 준다
    void Follow();

    // 움직임을 끝내고 실제 값에 맞춘다
    void Stop();
    float GetOffset() const;
    bool IsMoving() const;

private:
    // 보이는 자리와 실제 값의 차이, 그리고 그 차이가 변하는 빠르기(초당)
    float m_offset = 0.0f;
    float m_speed = 0.0f;
    float m_last = 0.0f;

    // 아직 반영하지 않은 튕김
    float m_kick = 0.0f;
    double m_time = 0.0;
    bool m_follow = true;
};
