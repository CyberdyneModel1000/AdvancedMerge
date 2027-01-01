// 기본으로 제공하는 테마 모음.
// 하나를 더하려면 Make 함수를 만들고 맨 아래 목록에 넣는다.

#include "Theme.h"

#include <algorithm>

// Visual Studio 계열의 어두운 화면. 각진 모서리, 테두리 없는 단추, 파란 상태 줄
static Theme MakeIdeDark()
{
    Theme t;

    t.name = L"IDE 다크";
    t.iconStyle = ICON_STYLE_STUDIO;
    t.desk = 0x181818;
    t.side = 0x1F1F1F;
    t.selectBack = 0x04395E;
    t.codeFont = L"Cascadia Mono";
    t.dark = true;
    t.flatButton = true;
    t.corner = 0.0f;
    t.fontSize = 13.5f;
    t.lineHeight = 21.0f;
    t.background = 0x1E1E1E;
    t.bar = 0x252526;
    t.panel = 0x1F1F1F;
    t.text = 0xDCDCDC;
    t.muted = 0xA0A0A0;
    t.border = 0x3C3C3C;
    t.accent = 0x3794FF;
    t.accentText = 0xFFFFFF;
    t.gap = 0x2D2D30;
    t.keyword = 0x569CD6;
    t.control = 0xD8A0DF;
    t.type = 0x4EC9B0;
    t.string = 0xD69D85;
    t.comment = 0x57A64A;
    t.number = 0xB5CEA8;
    t.preprocessor = 0x9B9B9B;
    t.function = 0xDCDCAA;
    t.macro = 0xBEB7FF;
    t.lineNumber = 0x6E7681;
    t.toolBack = 0x1F1F1F;
    t.statusBack = 0x007ACC;
    t.statusText = 0xFFFFFF;
    t.busyBack = 0x68217A;
    t.hoverBack = 0x3D3D3D;
    t.checkedBack = 0x3D3D3D;
    t.checkedEdge = 0x8F7EE7;
    t.lineColor[DIFF_COLOR_ADDED] = 0x1B3347;
    t.lineColor[DIFF_COLOR_REMOVED] = 0x45261E;
    t.lineColor[DIFF_COLOR_MODIFIED] = 0x3A3418;
    t.lineColor[DIFF_COLOR_MINOR] = 0x29292C;
    t.wordColor[DIFF_COLOR_ADDED] = 0x264F78;
    t.wordColor[DIFF_COLOR_REMOVED] = 0x7D3B2A;
    t.wordColor[DIFF_COLOR_MODIFIED] = 0x6B5A1E;
    t.wordColor[DIFF_COLOR_MINOR] = 0x3F3F46;
    return t;
}

// Visual Studio 계열의 밝은 화면
static Theme MakeIdeLight()
{
    Theme t;

    t.name = L"IDE 라이트";
    t.iconStyle = ICON_STYLE_STUDIO;
    t.desk = 0xE4E4EA;
    t.side = 0xF6F6F9;
    t.selectBack = 0xCCE8FF;
    t.codeFont = L"Cascadia Mono";
    t.flatButton = true;
    t.corner = 0.0f;
    t.fontSize = 13.5f;
    t.lineHeight = 21.0f;
    t.background = 0xFFFFFF;
    t.bar = 0xF5F5F5;
    t.panel = 0xEEEEF2;
    t.text = 0x1E1E1E;
    t.muted = 0x5C5C5C;
    t.border = 0xCCCEDB;
    t.accent = 0x005FB8;
    t.accentText = 0xFFFFFF;
    t.gap = 0xE7E8EC;
    t.keyword = 0x0000FF;
    t.control = 0x8F08C4;
    t.type = 0x2B91AF;
    t.string = 0xA31515;
    t.comment = 0x008000;
    t.number = 0x098658;
    t.preprocessor = 0x808080;
    t.function = 0x74531F;
    t.macro = 0x6F008A;
    t.lineNumber = 0x2B91AF;
    t.toolBack = 0xEEEEF2;
    t.statusBack = 0x007ACC;
    t.statusText = 0xFFFFFF;
    t.busyBack = 0x68217A;
    t.hoverBack = 0xC9DEF5;
    t.checkedBack = 0xE7E8EC;
    t.checkedEdge = 0x6750C4;
    t.lineColor[DIFF_COLOR_ADDED] = 0xE1EFFC;
    t.lineColor[DIFF_COLOR_REMOVED] = 0xFDEBE3;
    t.lineColor[DIFF_COLOR_MODIFIED] = 0xFFF8DC;
    t.lineColor[DIFF_COLOR_MINOR] = 0xF3F3F5;
    t.wordColor[DIFF_COLOR_ADDED] = 0xADD6FF;
    t.wordColor[DIFF_COLOR_REMOVED] = 0xF7C4AE;
    t.wordColor[DIFF_COLOR_MODIFIED] = 0xF3DF8E;
    t.wordColor[DIFF_COLOR_MINOR] = 0xDADBE2;
    return t;
}

