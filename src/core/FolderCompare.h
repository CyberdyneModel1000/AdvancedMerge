// 두 폴더를 하위 폴더까지 훑어 같은 이름끼리 짝짓고, 내용이 같은지 비교한다.
// 네트워크 폴더는 느릴 수 있으므로 모든 일을 뒤쪽 스레드에서 하고, 새 결과가 생기면 창에 메시지를 보낸다.
// 화면은 메시지를 받았을 때 Update 로 결과를 가져가기만 하면 된다.

#pragma once

#include "DiffEngine.h"

#include <windows.h>

#include <atomic>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

enum FolderState
{
    // 아직 내용을 비교하지 않음
    FOLDER_PENDING,
    FOLDER_SAME,
    FOLDER_DIFFERENT,
    FOLDER_LEFT_ONLY,
    FOLDER_RIGHT_ONLY,

    // 권한이 없거나 다른 프로그램이 잠가서 읽지 못함
    FOLDER_ERROR
};

struct FolderEntry
{
    std::wstring name;

    // 맨 위 폴더에서부터의 경로. 예: src\core\Main.cpp
    std::wstring path;

    int depth = 0;

    // 상위 폴더의 위치. 맨 위에 있으면 -1
    int parent = -1;

    bool isFolder = false;
    bool exists[SIDE_COUNT] = { false, false };
    unsigned long long size[SIDE_COUNT] = { 0, 0 };
    FILETIME time[SIDE_COUNT] = {};
    FolderState state = FOLDER_PENDING;
};

class CFolderCompare
{
public:
    ~CFolderCompare();

    // 비교를 시작한다. 진행 중이던 비교는 멈춘다.
    void Start(const std::wstring& left, const std::wstring& right, bool skipBuildFiles, HWND window, UINT message, WPARAM id);
    void Stop();

    // 그동안 나온 결과를 반영한다. 목록 자체가 새로 만들어졌으면 true
    bool Update();

    bool IsRunning() const;
    const std::vector<FolderEntry>& GetEntries() const;

    // 비교할 필요가 없는 파일과 폴더인지. 이름만 보고 정한다.
    static bool IsBuildFile(const std::wstring& name, bool isFolder);

private:
    struct Result
    {
        int index = 0;
        FolderState state = FOLDER_PENDING;
    };

    void Run();
    void Scan(std::vector<FolderEntry>& entries, const std::wstring& path, int parent, int depth, const bool* exists);
    FolderState CompareFile(const FolderEntry& entry) const;
    void UpdateFolderStates();

    std::wstring m_roots[SIDE_COUNT];
    bool m_skipBuildFiles = true;
    HWND m_window = nullptr;
    UINT m_message = 0;

    // 메시지에 실어 보내는 번호. 창이 어느 비교의 결과인지 구분할 때 쓴다.
    WPARAM m_id = 0;

    std::thread m_thread;
    std::atomic<bool> m_cancel = false;
    std::atomic<bool> m_running = false;

    // 아래 셋은 두 스레드가 함께 쓰므로 m_lock 을 잡고 다룬다
    std::mutex m_lock;
    std::vector<FolderEntry> m_scanned;
    bool m_hasScanned = false;
    std::vector<Result> m_results;

    // 화면 쪽 스레드만 쓴다
    std::vector<FolderEntry> m_entries;
};
