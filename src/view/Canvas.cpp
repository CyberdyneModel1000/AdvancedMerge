// CCanvas 의 구현

#include "Canvas.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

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

void CCanvas::SetTitleFont(const std::wstring& name, bool isBold)
{
    ComRef<IDWriteFontCollection> fonts;

    if (m_titleFont == name && m_titleBold == isBold)
    {
        return;
    }
    m_titleFont.clear();
    m_titleBold = isBold;
    if (!name.empty() && SUCCEEDED(m_write->GetSystemFontCollection(fonts.Put(), FALSE)) && HasFont(fonts.Get(), name.c_str()))
    {
        m_titleFont = name;
    }
    m_formats.clear();
    m_texts.clear();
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
    m_shades.clear();
    m_target.Reset();
}

bool CCanvas::Begin()
{
    // 붓을 하나도 만들 수 없는 상태라면 그리기를 시작하지 않는다
    m_broken = false;
    m_needsFrame = false;
    if (GetBrush(0x000000) == nullptr)
    {
        DropTarget();
        return false;
    }

    m_target->BeginDraw();
    PopMove();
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

void CCanvas::FillAlpha(const D2D1_RECT_F& rect, float corner, UINT32 color, float alpha)
{
    ID2D1SolidColorBrush* brush = GetBrush(color);

    // 붓은 다른 곳과 함께 쓰므로 쓴 뒤에 되돌려 놓는다
    brush->SetOpacity(alpha);
    m_target->FillRoundedRectangle(D2D1::RoundedRect(rect, corner, corner), brush);
    brush->SetOpacity(1.0f);
}

void CCanvas::FrameAlpha(const D2D1_RECT_F& rect, float corner, UINT32 color, float width, float alpha)
{
    ID2D1SolidColorBrush* brush = GetBrush(color);

    brush->SetOpacity(alpha);
    FrameRound(rect, corner, color, width);
    brush->SetOpacity(1.0f);
}

void CCanvas::FillCircle(float x, float y, float radius, UINT32 color, float alpha)
{
    ID2D1SolidColorBrush* brush = GetBrush(color);

    brush->SetOpacity(alpha);
    m_target->FillEllipse(D2D1::Ellipse(D2D1::Point2F(x, y), radius, radius), brush);
    brush->SetOpacity(1.0f);
}

void CCanvas::FrameCircle(float x, float y, float radius, UINT32 color, float width, float alpha)
{
    ID2D1SolidColorBrush* brush = GetBrush(color);

    brush->SetOpacity(alpha);
    m_target->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(x, y), radius, radius), brush, width);
    brush->SetOpacity(1.0f);
}

// 두 색을 잇는 붓. 만들지 못하면 nullptr 을 돌려주고 이번 화면은 End 에서 버린다.
ID2D1LinearGradientBrush* CCanvas::GetShade(UINT32 from, UINT32 to)
{
    UINT64 key = (static_cast<UINT64>(from) << 32) | to;
    ComRef<ID2D1LinearGradientBrush>& brush = m_shades[key];

    if (brush.Get() == nullptr)
    {
        D2D1_GRADIENT_STOP stops[] = { { 0.0f, D2D1::ColorF(from) }, { 1.0f, D2D1::ColorF(to) } };
        D2D1_LINEAR_GRADIENT_BRUSH_PROPERTIES line = D2D1::LinearGradientBrushProperties(D2D1::Point2F(0.0f, 0.0f), D2D1::Point2F(0.0f, 1.0f));
        ComRef<ID2D1GradientStopCollection> colors;

        if (FAILED(m_target->CreateGradientStopCollection(stops, ARRAYSIZE(stops), D2D1_GAMMA_2_2, D2D1_EXTEND_MODE_CLAMP, colors.Put()))
            || FAILED(m_target->CreateLinearGradientBrush(line, D2D1::BrushProperties(), colors.Get(), brush.Put())))
        {
            m_broken = true;
        }
    }
    return brush.Get();
}

void CCanvas::FillShade(const D2D1_RECT_F& rect, float corner, UINT32 top, UINT32 bottom, float alpha)
{
    ID2D1LinearGradientBrush* brush = GetShade(top, bottom);

    if (brush == nullptr)
    {
        return;
    }
    brush->SetStartPoint(D2D1::Point2F(0.0f, rect.top));
    brush->SetEndPoint(D2D1::Point2F(0.0f, rect.bottom));
    brush->SetOpacity(alpha);
    m_target->FillRoundedRectangle(D2D1::RoundedRect(rect, corner, corner), brush);
}

