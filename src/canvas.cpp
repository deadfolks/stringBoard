#include "canvas.h"
#include "photos.h"
#include "resource.h"

#include <d2d1_1.h>
#include <dwrite_3.h>

#include <cmath>
#include <utility>

// brighter/darker push a colour towards white/black; perceivedBrightness is a
// weighted root-mean-square of RGB (green counts most).

Colour Colour::brighter (float amount) const
{
    const float k = 1.0f / (1.0f + amount);
    return { 1 - k * (1 - r), 1 - k * (1 - g), 1 - k * (1 - b), a };
}

Colour Colour::darker (float amount) const
{
    const float k = 1.0f / (1.0f + amount);
    return { r * k, g * k, b * k, a };
}

Colour Colour::mixedWith (Colour o, float t) const
{
    return { r + (o.r - r) * t, g + (o.g - g) * t, b + (o.b - b) * t, a + (o.a - a) * t };
}

float Colour::perceivedBrightness() const
{
    return std::sqrt (r * r * 0.241f + g * g * 0.691f + b * b * 0.068f);
}

COLORREF Colour::gdi() const
{
    return RGB ((int) std::lround (r * 255), (int) std::lround (g * 255), (int) std::lround (b * 255));
}

namespace graphics
{
    namespace
    {
        struct LoadedFace
        {
            ComPtr<IDWriteFontCollection1> collection;
            std::wstring family, gdiFamily;
            DWRITE_FONT_WEIGHT weight = DWRITE_FONT_WEIGHT_NORMAL;
            float emPerHeight = 1;      // em size for 1 DIP of ascent + descent
            float baselinePerHeight = 1;
        };

        ComPtr<ID2D1Factory> d2dFactory;
        ComPtr<IDWriteFactory5> dwrite;
        ComPtr<IDWriteInMemoryFontFileLoader> memoryLoader;
        LoadedFace faces[3];
        std::map<std::pair<int, int>, ComPtr<IDWriteTextFormat>> formats;
        std::map<std::pair<int, int>, HFONT> gdiFonts;

        std::pair<const void*, DWORD> resourceBytes (int id)
        {
            HRSRC res = FindResourceW (nullptr, MAKEINTRESOURCEW (id), RT_RCDATA);
            if (res == nullptr) return { nullptr, 0 };
            HGLOBAL mem = LoadResource (nullptr, res);
            return { LockResource (mem), SizeofResource (nullptr, res) };
        }

        bool loadFace (int resourceId, LoadedFace& out)
        {
            auto [data, size] = resourceBytes (resourceId);
            if (data == nullptr) return false;

            ComPtr<IDWriteFontFile> file;
            ComPtr<IDWriteFontSetBuilder1> builder;
            ComPtr<IDWriteFontSet> set;
            if (FAILED (memoryLoader->CreateInMemoryFontFileReference (dwrite.Get(), data, size, nullptr, &file))
                || FAILED (dwrite->CreateFontSetBuilder (&builder))
                || FAILED (builder->AddFontFile (file.Get()))
                || FAILED (builder->CreateFontSet (&set))
                || FAILED (dwrite->CreateFontCollectionFromFontSet (set.Get(), &out.collection)))
                return false;

            ComPtr<IDWriteFontFamily> family;
            ComPtr<IDWriteFont> font;
            ComPtr<IDWriteLocalizedStrings> names;
            if (FAILED (out.collection->GetFontFamily (0, &family))
                || FAILED (family->GetFont (0, &font))
                || FAILED (family->GetFamilyNames (&names)))
                return false;

            auto firstName = [] (IDWriteLocalizedStrings* s)
            {
                UINT32 len = 0;
                s->GetStringLength (0, &len);
                std::wstring name (len + 1, L'\0');
                s->GetString (0, name.data(), len + 1);
                name.resize (len);
                return name;
            };
            out.family = firstName (names.Get());

            // GDI knows the font by its older "Win32" family name.
            ComPtr<IDWriteLocalizedStrings> win32Names;
            BOOL exists = FALSE;
            font->GetInformationalStrings (DWRITE_INFORMATIONAL_STRING_WIN32_FAMILY_NAMES, &win32Names, &exists);
            out.gdiFamily = exists ? firstName (win32Names.Get()) : out.family;
            out.weight = font->GetWeight();

            DWRITE_FONT_METRICS m {};
            font->GetMetrics (&m);
            const float units = (float) (m.ascent + m.descent);
            out.emPerHeight = (float) m.designUnitsPerEm / units;
            out.baselinePerHeight = (float) m.ascent / units;

            DWORD added = 0;
            AddFontMemResourceEx (const_cast<void*> (data), size, nullptr, &added);
            return true;
        }

