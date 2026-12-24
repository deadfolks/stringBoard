// Drawing: a thin layer over Direct2D and DirectWrite. Sizes are in DIPs (1/96 inch).
#pragma once

#include "geometry.h"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include <d2d1.h>
#include <dwrite.h>
#include <windows.h>
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;

struct Colour
{
    float r = 0, g = 0, b = 0, a = 1;

    static constexpr Colour argb (uint32_t c)
    {
        return { (float) ((c >> 16) & 0xff) / 255.0f, (float) ((c >> 8) & 0xff) / 255.0f,
                 (float) (c & 0xff) / 255.0f, (float) (c >> 24) / 255.0f };
    }

    Colour withAlpha (float alpha) const          { return { r, g, b, alpha }; }
    Colour withMultipliedAlpha (float k) const    { return { r, g, b, a * k }; }
    Colour brighter (float amount) const;
    Colour darker (float amount) const;
    Colour mixedWith (Colour o, float t) const;
    float perceivedBrightness() const;

    D2D1_COLOR_F d2d() const                      { return { r, g, b, a }; }
    COLORREF gdi() const;
};

enum class Face { body, title, marker };
struct Font { Face face; float height; };   // height = ascent + descent, in DIPs

enum class Align { topLeft, centreLeft, bottomLeft, centre, centreRight };

namespace graphics
{
    bool init();     // Direct2D, DirectWrite and the two embedded fonts
    ID2D1Factory& d2d();

    float textWidth (const std::wstring& text, Font f);
    float wrappedHeight (const std::wstring& text, Font f, float width);

    // A GDI font for the edit boxes, matching the DirectWrite one. Cached; don't delete it.
    HFONT gdiFont (Face face, float pixelHeight);
}

class Canvas
{
public:
    explicit Canvas (ID2D1RenderTarget& target);

    D2D1::Matrix3x2F transform() const;
    void setTransform (const D2D1::Matrix3x2F& m);
    void pushClip (Rect r);
    void popClip();

    void fill (Rect r, Colour c);
    void fillVertical (Rect r, Colour top, Colour bottom);
    void stroke (Rect r, Colour c, float width);
    void fillRounded (Rect r, float radius, Colour c);
    void strokeRounded (Rect r, float radius, Colour c, float width);
    void fillEllipse (Rect box, Colour c);
    void fillEllipseRadial (Rect box, Point centre, float radius, Colour inner, Colour outer);
    void line (Point a, Point b, Colour c, float width);
    void strokeSag (const Sag& s, Colour c, float width);   // round ends
    void fillPolygon (const std::vector<Point>& points, Colour c);
    void strokeLines (const std::vector<Point>& points, Colour c, float width);   // round ends and corners, smoothed
    void strokePolygon (const std::vector<Point>& points, Colour c, float width);

    void text (const std::wstring& s, Font f, Colour c, Rect r, Align align);   // one line, ... when too long
    void wrappedText (const std::wstring& s, Font f, Colour c, Rect r);

    // A diagonal shine across r, as on glossy plastic. The brush is made once.
    void gloss (Rect r);

    // A square tile made once from raw pixels (0xAARRGGBB, colours premultiplied
    // by alpha), then repeated, e.g. the cork.
    struct Tile { int pixels = 0; float dips = 0; std::vector<uint32_t> argb; };
    void fillPattern (Rect area, const std::string& name, const std::function<Tile()>& makeTile,
                      const D2D1::Matrix3x2F& placement);
    void fillPolygonPattern (const std::vector<Point>& points, const std::string& name,
                             const std::function<Tile()>& makeTile, const D2D1::Matrix3x2F& placement);

    // The board's wooden frame: everything in `outer` that isn't in the rounded `inner`.
    void fillFrame (Rect outer, Rect inner, float radius, Colour top, Colour middle, Colour bottom);

    // A picture file stretched into r. False (nothing drawn) if it can't be read.
    bool photo (const std::filesystem::path& file, Rect r);

private:
    ID2D1RenderTarget& rt;
    ComPtr<ID2D1SolidColorBrush> solid;
    ComPtr<ID2D1StrokeStyle> roundStroke;
    ComPtr<ID2D1LinearGradientBrush> shine;
    std::map<std::string, ComPtr<ID2D1BitmapBrush>> patterns;
    std::map<std::wstring, ComPtr<ID2D1Bitmap>> photoBitmaps;

    ID2D1SolidColorBrush* brush (Colour c);
    ID2D1BitmapBrush* pattern (const std::string& name, const std::function<Tile()>& makeTile);
};
