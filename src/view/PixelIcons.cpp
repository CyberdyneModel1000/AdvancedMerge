// Windows 95 테마에서 쓰는 점 그림 아이콘.
//
// 한 글자가 점 하나이다. 16 줄 x 16 칸이고, 그 시절의 16색만 쓴다.
// 좌우나 위아래만 다른 것은 따로 그리지 않고 뒤집어 쓴다(아래 PixelIcon 의 flip).

#include "PixelIcons.h"

struct PixelIcon
{
    IconId icon;

    // 0 그대로, 1 좌우를 뒤집음, 2 위아래를 뒤집음
    int flip;
    const char* const* rows;
};

static const char* const FILE_ROWS[PIXEL_ICON_SIZE] =
{
    "................",
    "..KKKKKKKK......",
    "..KWWWWWWKK.....",
    "..KWWWWWWKWK....",
    "..KWWWWWWKWWK...",
    "..KWWWWWWKKKKK..",
    "..KWWWWWWWWWWK..",
    "..KWLLLLLLLLWK..",
    "..KWWWWWWWWWWK..",
    "..KWLLLLLLLLWK..",
    "..KWWWWWWWWWWK..",
    "..KWLLLLLLWWWK..",
    "..KWWWWWWWWWWK..",
    "..KWWWWWWWWWWK..",
    "..KKKKKKKKKKKK..",
    "................"
};

static const char* const FOLDER_ROWS[PIXEL_ICON_SIZE] =
{
    "................",
    "................",
    "...OOOO.........",
    "..OYWYYO........",
    ".OYWYWYYOOOOOO..",
    ".OWYWYWYWYWYWOK.",
    ".OYWYWYWYWYWYOK.",
    ".OWYOOOOOOOOOOOO",
    ".OYOYYYYYYYYYYOK",
    ".OWOYYYYYYYYYOK.",
    ".OOYYYYYYYYYYOK.",
    ".OOYYYYYYYYYOK..",
    ".OOOOOOOOOOOOK..",
    "..KKKKKKKKKKKK..",
    "................",
    "................"
};

static const char* const SAVE_ROWS[PIXEL_ICON_SIZE] =
{
    "................",
    ".KKKKKKKKKKKKKK.",
    ".KBKSSSSSSSSKBK.",
    ".KBKSSSSSSSSKKK.",
    ".KBKSSSSSSSSKBK.",
    ".KBKSSSSSSSSKBK.",
    ".KBKSSSSSSSSKBK.",
    ".KBBKKKKKKKKBBK.",
    ".KBBBBBBBBBBBBK.",
    ".KBBKKKKKKKKBBK.",
    ".KBBKKKKKSSKBBK.",
    ".KBBKKKKKSSKBBK.",
    ".KBBKKKKKSSKBBK.",
    "..KKKKKKKKKKKK..",
    "................",
    "................"
};

static const char* const UNDO_ROWS[PIXEL_ICON_SIZE] =
{
    "................",
    "................",
    "....B...........",
    "...BB...........",
    "..BBBBBBBB......",
    ".BBBBBBBBBBB....",
    "..BBBBBBBBBBB...",
    "...BB......BBB..",
    "....B.......BB..",
    "............BB..",
    "............BB..",
    "...........BBB..",
    "..........BBB...",
    ".......BBBBB....",
    ".......BBB......",
    "................"
};

static const char* const ARROW_ROWS[PIXEL_ICON_SIZE] =
{
    "................",
    "................",
    "........KK......",
    "........KNK.....",
    "........KNNK....",
    ".KKKKKKKKNNNK...",
    ".KEEEEEEENNNNK..",
    ".KENNNNNNNNNNNK.",
    ".KNNNNNNNNNNNNK.",
    ".KNNNNNNNNNNNK..",
    ".KKKKKKKKNNNK...",
    "........KNNK....",
    "........KNK.....",
    "........KK......",
    "................",
    "................"
};

static const char* const DOWN_ROWS[PIXEL_ICON_SIZE] =
{
    "................",
    ".....KKKKKK.....",
    ".....KCLLLK.....",
    ".....KCLLLK.....",
    ".....KCLLLK.....",
    ".....KCLLLK.....",
    ".....KCLLLK.....",
    "..KKKKCLLLKKKK..",
    "..KLCLLLLLLLLK..",
    "...KLCLLLLLLK...",
    "....KLLLLLLK....",
    ".....KLLLLK.....",
    "......KLLK......",
    ".......KK.......",
    "................",
    "................"
};