void CCanvas::DrawStroke(float x0, float y0, float x1, float y1, UINT32 color, float width, float alpha)
{
    ID2D1SolidColorBrush* brush = GetBrush(color);

    if (m_roundStroke.Get() == nullptr)
    {
        m_factory->CreateStrokeStyle(D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND), nullptr, 0, m_roundStroke.Put());
    }
    brush->SetOpacity(alpha);
    m_target->DrawLine(D2D1::Point2F(x0, y0), D2D1::Point2F(x1, y1), brush, width, m_roundStroke.Get());
    brush->SetOpacity(1.0f);
}

void CCanvas::DrawFaded(const std::wstring& text, float x, float y, FontKind font, float size, UINT32 color, float alpha)
{
    const CachedText& cached = GetText(text, font, size, size * 1.4f);
    ID2D1SolidColorBrush* brush = GetBrush(color);

    if (cached.layout.Get() == nullptr)
    {
        return;
    }
    brush->SetOpacity(alpha);
    m_target->DrawTextLayout(D2D1::Point2F(x, y), cached.layout.Get(), brush);
    brush->SetOpacity(1.0f);
}

ComRef<ID2D1PathGeometry> CCanvas::CreateTextShape(const std::wstring& text, float size, float& width, float& height)
{
    ComRef<ID2D1PathGeometry> shape;
    ComRef<ID2D1PathGeometry> empty;
    ComRef<ID2D1GeometrySink> sink;
    ComRef<IDWriteFontCollection> fonts;
    ComRef<IDWriteFontFamily> family;
    ComRef<IDWriteFont> font;
    ComRef<IDWriteFontFace> face;
    UINT32 index = 0;
    BOOL exists = FALSE;

    width = 0.0f;
    height = 0.0f;
    if (FAILED(m_write->GetSystemFontCollection(fonts.Put(), FALSE)))
    {
        return empty;
    }
    fonts->FindFamilyName(L"Segoe UI", &index, &exists);
    if (!exists)
    {
        fonts->FindFamilyName(m_uiFont.c_str(), &index, &exists);
    }
    if (!exists || FAILED(fonts->GetFontFamily(index, family.Put())))
    {
        return empty;
    }
    if (FAILED(family->GetFirstMatchingFont(DWRITE_FONT_WEIGHT_BOLD, DWRITE_FONT_STRETCH_NORMAL, DWRITE_FONT_STYLE_NORMAL, font.Put())) || FAILED(font->CreateFontFace(face.Put())))
    {
        return empty;
    }

    UINT32 count = static_cast<UINT32>(text.size());
    std::vector<UINT32> codes(text.begin(), text.end());
    std::vector<UINT16> glyphs(count, 0);
    std::vector<DWRITE_GLYPH_METRICS> metrics(count);
    std::vector<float> advances(count, 0.0f);
    DWRITE_FONT_METRICS common = {};

    face->GetMetrics(&common);
    if (count == 0 || common.designUnitsPerEm == 0 || FAILED(face->GetGlyphIndices(&codes[0], count, &glyphs[0])) || FAILED(face->GetDesignGlyphMetrics(&glyphs[0], count, &metrics[0], FALSE)))
    {
        return empty;
    }
    for (UINT32 i = 0; i < count; ++i)
    {
        advances[i] = metrics[i].advanceWidth * size / common.designUnitsPerEm;
        width += advances[i];
    }
    height = common.capHeight * size / common.designUnitsPerEm;

    if (FAILED(m_factory->CreatePathGeometry(shape.Put())) || FAILED(shape->Open(sink.Put())))
    {
        return empty;
    }
    HRESULT result = face->GetGlyphRunOutline(size, &glyphs[0], &advances[0], nullptr, count, FALSE, FALSE, sink.Get());
    if (FAILED(sink->Close()) || FAILED(result))
    {
        return empty;
    }
    return shape;
}

void CCanvas::FillShape(ID2D1Geometry* shape, float from, float to, UINT32 left, UINT32 right, float alpha)
{
    ID2D1LinearGradientBrush* brush = GetShade(left, right);

    if (brush == nullptr)
    {
        return;
    }
    brush->SetStartPoint(D2D1::Point2F(from, 0.0f));
    brush->SetEndPoint(D2D1::Point2F(to, 0.0f));
    brush->SetOpacity(alpha);
    m_target->FillGeometry(shape, brush);
}

void CCanvas::FrameShape(ID2D1Geometry* shape, float from, float to, UINT32 left, UINT32 right, float line, float alpha)
{
    ID2D1LinearGradientBrush* brush = GetShade(left, right);

    if (brush == nullptr)
    {
        return;
    }
    brush->SetStartPoint(D2D1::Point2F(from, 0.0f));
    brush->SetEndPoint(D2D1::Point2F(to, 0.0f));
    brush->SetOpacity(alpha);
    m_target->DrawGeometry(shape, brush, line);
}