// 둥근 모서리와 옅은 단추를 쓰는 macOS 느낌의 어두운 화면
static Theme MakeMacDark()
{
    Theme t;

    t.name = L"macOS 다크";
    t.iconStyle = ICON_STYLE_MAC;
    t.desk = 0x232325;
    t.side = 0x2C2C2F;
    t.selectBack = 0x0A5FCC;
    t.selectText = 0xFFFFFF;
    t.dark = true;
    t.flatButton = true;
    t.captionStyle = CAPTION_MAC;
    t.captionBold = true;
    t.corner = 7.0f;
    t.lineHeight = 21.0f;
    t.background = 0x1E1E1E;
    t.bar = 0x2A2A2C;
    t.panel = 0x262628;
    t.text = 0xE4E4E6;
    t.muted = 0x98989D;
    t.border = 0x3A3A3C;
    t.accent = 0x0A84FF;
    t.accentText = 0xFFFFFF;
    t.gap = 0x2C2C2E;
    t.keyword = 0xFC5FA3;
    t.type = 0x9EF1DD;
    t.string = 0xFC6A5D;
    t.comment = 0x7F8C98;
    t.number = 0xD0BF69;
    t.preprocessor = 0xFD8F3F;
    t.function = 0x67B7A4;
    t.macro = 0xFD8F3F;
    t.lineNumber = 0x6E6E73;
    t.toolBack = 0x2D2D2F;
    t.buttonBack = 0x3A3A3C;
    t.hoverBack = 0x48484A;
    t.checkedBack = 0x636366;
    t.checkedEdge = 0x636366;
    t.lineColor[DIFF_COLOR_ADDED] = 0x17324D;
    t.lineColor[DIFF_COLOR_REMOVED] = 0x4A2622;
    t.lineColor[DIFF_COLOR_MODIFIED] = 0x3D3517;
    t.lineColor[DIFF_COLOR_MINOR] = 0x29292B;
    t.wordColor[DIFF_COLOR_ADDED] = 0x1F5C94;
    t.wordColor[DIFF_COLOR_REMOVED] = 0x8A3B33;
    t.wordColor[DIFF_COLOR_MODIFIED] = 0x70601F;
    t.wordColor[DIFF_COLOR_MINOR] = 0x444446;
    return t;
}

// macOS 느낌의 밝은 화면. 고른 단추는 흰 바탕으로 떠 보인다
static Theme MakeMacLight()
{
    Theme t;

    t.name = L"macOS 라이트";
    t.iconStyle = ICON_STYLE_MAC;
    t.desk = 0xE9E9EC;
    t.side = 0xF1F1F4;
    t.selectBack = 0x2B7BF3;
    t.selectText = 0xFFFFFF;
    t.flatButton = true;
    t.captionStyle = CAPTION_MAC;
    t.captionBold = true;
    t.corner = 7.0f;
    t.lineHeight = 21.0f;
    t.background = 0xFFFFFF;
    t.bar = 0xF6F6F6;
    t.panel = 0xF9F9FA;
    t.text = 0x1D1D1F;
    t.muted = 0x6E6E73;
    t.border = 0xD9D9DE;
    t.accent = 0x007AFF;
    t.accentText = 0xFFFFFF;
    t.gap = 0xEBEBEE;
    t.keyword = 0x9B2393;
    t.type = 0x0B4F79;
    t.string = 0xC41A16;
    t.comment = 0x5D6C79;
    t.number = 0x1C00CF;
    t.preprocessor = 0x643820;
    t.function = 0x326D74;
    t.macro = 0x643820;
    t.lineNumber = 0xA1A1A6;
    t.toolBack = 0xF2F2F4;
    t.buttonBack = 0xE5E5EA;
    t.hoverBack = 0xDADAE0;
    t.checkedBack = 0xFFFFFF;
    t.checkedEdge = 0xC7C7CC;
    t.lineColor[DIFF_COLOR_ADDED] = 0xE2F0FF;
    t.lineColor[DIFF_COLOR_REMOVED] = 0xFFE9E5;
    t.lineColor[DIFF_COLOR_MODIFIED] = 0xFFF7D6;
    t.lineColor[DIFF_COLOR_MINOR] = 0xF4F4F6;
    t.wordColor[DIFF_COLOR_ADDED] = 0xA8D3FF;
    t.wordColor[DIFF_COLOR_REMOVED] = 0xFFBDB3;
    t.wordColor[DIFF_COLOR_MODIFIED] = 0xF7DF85;
    t.wordColor[DIFF_COLOR_MINOR] = 0xDCDCE1;
    return t;
}