static const char* const LINE_ROWS[PIXEL_ICON_SIZE] =
{
    "................",
    ".GGGGGGG........",
    "................",
    ".GGGGGGG........",
    "................",
    ".KKKKKKKK..KK...",
    ".KYYYYYYK..KNK..",
    ".KYYYYYYKKKKNNK.",
    ".KYYYYYYKNNNNNNK",
    ".KYYYYYYKKKKNNK.",
    ".KKKKKKKK..KNK..",
    "...........KK...",
    ".GGGGGGG........",
    "................",
    ".GGGGGGG........",
    "................"
};

static const char* const LOCK_ROWS[PIXEL_ICON_SIZE] =
{
    "................",
    "......KKKK......",
    ".....KSSSSK.....",
    "....KSKKKKSK....",
    "....KSK..KSK....",
    "....KSK..KSK....",
    "....KSK..KSK....",
    "..KKKKKKKKKKKK..",
    "..KWYYYYYYYYOK..",
    "..KWYYYKKYYYOK..",
    "..KWYYYKKYYYOK..",
    "..KWYYYYKYYYOK..",
    "..KWYYYYKYYYOK..",
    "..KWOOOOOOOOOK..",
    "..KKKKKKKKKKKK..",
    "................"
};

static const char* const UNLOCK_ROWS[PIXEL_ICON_SIZE] =
{
    "......KKKK......",
    ".....KSSSSK.....",
    "....KSKKKKSK....",
    "....KSK..KSK....",
    "....KSK..KKK....",
    "....KSK.........",
    "....KSK.........",
    "..KKKKKKKKKKKK..",
    "..KWYYYYYYYYOK..",
    "..KWYYYKKYYYOK..",
    "..KWYYYKKYYYOK..",
    "..KWYYYYKYYYOK..",
    "..KWYYYYKYYYOK..",
    "..KWOOOOOOOOOK..",
    "..KKKKKKKKKKKK..",
    "................"
};

static const char* const REFRESH_ROWS[PIXEL_ICON_SIZE] =
{
    "................",
    ".....NNNNN..N...",
    "...NNNNNNNNNN...",
    "..NNN.....NNN...",
    "..NN.....NNNN...",
    ".NN.............",
    ".NN.............",
    "................",
    ".............NN.",
    ".............NN.",
    "...NNNN.....NN..",
    "...NNN.....NNN..",
    "...NNNNNNNNNN...",
    "...N..NNNNN.....",
    "................",
    "................"
};

static const char* const SWAP_ROWS[PIXEL_ICON_SIZE] =
{
    "................",
    "..........K.....",
    "..........KK....",
    ".KKKKKKKKKKLK...",
    ".KLLLLLLLLLLLK..",
    ".KKKKKKKKKKLK...",
    "..........KK....",
    "..........K.....",
    ".....K..........",
    "....KK..........",
    "...KRKKKKKKKKKK.",
    "..KRRRRRRRRRRRK.",
    "...KRKKKKKKKKKK.",
    "....KK..........",
    ".....K..........",
    "................"
};

static const char* const SEARCH_ROWS[PIXEL_ICON_SIZE] =
{
    "................",
    "....KKKK........",
    "...KCWCCK.......",
    "..KCWCCCCK......",
    ".KCWCCCCCCK.....",
    ".KCCCCCCCCK.....",
    ".KCCCCCCCWK.....",
    ".KCCCCCCWCK.....",
    "..KCCCCWCK......",
    "...KCCCCKKK.....",
    "....KKKKKYOK....",
    ".........KYOK...",
    "..........KYOK..",
    "...........KYOK.",
    "............KKK.",
    "................"
};

static const char* const GEAR_ROWS[PIXEL_ICON_SIZE] =
{
    "................",
    "......KKKK......",
    "..KK..KSGK..KK..",
    ".KSSKKKSGKKKSSK.",
    ".KSSSSSSSSSSSGK.",
    "..KSSSSSSSSSGK..",
    ".KKSSSKKKKSSGKK.",
    ".KSSSK....KSSGK.",
    ".KSSSK....KSSGK.",
    ".KKSSSKKKKSSGKK.",
    "..KSSSSSSSSSGK..",
    ".KSSSSSSSSSSSGK.",
    ".KSGKKKSGKKKSGK.",
    "..KK..KSGK..KK..",
    "......KKKK......",
    "................"
};