// 숫자 하나를 읽고 다음 자리로 옮긴다
static float ReadNumber(const char*& text)
{
    char* end = nullptr;
    float value = strtof(text, &end);

    text = end;
    return value;
}

// 원을 네 개의 굽은 선으로 잇는다
static void AddCircle(ID2D1GeometrySink* sink, float x, float y, float radius)
{
    const float HANDLE = 0.5523f;
    float k = radius * HANDLE;

    sink->BeginFigure(D2D1::Point2F(x + radius, y), D2D1_FIGURE_BEGIN_FILLED);
    sink->AddBezier(D2D1::BezierSegment(D2D1::Point2F(x + radius, y + k), D2D1::Point2F(x + k, y + radius), D2D1::Point2F(x, y + radius)));
    sink->AddBezier(D2D1::BezierSegment(D2D1::Point2F(x - k, y + radius), D2D1::Point2F(x - radius, y + k), D2D1::Point2F(x - radius, y)));
    sink->AddBezier(D2D1::BezierSegment(D2D1::Point2F(x - radius, y - k), D2D1::Point2F(x - k, y - radius), D2D1::Point2F(x, y - radius)));
    sink->AddBezier(D2D1::BezierSegment(D2D1::Point2F(x + k, y - radius), D2D1::Point2F(x + radius, y - k), D2D1::Point2F(x + radius, y)));
    sink->EndFigure(D2D1_FIGURE_END_CLOSED);
}

// 네모의 한 모퉁이를 굽은 선으로 돈다. (cornerX, cornerY) 는 깎이기 전의 꼭짓점이다.
static void AddTurn(ID2D1GeometrySink* sink, float fromX, float fromY, float cornerX, float cornerY, float toX, float toY)
{
    const float HANDLE = 0.5523f;

    sink->AddBezier(D2D1::BezierSegment(
        D2D1::Point2F(fromX + (cornerX - fromX) * HANDLE, fromY + (cornerY - fromY) * HANDLE),
        D2D1::Point2F(toX + (cornerX - toX) * HANDLE, toY + (cornerY - toY) * HANDLE),
        D2D1::Point2F(toX, toY)));
}

static void AddBox(ID2D1GeometrySink* sink, float left, float top, float width, float height, float corner)
{
    float right = left + width;
    float bottom = top + height;

    sink->BeginFigure(D2D1::Point2F(left + corner, top), D2D1_FIGURE_BEGIN_FILLED);
    sink->AddLine(D2D1::Point2F(right - corner, top));
    AddTurn(sink, right - corner, top, right, top, right, top + corner);
    sink->AddLine(D2D1::Point2F(right, bottom - corner));
    AddTurn(sink, right, bottom - corner, right, bottom, right - corner, bottom);
    sink->AddLine(D2D1::Point2F(left + corner, bottom));
    AddTurn(sink, left + corner, bottom, left, bottom, left, bottom - corner);
    sink->AddLine(D2D1::Point2F(left, top + corner));
    AddTurn(sink, left, top + corner, left, top, left + corner, top);
    sink->EndFigure(D2D1_FIGURE_END_CLOSED);
}

ComRef<ID2D1PathGeometry> CCanvas::CreateIconPath(const char* text)
{
    ComRef<ID2D1PathGeometry> path;
    ComRef<ID2D1PathGeometry> empty;
    ComRef<ID2D1GeometrySink> sink;
    bool isOpen = false;

    if (FAILED(m_factory->CreatePathGeometry(path.Put())) || FAILED(path->Open(sink.Put())))
    {
        return empty;
    }
    sink->SetFillMode(D2D1_FILL_MODE_WINDING);
    while (*text != '\0')
    {
        char command = *text;
        ++text;
        if (command == ' ')
        {
            continue;
        }

        // 새 도형을 시작하기 전에 긋던 선을 끝낸다
        if (isOpen && (command == 'M' || command == 'O' || command == 'R'))
        {
            sink->EndFigure(D2D1_FIGURE_END_OPEN);
            isOpen = false;
        }
        if (command == 'Z')
        {
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
            isOpen = false;
            continue;
        }

        float x = ReadNumber(text);
        float y = ReadNumber(text);
        if (command == 'M')
        {
            sink->BeginFigure(D2D1::Point2F(x, y), D2D1_FIGURE_BEGIN_FILLED);
            isOpen = true;
        }
        else if (command == 'L')
        {
            sink->AddLine(D2D1::Point2F(x, y));
        }
        else if (command == 'C')
        {
            float x2 = ReadNumber(text);
            float y2 = ReadNumber(text);
            float x3 = ReadNumber(text);
            float y3 = ReadNumber(text);
            sink->AddBezier(D2D1::BezierSegment(D2D1::Point2F(x, y), D2D1::Point2F(x2, y2), D2D1::Point2F(x3, y3)));
        }
        else if (command == 'O')
        {
            AddCircle(sink.Get(), x, y, ReadNumber(text));
        }
        else
        {
            float width = ReadNumber(text);
            float height = ReadNumber(text);
            AddBox(sink.Get(), x, y, width, height, ReadNumber(text));
        }
    }
    if (isOpen)
    {
        sink->EndFigure(D2D1_FIGURE_END_OPEN);
    }
    if (FAILED(sink->Close()))
    {
        return empty;
    }
    return path;
}

