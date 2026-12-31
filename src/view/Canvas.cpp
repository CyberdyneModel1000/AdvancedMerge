// CCanvas 의 구현

#include "Canvas.h"

#include <algorithm>
#include <cmath>

// 가로로 자르지 않는 배치를 만들 때 쓰는 충분히 큰 폭
static const float WIDE = 100000.0f;

// 이보다 많이 쌓이면 저장해 둔 글자 배치를 비운다. 한 화면에 쓰는 것은 몇백 개다.
static const size_t MAX_TEXTS = 4000;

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

    m_formats.clear();
    m_texts.clear();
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
        m_formats.clear();
        m_texts.clear();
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

    // 빗금 무늬는 배율에 맞춰 만든 그림이라 다시 만들어야 한다
    m_hatches.clear();
    GetClientRect(m_window, &rect);
    m_target->SetDpi(96.0f * m_scale, 96.0f * m_scale);
    m_target->Resize(D2D1::SizeU(rect.right, rect.bottom));
}

// 그릴 대상이 없으면 만든다. 절전에서 깨어나거나 원격 접속으로 바뀌면 장치가 사라져 다시 만들어야 한다.
bool CCanvas::PrepareTarget()
{
    if (m_target.Get() != nullptr)
    {
        return true;
    }

    RECT rect = {};
    GetClientRect(m_window, &rect);

    D2D1_RENDER_TARGET_PROPERTIES common = D2D1::RenderTargetProperties();
    D2D1_HWND_RENDER_TARGET_PROPERTIES target = D2D1::HwndRenderTargetProperties(m_window, D2D1::SizeU(rect.right, rect.bottom), static_cast<D2D1_PRESENT_OPTIONS>(D2D1_PRESENT_OPTIONS_IMMEDIATELY | D2D1_PRESENT_OPTIONS_RETAIN_CONTENTS));

    // 모니터가 다음 화면을 그릴 때까지 기다리지 않는다. 기다리면 그동안 키 입력이 밀린다.
    // 앞서 그린 화면을 남겨 두게 한 것은 글자를 칠 때 그 줄만 다시 그리기 위해서다.
    common.dpiX = 96.0f * m_scale;
    common.dpiY = 96.0f * m_scale;
    if (FAILED(m_factory->CreateHwndRenderTarget(common, target, m_target.Put())))
    {
        return false;
    }
    ++m_deviceNumber;
    return true;
}

// 붓과 빗금은 장치에 묶여 있어 함께 버린다
void CCanvas::DropTarget()
{
    m_brushes.clear();
    m_hatches.clear();
    m_target.Reset();
}

bool CCanvas::Begin()
{
    // 붓을 하나도 만들 수 없는 상태라면 그리기를 시작하지 않는다
    m_broken = false;
    if (GetBrush(0x000000) == nullptr)
    {
        DropTarget();
        return false;
    }

    m_target->BeginDraw();
    m_target->SetTransform(D2D1::Matrix3x2F::Identity());
    return true;
}

bool CCanvas::End()
{
    HRESULT result = m_target->EndDraw();

    if (FAILED(result) || m_broken)
    {
        // 원격 접속 전환이나 드라이버 갱신으로 장치가 사라진 경우가 대부분이다. 다른 실패도 새로 만드는 것이 가장 안전하다.
        DropTarget();
        return false;
    }
    return true;
}

ID2D1SolidColorBrush* CCanvas::GetBrush(UINT32 color)
{
    // 화면을 그리기 전에 커서 자리를 재느라 먼저 불리는 일이 있으므로 여기서도 장치를 확인한다
    if (!PrepareTarget())
    {
        return nullptr;
    }

    ComRef<ID2D1SolidColorBrush>& brush = m_brushes[color];
    if (brush.Get() == nullptr && FAILED(m_target->CreateSolidColorBrush(D2D1::ColorF(color), brush.Put())))
    {
        // 그리는 도중에 장치가 사라졌다. 빈 붓을 넘기면 Direct2D 안에서 멈추므로 전에 만든 아무 붓이나 준다.
        // 이번 화면은 End 에서 버리고 새로 그린다.
        m_brushes.erase(color);
        m_broken = true;
        if (m_brushes.empty())
        {
            return nullptr;
        }
        return m_brushes.begin()->second.Get();
    }
    return brush.Get();
}