// Windows 11 설정 화면 느낌의 어두운 화면
static Theme MakeWin11Dark()
{
    Theme t;

    t.name = L"Windows 11 다크";
    t.iconStyle = ICON_STYLE_FLUENT;
    t.desk = 0x1A1A1A;
    t.selectBack = 0x3A3A3A;
    t.codeFont = L"Cascadia Mono";
    t.dark = true;
    t.corner = 4.0f;
    t.lineHeight = 21.0f;
    t.background = 0x1F1F1F;
    t.bar = 0x202020;
    t.panel = 0x272727;
    t.text = 0xF3F3F3;
    t.muted = 0xB0B0B0;
    t.border = 0x3A3A3A;
    t.accent = 0x60CDFF;
    t.accentText = 0x000000;
    t.gap = 0x2D2D2D;
    t.keyword = 0x569CD6;
    t.control = 0xC586C0;
    t.type = 0x4EC9B0;
    t.string = 0xCE9178;
    t.comment = 0x6A9955;
    t.number = 0xB5CEA8;
    t.preprocessor = 0xC586C0;
    t.function = 0xDCDCAA;
    t.macro = 0x4FC1FF;
    t.lineNumber = 0x858585;
    t.toolBack = 0x202020;
    t.buttonBack = 0x2D2D2D;
    t.buttonEdge = 0x383838;
    t.hoverBack = 0x343434;
    t.checkedBack = 0x60CDFF;
    t.checkedEdge = 0x60CDFF;
    t.checkedText = 0x000000;
    t.lineColor[DIFF_COLOR_ADDED] = 0x17344A;
    t.lineColor[DIFF_COLOR_REMOVED] = 0x45271F;
    t.lineColor[DIFF_COLOR_MODIFIED] = 0x3B3518;
    t.lineColor[DIFF_COLOR_MINOR] = 0x2A2A2A;
    t.wordColor[DIFF_COLOR_ADDED] = 0x1F5F87;
    t.wordColor[DIFF_COLOR_REMOVED] = 0x80402C;
    t.wordColor[DIFF_COLOR_MODIFIED] = 0x6E5E1F;
    t.wordColor[DIFF_COLOR_MINOR] = 0x444444;
    return t;
}

// Windows 11 설정 화면 느낌의 밝은 화면
static Theme MakeWin11Light()
{
    Theme t;

    t.name = L"Windows 11 라이트";
    t.iconStyle = ICON_STYLE_FLUENT;
    t.desk = 0xEBEEF3;
    t.selectBack = 0xEAEAEA;
    t.codeFont = L"Cascadia Mono";
    t.corner = 4.0f;
    t.lineHeight = 21.0f;
    t.background = 0xFFFFFF;
    t.bar = 0xF3F3F3;
    t.panel = 0xF9F9F9;
    t.text = 0x1B1B1B;
    t.muted = 0x5F5F5F;
    t.border = 0xE0E0E0;
    t.accent = 0x005FB8;
    t.accentText = 0xFFFFFF;
    t.gap = 0xEBEBEB;
    t.keyword = 0x0000FF;
    t.control = 0xAF00DB;
    t.type = 0x267F99;
    t.string = 0xA31515;
    t.comment = 0x008000;
    t.number = 0x098658;
    t.preprocessor = 0xAF00DB;
    t.function = 0x795E26;
    t.macro = 0x0070C1;
    t.lineNumber = 0x237893;
    t.toolBack = 0xF3F3F3;
    t.buttonBack = 0xFDFDFD;
    t.buttonEdge = 0xDDDDDD;
    t.hoverBack = 0xF0F0F0;
    t.checkedBack = 0x005FB8;
    t.checkedEdge = 0x005FB8;
    t.checkedText = 0xFFFFFF;
    t.lineColor[DIFF_COLOR_ADDED] = 0xE0EFFB;
    t.lineColor[DIFF_COLOR_REMOVED] = 0xFDEAE2;
    t.lineColor[DIFF_COLOR_MODIFIED] = 0xFFF7D9;
    t.lineColor[DIFF_COLOR_MINOR] = 0xF4F4F4;
    t.wordColor[DIFF_COLOR_ADDED] = 0xA6D2F7;
    t.wordColor[DIFF_COLOR_REMOVED] = 0xF8C3A9;
    t.wordColor[DIFF_COLOR_MODIFIED] = 0xF4DD84;
    t.wordColor[DIFF_COLOR_MINOR] = 0xDCDCDC;
    return t;
}

static Theme MakeLight()
{
    Theme t;

    t.name = L"밝은 기본";
    t.background = 0xFFFFFF;
    t.bar = 0xF4F6F8;
    t.panel = 0xFAFBFC;
    t.text = 0x1C2430;
    t.muted = 0x566070;
    t.border = 0xD9DEE5;
    t.accent = 0x1F5FBF;
    t.accentText = 0xFFFFFF;
    t.gap = 0xE4E8ED;
    t.keyword = 0x0B4F9E;
    t.string = 0x8A3B12;
    t.comment = 0x5A6B5E;
    t.number = 0x6A3FA0;
    t.lineColor[DIFF_COLOR_ADDED] = 0xE3F0FB;
    t.lineColor[DIFF_COLOR_REMOVED] = 0xFCEBDD;
    t.lineColor[DIFF_COLOR_MODIFIED] = 0xFFF6D6;
    t.lineColor[DIFF_COLOR_MINOR] = 0xF3F4F5;
    t.wordColor[DIFF_COLOR_ADDED] = 0xA9D1F5;
    t.wordColor[DIFF_COLOR_REMOVED] = 0xF7C49A;
    t.wordColor[DIFF_COLOR_MODIFIED] = 0xF5DC83;
    t.wordColor[DIFF_COLOR_MINOR] = 0xDCDFE2;
    return t;
}

