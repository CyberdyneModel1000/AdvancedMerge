// 저장소 만들기, 공유폴더에 올리기, 복제처럼 저장소 화면을 열기 전에 하는 일의 안내.
// 실제로 Git 을 다루는 코드는 src/core/GitSetup 에 있다.

#pragma once

#include "Page.h"

// 폴더를 저장소로 쓸 수 있게 한다. 저장소가 아니면 허락을 받아 만들고 첫 커밋까지 한다.
// 저장소의 맨 위 폴더를 돌려주고, 그만두었으면 빈 문자열
std::wstring PrepareRepository(IHost& host, const std::wstring& folder);

// 폴더를 공유폴더에 올린다. folder 가 비어 있으면 묻는다. 돌려주는 값은 위와 같다.
std::wstring ShareRepository(IHost& host, const std::wstring& folder);

// address 가 비어 있으면 묻는다. 만들어진 작업 폴더를 돌려준다.
std::wstring CloneRepository(IHost& host, const std::wstring& address);

// 커밋에 적힐 이름이 없으면 묻는다. 그만두면 false
bool AskIdentity(IHost& host, const std::wstring& folder);
