// 폴더를 Git 저장소로 만들고 공유폴더에 원본 저장소를 두는 일. 화면은 모르고 결과만 돌려준다.
// 묻고 안내하는 일은 src/app/GitShare 가 맡는다.

#pragma once

#include "Process.h"

ProcessResult RunGit(const std::wstring& folder, const std::vector<std::wstring>& arguments, const std::string& input = std::string(), CProcessControl* control = nullptr);

// 사용자에게 보여 줄 오류 문구
std::wstring GetGitError(const ProcessResult& result);

// 영어로 된 Git 의 답을 풀어 설명하고 무엇을 하면 되는지 알려 준다. 모르는 오류면 원문만 돌려준다.
std::wstring ExplainGitError(const ProcessResult& result);

// 상대가 먼저 올린 것이 있어 올리기를 거절당했는지. 받은 뒤 다시 올리면 된다.
bool IsPushRejected(const ProcessResult& result);

// "Receiving objects: 45% ..." 를 "받는 중 45%" 로 바꾼다. 진행 상황이 아니면 빈 문자열
std::wstring GetProgressText(const std::string& status);

// 붙여 넣은 주소의 따옴표와 끝 빗금을 떼고, 공유폴더 경로는 Git 이 읽는 모양으로 바꾼다
std::wstring CleanAddress(const std::wstring& address);

// 원격 주소를 화면에 보일 모양으로 줄인다. 주소에 적힌 암호는 빼고 보여 준다.
std::wstring GetShortAddress(const std::wstring& address);

// 공유폴더나 이 PC 가 아니라 네트워크 너머의 서버인지
bool IsServerAddress(const std::wstring& address);

// 폴더 주인이 달라 Git 이 접근을 막은 것이면, 믿는 폴더로 등록할 경로를 돌려준다. 다른 오류면 빈 문자열
std::wstring GetUntrustedFolder(const ProcessResult& result);

struct GitFolder
{
    bool hasGit = false;
    bool isRepository = false;

    // 작업 파일이 없는 원본 저장소. 공유폴더에 두는 것이 이것이다.
    bool isBare = false;
    bool hasCommit = false;

    // 저장소의 맨 위 폴더. 고른 폴더가 저장소 안쪽이면 고른 폴더와 다르다.
    std::wstring root;
    std::wstring branch;
    std::wstring origin;

    // 저장소가 있는데도 열지 못했을 때의 결과
    ProcessResult problem;
};

GitFolder InspectFolder(const std::wstring& folder);

// 첫 커밋에 들어갈 것
struct FirstCommit
{
    int fileCount = 0;
    unsigned long long bytes = 0;

    // 안쪽에 따로 있는 저장소. Git 은 그 내용을 함께 담지 못한다.
    std::vector<std::wstring> nested;
};

// 저장소를 만들고 제외 목록을 놓는다. 이미 있는 .gitignore 와 .gitattributes 는 건드리지 않는다.
ProcessResult CreateRepository(const std::wstring& folder);
FirstCommit MeasureFirstCommit(const std::wstring& root);
ProcessResult MakeFirstCommit(const std::wstring& root, const std::vector<std::wstring>& nested);

bool HasIdentity(const std::wstring& folder);
void SetIdentity(const std::wstring& name, const std::wstring& email);

// target 에 원본 저장소를 만들고 모든 브랜치를 올린 뒤 origin 으로 연결한다.
// 중간에 실패하면 만들던 폴더를 지우고, 내 저장소의 연결도 그대로 둔다.
ProcessResult CreateSharedRepository(const std::wstring& root, const std::wstring& target);

// 취소하거나 실패하면 만들던 폴더를 지운다. folder 는 아직 없는 곳이어야 한다.
ProcessResult CloneTo(const std::wstring& address, const std::wstring& folder, CProcessControl* control = nullptr);

// 네트워크 드라이브(Z:\...)를 다른 PC 에서도 통하는 \\서버\공유 주소로 바꾼다
std::wstring GetNetworkPath(const std::wstring& path);

// Visual Studio 가 만들어 내는 파일의 제외 목록
std::string GetIgnoreText();