static Theme MakeDark()
{
    Theme t;

    t.name = L"어두운 기본";
    t.dark = true;
    t.background = 0x14181E;
    t.bar = 0x1C222A;
    t.panel = 0x181D24;
    t.text = 0xDCE3EC;
    t.muted = 0x9AA6B5;
    t.border = 0x2E3742;
    t.accent = 0x6FB1F2;
    t.accentText = 0x0E141B;
    t.gap = 0x262D37;
    t.keyword = 0x8CC4FF;
    t.string = 0xF2B48A;
    t.comment = 0x93A598;
    t.number = 0xC7AEF5;
    t.lineColor[DIFF_COLOR_ADDED] = 0x16304A;
    t.lineColor[DIFF_COLOR_REMOVED] = 0x43291A;
    t.lineColor[DIFF_COLOR_MODIFIED] = 0x3B3417;
    t.lineColor[DIFF_COLOR_MINOR] = 0x24272B;
    t.wordColor[DIFF_COLOR_ADDED] = 0x24598A;
    t.wordColor[DIFF_COLOR_REMOVED] = 0x85491F;
    t.wordColor[DIFF_COLOR_MODIFIED] = 0x75651D;
    t.wordColor[DIFF_COLOR_MINOR] = 0x3B4046;
    return t;
}

static Theme MakeBlack()
{
    Theme t = MakeDark();

    t.name = L"완전한 검정";
    t.outline = true;
    t.corner = 2.0f;
    t.background = 0x000000;
    t.bar = 0x0A0A0A;
    t.panel = 0x060606;
    t.text = 0xE8E8E8;
    t.muted = 0xA0A0A0;
    t.border = 0x2A2A2A;
    t.accent = 0xFFB454;
    t.accentText = 0x201200;
    t.gap = 0x202020;
    return t;
}

static Theme MakeHighContrast()
{
    Theme t = MakeDark();

    t.name = L"고대비";
    t.plainIcon = true;
    t.corner = 0.0f;
    t.fontSize = 14.0f;
    t.lineHeight = 22.0f;
    t.background = 0x000000;
    t.bar = 0x000000;
    t.panel = 0x000000;
    t.text = 0xFFFFFF;
    t.muted = 0xFFFFFF;
    t.border = 0xFFFFFF;
    t.accent = 0xFFFF00;
    t.accentText = 0x000000;
    t.gap = 0x404040;
    t.keyword = 0x7FE7FF;
    t.string = 0xFFC48A;
    t.comment = 0xB7F0B7;
    t.number = 0xE3C8FF;
    t.lineColor[DIFF_COLOR_ADDED] = 0x003A5C;
    t.lineColor[DIFF_COLOR_REMOVED] = 0x5C2400;
    t.lineColor[DIFF_COLOR_MODIFIED] = 0x4A4200;
    t.lineColor[DIFF_COLOR_MINOR] = 0x222222;
    t.wordColor[DIFF_COLOR_ADDED] = 0x0078B8;
    t.wordColor[DIFF_COLOR_REMOVED] = 0xB34700;
    t.wordColor[DIFF_COLOR_MODIFIED] = 0x857600;
    t.wordColor[DIFF_COLOR_MINOR] = 0x555555;
    return t;
}

static Theme MakeColorBlind()
{
    Theme t = MakeLight();

    t.name = L"색각 대응";
    t.accent = 0x0F4C81;
    t.lineColor[DIFF_COLOR_ADDED] = 0xD6EAFB;
    t.lineColor[DIFF_COLOR_REMOVED] = 0xFFE3C7;
    t.lineColor[DIFF_COLOR_MODIFIED] = 0xECECEC;
    t.wordColor[DIFF_COLOR_ADDED] = 0x6DB1EA;
    t.wordColor[DIFF_COLOR_REMOVED] = 0xF09A45;
    t.wordColor[DIFF_COLOR_MODIFIED] = 0xBDBDBD;
    return t;
}

static Theme MakeMono()
{
    Theme t = MakeLight();

    t.name = L"흑백";
    t.plainIcon = true;
    t.accent = 0x1C2430;
    t.bar = 0xF2F2F2;
    t.keyword = 0x1C2430;
    t.string = 0x1C2430;
    t.number = 0x1C2430;
    t.comment = 0x5C626B;
    for (int i = 0; i < DIFF_COLOR_COUNT; ++i)
    {
        t.lineColor[i] = 0xFFFFFF;
        t.wordColor[i] = 0xC9CED6;
    }
    return t;
}

static Theme MakeAmber()
{
    Theme t = MakeDark();

    t.name = L"호박색 단말기";
    t.plainIcon = true;
    t.selectBack = 0x5A3F12;
    t.corner = 0.0f;
    t.background = 0x17110A;
    t.bar = 0x1F170D;
    t.panel = 0x1B140B;
    t.text = 0xFFC46B;
    t.muted = 0xC08F48;
    t.border = 0x4A3718;
    t.accent = 0xFFD58F;
    t.accentText = 0x17110A;
    t.gap = 0x33260F;
    t.keyword = 0xFFE0A8;
    t.string = 0xFF9F5A;
    t.comment = 0xBC9A62;
    t.number = 0xFFD06A;
    t.lineColor[DIFF_COLOR_ADDED] = 0x33270F;
    t.lineColor[DIFF_COLOR_REMOVED] = 0x3D1C0C;
    t.lineColor[DIFF_COLOR_MODIFIED] = 0x2B2412;
    t.lineColor[DIFF_COLOR_MINOR] = 0x211A10;
    t.wordColor[DIFF_COLOR_ADDED] = 0x6B4E14;
    t.wordColor[DIFF_COLOR_REMOVED] = 0x7D3816;
    t.wordColor[DIFF_COLOR_MODIFIED] = 0x5E4C1E;
    t.wordColor[DIFF_COLOR_MINOR] = 0x3E311C;
    return t;
}

