// 기본으로 제공하는 테마 11종

#include "Theme.h"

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

static Theme MakeClassic()
{
    Theme t = MakeLight();

    t.name = L"고전 데스크톱";
    t.corner = 0.0f;
    t.lineHeight = 18.0f;
    t.bar = 0xE4E4E4;
    t.panel = 0xE4E4E4;
    t.border = 0xA5A5A5;
    t.accent = 0x10418C;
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

const std::vector<Theme>& GetThemes()
{
    static const std::vector<Theme> themes =
    {
        MakeLight(), MakeDark(), MakeBlack(), MakeHighContrast(), MakeColorBlind(), MakeMono(),
        MakeAmber(), MakeBlueprint(), MakeRounded(), MakeClassic(), MakeTeal()
    };
    return themes;
}