static const char* const MERGE_ROWS[PIXEL_ICON_SIZE] =
{
    "................",
    ".KKKK...........",
    ".KRRK...........",
    ".KRRKK..........",
    ".KKKKPP.........",
    ".....PPP........",
    "......PPP..KKKK.",
    ".......PPPPKNNK.",
    ".......PPPPKNNK.",
    "......PPP..KKKK.",
    ".....PPP........",
    ".KKKKPP.........",
    ".KLLKK..........",
    ".KLLK...........",
    ".KKKK...........",
    "................"
};

static const char* const BRANCH_ROWS[PIXEL_ICON_SIZE] =
{
    "................",
    "..KKKK..........",
    "..KRRK....KKKK..",
    "..KRRK....KLLK..",
    "..KKKK....KLLK..",
    "...KK.....KKKK..",
    "...KK......KK...",
    "...KK.....KK....",
    "...KK....KK.....",
    "...KKKKKKK......",
    "...KKKKKK.......",
    "..KKKK..........",
    "..KNNK..........",
    "..KNNK..........",
    "..KKKK..........",
    "................"
};

static const char* const LIST_ROWS[PIXEL_ICON_SIZE] =
{
    "................",
    "................",
    "..LL..KKKKKKKK..",
    "..LL............",
    "................",
    "................",
    "..RR..KKKKKKKK..",
    "..RR............",
    "................",
    "................",
    "..NN..KKKKKKKK..",
    "..NN............",
    "................",
    "................",
    "................",
    "................"
};

static const char* const PULL_ROWS[PIXEL_ICON_SIZE] =
{
    "......KKKK......",
    "......KNNK......",
    "......KNNK......",
    "......KNNK......",
    "...KKKKNNKKKK...",
    "....KNNNNNNK....",
    ".....KNNNNK.....",
    "......KNNK......",
    ".......KK.......",
    ".KKKKKKKKKKKKKK.",
    ".KWWWWWWWWWWWGK.",
    ".KWSSSSSSSSSSGK.",
    ".KWSSSSSSSNNSGK.",
    ".KGGGGGGGGGGGGK.",
    ".KKKKKKKKKKKKKK.",
    "................"
};

static const char* const PUSH_ROWS[PIXEL_ICON_SIZE] =
{
    ".......KK.......",
    "......KRRK......",
    ".....KRRRRK.....",
    "....KRRRRRRK....",
    "...KKKKRRKKKK...",
    "......KRRK......",
    "......KRRK......",
    "......KRRK......",
    "......KKKK......",
    ".KKKKKKKKKKKKKK.",
    ".KWWWWWWWWWWWGK.",
    ".KWSSSSSSSSSSGK.",
    ".KWSSSSSSSNNSGK.",
    ".KGGGGGGGGGGGGK.",
    ".KKKKKKKKKKKKKK.",
    "................"
};

static const char* const REVEAL_ROWS[PIXEL_ICON_SIZE] =
{
    "..........KKK...",
    ".........K...K.K",
    "..............KK",
    "...OOOO......KKK",
    "..OYWYYO........",
    ".OYWYWYYOOOOOO..",
    ".OWYWYWYWYWYWOK.",
    ".OYWYWYWYWYWYOK.",
    ".OWYOOOOOOOOOOOO",
    ".OYOYYYYYYYYYYOK",
    ".OWOYYYYYYYYYOK.",
    ".OOYYYYYYYYYYOK.",
    ".OOOOOOOOOOOOOK.",
    "..KKKKKKKKKKKKK.",
    "................",
    "................"
};

static const char* const COMPARE_ROWS[PIXEL_ICON_SIZE] =
{
    "................",
    ".KKKKKK..KKKKKK.",
    ".KWWWWK..KWWWWK.",
    ".KLLLWK..KLLLWK.",
    ".KWWWWK..KWWWWK.",
    ".KRRRRK..KNNNNK.",
    ".KWWWWK..KWWWWK.",
    ".KLLWWK..KLLWWK.",
    ".KWWWWK..KWWWWK.",
    ".KLLLWK..KNNNNK.",
    ".KWWWWK..KWWWWK.",
    ".KLLLWK..KLLLWK.",
    ".KWWWWK..KWWWWK.",
    ".KKKKKK..KKKKKK.",
    "................",
    "................"
};

static const char* const CUT_ROWS[PIXEL_ICON_SIZE] =
{
    "................",
    "....K......K....",
    "....K......K....",
    "....KK....KK....",
    ".....K....K.....",
    ".....KK..KK.....",
    "......KKKK......",
    ".......KK.......",
    "......BBBB......",
    ".....BB..BBB....",
    "...BBBB..B..B...",
    "..B..B...B..B...",
    "..B..B...B..B...",
    "..B..B....BB....",
    "...BB...........",
    "................"
};