void CCanvas::FillIcon(ID2D1Geometry* path, float x, float y, UINT32 color, float alpha)
{
    ID2D1SolidColorBrush* brush = GetBrush(color);
    D2D1_MATRIX_3X2_F before = {};

    m_target->GetTransform(&before);
    m_target->SetTransform(D2D1::Matrix3x2F::Translation(x, y) * before);
    brush->SetOpacity(alpha);
    m_target->FillGeometry(path, brush);
    brush->SetOpacity(1.0f);
    m_target->SetTransform(before);
}

void CCanvas::ShadeIcon(ID2D1Geometry* path, float x, float y, UINT32 left, UINT32 right)
{
    const float ICON_SIZE = 16.0f;
    D2D1_MATRIX_3X2_F before = {};

    m_target->GetTransform(&before);
    m_target->SetTransform(D2D1::Matrix3x2F::Translation(x, y) * before);
    FillShape(path, 0.0f, ICON_SIZE, left, right, 1.0f);
    m_target->SetTransform(before);
}

void CCanvas::StrokeIcon(ID2D1Geometry* path, float x, float y, UINT32 color, float width)
{
    D2D1_MATRIX_3X2_F before = {};

    if (m_iconStroke.Get() == nullptr)
    {
        m_factory->CreateStrokeStyle(D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND), nullptr, 0, m_iconStroke.Put());
    }
    m_target->GetTransform(&before);
    m_target->SetTransform(D2D1::Matrix3x2F::Translation(x, y) * before);
    m_target->DrawGeometry(path, GetBrush(color), width, m_iconStroke.Get());
    m_target->SetTransform(before);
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

