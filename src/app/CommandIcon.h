// 메뉴 항목 앞에 그릴 아이콘을 명령 번호로 찾는다.

#pragma once

#include "../view/Icons.h"

// 알맞은 그림이 없으면 ICON_NONE
IconId GetCommandIcon(int command);
