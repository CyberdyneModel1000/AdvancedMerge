// 폴더를 Git 저장소로 만들고 공유폴더에 원본 저장소를 두는 일. 화면은 모르고 결과만 돌려준다.
// 묻고 안내하는 일은 src/app/GitShare 가 맡는다.

#pragma once

#include "Process.h"

ProcessResult RunGit(const std::wstring& folder, const std::vector<std::wstring>& arguments, const std::string& input = std::string());

// 사용자에게 보여 줄 오류 문구
std::wstring GetGitError(const ProcessResult& result);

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

ProcessResult CloneTo(const std::wstring& address, const std::wstring& folder);

// 네트워크 드라이브(Z:\...)를 다른 PC 에서도 통하는 \\서버\공유 주소로 바꾼다
std::wstring GetNetworkPath(const std::wstring& path);

// Visual Studio 가 만들어 내는 파일의 제외 목록
std::string GetIgnoreText();