static Theme MakeBlueprint()
{
    Theme t = MakeDark();

    t.name = L"청사진";
    t.plainIcon = true;
    t.selectBack = 0x1F6CA6;
    t.corner = 0.0f;
    t.background = 0x0E3A5F;
    t.bar = 0x0B3152;
    t.panel = 0x0C3557;
    t.text = 0xEAF4FC;
    t.muted = 0xA9CBE4;
    t.border = 0x3F6E94;
    t.accent = 0xFFFFFF;
    t.accentText = 0x0E3A5F;
    t.gap = 0x1F517A;
    t.keyword = 0xBFE3FF;
    t.string = 0xFFD2A8;
    t.comment = 0xA8CBB8;
    t.number = 0xDCCBFF;
    t.lineColor[DIFF_COLOR_ADDED] = 0x17588A;
    t.lineColor[DIFF_COLOR_REMOVED] = 0x5B4540;
    t.lineColor[DIFF_COLOR_MODIFIED] = 0x49583A;
    t.lineColor[DIFF_COLOR_MINOR] = 0x174567;
    t.wordColor[DIFF_COLOR_ADDED] = 0x2F86C4;
    t.wordColor[DIFF_COLOR_REMOVED] = 0xA2624A;
    t.wordColor[DIFF_COLOR_MODIFIED] = 0x7D7A34;
    t.wordColor[DIFF_COLOR_MINOR] = 0x2F6288;
    return t;
}

static Theme MakeRounded()
{
    Theme t = MakeLight();

    t.name = L"둥근 카드";
    t.corner = 10.0f;
    t.background = 0xFBFBFD;
    t.bar = 0xE9EEF6;
    t.panel = 0xF5F7FB;
    t.border = 0xDCE2EC;
    t.accent = 0x2B62C4;
    return t;
}

// 옛 Visual Studio 의 글자색. 밝은 바탕의 옛 운영체제 테마가 함께 쓴다.
static Theme MakeRetroBase()
{
    Theme t = MakeLight();

    t.background = 0xFFFFFF;
    t.text = 0x000000;
    t.keyword = 0x0000FF;
    t.string = 0xA31515;
    t.comment = 0x008000;
    t.number = 0x000000;
    t.lineNumber = 0x6D6D6D;
    return t;
}

static Theme MakeWindows95()
{
    Theme t = MakeRetroBase();

    t.name = L"Windows 95";
    t.iconStyle = ICON_STYLE_PIXEL;
    t.desk = 0xC0C0C0;
    t.side = 0xFFFFFF;
    t.selectBack = 0x000080;
    t.selectText = 0xFFFFFF;
    t.cardCorner = 0.0f;
    t.bevel = true;
    t.corner = 0.0f;
    t.bar = 0xD4D4D4;
    t.panel = 0xC0C0C0;
    t.toolBack = 0xC0C0C0;
    t.tabBack = 0xFFFFFF;
    t.statusBack = 0xC0C0C0;
    t.statusText = 0x000000;
    t.hoverBack = 0xD8D8D8;
    t.muted = 0x404040;
    t.border = 0x808080;
    t.accent = 0x000080;
    t.accentText = 0xFFFFFF;
    t.gap = 0xD8D8D8;
    t.caption = 0x000080;
    t.captionText = 0xFFFFFF;
    t.captionStyle = CAPTION_CLASSIC;
    t.captionBold = true;
    return t;
}

static Theme MakeWindowsXp()
{
    Theme t = MakeRetroBase();

    t.name = L"Windows XP";
    t.iconStyle = ICON_STYLE_LUNA;
    t.desk = 0xE0DCC8;
    t.side = 0xFFFFFF;
    t.selectBack = 0x316AC5;
    t.selectText = 0xFFFFFF;
    t.cardCorner = 3.0f;
    t.corner = 3.0f;
    t.bar = 0xF3F1E7;
    t.panel = 0xECE9D8;
    t.toolBack = 0xECE9D8;
    t.tabBack = 0xFFFFFF;
    t.statusBack = 0xECE9D8;
    t.statusText = 0x000000;
    t.hoverBack = 0xF6F5EE;
    t.muted = 0x5C5A50;
    t.border = 0xACA899;
    t.accent = 0x316AC5;
    t.accentText = 0xFFFFFF;
    t.gap = 0xE3E0D0;
    t.caption = 0x0053EE;
    t.captionText = 0xFFFFFF;
    t.captionStyle = CAPTION_LUNA;
    t.captionFont = L"Trebuchet MS";
    t.captionBold = true;
    t.toolShade = { 0xF8F7F1, NO_COLOR, NO_COLOR, 0xE3DFCB };
    t.headShade = { 0xFBFAF4, NO_COLOR, NO_COLOR, 0xE8E4D3 };
    t.tabShade = { 0xFFFFFF, NO_COLOR, NO_COLOR, 0xFFFFFF };
    t.buttonShade = { 0xFFFFFF, NO_COLOR, NO_COLOR, 0xECEBE6 };
    t.buttonEdge = 0x003C74;
    t.hoverShade = { 0xFFFFFF, NO_COLOR, NO_COLOR, 0xFCE8BE };
    t.hoverEdge = 0xF8B330;
    t.primaryShade = { 0xFFFFFF, NO_COLOR, NO_COLOR, 0xCEE7FF };
    t.primaryEdge = 0x003C74;
    t.checkedBack = 0xE2E1D6;
    t.checkedEdge = 0x9D9DA1;
    return t;
}

