// 저장소의 지금 상태(이력, 브랜치, 원격, 태그, 치워 둔 것, 바뀐 파일)를 읽어 온다. 화면은 모른다.

#pragma once

#include "Patch.h"
#include "Process.h"

#include <string>
#include <utility>
#include <vector>

struct GitCommit
{
    std::string hash;
    std::vector<std::string> parents;
    std::wstring author;
    std::wstring date;
    std::wstring subject;

    // 제목을 포함한 메시지 전체
    std::wstring message;
    std::wstring refs;

    // 가지 그림에서 이 커밋이 놓이는 칸과, 다음 줄로 이어지는 선(위 칸, 아래 칸)
    int lane = 0;
    std::vector<std::pair<int, int>> links;
};

struct GitFile
{
    std::wstring path;

    // 이름이 바뀐 파일의 옛 이름. 아니면 비어 있다.
    std::wstring oldPath;

    // 커밋할 목록에 올린 상태와 작업 폴더의 상태. Git 의 두 글자 표시와 같다.
    wchar_t staged = L' ';
    wchar_t changed = L' ';
};

struct GitBranch
{
    std::wstring name;
    std::string hash;
    bool isCurrent = false;

    // 원격 브랜치면 그 원격의 이름. 내 브랜치면 비어 있다.
    std::wstring remote;

    // 내 브랜치가 연결된 원격 브랜치. 예: origin/main
    std::wstring upstream;
    std::wstring upstreamRemote;

    // 올릴 커밋 수와 받을 커밋 수
    int ahead = 0;
    int behind = 0;
};

struct GitRemote
{
    std::wstring name;
    std::wstring address;
};

struct GitTag
{
    std::wstring name;
    std::string hash;
};

enum GitOperation
{
    OPERATION_NONE,
    OPERATION_MERGE,
    OPERATION_CHERRY_PICK,
    OPERATION_REVERT,
    OPERATION_REBASE
};

struct GitState
{
    bool ok = false;
    std::wstring error;
    std::vector<GitCommit> commits;
    std::vector<GitFile> files;
    std::vector<GitBranch> branches;
    std::vector<GitRemote> remotes;
    std::vector<GitTag> tags;

    // 치워 둔 것. 맨 앞이 가장 최근 것이고, 순서가 곧 stash@{번호} 이다.
    std::vector<GitCommit> stashes;
    int laneCount = 1;

    // 지금 커밋. 첫 커밋 전이면 비어 있다.
    std::string head;

    // 충돌로 멈춰 있는 작업과, Git 이 준비해 둔 커밋 설명
    GitOperation operation = OPERATION_NONE;
    std::wstring preparedMessage;

    const GitBranch* GetCurrentBranch() const;
    const GitBranch* FindBranch(const std::wstring& name) const;
};

bool IsConflict(const GitFile& file);

GitState ReadGitState(const std::wstring& root);

// 커밋에서 바뀐 내용. 합친 커밋은 첫째 부모와 견준다.
std::vector<PatchFile> ReadCommitPatch(const std::wstring& root, const std::string& hash, bool isStash, CProcessControl* control);

// 마지막 커밋과 작업 폴더의 차이. 아직 관리하지 않는 새 파일도 넣는다.
std::vector<PatchFile> ReadWorkingPatch(const std::wstring& root, const std::vector<GitFile>& files, bool hasCommit, CProcessControl* control);
