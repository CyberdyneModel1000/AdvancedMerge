#pragma once

// 프로그램이 갑자기 꺼지거나 Debug 검사에 걸렸을 때 그 자리를 파일로 남긴다.
// 기록에는 오류 종류, 호출 순서, 최근에 누른 명령 번호만 적는다. 파일 내용이나 경로는 적지 않으며 어디로도 보내지 않는다.

#include <windows.h>

#include <string>

// 최근 동작의 종류. 기록 파일에는 이름과 번호로 적힌다.
enum CrashNote
{
    NOTE_COMMAND,
    NOTE_KEY,
    NOTE_MOUSE,
    NOTE_RESULT,
    NOTE_PAGE,
    NOTE_COUNT
};

typedef void (*RescueFunction)();

// 프로그램을 시작할 때 한 번 부른다. 모든 스레드의 오류를 받는다.
void StartCrashLog();

// 꺼지기 직전에 부를 함수. 저장하지 않은 편집을 복구 파일로 남기는 데 쓴다.
void SetRescue(RescueFunction rescue);

// 최근 동작을 적어 둔다. 메모리에만 있다가 오류가 났을 때만 파일로 나간다. 화면 스레드에서만 부른다.
void AddCrashNote(CrashNote kind, int value);

// 기록이 쌓이는 폴더
std::wstring GetCrashFolder();

// 일부러 오류를 내어 기록이 남는지 확인한다. --test-crash 로 부른다.
void TestCrash(int kind);