// 도구 모음이 짙은 청록 유리인 화면
static Theme MakeWindowsVista()
{
    Theme t = MakeRetroBase();

    t.name = L"Windows Vista";
    t.iconStyle = ICON_STYLE_GLASS;
    t.desk = 0xCBDCEC;
    t.side = 0xFFFFFF;
    t.selectBack = 0xCBE3FB;
    t.cardCorner = 4.0f;
    t.corner = 3.0f;
    t.bar = 0xEEF3FA;
    t.panel = 0xF0F0F0;
    t.toolBack = 0xB8CEE6;
    t.tabBack = 0xFFFFFF;
    t.statusBack = 0xF1F1F1;
    t.statusText = 0x000000;
    t.hoverBack = 0xE8F0FC;
    t.muted = 0x4C607A;
    t.border = 0xA9B4C4;
    t.accent = 0x3399FF;
    t.accentText = 0xFFFFFF;
    t.gap = 0xE6EAF0;
    t.caption = 0xB0C8E1;
    t.captionText = 0x000000;
    t.captionStyle = CAPTION_AERO;
    t.menuShade = { 0xB8CEE6, NO_COLOR, NO_COLOR, 0xACC6E0 };
    t.toolShade = { 0x83ADC4, 0x5090AC, 0x156387, 0x2F7E8D };
    t.toolText = 0xFFFFFF;
    t.toolMuted = 0x9CC3D2;
    t.statusShade = { 0xF1F1F1, NO_COLOR, NO_COLOR, 0xE6E6E6 };
    t.headShade = { 0xFFFFFF, 0xFFFFFF, 0xF7F8FA, 0xF1F2F4 };
    t.buttonShade = { 0xF2F2F2, 0xEBEBEB, 0xDDDDDD, 0xCFCFCF };
    t.buttonEdge = 0x707070;
    t.hoverShade = { 0xEAF6FD, 0xD9F0FC, 0xBEE6FD, 0xA7D9F5 };
    t.hoverEdge = 0x3C7FB1;
    t.primaryShade = { 0xE5F4FC, 0xC4E5F6, 0x98D1EF, 0x68B3DB };
    t.primaryEdge = 0x2C628B;
    t.checkedBack = 0xD6E9FB;
    t.checkedEdge = 0x7DA2CE;
    return t;
}

static Theme MakeWindows7()
{
    Theme t = MakeWindowsVista();

    t.name = L"Windows 7";
    t.desk = 0xD5E3F4;
    t.side = 0xFCFDFE;
    t.bar = 0xEAF2FB;
    t.panel = 0xF1F5FB;
    t.toolBack = 0xBAD2EE;
    t.border = 0xB6C6DA;
    t.caption = 0xBAD2EE;
    t.menuShade = { 0xC8DAF0, 0xB2CAE8, 0xB2CAE8, 0xBAD2F0 };
    t.toolShade = { 0xFAFCFE, NO_COLOR, NO_COLOR, 0xE6F0FA };
    t.toolText = NO_COLOR;
    t.toolMuted = NO_COLOR;
    t.statusShade = { 0xF5F9FD, NO_COLOR, NO_COLOR, 0xE7EFF8 };
    return t;
}

// 물방울 같은 파란 단추와 은색 막대를 쓰던 시절의 macOS
static Theme MakeAqua()
{
    Theme t = MakeRetroBase();

    t.name = L"macOS 아쿠아";
    t.iconStyle = ICON_STYLE_AQUA;
    t.desk = 0xD6D6D6;
    t.side = 0xE7EDF5;
    t.selectBack = 0x3875D7;
    t.selectText = 0xFFFFFF;
    t.cardCorner = 6.0f;
    t.corner = 9.0f;
    t.bar = 0xF0F0F0;
    t.panel = 0xE8ECF1;
    t.toolBack = 0xE4E4E4;
    t.tabBack = 0xFFFFFF;
    t.statusBack = 0xDCDCDC;
    t.statusText = 0x202020;
    t.hoverBack = 0xDCE8F7;
    t.muted = 0x5A5A5A;
    t.border = 0xB4B4B4;
    t.accent = 0x2F7DE1;
    t.accentText = 0xFFFFFF;
    t.gap = 0xE6E8EC;
    t.caption = 0xE8E8E8;
    t.captionText = 0x202020;
    t.captionStyle = CAPTION_AQUA;
    t.menuShade = { 0xFFFFFF, 0xF4F4F4, 0xEAEAEA, 0xF2F2F2 };
    t.toolShade = { 0xEDEDED, NO_COLOR, NO_COLOR, 0xC9C9C9 };
    t.statusShade = { 0xE9E9E9, NO_COLOR, NO_COLOR, 0xCBCBCB };
    t.headShade = { 0xFDFDFD, 0xF1F1F1, 0xE4E4E4, 0xF6F6F6 };
    t.buttonShade = { 0xFFFFFF, 0xF3F3F3, 0xE2E2E2, 0xFAFAFA };
    t.buttonEdge = 0x8E8E8E;
    t.hoverShade = { 0xF3F9FF, 0xD9EBFD, 0xBBDBFB, 0xE4F3FF };
    t.hoverEdge = 0x6F9FD6;
    t.primaryShade = { 0xD5E9FD, 0x7DB8F2, 0x4A9AEC, 0xA9E1FF };
    t.primaryEdge = 0x2A5FA8;
    t.checkedBack = 0xCFE3FA;
    t.checkedEdge = 0x6F9FD6;
    return t;
}