        IDWriteTextFormat* format (Font f)
        {
            const auto key = std::make_pair ((int) f.face, (int) std::lround (f.height * 100));
            auto& slot = formats[key];
            if (slot == nullptr)
            {
                auto& face = faces[(int) f.face];
                dwrite->CreateTextFormat (face.family.c_str(), face.collection.Get(), face.weight,
                                          DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                                          f.height * face.emPerHeight, L"en-us", &slot);
                if (slot != nullptr)
                    slot->SetLineSpacing (DWRITE_LINE_SPACING_METHOD_UNIFORM, f.height, f.height * face.baselinePerHeight);
            }
            return slot.Get();
        }

        ComPtr<IDWriteTextLayout> layout (const std::wstring& s, Font f, float width, float height, bool wrap)
        {
            ComPtr<IDWriteTextLayout> l;
            if (auto* fmt = format (f))
                dwrite->CreateTextLayout (s.c_str(), (UINT32) s.size(), fmt, width, height, &l);
            if (l != nullptr)
                l->SetWordWrapping (wrap ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP);
            return l;
        }
    }

    bool init()
    {
        if (FAILED (D2D1CreateFactory (D2D1_FACTORY_TYPE_SINGLE_THREADED, d2dFactory.GetAddressOf()))
            || FAILED (DWriteCreateFactory (DWRITE_FACTORY_TYPE_SHARED, __uuidof (IDWriteFactory5),
                                            reinterpret_cast<IUnknown**> (dwrite.GetAddressOf())))
            || FAILED (dwrite->CreateInMemoryFontFileLoader (&memoryLoader))
            || FAILED (dwrite->RegisterFontFileLoader (memoryLoader.Get())))
            return false;

        return loadFace (IDR_FONT_BODY, faces[(int) Face::body])
            && loadFace (IDR_FONT_TITLE, faces[(int) Face::title])
            && loadFace (IDR_FONT_MARKER, faces[(int) Face::marker]);
    }

    ID2D1Factory& d2d() { return *d2dFactory.Get(); }

    float textWidth (const std::wstring& text, Font f)
    {
        auto l = layout (text, f, 100000.0f, 1000.0f, false);
        DWRITE_TEXT_METRICS m {};
        if (l == nullptr || FAILED (l->GetMetrics (&m))) return 0;
        return m.widthIncludingTrailingWhitespace;
    }

    float wrappedHeight (const std::wstring& text, Font f, float width)
    {
        if (text.empty()) return 0;
        auto l = layout (text, f, width, 100000.0f, true);
        DWRITE_TEXT_METRICS m {};
        if (l == nullptr || FAILED (l->GetMetrics (&m))) return 0;
        return m.height;
    }

    HFONT gdiFont (Face face, float pixelHeight)
    {
        const auto key = std::make_pair ((int) face, (int) std::lround (pixelHeight * 100));
        auto& slot = gdiFonts[key];
        if (slot == nullptr)
        {
            auto& lf = faces[(int) face];
            slot = CreateFontW (-(int) std::lround (pixelHeight * lf.emPerHeight), 0, 0, 0, (int) lf.weight,
                                FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                                CLEARTYPE_QUALITY, DEFAULT_PITCH, lf.gdiFamily.c_str());
        }
        return slot;
    }
}

static D2D1_RECT_F rectF (Rect r)          { return D2D1::RectF (r.x, r.y, r.right(), r.bottom()); }
static D2D1_POINT_2F pointF (Point p)      { return D2D1::Point2F (p.x, p.y); }

Canvas::Canvas (ID2D1RenderTarget& target) : rt (target)
{
    rt.CreateSolidColorBrush (D2D1::ColorF (0, 0, 0), &solid);
    graphics::d2d().CreateStrokeStyle (D2D1::StrokeStyleProperties (D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND,
                                                                    D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND),
                                       nullptr, 0, &roundStroke);
}

ID2D1SolidColorBrush* Canvas::brush (Colour c)
{
    solid->SetColor (c.d2d());
    return solid.Get();
}

D2D1::Matrix3x2F Canvas::transform() const
{
    D2D1::Matrix3x2F m;
    rt.GetTransform (&m);
    return m;
}

