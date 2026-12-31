// 비교 결과를 HTML 파일로 저장한다. 프로그램이 없는 사람에게도 차이를 보여 줄 때 쓴다.

#pragma once

#include "Document.h"
#include "FolderCompare.h"

// 차이가 있는 곳과 그 앞뒤 몇 줄만 담는다
bool SaveFileReport(const CDocument& document, const std::wstring& path, bool newLeft);
bool SaveFolderReport(const std::wstring& left, const std::wstring& right, const std::vector<FolderEntry>& entries, const std::wstring& path, bool newLeft);