static Theme MakeNordic()
{
    Theme t = MakeLight();

    t.name = L"Nordic Frost";
    t.corner = 10.0f;
    t.background = 0xF7F8FB;
    t.bar = 0xEAEEF4;
    t.panel = 0xECEFF4;
    t.toolBack = 0xE2E7EF;
    t.text = 0x2E3440;
    t.muted = 0x677184;
    t.border = 0xD3DAE6;
    t.accent = 0x4C709B;
    t.accentText = 0xFFFFFF;
    t.gap = 0xE3E8F0;
    t.keyword = 0x4C709B;
    t.string = 0x9A5B3A;
    t.comment = 0x5F7F62;
    t.number = 0x86598A;
    return t;
}

static Theme MakeSand()
{
    Theme t = MakeLight();

    t.name = L"Warm Sand";
    t.corner = 10.0f;
    t.background = 0xFBF8F2;
    t.bar = 0xF3EEE4;
    t.panel = 0xF6F2EA;
    t.toolBack = 0xEDE6D9;
    t.text = 0x2B261D;
    t.muted = 0x7D735F;
    t.border = 0xDDD3C0;
    t.accent = 0x5F7A3A;
    t.accentText = 0xFFFFFF;
    t.gap = 0xEAE3D4;
    t.keyword = 0x4F6B9A;
    t.string = 0xA04A1E;
    t.comment = 0x6B7B4F;
    t.number = 0x8A4E86;
    return t;
}

static Theme MakeNavyGlass()
{
    Theme t = MakeDark();

    t.name = L"Navy Glass";
    t.corner = 10.0f;
    t.background = 0x0D1129;
    t.bar = 0x1B1F36;
    t.panel = 0x12162F;
    t.toolBack = 0x0B0F24;
    t.text = 0xEEF0FF;
    t.muted = 0x9BA2C6;
    t.border = 0x2D3352;
    t.accent = 0x8B9CFF;
    t.accentText = 0x0B0F24;
    t.gap = 0x23284A;
    t.hoverBack = 0x272D4E;
    t.toolShade = { 0x1A2048, NO_COLOR, NO_COLOR, 0x0D1129 };
    t.menuShade = { 0x222959, NO_COLOR, NO_COLOR, 0x1A2048 };
    t.keyword = 0x8B9CFF;
    t.string = 0xFCD34D;
    t.comment = 0x7C9A92;
    t.number = 0x5EEAD4;
    return t;
}

static Theme MakeAurora()
{
    Theme t = MakeDark();

    t.name = L"Aurora";
    t.corner = 10.0f;
    t.background = 0x0D0B16;
    t.bar = 0x1C172B;
    t.panel = 0x151122;
    t.toolBack = 0x0D0B16;
    t.text = 0xF3F0FF;
    t.muted = 0xA79FC2;
    t.border = 0x332B4A;
    t.accent = 0xC084FC;
    t.accentText = 0x120B1F;
    t.gap = 0x292140;
    t.hoverBack = 0x2C2442;
    t.menuShade = { 0x123A3C, NO_COLOR, NO_COLOR, 0x1E1838 };
    t.toolShade = { 0x1E1838, NO_COLOR, NO_COLOR, 0x0D0B16 };
    t.keyword = 0xC084FC;
    t.string = 0xFBBF24;
    t.comment = 0x7F9A93;
    t.number = 0x2DD4BF;
    return t;
}

static Theme MakeTeal()
{
    Theme t = MakeDark();

    t.name = L"촘촘한 청록";
    t.fontSize = 12.0f;
    t.lineHeight = 16.0f;
    t.background = 0x10201F;
    t.bar = 0x0C1918;
    t.panel = 0x122624;
    t.text = 0xDDEBE8;
    t.muted = 0x93ADA8;
    t.border = 0x28433F;
    t.accent = 0x7ED6C4;
    t.accentText = 0x0C1918;
    t.gap = 0x1F3F3B;
    return t;
}

static void Fill(UINT32& color, UINT32 value)
{
    if (color == NO_COLOR)
    {
        color = value;
    }
}