void Canvas::setTransform (const D2D1::Matrix3x2F& m) { rt.SetTransform (m); }
void Canvas::pushClip (Rect r) { rt.PushAxisAlignedClip (rectF (r), D2D1_ANTIALIAS_MODE_ALIASED); }
void Canvas::popClip()         { rt.PopAxisAlignedClip(); }

void Canvas::fill (Rect r, Colour c)              { rt.FillRectangle (rectF (r), brush (c)); }
void Canvas::stroke (Rect r, Colour c, float w)   { rt.DrawRectangle (rectF (r), brush (c), w); }

void Canvas::fillVertical (Rect r, Colour top, Colour bottom)
{
    const D2D1_GRADIENT_STOP stops[] { { 0, top.d2d() }, { 1, bottom.d2d() } };
    ComPtr<ID2D1GradientStopCollection> collection;
    ComPtr<ID2D1LinearGradientBrush> b;
    if (FAILED (rt.CreateGradientStopCollection (stops, 2, &collection))
        || FAILED (rt.CreateLinearGradientBrush ({ pointF ({ r.x, r.y }), pointF ({ r.x, r.bottom() }) },
                                                 collection.Get(), &b)))
        return;
    rt.FillRectangle (rectF (r), b.Get());
}

void Canvas::fillRounded (Rect r, float radius, Colour c)
{
    rt.FillRoundedRectangle (D2D1::RoundedRect (rectF (r), radius, radius), brush (c));
}

void Canvas::strokeRounded (Rect r, float radius, Colour c, float width)
{
    rt.DrawRoundedRectangle (D2D1::RoundedRect (rectF (r), radius, radius), brush (c), width);
}

void Canvas::fillEllipse (Rect box, Colour c)
{
    rt.FillEllipse (D2D1::Ellipse (pointF (box.centre()), box.w * 0.5f, box.h * 0.5f), brush (c));
}

void Canvas::fillEllipseRadial (Rect box, Point centre, float radius, Colour inner, Colour outer)
{
    const D2D1_GRADIENT_STOP stops[] { { 0, inner.d2d() }, { 1, outer.d2d() } };
    ComPtr<ID2D1GradientStopCollection> collection;
    ComPtr<ID2D1RadialGradientBrush> b;
    if (FAILED (rt.CreateGradientStopCollection (stops, 2, &collection))
        || FAILED (rt.CreateRadialGradientBrush (D2D1::RadialGradientBrushProperties (pointF (centre), {}, radius, radius),
                                                 collection.Get(), &b)))
        return;
    rt.FillEllipse (D2D1::Ellipse (pointF (box.centre()), box.w * 0.5f, box.h * 0.5f), b.Get());
}

void Canvas::line (Point a, Point b, Colour c, float width)
{
    rt.DrawLine (pointF (a), pointF (b), brush (c), width);
}

void Canvas::strokeSag (const Sag& s, Colour c, float width)
{
    ComPtr<ID2D1PathGeometry> path;
    ComPtr<ID2D1GeometrySink> sink;
    if (FAILED (graphics::d2d().CreatePathGeometry (&path)) || FAILED (path->Open (&sink)))
        return;
    sink->BeginFigure (pointF (s.a), D2D1_FIGURE_BEGIN_HOLLOW);
    sink->AddQuadraticBezier (D2D1::QuadraticBezierSegment (pointF (s.control), pointF (s.b)));
    sink->EndFigure (D2D1_FIGURE_END_OPEN);
    sink->Close();
    rt.DrawGeometry (path.Get(), brush (c), width, roundStroke.Get());
}

static ComPtr<ID2D1PathGeometry> polygon (const std::vector<Point>& points)
{
    ComPtr<ID2D1PathGeometry> path;
    ComPtr<ID2D1GeometrySink> sink;
    if (points.size() < 3 || FAILED (graphics::d2d().CreatePathGeometry (&path)) || FAILED (path->Open (&sink)))
        return nullptr;
    sink->BeginFigure (pointF (points.front()), D2D1_FIGURE_BEGIN_FILLED);
    for (size_t i = 1; i < points.size(); ++i)
        sink->AddLine (pointF (points[i]));
    sink->EndFigure (D2D1_FIGURE_END_CLOSED);
    sink->Close();
    return path;
}

