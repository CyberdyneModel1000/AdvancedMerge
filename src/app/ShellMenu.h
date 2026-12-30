// 탐색기 우클릭 메뉴(Compare Select, Compare with) 연동.
//
// 별도 DLL 이나 인증서 없이 레지스트리의 HKCU 아래에 항목을 적는 방식이라 관리자 권한이 필요 없다.
// Windows 11 에서는 "추가 옵션 표시" 를 누르거나 Shift 를 누른 채 우클릭해야 보인다.
//
// 메뉴의 글자는 레지스트리에 적힌 그대로 표시되므로, 첫 파일을 고르는 순간
// "Compare with '파일명'" 이라는 항목을 새로 적고 비교가 시작되면 지운다.

#pragma once

#include <string>

bool RegisterShellMenu();
void UnregisterShellMenu();
bool IsShellMenuRegistered();

// 설치 프로그램이 Windows 11 첫 메뉴에 등록해 두었는지. 그때는 레지스트리 메뉴를 쓰지 않는다.
bool IsShellPackageInstalled();

// 첫 파일을 기억하고 두 번째 메뉴를 만든다
bool SelectForCompare(const std::wstring& path);

// 기억해 둔 첫 파일을 꺼내고 두 번째 메뉴를 지운다. 기억한 것이 없으면 빈 문자열을 돌려준다.
std::wstring TakeSelected();