UINT32 MixColor(UINT32 from, UINT32 to, float ratio)
{
    UINT32 result = 0;

    for (int shift = 0; shift <= 16; shift += 8)
    {
        float a = static_cast<float>((from >> shift) & 0xFF);
        float b = static_cast<float>((to >> shift) & 0xFF);
        result |= static_cast<UINT32>(a + (b - a) * ratio + 0.5f) << shift;
    }
    return result;
}

// 테마마다 모든 색을 적지 않아도 되도록, 비워 둔 색을 비슷한 역할의 색으로 채운다
static Theme FinishTheme(Theme t)
{
    // 도구 모음의 색을 따로 정하지 않은 테마는 바닥을 바탕색보다 조금 가라앉힌다
    UINT32 desk = t.toolBack;
    if (desk == NO_COLOR || desk == t.background)
    {
        desk = t.gap;
        if (t.dark)
        {
            desk = MixColor(t.background, 0x000000, 0.35f);
        }
    }
    Fill(t.desk, desk);
    Fill(t.side, t.panel);
    if (t.cardCorner < 0.0f)
    {
        t.cardCorner = t.corner;
        if (t.corner > 0.0f)
        {
            t.cardCorner = std::min(10.0f, t.corner + 3.0f);
        }
    }
    Fill(t.control, t.keyword);
    Fill(t.type, t.keyword);
    Fill(t.function, t.text);
    Fill(t.preprocessor, t.keyword);
    Fill(t.macro, t.text);
    Fill(t.lineNumber, t.muted);
    Fill(t.toolBack, t.background);
    Fill(t.tabBack, t.hoverBack);
    Fill(t.tabBack, t.background);
    Fill(t.statusBack, t.bar);
    Fill(t.statusText, t.muted);
    Fill(t.busyBack, t.statusBack);
    Fill(t.hoverBack, t.bar);
    Fill(t.checkedBack, t.lineColor[DIFF_COLOR_ADDED]);
    Fill(t.checkedEdge, t.accent);
    Fill(t.checkedText, t.text);
    if (t.dark)
    {
        Fill(t.mergeMark, 0xB294FF);
        Fill(t.selection, 0x264F78);
        Fill(t.selectBack, MixColor(t.background, t.accent, 0.30f));
        Fill(t.lineColor[DIFF_COLOR_MOVED], 0x2F2746);
        Fill(t.wordColor[DIFF_COLOR_MOVED], 0x574590);
    }
    else
    {
        Fill(t.mergeMark, 0x8B5CF6);
        Fill(t.selection, 0xADD6FF);
        Fill(t.selectBack, MixColor(t.background, t.accent, 0.20f));
        Fill(t.lineColor[DIFF_COLOR_MOVED], 0xEFE9FA);
        Fill(t.wordColor[DIFF_COLOR_MOVED], 0xCFBFF0);
    }
    Fill(t.selectText, t.text);
    Fill(t.caption, t.toolBack);
    Fill(t.captionText, t.text);
    Fill(t.toolText, t.text);
    Fill(t.hoverEdge, t.border);
    Fill(t.primaryEdge, t.accent);
    if (!t.flatButton)
    {
        Fill(t.buttonEdge, t.border);
    }
    return t;
}

const std::vector<Theme>& GetThemes()
{
    // 앞의 두 묶음은 MODERN_THEME_COUNT, RETRO_THEME_COUNT 와 수가 맞아야 한다
    static const std::vector<Theme> themes =
    {
        FinishTheme(MakeIdeDark()), FinishTheme(MakeIdeLight()), FinishTheme(MakeMacDark()), FinishTheme(MakeMacLight()),
        FinishTheme(MakeWin11Dark()), FinishTheme(MakeWin11Light()),
        FinishTheme(MakeWindows95()), FinishTheme(MakeWindowsXp()), FinishTheme(MakeWindowsVista()), FinishTheme(MakeWindows7()), FinishTheme(MakeAqua()),
        FinishTheme(MakeLight()), FinishTheme(MakeDark()), FinishTheme(MakeBlack()), FinishTheme(MakeHighContrast()),
        FinishTheme(MakeColorBlind()), FinishTheme(MakeMono()), FinishTheme(MakeAmber()), FinishTheme(MakeBlueprint()),
        FinishTheme(MakeRounded()), FinishTheme(MakeTeal()),
        FinishTheme(MakeNordic()), FinishTheme(MakeSand()), FinishTheme(MakeNavyGlass()), FinishTheme(MakeAurora())
    };
    return themes;
}

UINT32 GetSyntaxColor(const Theme& theme, SyntaxKind kind)
{
    switch (kind)
    {
    case SYNTAX_KEYWORD:
        return theme.keyword;
    case SYNTAX_CONTROL:
        return theme.control;
    case SYNTAX_TYPE:
        return theme.type;
    case SYNTAX_FUNCTION:
        return theme.function;
    case SYNTAX_PREPROCESSOR:
        return theme.preprocessor;
    case SYNTAX_MACRO:
        return theme.macro;
    case SYNTAX_STRING:
        return theme.string;
    case SYNTAX_COMMENT:
        return theme.comment;
    case SYNTAX_NUMBER:
        return theme.number;
    default:
        return theme.text;
    }
}
