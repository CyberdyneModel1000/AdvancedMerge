// CCanvas 의 구현

#include "Canvas.h"

// 가로로 자르지 않는 배치를 만들 때 쓰는 충분히 큰 폭
static const float WIDE = 100000.0f;

bool CCanvas::Create(HWND window)
{
    m_window = window;

    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, m_factory.Put())))
    {
        return false;
    }
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(m_write.Put()))))
    {
        return false;
    }

    m_scale = GetDpiForWindow(window) / 96.0f;
    ChooseFonts();
    return true;
}

bool CCanvas::HasFont(IDWriteFontCollection* fonts, const wchar_t* name) const
{
    UINT32 index = 0;
    BOOL exists = FALSE;

    fonts->FindFamilyName(name, &index, &exists);
    return exists != FALSE;
}

// 설치된 글꼴 가운데 앞에 적힌 것부터 고른다. 코드 글꼴은 한글과 영문의 폭이 맞는 D2Coding 을 먼저 찾는다.
void CCanvas::ChooseFonts()
{
    static const wchar_t* const codeFonts[] = { L"D2Coding", L"Cascadia Mono", L"Consolas", L"Noto Sans Mono CJK KR", L"Courier New" };
    static const wchar_t* const uiFonts[] = { L"Malgun Gothic", L"맑은 고딕", L"Noto Sans CJK KR", L"Segoe UI" };
    ComRef<IDWriteFontCollection> fonts;

    m_codeFont = L"Courier New";
    m_uiFont = L"Segoe UI";
    if (FAILED(m_write->GetSystemFontCollection(fonts.Put(), FALSE)))
    {
        return;
    }

    for (const wchar_t* name : codeFonts)
    {
        if (HasFont(fonts.Get(), name))
        {
            m_codeFont = name;
            break;
        }
    }
    for (const wchar_t* name : uiFonts)
    {
        if (HasFont(fonts.Get(), name))
        {
            m_uiFont = name;
            break;
        }
    }
}

void CCanvas::SetCodeFont(const std::wstring& name)
{
    ComRef<IDWriteFontCollection> fonts;

    ChooseFonts();
    if (!name.empty() && SUCCEEDED(m_write->GetSystemFontCollection(fonts.Put(), FALSE)) && HasFont(fonts.Get(), name.c_str()))
    {
        m_codeFont = name;
    }
}

void CCanvas::Resize()
{
    RECT rect = {};

    m_scale = GetDpiForWindow(m_window) / 96.0f;
    if (m_target.Get() == nullptr)
    {
        return;
    }

    GetClientRect(m_window, &rect);
    m_target->SetDpi(96.0f * m_scale, 96.0f * m_scale);
    m_target->Resize(D2D1::SizeU(rect.right, rect.bottom));
}

bool CCanvas::Begin()
{
    if (m_target.Get() == nullptr)
    {
        RECT rect = {};
        GetClientRect(m_window, &rect);

        D2D1_RENDER_TARGET_PROPERTIES common = D2D1::RenderTargetProperties();
        D2D1_HWND_RENDER_TARGET_PROPERTIES target = D2D1::HwndRenderTargetProperties(m_window, D2D1::SizeU(rect.right, rect.bottom));

        common.dpiX = 96.0f * m_scale;
        common.dpiY = 96.0f * m_scale;
        if (FAILED(m_factory->CreateHwndRenderTarget(common, target, m_target.Put())))
        {
            return false;
        }
    }

    m_target->BeginDraw();
    m_target->SetTransform(D2D1::Matrix3x2F::Identity());
    return true;
}

bool CCanvas::End()
{
    HRESULT result = m_target->EndDraw();

    if (result == static_cast<HRESULT>(D2DERR_RECREATE_TARGET))
    {
        // 원격 접속 전환이나 드라이버 갱신으로 장치가 사라진 경우. 붓도 장치에 묶여 있어 함께 버린다.
        m_brushes.clear();
        m_target.Reset();
        return false;
    }
    return true;
}

ID2D1SolidColorBrush* CCanvas::GetBrush(UINT32 color)
{
    ComRef<ID2D1SolidColorBrush>& brush = m_brushes[color];

    if (brush.Get() == nullptr)
    {
        m_target->CreateSolidColorBrush(D2D1::ColorF(color), brush.Put());
    }
    return brush.Get();
}

void CCanvas::FillRect(const D2D1_RECT_F& rect, UINT32 color)
{
    m_target->FillRectangle(rect, GetBrush(color));
}

void CCanvas::FillRound(const D2D1_RECT_F& rect, float corner, UINT32 color)
{
    if (corner <= 0.0f)
    {
        FillRect(rect, color);
        return;
    }
    m_target->FillRoundedRectangle(D2D1::RoundedRect(rect, corner, corner), GetBrush(color));
}

void CCanvas::FrameRound(const D2D1_RECT_F& rect, float corner, UINT32 color, float width)
{
    // 선은 좌표를 중심으로 양쪽에 걸쳐 그려지므로 안쪽으로 반만큼 밀어야 또렷하다
    float half = width / 2.0f;
    D2D1_RECT_F inner = D2D1::RectF(rect.left + half, rect.top + half, rect.right - half, rect.bottom - half);

    m_target->DrawRoundedRectangle(D2D1::RoundedRect(inner, corner, corner), GetBrush(color), width);
}

void CCanvas::DrawLine(float x0, float y0, float x1, float y1, UINT32 color, float width)
{
    m_target->DrawLine(D2D1::Point2F(x0, y0), D2D1::Point2F(x1, y1), GetBrush(color), width);
}

