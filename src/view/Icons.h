// 아이콘의 모양과 색조.
//
// 모양은 16 x 16 칸 위의 짧은 그리기 명령으로 적는다. 쓸 수 있는 명령은 다음과 같다.
//   M x y                 그 자리로 옮긴다
//   L x y                 거기까지 곧은 선을 긋는다
//   C x1 y1 x2 y2 x y     거기까지 굽은 선을 긋는다
//   Z                     처음 자리로 이어 닫는다
//   O x y r               원
//   R x y w h r           모서리가 둥근 네모
// 하나를 더하려면 IconId 에 이름을 넣고 Icons.cpp 의 표 같은 자리에 한 줄을 적는다.

#pragma once

enum IconId
{
    ICON_NONE,
    ICON_FILE,
    ICON_FOLDER,
    ICON_SAVE,
    ICON_UNDO,
    ICON_REDO,
    ICON_UP,
    ICON_DOWN,
    ICON_LEFT,
    ICON_RIGHT,
    ICON_LOCK,
    ICON_UNLOCK,
    ICON_REFRESH,
    ICON_SWAP,
    ICON_SEARCH,
    ICON_CLOSE,
    ICON_CHEVRON_DOWN,
    ICON_CHEVRON_RIGHT,
    ICON_GEAR,
    ICON_MERGE,
    ICON_BRANCH,
    ICON_PLUS,
    ICON_CHECK,
    ICON_LIST,
    ICON_PULL,
    ICON_PUSH,
    ICON_LINE_LEFT,
    ICON_LINE_RIGHT,

    // 위아래로 마주 본 작은 화살표와 속을 채운 세모. 콤보 단추에 쓴다.
    ICON_CHEVRON_BOTH,
    ICON_TRIANGLE,

    // 속이 찬 세모 화살표 (IDE 테마)
    ICON_PLAY_LEFT,
    ICON_PLAY_RIGHT,
    ICON_PLAY_UP,
    ICON_PLAY_DOWN,
    ICON_PLAY_LINE_LEFT,
    ICON_PLAY_LINE_RIGHT,

    ICON_REVEAL,
    ICON_COMPARE,
    ICON_CUT,
    ICON_COPY,
    ICON_PASTE,
    ICON_CLIPBOARD,
    ICON_EDIT,
    ICON_EYE,
    ICON_PALETTE,
    ICON_CPU,
    ICON_MEMORY,
    ICON_DISK,
    ICON_CLOCK,
    ICON_BOLT,
    ICON_MAP,
    ICON_PANEL_LEFT,
    ICON_PANEL_BOTTOM,
    ICON_WINDOW,
    ICON_CLOUD,
    ICON_BOX,
    ICON_TAG,
    ICON_INFO,
    ICON_ZOOM_IN,
    ICON_ZOOM_OUT,
    ICON_PIN,
    ICON_REPORT,
    ICON_TRASH,
    ICON_EXIT,
    ICON_FILTER,
    ICON_LINK,
    ICON_WARNING,
    ICON_RIBBON,
    ICON_COUNT
};

enum IconTone
{
    TONE_NEUTRAL,
    TONE_BLUE,
    TONE_AMBER,
    TONE_GREEN,
    TONE_RED,
    TONE_PURPLE,
    TONE_TEAL,
    TONE_ORANGE,
    TONE_COUNT
};

struct IconShape
{
    // 옅게 칠할 면과, 그 위에 그을 선. 비어 있을 수 있다.
    const char* face;
    const char* line;
    IconTone tone;
};

const IconShape& GetIconShape(IconId icon);