void CCanvas::DrawPlay(float x, float y, int direction, UINT32 color)
{
    const char* shape = "M-3.5 -5L-3.5 5L5 0Z";
    ComRef<ID2D1PathGeometry> path;

    if (direction < 0)
    {
        shape = "M3.5 -5L3.5 5L-5 0Z";
    }
    path = CreateIconPath(shape);
    if (path.Get() != nullptr)
    {
        FillIcon(path.Get(), x, y, color, 1.0f);
    }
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
    DWRITE_FONT_WEIGHT weight = DWRITE_FONT_WEIGHT_NORMAL;
    if (font == FONT_CODE)
    {
        name = &m_codeFont;
    }
    if (font == FONT_TITLE)
    {
        if (!m_titleFont.empty())
        {
            name = &m_titleFont;
        }
        if (m_titleBold)
        {
            weight = DWRITE_FONT_WEIGHT_BOLD;
        }
    }
    if (FAILED(m_write->CreateTextFormat(name->c_str(), nullptr, weight, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size, L"ko-kr", format.Put())))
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

// n 번째 글자가 시작하는 가로 위치를 모두 구한다. 글자 여러 개가 한 덩어리로 그려지면 같은 위치를 갖는다.
std::vector<float> CCanvas::GetCharPositions(IDWriteTextLayout* layout, size_t length)
{
    std::vector<float> positions;
    UINT32 count = 0;
    float x = 0.0f;

    layout->GetClusterMetrics(nullptr, 0, &count);
    std::vector<DWRITE_CLUSTER_METRICS> clusters(count);
    if (count > 0)
    {
        layout->GetClusterMetrics(&clusters[0], count, &count);
    }

    for (const DWRITE_CLUSTER_METRICS& cluster : clusters)
    {
        positions.insert(positions.end(), cluster.length, x);
        x += cluster.width;
    }

    // 끝 위치까지 물어볼 수 있도록 한 칸 더 채운다
    positions.resize(length + 1, x);
    return positions;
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

void CCanvas::PushRoundClip(const D2D1_RECT_F& rect, float corner)
{
    ComRef<ID2D1RoundedRectangleGeometry> shape;

    // 모양을 만들지 못하면 네모난 자리로 대신한다. 짝이 맞아야 하므로 어느 쪽이든 레이어는 하나 쌓는다.
    m_factory->CreateRoundedRectangleGeometry(D2D1::RoundedRect(rect, corner, corner), shape.Put());
    m_target->PushLayer(D2D1::LayerParameters(rect, shape.Get()), nullptr);
}

void CCanvas::PopRoundClip()
{
    m_target->PopLayer();
}

void CCanvas::PushMove(float moveX, float moveY, float scaleX, float scaleY, float x, float y)
{
    m_target->SetTransform(D2D1::Matrix3x2F::Scale(scaleX, scaleY, D2D1::Point2F(x, y)) * D2D1::Matrix3x2F::Translation(moveX + m_frame.left, moveY + m_frame.top));
}

void CCanvas::PopMove()
{
    m_target->SetTransform(D2D1::Matrix3x2F::Translation(m_frame.left, m_frame.top));
}

void CCanvas::RequestFrame()
{
    m_needsFrame = true;
}

bool CCanvas::NeedsFrame() const
{
    return m_needsFrame;
}

float CCanvas::GetScale() const
{
    return m_scale;
}

D2D1_SIZE_F CCanvas::GetSize() const
{
    RECT rect = {};

    GetClientRect(m_window, &rect);
    return D2D1::SizeF(std::max(0.0f, rect.right / m_scale - m_frame.left - m_frame.right), std::max(0.0f, rect.bottom / m_scale - m_frame.top - m_frame.bottom));
}

void CCanvas::SetFrame(float left, float top, float right, float bottom)
{
    m_frame = D2D1::RectF(left, top, right, bottom);
}

const D2D1_RECT_F& CCanvas::GetFrame() const
{
    return m_frame;
}

D2D1_POINT_2F CCanvas::FromPixel(int x, int y) const
{
    return D2D1::Point2F(x / m_scale - m_frame.left, y / m_scale - m_frame.top);
}

POINT CCanvas::ToPixel(float x, float y) const
{
    POINT point = { static_cast<LONG>((x + m_frame.left) * m_scale), static_cast<LONG>((y + m_frame.top) * m_scale) };

    return point;
}

RECT CCanvas::ToPixels(const D2D1_RECT_F& rect) const
{
    POINT first = ToPixel(rect.left, rect.top);
    RECT result = { first.x, first.y, 0, 0 };

    // 폭은 따로 계산한다. 자리에 따라 한 픽셀씩 늘었다 줄었다 하지 않게 하기 위해서다.
    result.right = result.left + static_cast<LONG>((rect.right - rect.left) * m_scale);
    result.bottom = result.top + static_cast<LONG>((rect.bottom - rect.top) * m_scale);
    return result;
}

void CCanvas::PushShapeClip(ID2D1Geometry* shape)
{
    m_target->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), shape), nullptr);
}

void CCanvas::PushFade(float alpha)
{
    m_target->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), nullptr, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, D2D1::IdentityMatrix(), alpha), nullptr);
}

void CCanvas::PopLayer()
{
    m_target->PopLayer();
}

void CCanvas::CoverCorners(const D2D1_RECT_F& rect, float corner, UINT32 color)
{
    // 모서리마다 네모의 꼭짓점과, 거기서 뻗는 방향
    const struct
    {
        float x;
        float y;
        float dirX;
        float dirY;
    } corners[] =
    {
        { rect.left, rect.top, 1.0f, 1.0f },
        { rect.right, rect.top, -1.0f, 1.0f },
        { rect.left, rect.bottom, 1.0f, -1.0f },
        { rect.right, rect.bottom, -1.0f, -1.0f }
    };
    ComRef<ID2D1PathGeometry> path;
    ComRef<ID2D1GeometrySink> sink;

    if (corner <= 0.0f || FAILED(m_factory->CreatePathGeometry(path.Put())) || FAILED(path->Open(sink.Put())))
    {
        return;
    }
    for (const auto& item : corners)
    {
        sink->BeginFigure(D2D1::Point2F(item.x, item.y), D2D1_FIGURE_BEGIN_FILLED);
        sink->AddLine(D2D1::Point2F(item.x + corner * item.dirX, item.y));
        AddTurn(sink.Get(), item.x + corner * item.dirX, item.y, item.x, item.y, item.x, item.y + corner * item.dirY);
        sink->EndFigure(D2D1_FIGURE_END_CLOSED);
    }
    if (SUCCEEDED(sink->Close()))
    {
        m_target->FillGeometry(path.Get(), GetBrush(color));
    }
}