int CCanvas::GetDeviceNumber() const
{
    return m_deviceNumber;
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

void CCanvas::FillHatch(const D2D1_RECT_F& rect, UINT32 color)
{
    const float STEP = 9.0f;
    ComRef<ID2D1BitmapBrush>& brush = m_hatches[color];

    if (brush.Get() == nullptr)
    {
        // 빗금 한 칸을 작은 그림으로 만들어 바둑판처럼 이어 붙인다. 선을 하나씩 긋는 것보다 훨씬 빠르다.
        // 칸의 크기가 픽셀에 딱 맞아야 이음매가 보이지 않는다.
        UINT32 pixels = static_cast<UINT32>(std::lround(STEP * m_scale));
        float size = pixels / m_scale;
        ComRef<ID2D1BitmapRenderTarget> tile;
        ComRef<ID2D1SolidColorBrush> ink;
        ComRef<ID2D1Bitmap> bitmap;

        if (FAILED(m_target->CreateCompatibleRenderTarget(D2D1::SizeF(size, size), D2D1::SizeU(pixels, pixels), tile.Put())))
        {
            return;
        }
        if (FAILED(tile->CreateSolidColorBrush(D2D1::ColorF(color), ink.Put())))
        {
            return;
        }
        tile->BeginDraw();
        tile->Clear(D2D1::ColorF(0, 0.0f));
        for (int i = -1; i <= 1; ++i)
        {
            float shift = i * size;
            tile->DrawLine(D2D1::Point2F(shift - size, size * 2.0f), D2D1::Point2F(shift + size * 2.0f, -size), ink.Get(), 2.0f);
        }
        tile->EndDraw();
        tile->GetBitmap(bitmap.Put());

        D2D1_BITMAP_BRUSH_PROPERTIES wrap = D2D1::BitmapBrushProperties(D2D1_EXTEND_MODE_WRAP, D2D1_EXTEND_MODE_WRAP, D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
        if (bitmap.Get() == nullptr || FAILED(m_target->CreateBitmapBrush(bitmap.Get(), wrap, brush.Put())))
        {
            return;
        }
    }
    m_target->FillRectangle(rect, brush.Get());
}

// lineHeight 가 0 이면 폭만 재는 용도라 줄 높이를 정하지 않는다
IDWriteTextFormat* CCanvas::GetFormat(FontKind font, float size, float lineHeight)
{
    std::wstring key = std::to_wstring(font) + L"/" + std::to_wstring(size) + L"/" + std::to_wstring(lineHeight);
    ComRef<IDWriteTextFormat>& format = m_formats[key];
    const std::wstring* name = &m_uiFont;

    if (format.Get() != nullptr)
    {
        return format.Get();
    }
    if (font == FONT_CODE)
    {
        name = &m_codeFont;
    }
    if (FAILED(m_write->CreateTextFormat(name->c_str(), nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size, L"ko-kr", format.Put())))
    {
        return nullptr;
    }

    format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    if (lineHeight > 0.0f)
    {
        format->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

        // 한글이 섞이면 대체 글꼴의 높이가 달라 줄이 들쭉날쭉해진다. 줄 높이를 고정해 막는다.
        format->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM, lineHeight, lineHeight * 0.75f);
    }
    if (font == FONT_CODE && lineHeight > 0.0f)
    {
        // 탭은 숫자 0 네 개의 폭으로 맞춘다
        format->SetIncrementalTabStop(MeasureText(L"0", FONT_CODE, size) * 4.0f);
    }
    return format.Get();
}

ComRef<IDWriteTextLayout> CCanvas::CreateLayout(const std::wstring& text, FontKind font, float size, float lineHeight)
{
    ComRef<IDWriteTextLayout> layout;
    IDWriteTextFormat* format = GetFormat(font, size, lineHeight);

    if (format != nullptr)
    {
        m_write->CreateTextLayout(text.c_str(), static_cast<UINT32>(text.size()), format, WIDE, std::max(lineHeight, 1.0f), layout.Put());
    }
    return layout;
}

const CCanvas::CachedText& CCanvas::GetText(const std::wstring& text, FontKind font, float size, float lineHeight)
{
    std::wstring key = std::to_wstring(font) + L"/" + std::to_wstring(size) + L"/" + std::to_wstring(lineHeight) + L"/" + text;

    auto found = m_texts.find(key);
    if (found != m_texts.end())
    {
        return found->second;
    }
    if (m_texts.size() > MAX_TEXTS)
    {
        m_texts.clear();
    }

    // 배치를 만드는 동안 탭 폭을 재느라 이 함수가 다시 불릴 수 있다. 다 만든 뒤에 넣어야 안전하다.
    CachedText cached;
    DWRITE_TEXT_METRICS metrics = {};
    cached.layout = CreateLayout(text, font, size, lineHeight);
    if (cached.layout.Get() != nullptr)
    {
        cached.layout->GetMetrics(&metrics);
        cached.width = metrics.widthIncludingTrailingWhitespace;
    }
    m_texts[key] = cached;
    return m_texts[key];
}

float CCanvas::MeasureText(const std::wstring& text, FontKind font, float size)
{
    return GetText(text, font, size, 0.0f).width;
}

void CCanvas::DrawText(const std::wstring& text, const D2D1_RECT_F& rect, FontKind font, float size, TextAlign align, UINT32 color)
{
    float height = rect.bottom - rect.top;
    float x = rect.left;
    const CachedText& cached = GetText(text, font, size, height);

    if (cached.layout.Get() == nullptr)
    {
        return;
    }
    if (align != TEXT_LEFT)
    {
        float space = rect.right - rect.left - cached.width;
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
    m_target->DrawTextLayout(D2D1::Point2F(x, rect.top + wanted - baseline), cached.layout.Get(), GetBrush(color));
    PopClip();
}

void CCanvas::DrawLayout(IDWriteTextLayout* layout, float x, float y, UINT32 color)
{
    m_target->DrawTextLayout(D2D1::Point2F(x, y), layout, GetBrush(color));
}

ComRef<ID2D1Bitmap> CCanvas::CreatePicture(const std::vector<UINT32>& pixels, int width, int height)
{
    ComRef<ID2D1Bitmap> picture;

    if (!PrepareTarget() || width <= 0 || height <= 0 || pixels.size() < static_cast<size_t>(width) * height)
    {
        return picture;
    }

    D2D1_PIXEL_FORMAT format = D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED);
    m_target->CreateBitmap(D2D1::SizeU(width, height), &pixels[0], width * sizeof(UINT32), D2D1::BitmapProperties(format, 96.0f * m_scale, 96.0f * m_scale), picture.Put());
    return picture;
}

void CCanvas::DrawPicture(ID2D1Bitmap* picture, float x, float y)
{
    if (picture == nullptr)
    {
        return;
    }

    D2D1_SIZE_F size = picture->GetSize();
    m_target->DrawBitmap(picture, D2D1::RectF(x, y, x + size.width, y + size.height), 1.0f, D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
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