void Canvas::strokeLines (const std::vector<Point>& points, Colour c, float width)
{
    if (points.empty()) return;
    if (points.size() == 1)
    {
        fillEllipse ({ points[0].x - width * 0.5f, points[0].y - width * 0.5f, width, width }, c);
        return;
    }

    // through the midpoints, each point a control point: a hand-drawn line without the corners
    ComPtr<ID2D1PathGeometry> path;
    ComPtr<ID2D1GeometrySink> sink;
    if (FAILED (graphics::d2d().CreatePathGeometry (&path)) || FAILED (path->Open (&sink)))
        return;
    sink->BeginFigure (pointF (points[0]), D2D1_FIGURE_BEGIN_HOLLOW);
    for (size_t i = 1; i + 1 < points.size(); ++i)
        sink->AddQuadraticBezier (D2D1::QuadraticBezierSegment (pointF (points[i]), pointF ((points[i] + points[i + 1]) * 0.5f)));
    sink->AddLine (pointF (points.back()));
    sink->EndFigure (D2D1_FIGURE_END_OPEN);
    sink->Close();
    rt.DrawGeometry (path.Get(), brush (c), width, roundStroke.Get());
}

void Canvas::fillPolygon (const std::vector<Point>& points, Colour c)
{
    if (auto path = polygon (points)) rt.FillGeometry (path.Get(), brush (c));
}

void Canvas::strokePolygon (const std::vector<Point>& points, Colour c, float width)
{
    if (auto path = polygon (points)) rt.DrawGeometry (path.Get(), brush (c), width, roundStroke.Get());
}

void Canvas::text (const std::wstring& s, Font f, Colour c, Rect r, Align align)
{
    auto l = graphics::layout (s, f, r.w, r.h, false);
    if (l == nullptr) return;

    switch (align)
    {
        case Align::centre:      l->SetTextAlignment (DWRITE_TEXT_ALIGNMENT_CENTER); break;
        case Align::centreRight: l->SetTextAlignment (DWRITE_TEXT_ALIGNMENT_TRAILING); break;
        default:                 l->SetTextAlignment (DWRITE_TEXT_ALIGNMENT_LEADING); break;
    }
    switch (align)
    {
        case Align::topLeft:    l->SetParagraphAlignment (DWRITE_PARAGRAPH_ALIGNMENT_NEAR); break;
        case Align::bottomLeft: l->SetParagraphAlignment (DWRITE_PARAGRAPH_ALIGNMENT_FAR); break;
        default:                l->SetParagraphAlignment (DWRITE_PARAGRAPH_ALIGNMENT_CENTER); break;
    }

    ComPtr<IDWriteInlineObject> dots;
    if (SUCCEEDED (graphics::dwrite->CreateEllipsisTrimmingSign (l.Get(), &dots)))
    {
        const DWRITE_TRIMMING trim { DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0 };
        l->SetTrimming (&trim, dots.Get());
    }
    rt.PushAxisAlignedClip (rectF (r), D2D1_ANTIALIAS_MODE_ALIASED);
    rt.DrawTextLayout (pointF ({ r.x, r.y }), l.Get(), brush (c));
    rt.PopAxisAlignedClip();
}

void Canvas::wrappedText (const std::wstring& s, Font f, Colour c, Rect r)
{
    if (auto l = graphics::layout (s, f, r.w, r.h, true))
        rt.DrawTextLayout (pointF ({ r.x, r.y }), l.Get(), brush (c));
}

void Canvas::gloss (Rect r)
{
    if (shine == nullptr)
    {
        // Over a unit square, stretched to each card. A little shade either side,
        // or a white shine wouldn't show on a white border.
        const D2D1_GRADIENT_STOP stops[] {
            { 0.00f, { 0, 0, 0, 0.0f } },  { 0.20f, { 1, 1, 1, 0.0f } },  { 0.30f, { 1, 1, 1, 0.65f } },
            { 0.42f, { 1, 1, 1, 0.0f } },  { 0.55f, { 0, 0, 0, 0.045f } }, { 1.00f, { 0, 0, 0, 0.075f } } };
        ComPtr<ID2D1GradientStopCollection> collection;
        if (FAILED (rt.CreateGradientStopCollection (stops, 6, &collection))
            || FAILED (rt.CreateLinearGradientBrush ({ { 0, 0 }, { 1, 1 } }, collection.Get(), &shine)))
            return;
    }
    shine->SetTransform (D2D1::Matrix3x2F::Scale (r.w, r.h) * D2D1::Matrix3x2F::Translation (r.x, r.y));
    rt.FillRectangle (rectF (r), shine.Get());
}