static const char* const COPY_ROWS[PIXEL_ICON_SIZE] =
{
    "................",
    ".KKKKKKK........",
    ".KWWWWWKK.......",
    ".KWLLLWKWK......",
    ".KWWWWBBBBBBB...",
    ".KWLLLBWWWWWBB..",
    ".KWWWWBWLLLWBWB.",
    ".KWLLLBWWWWWBBBB",
    ".KWWWWBWLLLLLWWB",
    ".KWLLLBWWWWWWWWB",
    ".KWWWWBWLLLLLLWB",
    ".KKKKKBWWWWWWWWB",
    "......BWLLLLLLWB",
    "......BWWWWWWWWB",
    "......BBBBBBBBBB",
    "................"
};

static const char* const PASTE_ROWS[PIXEL_ICON_SIZE] =
{
    "................",
    "......KKKK......",
    ".KKKKKYYYYKKKKK.",
    ".KOOKYYKKYYKOOK.",
    ".KOKSSSSSSSSKOK.",
    ".KOKKKKKKKKKKOK.",
    ".KOOOOOBBBBBBB..",
    ".KOOOOOBWWWWWBB.",
    ".KOOOOOBWLLLWBWB",
    ".KOOOOOBWWWWWBBB",
    ".KOOOOOBWLLLLLWB",
    ".KOOOOOBWWWWWWWB",
    ".KOOOOOBWLLLLLWB",
    ".KKKKKKBWWWWWWWB",
    ".......BBBBBBBBB",
    "................"
};

static const char* const EDIT_ROWS[PIXEL_ICON_SIZE] =
{
    "................",
    "...........KK...",
    "..........KRRK..",
    ".........KSKRRK.",
    "........KYYSKRK.",
    ".......KYYYYSK..",
    "......KYYYYOK...",
    ".....KYYYYOK....",
    "....KYYYYOK.....",
    "...KYYYYOK......",
    "..KWYYYOK.......",
    "..KWWYOK........",
    ".KKWWKK.........",
    ".KKKK...........",
    ".KK.............",
    "................"
};

static const char* const CPU_ROWS[PIXEL_ICON_SIZE] =
{
    "................",
    "....K.K.K.K.....",
    "....S.S.S.S.....",
    "...KKKKKKKKK....",
    ".KSKGGGGGGGKSK..",
    "...KGKKKKKGK....",
    ".KSKGKGGGKGKSK..",
    "...KGKGWGKGK....",
    ".KSKGKGGGKGKSK..",
    "...KGKKKKKGK....",
    ".KSKGGGGGGGKSK..",
    "...KKKKKKKKK....",
    "....S.S.S.S.....",
    "....K.K.K.K.....",
    "................",
    "................"
};

static const char* const MEMORY_ROWS[PIXEL_ICON_SIZE] =
{
    "................",
    "................",
    "................",
    "................",
    "KKKKKKKKKKKKKKKK",
    "KNNNNNNNNNNNNNNK",
    "KNKKKNKKKNKKKNNK",
    "KNKGKNKGKNKGKNNK",
    "KNKGKNKGKNKGKNNK",
    "KNKKKNKKKNKKKNNK",
    "KNNNNNNNNNNNNNNK",
    "KKKKKKKKKKKKKKKK",
    ".YKYKYKYKYKYKYK.",
    "................",
    "................",
    "................"
};

static const char* const DISK_ROWS[PIXEL_ICON_SIZE] =
{
    "................",
    "................",
    "................",
    "..KKKKKKKKKKKK..",
    ".KWWWWWWWWWWWGK.",
    ".KWSSSSSSSSSSGK.",
    "KKKKKKKKKKKKKKKK",
    "KWWWWWWWWWWWWWGK",
    "KWSSSSSSSSSSSSGK",
    "KWSKKKKKKSSNNSGK",
    "KWSSSSSSSSSSSSGK",
    "KGGGGGGGGGGGGGGK",
    "KKKKKKKKKKKKKKKK",
    "................",
    "................",
    "................"
};

