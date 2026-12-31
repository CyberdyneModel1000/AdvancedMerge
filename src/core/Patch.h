// git 이 내놓은 변경 내용(patch)을 파일과 줄로 풀어 놓는다. 화면은 모른다.

#pragma once

#include "DiffEngine.h"

#include <string>
#include <vector>

enum PatchKind
{
    // 바뀌지 않은 앞뒤 줄
    PATCH_SAME,
    PATCH_ADDED,
    PATCH_REMOVED,

    // 떨어진 두 곳 사이의 구분선. text 에는 그 자리가 속한 함수 이름이 들어 있다.
    PATCH_BREAK
};

struct PatchLine
{
    PatchKind kind = PATCH_SAME;
    std::wstring text;

    // 옛 파일과 새 파일에서의 줄 번호(1부터). 없으면 0
    int oldLine = 0;
    int newLine = 0;

    // 짝이 되는 줄과 달라진 글자의 자리
    std::vector<TextRange> words;
};

struct PatchFile
{
    std::wstring path;
    std::wstring oldPath;

    // Git 의 상태 글자. A 추가, D 삭제, R 이름 변경, M 수정
    wchar_t state = L'M';
    bool isBinary = false;

    // 줄이 너무 많아 뒷부분을 뺐는지
    bool isCut = false;
    int added = 0;
    int removed = 0;
    std::vector<PatchLine> lines;
};

std::vector<PatchFile> ParsePatch(const std::string& patch);

// Git 이 관리하지 않는 새 파일은 patch 에 나오지 않는다. 내용 전체가 추가된 것으로 만든다.
PatchFile MakeNewFile(const std::wstring& path, const std::string& bytes);