void CCanvas::DrawRibbon(float x0, float x1, float leftTop, float leftBottom, float rightTop, float rightBottom, UINT32 fill, UINT32 edge)
{
    ComRef<ID2D1PathGeometry> path;
    ComRef<ID2D1GeometrySink> sink;
    float middle = (x0 + x1) / 2.0f;

    if (FAILED(m_factory->CreatePathGeometry(path.Put())) || FAILED(path->Open(sink.Put())))
    {
        return;
    }

    // 조절점을 가운데에 두면 양쪽 끝에서 수평으로 출발하는 S 자 곡선이 된다
    sink->BeginFigure(D2D1::Point2F(x0, leftTop), D2D1_FIGURE_BEGIN_FILLED);
    sink->AddBezier(D2D1::BezierSegment(D2D1::Point2F(middle, leftTop), D2D1::Point2F(middle, rightTop), D2D1::Point2F(x1, rightTop)));
    sink->AddLine(D2D1::Point2F(x1, rightBottom));
    sink->AddBezier(D2D1::BezierSegment(D2D1::Point2F(middle, rightBottom), D2D1::Point2F(middle, leftBottom), D2D1::Point2F(x0, leftBottom)));
    sink->EndFigure(D2D1_FIGURE_END_CLOSED);
    if (FAILED(sink->Close()))
    {
        return;
    }

    m_target->FillGeometry(path.Get(), GetBrush(fill));
    m_target->DrawGeometry(path.Get(), GetBrush(edge), 1.0f);
}

void CCanvas::DrawArrow(float x, float y, int direction, UINT32 color)
{
    float d = static_cast<float>(direction);

    DrawLine(x - 5.0f * d, y, x + 5.0f * d, y, color, 1.6f);
    DrawLine(x + 1.0f * d, y - 4.0f, x + 5.0f * d, y, color, 1.6f);
    DrawLine(x + 1.0f * d, y + 4.0f, x + 5.0f * d, y, color, 1.6f);
}

ComRef<IDWriteTextLayout> CCanvas::CreateLayout(const std::wstring& text, FontKind font, float size, float lineHeight)
{
    ComRef<IDWriteTextFormat> format;
    ComRef<IDWriteTextLayout> layout;
    const std::wstring* name = &m_uiFont;

    if (font == FONT_CODE)
    {
        name = &m_codeFont;
    }
    if (FAILED(m_write->CreateTextFormat(name->c_str(), nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size, L"ko-kr", format.Put())))
    {
        return layout;
    }

    format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    format->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

    // 한글이 섞이면 대체 글꼴의 높이가 달라 줄이 들쭉날쭉해진다. 줄 높이를 고정해 막는다.
    format->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM, lineHeight, lineHeight * 0.75f);
    if (FAILED(m_write->CreateTextLayout(text.c_str(), static_cast<UINT32>(text.size()), format.Get(), WIDE, lineHeight, layout.Put())))
    {
        return layout;
    }

    if (font == FONT_CODE)
    {
        // 탭은 숫자 0 네 개의 폭으로 맞춘다
        layout->SetIncrementalTabStop(MeasureText(L"0", FONT_CODE, size) * 4.0f);
    }
    return layout;
}

float CCanvas::MeasureText(const std::wstring& text, FontKind font, float size)
{
    ComRef<IDWriteTextFormat> format;
    ComRef<IDWriteTextLayout> layout;
    DWRITE_TEXT_METRICS metrics = {};
    const std::wstring* name = &m_uiFont;

    if (font == FONT_CODE)
    {
        name = &m_codeFont;
    }
    if (FAILED(m_write->CreateTextFormat(name->c_str(), nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size, L"ko-kr", format.Put())))
    {
        return 0.0f;
    }
    if (FAILED(m_write->CreateTextLayout(text.c_str(), static_cast<UINT32>(text.size()), format.Get(), WIDE, 100.0f, layout.Put())))
    {
        return 0.0f;
    }

    layout->GetMetrics(&metrics);
    return metrics.widthIncludingTrailingWhitespace;
}

void CCanvas::DrawText(const std::wstring& text, const D2D1_RECT_F& rect, FontKind font, float size, TextAlign align, UINT32 color)
{
    float height = rect.bottom - rect.top;
    float x = rect.left;
    ComRef<IDWriteTextLayout> layout = CreateLayout(text, font, size, height);

    if (layout.Get() == nullptr)
    {
        return;
    }
    if (align != TEXT_LEFT)
    {
        DWRITE_TEXT_METRICS metrics = {};
        layout->GetMetrics(&metrics);

        float space = rect.right - rect.left - metrics.width;
        if (align == TEXT_CENTER)
        {
            space /= 2.0f;
        }
        x += space;
    }

    // 줄 기준선이 높이의 3/4 에 놓이므로, 칸이 글자보다 클 때도 세로 가운데로 보이도록 보정한다
    float baseline = height * 0.75f;
    float wanted = height / 2.0f + size * 0.36f;

    PushClip(rect);
    m_target->DrawTextLayout(D2D1::Point2F(x, rect.top + wanted - baseline), layout.Get(), GetBrush(color));
    PopClip();
}

void CCanvas::DrawLayout(IDWriteTextLayout* layout, float x, float y, UINT32 color)
{
    m_target->DrawTextLayout(D2D1::Point2F(x, y), layout, GetBrush(color));
}

void CCanvas::PushClip(const D2D1_RECT_F& rect)
{
    m_target->PushAxisAlignedClip(rect, D2D1_ANTIALIAS_MODE_ALIASED);
}

void CCanvas::PopClip()
{
    m_target->PopAxisAlignedClip();
}

float CCanvas::GetScale() const
{
    return m_scale;
}

D2D1_SIZE_F CCanvas::GetSize() const
{
    RECT rect = {};

    GetClientRect(m_window, &rect);
    return D2D1::SizeF(rect.right / m_scale, rect.bottom / m_scale);
}