void Canvas::fillPattern (Rect area, const std::string& name, const std::function<Tile()>& makeTile,
                          const D2D1::Matrix3x2F& placement)
{
    if (auto* b = pattern (name, makeTile))
    {
        b->SetTransform (placement);
        rt.FillRectangle (rectF (area), b);
    }
}

void Canvas::fillPolygonPattern (const std::vector<Point>& points, const std::string& name,
                                 const std::function<Tile()>& makeTile, const D2D1::Matrix3x2F& placement)
{
    auto* b = pattern (name, makeTile);
    auto path = polygon (points);
    if (b == nullptr || path == nullptr) return;
    b->SetTransform (placement);
    rt.FillGeometry (path.Get(), b);
}

ID2D1BitmapBrush* Canvas::pattern (const std::string& name, const std::function<Tile()>& makeTile)
{
    auto& slot = patterns[name];
    if (slot == nullptr)
    {
        const auto tile = makeTile();
        const float dpi = 96.0f * (float) tile.pixels / tile.dips;    // more pixels than DIPs = sharper on hi-DPI
        ComPtr<ID2D1Bitmap> bitmap;
        if (FAILED (rt.CreateBitmap (D2D1::SizeU ((UINT32) tile.pixels, (UINT32) tile.pixels), tile.argb.data(),
                                     (UINT32) tile.pixels * 4,
                                     D2D1::BitmapProperties (D2D1::PixelFormat (DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), dpi, dpi),
                                     &bitmap))
            || FAILED (rt.CreateBitmapBrush (bitmap.Get(),
                                             D2D1::BitmapBrushProperties (D2D1_EXTEND_MODE_WRAP, D2D1_EXTEND_MODE_WRAP,
                                                                          D2D1_BITMAP_INTERPOLATION_MODE_LINEAR),
                                             &slot)))
            return nullptr;
    }
    return slot.Get();
}

void Canvas::fillFrame (Rect outer, Rect inner, float radius, Colour top, Colour middle, Colour bottom)
{
    ComPtr<ID2D1RectangleGeometry> outerShape;
    ComPtr<ID2D1RoundedRectangleGeometry> innerShape;
    ComPtr<ID2D1PathGeometry> frame;
    ComPtr<ID2D1GeometrySink> sink;
    auto& f = graphics::d2d();
    if (FAILED (f.CreateRectangleGeometry (rectF (outer), &outerShape))
        || FAILED (f.CreateRoundedRectangleGeometry (D2D1::RoundedRect (rectF (inner), radius, radius), &innerShape))
        || FAILED (f.CreatePathGeometry (&frame))
        || FAILED (frame->Open (&sink))
        || FAILED (outerShape->CombineWithGeometry (innerShape.Get(), D2D1_COMBINE_MODE_EXCLUDE, nullptr, sink.Get()))
        || FAILED (sink->Close()))
        return;

    const D2D1_GRADIENT_STOP stops[] { { 0, top.d2d() }, { 0.5f, middle.d2d() }, { 1, bottom.d2d() } };
    ComPtr<ID2D1GradientStopCollection> collection;
    ComPtr<ID2D1LinearGradientBrush> wood;
    if (FAILED (rt.CreateGradientStopCollection (stops, 3, &collection))
        || FAILED (rt.CreateLinearGradientBrush ({ pointF ({ 0, outer.y }), pointF ({ 0, outer.bottom() }) },
                                                 collection.Get(), &wood)))
        return;
    rt.FillGeometry (frame.Get(), wood.Get());
}

bool Canvas::photo (const std::filesystem::path& file, Rect r)
{
    const auto key = file.lexically_normal().wstring();
    auto it = photoBitmaps.find (key);
    if (it == photoBitmaps.end())
    {
        auto* pixels = photos::pixels (file);
        ComPtr<ID2D1Bitmap> bitmap;
        if (pixels == nullptr || FAILED (rt.CreateBitmapFromWicBitmap (pixels, nullptr, &bitmap)))
            return false;    // not remembered, so it shows up once the file does
        it = photoBitmaps.emplace (key, bitmap).first;
    }

    // Pictures are mostly drawn much smaller than they are; plain linear
    // scaling makes them shimmer, so use the better filter where there is one.
    ComPtr<ID2D1DeviceContext> dc;
    const auto dest = rectF (r);
    if (SUCCEEDED (rt.QueryInterface (IID_PPV_ARGS (&dc))))
        dc->DrawBitmap (it->second.Get(), &dest, 1.0f, D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC, nullptr, nullptr);
    else
        rt.DrawBitmap (it->second.Get(), dest, 1.0f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
    return true;
}
