// 저장하지 않은 편집을 따로 적어 두었다가, 프로그램이 비정상으로 끝나면 다음에 되살린다.
//
// 파일은 %APPDATA%\AdvancedMerge\recovery 에 "프로세스번호-탭번호-쪽.txt" 로 둔다.
// 첫 두 줄은 비교하던 두 경로이고 그 뒤가 내용이다. 저장하거나 탭을 닫으면 지운다.

#pragma once

#include "../core/DiffEngine.h"

#include <string>
#include <vector>

struct RecoveryItem
{
    std::wstring file;
    std::wstring path[SIDE_COUNT];
    Side side = SIDE_LEFT;
    std::wstring text;
};

void WriteRecovery(int page, Side side, const std::wstring& left, const std::wstring& right, const std::wstring& text);
void ClearRecovery(int page, Side side);

// 이미 끝난 프로세스가 남긴 것만 찾는다
std::vector<RecoveryItem> FindRecovery();
