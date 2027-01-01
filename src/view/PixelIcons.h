// Windows 95 테마에서 쓰는 점 그림 아이콘

#pragma once

#include "Icons.h"

#include <windows.h>

#include <vector>

const int PIXEL_ICON_SIZE = 16;

// 한 변이 size 픽셀인 그림을 만든다. 색은 CCanvas::CreatePicture 가 받는 순서이다. 그려 둔 것이 없으면 false
bool GetPixelIcon(IconId icon, int size, std::vector<UINT32>& pixels);