static const char* const CLOCK_ROWS[PIXEL_ICON_SIZE] =
{
    "................",
    ".....KKKKKK.....",
    "...KKWWKKWWKK...",
    "..KWWWWWWWWWWK..",
    "..KWWWWKKWWWWK..",
    ".KWWWWWKKWWWWWK.",
    ".KWWWWWKKWWWWWK.",
    ".KKWWWWKKWWWWKK.",
    ".KKWWWWKKKKWWKK.",
    ".KWWWWWWKKKWWWK.",
    ".KWWWWWWWWWWWWK.",
    "..KWWWWWWWWWWK..",
    "..KWWWWWWWWWWK..",
    "...KKWWKKWWKK...",
    ".....KKKKKK.....",
    "................"
};

static const char* const TRASH_ROWS[PIXEL_ICON_SIZE] =
{
    "................",
    "......KKKK......",
    "..KKKKKSSKKKKK..",
    "..KWSSSSSSSSGK..",
    "..KKKKKKKKKKKK..",
    "...KWSKSSKSGK...",
    "...KWSKSSKSGK...",
    "...KWSKSSKSGK...",
    "...KWSKSSKSGK...",
    "...KWSKSSKSGK...",
    "...KWSKSSKSGK...",
    "...KWSKSSKSGK...",
    "...KWSSSSSSGK...",
    "...KKKKKKKKKK...",
    "................",
    "................"
};

static const char* const BOX_ROWS[PIXEL_ICON_SIZE] =
{
    "................",
    "................",
    ".KKKKKKKKKKKKKK.",
    ".KYYYYYYYYYYYOK.",
    ".KYOOOOOOOOOOOK.",
    ".KKKKKKKKKKKKKK.",
    "..KYYYYYYYYYOK..",
    "..KYYYKKKKYYOK..",
    "..KYYYYYYYYYOK..",
    "..KYYYYYYYYYOK..",
    "..KYYYYYYYYYOK..",
    "..KOOOOOOOOOOK..",
    "..KKKKKKKKKKKK..",
    "................",
    "................",
    "................"
};

static const char* const PLUS_ROWS[PIXEL_ICON_SIZE] =
{
    "................",
    "................",
    "......KKKK......",
    "......KNNK......",
    "......KNNK......",
    "......KNNK......",
    "..KKKKKNNKKKKK..",
    "..KNNNNNNNNNNK..",
    "..KNNNNNNNNNNK..",
    "..KKKKKNNKKKKK..",
    "......KNNK......",
    "......KNNK......",
    "......KNNK......",
    "......KKKK......",
    "................",
    "................"
};

static const char* const REPORT_ROWS[PIXEL_ICON_SIZE] =
{
    "................",
    ".KKKKKKKKKKKKKK.",
    ".KWWWWWWWWWWWWK.",
    ".KWWWWWWWWWRRWK.",
    ".KWWWWWWWWWRRWK.",
    ".KWWWWNNWWWRRWK.",
    ".KWWWWNNWWWRRWK.",
    ".KWLLWNNWWWRRWK.",
    ".KWLLWNNWYYRRWK.",
    ".KWLLWNNWYYRRWK.",
    ".KWLLWNNWYYRRWK.",
    ".KWKKKKKKKKKKWK.",
    ".KWWWWWWWWWWWWK.",
    ".KKKKKKKKKKKKKK.",
    "................",
    "................"
};

static const char* const WARNING_ROWS[PIXEL_ICON_SIZE] =
{
    "................",
    ".......KK.......",
    "......KYYK......",
    "......KYYK......",
    ".....KYYYYK.....",
    ".....KYKKYK.....",
    "....KYYKKYYK....",
    "....KYYKKYYK....",
    "...KYYYKKYYYK...",
    "...KYYYKKYYYK...",
    "..KYYYYYYYYYYK..",
    "..KYYYYKKYYYYK..",
    ".KYYYYYKKYYYYYK.",
    ".KYYYYYYYYYYYYK.",
    ".KKKKKKKKKKKKKK.",
    "................"
};

static const char* const INFO_ROWS[PIXEL_ICON_SIZE] =
{
    "................",
    ".....KKKKKK.....",
    "...KKWWWWWWKK...",
    "..KWWWWLLWWWWK..",
    "..KWWWWLLWWWWK..",
    ".KWWWWWWWWWWWWK.",
    ".KWWWWLLLWWWWWK.",
    ".KWWWWWLLWWWWWK.",
    ".KWWWWWLLWWWWWK.",
    "..KWWWWLLWWWWK..",
    "..KWWWLLLLWWWK..",
    "...KKWWWWWWKK...",
    ".....KKKWWK.....",
    "........KWK.....",
    ".........KK.....",
    "................"
};

static const PixelIcon ICONS[] =
{
    { ICON_FILE, 0, FILE_ROWS },
    { ICON_FOLDER, 0, FOLDER_ROWS },
    { ICON_SAVE, 0, SAVE_ROWS },
    { ICON_UNDO, 0, UNDO_ROWS },
    { ICON_REDO, 1, UNDO_ROWS },
    { ICON_RIGHT, 0, ARROW_ROWS },
    { ICON_LEFT, 1, ARROW_ROWS },
    { ICON_DOWN, 0, DOWN_ROWS },
    { ICON_UP, 2, DOWN_ROWS },
    { ICON_LINE_RIGHT, 0, LINE_ROWS },
    { ICON_LINE_LEFT, 1, LINE_ROWS },
    { ICON_LOCK, 0, LOCK_ROWS },
    { ICON_UNLOCK, 0, UNLOCK_ROWS },
    { ICON_REFRESH, 0, REFRESH_ROWS },
    { ICON_SWAP, 0, SWAP_ROWS },
    { ICON_SEARCH, 0, SEARCH_ROWS },
    { ICON_ZOOM_IN, 0, SEARCH_ROWS },
    { ICON_ZOOM_OUT, 0, SEARCH_ROWS },
    { ICON_GEAR, 0, GEAR_ROWS },
    { ICON_MERGE, 0, MERGE_ROWS },
    { ICON_BRANCH, 0, BRANCH_ROWS },
    { ICON_LIST, 0, LIST_ROWS },
    { ICON_PULL, 0, PULL_ROWS },
    { ICON_PUSH, 0, PUSH_ROWS },
    { ICON_REVEAL, 0, REVEAL_ROWS },
    { ICON_COMPARE, 0, COMPARE_ROWS },
    { ICON_CUT, 0, CUT_ROWS },
    { ICON_COPY, 0, COPY_ROWS },
    { ICON_PASTE, 0, PASTE_ROWS },
    { ICON_CLIPBOARD, 0, PASTE_ROWS },
    { ICON_EDIT, 0, EDIT_ROWS },
    { ICON_CPU, 0, CPU_ROWS },
    { ICON_MEMORY, 0, MEMORY_ROWS },
    { ICON_DISK, 0, DISK_ROWS },
    { ICON_CLOCK, 0, CLOCK_ROWS },
    { ICON_TRASH, 0, TRASH_ROWS },
    { ICON_BOX, 0, BOX_ROWS },
    { ICON_PLUS, 0, PLUS_ROWS },
    { ICON_REPORT, 0, REPORT_ROWS },
    { ICON_WARNING, 0, WARNING_ROWS },
    { ICON_INFO, 0, INFO_ROWS }
};

static UINT32 GetPixelColor(char code)
{
    const UINT32 OPAQUE_BLACK = 0xFF000000;

    switch (code)
    {
    case 'K':
        return OPAQUE_BLACK;
    case 'W':
        return 0xFFFFFFFF;
    case 'G':
        return 0xFF808080;
    case 'S':
        return 0xFFC0C0C0;
    case 'Y':
        return 0xFFFFFF00;
    case 'O':
        return 0xFF808000;
    case 'B':
        return 0xFF000080;
    case 'L':
        return 0xFF0000FF;
    case 'C':
        return 0xFF00FFFF;
    case 'R':
        return 0xFFFF0000;
    case 'N':
        return 0xFF008000;
    case 'E':
        return 0xFF00FF00;
    case 'P':
        return 0xFF800080;
    default:
        return 0;
    }
}

bool GetPixelIcon(IconId icon, int size, std::vector<UINT32>& pixels)
{
    const PixelIcon* found = nullptr;

    for (const PixelIcon& item : ICONS)
    {
        if (item.icon == icon)
        {
            found = &item;
        }
    }
    if (found == nullptr)
    {
        return false;
    }

    // 화면 배율이 달라도 흐려지지 않게 가장 가까운 점을 그대로 가져온다
    pixels.assign(size * size, 0);
    for (int y = 0; y < size; ++y)
    {
        for (int x = 0; x < size; ++x)
        {
            int column = x * PIXEL_ICON_SIZE / size;
            int row = y * PIXEL_ICON_SIZE / size;
            if (found->flip == 1)
            {
                column = PIXEL_ICON_SIZE - 1 - column;
            }
            if (found->flip == 2)
            {
                row = PIXEL_ICON_SIZE - 1 - row;
            }
            pixels[y * size + x] = GetPixelColor(found->rows[row][column]);
        }
    }
    return true;
}
