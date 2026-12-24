#include "paint.h"
#include "photos.h"
#include "str.h"

#include <algorithm>
#include <cmath>

namespace
{
    // Small fixed-seed generator: the cork and every string's fuzz come out
    // the same on each repaint instead of crawling.
    struct Random
    {
        uint64_t state;
        explicit Random (uint64_t seed) : state (seed * 0x9e3779b97f4a7c15ull + 1) {}

        uint32_t next()
        {
            state ^= state << 13;
            state ^= state >> 7;
            state ^= state << 17;
            return (uint32_t) (state >> 32);
        }
        float nextFloat() { return (float) (next() >> 8) / 16777216.0f; }
        bool nextBool()   { return (next() & 0x80000000u) != 0; }
    };

    uint32_t hashOf (int x, int y)
    {
        uint32_t h = (uint32_t) x * 374761393u + (uint32_t) y * 668265263u;
        h = (h ^ (h >> 13)) * 1274126177u;
        return h ^ (h >> 16);
    }

    constexpr float radiansToDegrees = 57.29578f;

    // In radians. Dropped pictures carry their own ("tilt", degrees, in the
    // file); other cards get a slight one from their id.
    float tilt (const Note& n)
    {
        if (auto* v = n.extra.find ("tilt"); v != nullptr && v->isNumber())
            return std::clamp ((float) v->number, -15.0f, 15.0f) / radiansToDegrees;
        return ((float) (stableHash (n.id) % 1000) / 1000.0f - 0.5f) * 0.07f;
    }

    Colour pinColour (const Note& n)
    {
        static const Colour colours[] { palette::red, palette::yellow, palette::lavender, palette::green };
        return colours[(stableHash (n.id) >> 4) % 4];
    }

    // Where a string's label goes: the middle, or slid along the string to the
    // nearest spot no card and no other label covers. Nothing when there's no such spot.
    std::optional<Rect> tagSpot (const Board& board, const Yarn& y, float width, const std::vector<Rect>& taken)
    {
        const auto sag = Sag::between (board.find (y.from)->pin(), board.find (y.to)->pin(), y.slack);
        for (float t : { 0.5f, 0.42f, 0.58f, 0.34f, 0.66f, 0.26f, 0.74f, 0.18f, 0.82f, 0.12f, 0.88f })
        {
            const auto p = sag.at (t);
            const Rect tag { p.x - width * 0.5f, p.y - 10, width, 20 };
            if (std::none_of (board.notes.begin(), board.notes.end(), [&] (const Note& n) { return n.bounds().intersects (tag); })
                && std::none_of (taken.begin(), taken.end(), [&] (const Rect& r) { return r.expanded (2).intersects (tag); }))
                return tag;
        }
        return std::nullopt;
    }
}

Colour cardColour (const std::wstring& name)
{
    if (name == L"yellow")   return Colour::argb (0xfff7dd7a);
    if (name == L"red")      return Colour::argb (0xfff0b49a);
    if (name == L"lavender") return Colour::argb (0xffd3cde8);
    if (name == L"green")    return Colour::argb (0xffbfcdb0);
    return Colour::argb (0xfffbf7ee);
}

Colour yarnColour (const std::wstring& name)
{
    if (name == L"yellow")   return Colour::argb (0xffe0a400);
    if (name == L"lavender") return Colour::argb (0xff7466b0);
    if (name == L"green")    return Colour::argb (0xff3d6a2c);
    if (name == L"black")    return Colour::argb (0xff242424);
    if (name == L"white")    return Colour::argb (0xffece6dc);
    return Colour::argb (0xffb01e10);
}

Colour inkColour (const std::wstring& name)
{
    // see-through enough that the picture shows under it, not so much it looks faint
    constexpr float alpha = 0.78f;
    if (name == L"yellow") return Colour::argb (0xfff2e600).withAlpha (0.6f);    // a highlighter is thinner ink
    if (name == L"green")  return Colour::argb (0xff1f9e3a).withAlpha (alpha);
    if (name == L"blue")   return Colour::argb (0xff2456d6).withAlpha (alpha);
    if (name == L"black")  return Colour::argb (0xff151515).withAlpha (alpha);
    if (name == L"white")  return Colour::argb (0xfff7f7f2).withAlpha (alpha);
    return Colour::argb (0xffe0141a).withAlpha (alpha);
}

Colour tapeColour (const std::wstring& name)
{
    if (name == L"white")    return Colour::argb (0xfff4f1ea);
    if (name == L"yellow")   return Colour::argb (0xfff2d45c);
    if (name == L"red")      return Colour::argb (0xffe58e72);
    if (name == L"lavender") return Colour::argb (0xffc4bce2);
    if (name == L"green")    return Colour::argb (0xffb2c49a);
    return Colour::argb (0xffe6d6ae);    // masking tape
}

std::wstring linkLabel (const std::wstring& link)
{
    auto s = link;
    if (auto p = s.find (L"://"); p != std::wstring::npos) s = s.substr (p + 3);
    if (str::startsWith (s, L"www.")) s = s.substr (4);
    return s.size() > 34 ? s.substr (0, 33) + L"..." : s;
}

uint32_t yarnSeed (const Yarn& y) { return stableHash (y.from + L">" + y.to); }

namespace
{
    constexpr float photoBorder = 10;

    // The long side of the picture: small, medium, large, each half again the last.
    float photoLongest (const Note& n)
    {
        if (n.photoSize == L"large")  return 450;
        if (n.photoSize == L"medium") return 300;
        return 200;
    }

    bool hasPhoto (const Note& n) { return n.photoBox.w > 0; }
    float sideInset (const Note& n) { return hasPhoto (n) ? photoBorder : 14; }
}

// A plain note is as wide as its words want. A photo card is as wide as its
// picture (fitted into a square of its size) plus a white border, with the words under
// it like a caption, and a deeper bottom edge when there are none.
void layoutNote (Note& n)
{
    const auto titleFont = fonts::title (19), bodyFont = fonts::body (13.5f);

    if (n.tape)    // one strip, as long as the writing on it
    {
        n.photoBox = {};
        n.linkRows.clear();
        n.titleH = n.textH = 0;
        n.w = std::max (90.0f, graphics::textWidth (n.text, fonts::marker (21)) + 40);
        n.h = 32;
        return;
    }

    n.photoBox = {};
    if (! n.photoFile.empty())
    {
        const float longest = photoLongest (n);
        float pw = longest, ph = longest * 0.75f;    // the placeholder when it can't be read
        if (auto px = photos::size (n.photoFile))
        {
            const float k = longest / (float) std::max (px->first, px->second);
            pw = std::max (40.0f, (float) px->first * k);
            ph = std::max (40.0f, (float) px->second * k);
        }
        if (! n.border)    // just the picture: no frame, no caption (the words are kept, only not shown)
        {
            n.photoBox = { 0, 0, std::round (pw), std::round (ph) };
            n.w = n.photoBox.w;
            n.h = n.photoBox.h;
            n.bodyTop = n.h;
            n.titleH = n.textH = 0;
            n.linkRows.clear();
            return;
        }
        n.photoBox = { photoBorder, photoBorder, std::round (pw), std::round (ph) };
        n.w = n.photoBox.w + photoBorder * 2;
        n.bodyTop = n.photoBox.bottom() + 8;
    }
    else
    {
        // As wide as the longest line wants, within reason; then wrap.
        float want = graphics::textWidth (n.title, titleFont) + 34;
        for (auto& line : str::lines (n.text))
            want = std::max (want, graphics::textWidth (line, bodyFont) + 30);
        n.w = std::clamp (want, 150.0f, 290.0f);
        n.bodyTop = 28;
    }

    const float side = sideInset (n), inner = n.w - side * 2;
    const bool showUntitled = ! hasPhoto (n);    // a photo needs no title
    n.titleH = n.title.empty() && ! showUntitled ? 0
             : graphics::wrappedHeight (n.title.empty() ? L"untitled" : n.title, titleFont, inner);
    n.textH = graphics::wrappedHeight (n.text, bodyFont, inner);

    float y = n.bodyTop + n.titleH + (n.textH > 0 ? 6 + n.textH : 0);
    n.linkRows.clear();
    if (! n.links.empty()) y += 6;
    for (size_t i = 0; i < n.links.size(); ++i, y += 18)
        n.linkRows.push_back ({ side, y, inner, 18 });

    const bool words = n.titleH > 0 || n.textH > 0 || ! n.links.empty();
    n.h = hasPhoto (n) && ! words ? n.photoBox.bottom() + 34 : y + (hasPhoto (n) ? 10 : 14);
}

void layoutAll (Board& b)
{
    for (auto& n : b.notes) layoutNote (n);
}

Rect inkFrame (const Note& n)
{
    return n.photoBox.w > 0 ? n.photoBox.translated (n.pos.x, n.pos.y) : n.bounds();
}

Point straightened (const Note& n, Point board)
{
    const auto c = n.bounds().centre();
    const float a = -tilt (n), s = std::sin (a), k = std::cos (a);
    const auto d = board - c;
    return c + Point { d.x * k - d.y * s, d.x * s + d.y * k };
}

// Cork is pressed granules of mixed sizes, each sitting a little higher or
// lower than its neighbours, with its own shade, and peppered with small dark
// pits. That's built as a height map, then lit from the top-left (where the
// pins and card shadows say the light is). It's all worked out once into a
// tile, so it costs nothing per frame.
namespace
{
    constexpr int corkPixels = 512;

    int wrapped (int v, int n) { return ((v % n) + n) % n; }

    // One layer of granules: a grid of cells, one granule somewhere in each.
    // Each pixel belongs to its nearest granule and takes that granule's
    // height and shade, rounded off a little towards the granule's edge.
    void addGranules (int cells, float weight, uint64_t seed, std::vector<float>& height, std::vector<float>& tone)
    {
        struct Granule { float x, y, lift, shade; };
        Random r (seed);
        std::vector<Granule> granules ((size_t) cells * cells);
        for (auto& g : granules) g = { r.nextFloat(), r.nextFloat(), r.nextFloat(), r.nextFloat() };

        const float cellPx = (float) corkPixels / (float) cells;
        for (int y = 0; y < corkPixels; ++y)
            for (int x = 0; x < corkPixels; ++x)
            {
                const float px = ((float) x + 0.5f) / cellPx, py = ((float) y + 0.5f) / cellPx;
                const int cx = (int) px, cy = (int) py;
                float nearest = 1e9f, second = 1e9f;    // squared distances until the end
                const Granule* owner = nullptr;
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx)
                    {
                        const auto& g = granules[(size_t) (wrapped (cy + dy, cells) * cells + wrapped (cx + dx, cells))];
                        const float ox = (float) (cx + dx) + g.x - px, oy = (float) (cy + dy) + g.y - py;
                        const float d = ox * ox + oy * oy;
                        if (d < nearest) { second = nearest; nearest = d; owner = &g; }
                        else if (d < second) second = d;
                    }
                const float edge = std::clamp ((std::sqrt (second) - std::sqrt (nearest)) / 0.35f, 0.0f, 1.0f);
                const auto i = (size_t) (y * corkPixels + x);
                height[i] += weight * (owner->lift * 0.7f + 0.3f * edge);
                tone[i] += weight * owner->shade;
            }
    }

    uint32_t corkPixel (Colour c, float light)
    {
        auto channel = [light] (float v) { return (uint32_t) std::lround (std::clamp (v * light, 0.0f, 1.0f) * 255); };
        return 0xff000000u | channel (c.r) << 16 | channel (c.g) << 8 | channel (c.b);
    }
}

static Canvas::Tile makeCork()
{
    constexpr int size = corkPixels;
    std::vector<float> height ((size_t) size * size), tone ((size_t) size * size), pit ((size_t) size * size);
    addGranules (90, 0.55f, 7, height, tone);    // fine grain
    addGranules (38, 0.30f, 8, height, tone);    // coarser lumps under it
    addGranules (14, 0.15f, 9, height, tone);    // broad, gentle unevenness

    Random r (10);
    for (int k = 0; k < 2600; ++k)
    {
        const float cx = r.nextFloat() * size, cy = r.nextFloat() * size;
        const float radius = 0.7f + r.nextFloat() * r.nextFloat() * 2.2f, depth = 0.3f + r.nextFloat() * 0.5f;
        for (int y = (int) (cy - radius) - 1; y <= (int) (cy + radius) + 1; ++y)
            for (int x = (int) (cx - radius) - 1; x <= (int) (cx + radius) + 1; ++x)
            {
                const float d = Point { (float) x, (float) y }.distanceTo ({ cx, cy }) / radius;
                if (d < 1) pit[(size_t) (wrapped (y, size) * size + wrapped (x, size))] += depth * (1 - d * d);
            }
    }

    const Colour dark = Colour::argb (0xff87552c), light = Colour::argb (0xffd9a46d);
    const float lx = -0.5f, ly = -0.62f, lz = 0.6f, lightLen = std::sqrt (lx * lx + ly * ly + lz * lz);
    const float steepness = 1.5f;
    auto h = [&] (int x, int y)
    {
        const auto i = (size_t) (wrapped (y, size) * size + wrapped (x, size));
        return height[i] - pit[i];
    };

    Canvas::Tile tile { size, 256, std::vector<uint32_t> ((size_t) size * size) };
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x)
        {
            const auto i = (size_t) (y * size + x);
            const float nx = -(h (x + 1, y) - h (x - 1, y)) * steepness, ny = -(h (x, y + 1) - h (x, y - 1)) * steepness;
            const float facing = (nx * lx + ny * ly + lz) / (std::sqrt (nx * nx + ny * ny + 1) * lightLen);
            const float shade = 1 + 0.7f * (facing - lz / lightLen);                     // flat ground = unchanged
            const float hollow = 1 - 0.55f * std::min (1.0f, pit[i]);                    // pits hold shadow

            float t = std::clamp ((tone[i] - 0.5f) * 1.6f + 0.5f, 0.0f, 1.0f);          // spread the granule shades out
            t = std::clamp (t + ((float) (hashOf (x, y) & 0xff) / 255.0f - 0.5f) * 0.1f, 0.0f, 1.0f);
            tile.argb[i] = corkPixel (dark.mixedWith (light, t), shade * hollow);
        }
    return tile;
}

void paintCork (Canvas& g, Rect area, const D2D1::Matrix3x2F& boardToScreen)
{
    g.fillPattern (area, "cork", makeCork, boardToScreen);
}

void paintCard (Canvas& g, const Note& n, bool selected)
{
    const auto r = n.bounds();
    const auto outer = g.transform();
    g.setTransform (D2D1::Matrix3x2F::Rotation (tilt (n) * radiansToDegrees, { r.centre().x, r.centre().y }) * outer);

    // shadow, then the paper, a touch darker towards the bottom
    g.fill (r.translated (3, 5), palette::black.withAlpha (0.18f));
    g.fill (r.translated (1, 2).expanded (1), palette::black.withAlpha (0.12f));
    const bool framed = ! hasPhoto (n) || n.border;    // a borderless photo is only the print
    const auto base = cardColour (n.colour);
    if (framed) g.fillVertical (r, base.brighter (0.04f), base.darker (0.06f));

    if (hasPhoto (n) && framed)    // glossy plastic; the picture goes over it, so it shows on the border
    {
        g.gloss (r);
        g.stroke (r.reduced (0.5f), palette::black.withAlpha (0.10f), 1);
        g.stroke (r.reduced (1.5f), palette::white.withAlpha (0.55f), 1);
    }

    if (selected)
        g.stroke (r.expanded (0.75f), palette::lavender, 2.5f);

    if (hasPhoto (n))
    {
        const auto box = n.photoBox.translated (r.x, r.y);
        if (! g.photo (n.photoFile, box))
        {
            g.fill (box, palette::cream.darker (0.25f));
            g.text (L"picture not found", fonts::title (16), palette::ink.withAlpha (0.55f),
                    box.translated (0, -10), Align::centre);
            g.text (n.photoFile.filename().wstring(), fonts::body (11.5f), palette::ink.withAlpha (0.45f),
                    { box.x + 8, box.centre().y + 4, box.w - 16, 16 }, Align::centre);
        }
        g.stroke (box.reduced (0.5f), palette::black.withAlpha (0.14f), 1);    // where the print meets the border
    }

    const float x = r.x + sideInset (n), inner = n.w - sideInset (n) * 2;
    float y = r.y + n.bodyTop;
    if (n.title.empty() && n.titleH > 0)
        g.wrappedText (L"untitled", fonts::title (19), palette::ink.withAlpha (0.35f), { x, y, inner, n.titleH + 2 });
    else if (! n.title.empty() && n.titleH > 0)    // (a borderless photo shows no caption)
        g.wrappedText (n.title, fonts::title (19), palette::ink, { x, y, inner, n.titleH + 2 });
    y += n.titleH;

    if (n.textH > 0)
        g.wrappedText (n.text, fonts::body (13.5f), palette::ink.withAlpha (0.82f), { x, y + 6, inner, n.textH + 2 });

    for (size_t i = 0; i < n.linkRows.size(); ++i)
        g.text (L"\u2197 " + linkLabel (n.links[i]), fonts::body (12.5f), palette::link,
                n.linkRows[i].translated (r.x, r.y), Align::centreLeft);

    // marker on top of everything on the card, cut off at the edge of the picture
    // (older boards can hold lines drawn past it)
    const auto frame = inkFrame (n);
    auto onCard = [] (Point p) { return p.x >= 0 && p.x <= 1 && p.y >= 0 && p.y <= 1; };
    for (auto& line : n.ink)
    {
        const auto col = inkColour (line.colour);
        std::vector<Point> run;
        auto flush = [&]
        {
            if (run.size() > 1) g.strokeLines (run, col, markerWidth);
            run.clear();
        };
        auto toBoard = [&] (Point p) { return Point { frame.x + p.x * frame.w, frame.y + p.y * frame.h }; };
        if (line.points.size() == 1 && onCard (line.points[0]))
            g.strokeLines ({ toBoard (line.points[0]) }, col, markerWidth);    // a dot, as before
        for (size_t i = 1; i < line.points.size(); ++i)
        {
            Point a = line.points[i - 1], b = line.points[i];
            if (! clipToUnit (a, b)) { flush(); continue; }
            if (run.empty() || a.x != line.points[i - 1].x || a.y != line.points[i - 1].y)
            {
                flush();
                run.push_back (toBoard (a));
            }
            run.push_back (toBoard (b));
            if (b.x != line.points[i].x || b.y != line.points[i].y) flush();    // left the picture here
        }
        flush();
    }

    g.setTransform (outer);
}

// The paper of the tape, seen close: short fibres running every which way but
// mostly up and down (the crepe), light and dark, all very faint. Made once.
static Canvas::Tile makeFibres()
{
    constexpr int size = 128;
    Canvas::Tile tile { size, size, std::vector<uint32_t> ((size_t) size * size, 0) };
    Random r (11);
    for (int k = 0; k < 1100; ++k)
    {
        const bool light = r.nextBool();
        const uint32_t a = light ? 12 + r.next() % 40 : 10 + r.next() % 18;
        const uint32_t pixel = light ? a << 24 | a << 16 | a << 8 | a : a << 24;    // premultiplied white or black
        float x = r.nextFloat() * size, y = r.nextFloat() * size;
        const float dx = (r.nextFloat() - 0.5f) * 0.7f;
        for (int i = 2 + (int) (r.next() % 7); i > 0; --i, x += dx, y += 1)
            tile.argb[(size_t) (wrapped ((int) std::floor (y), size) * size + wrapped ((int) std::floor (x), size))] = pixel;
    }
    return tile;
}

// Torn off the roll by hand: put on crooked, ragged at both ends, thin
// enough that what's under it shows a little, written on with a marker.
// No two strips alike, but each one the same every time it's drawn.
void paintTape (Canvas& g, const Note& t, bool selected)
{
    const auto r = t.bounds();
    Random rnd (stableHash (t.id));
    const float angle = (rnd.nextFloat() - 0.5f) * 17.0f;    // degrees, either way
    const auto outer = g.transform();
    g.setTransform (D2D1::Matrix3x2F::Rotation (angle, { r.centre().x, r.centre().y }) * outer);

    // The outline: top and bottom barely off straight, a tear at each end. Each
    // end runs a bit long or short, on its own slant, in its own number of teeth.
    std::vector<Point> shape;
    const float thick = r.h + (rnd.nextFloat() - 0.5f) * 2.0f, top = r.centre().y - thick * 0.5f;
    auto tear = [&] (float x, float inwards, bool downwards)
    {
        const float over = rnd.nextFloat() * 6 - 1.5f, slant = (rnd.nextFloat() - 0.5f) * 7;
        const float ragged = 3 + rnd.nextFloat() * 4, bite = 1 + rnd.nextFloat() * 2.5f;
        const int teeth = 4 + (int) (rnd.next() % 5);
        for (int i = 0; i <= teeth; ++i)
        {
            const float t = (float) (downwards ? i : teeth - i) / (float) teeth;
            const float in = rnd.nextFloat() * ragged + (float) (i % 2) * bite - over + (t - 0.5f) * slant;
            shape.push_back ({ x + inwards * in, top + thick * t });
        }
    };
    tear (r.right(), -1, true);
    shape.push_back ({ r.x + r.w * (0.3f + rnd.nextFloat() * 0.4f), top + thick + (rnd.nextFloat() - 0.5f) * 1.6f });
    tear (r.x, 1, false);
    shape.push_back ({ r.x + r.w * (0.3f + rnd.nextFloat() * 0.4f), top + (rnd.nextFloat() - 0.5f) * 1.6f });

    std::vector<Point> shadow;
    for (auto& p : shape) shadow.push_back (p + Point { 1.5f, 2.5f });
    g.fillPolygon (shadow, palette::black.withAlpha (0.16f));

    const auto base = tapeColour (t.colour);
    g.fillPolygon (shape, base.withAlpha (0.88f));
    // the fibres, from a different part of the tile on each strip
    const float slideX = rnd.nextFloat() * 128, slideY = rnd.nextFloat() * 128;
    g.fillPolygonPattern (shape, "tape", makeFibres, D2D1::Matrix3x2F::Translation (r.x + slideX, r.y + slideY));
    for (int i = 1; i < 4; ++i)    // the crepe: faint lines along the strip
    {
        const float y = top + thick * ((float) i / 4 + (rnd.nextFloat() - 0.5f) * 0.14f);
        g.line ({ r.x + 6, y }, { r.right() - 6, y + (rnd.nextFloat() - 0.5f) * 2 }, base.darker (0.25f).withAlpha (0.10f), 0.8f);
    }
    if (rnd.nextFloat() < 0.5f)    // now and then a crease where it was smoothed down badly
    {
        const float x = r.x + r.w * (0.12f + rnd.nextFloat() * 0.76f), lean = (rnd.nextFloat() - 0.5f) * 18;
        const Point a { x - lean * 0.5f, top + 1 }, b { x + lean * 0.5f, top + thick - 1 };
        g.line (a, b, palette::white.withAlpha (0.28f), 1.2f);
        g.line (a + Point { 1.4f, 0 }, b + Point { 1.4f, 0 }, palette::black.withAlpha (0.07f), 0.9f);
    }
    g.line ({ r.x + 6, top + 0.5f }, { r.right() - 6, top + 0.5f }, palette::white.withAlpha (0.35f), 1);
    g.line ({ r.x + 6, top + thick - 0.5f }, { r.right() - 6, top + thick - 0.5f }, palette::black.withAlpha (0.10f), 1);

    if (selected)
        g.strokePolygon (shape, palette::lavender, 2.5f);

    if (! t.text.empty())
    {
        // the writing never quite lines up with the tape
        const float wobble = (rnd.nextFloat() - 0.5f) * 4.0f, nudge = (rnd.nextFloat() - 0.5f) * 6.0f;
        g.setTransform (D2D1::Matrix3x2F::Rotation (angle + wobble, { r.centre().x, r.centre().y }) * outer);
        g.text (t.text, fonts::marker (21), Colour::argb (0xff1d1c22).withAlpha (0.9f),
                { r.x + 8 + nudge, r.y - 2, r.w - 16, r.h + 4 }, Align::centre);
    }
    g.setTransform (outer);
}

void paintPin (Canvas& g, const Note& n)
{
    const auto c = n.pin();
    const auto col = pinColour (n);
    const float r = 7.5f;
    g.fillEllipse ({ c.x - 5, c.y + 1, 14, 11 }, palette::black.withAlpha (0.3f));
    const Point light { c.x - 3, c.y - 4 };
    g.fillEllipseRadial ({ c.x - r, c.y - r, r * 2, r * 2 }, light, light.distanceTo ({ c.x + r, c.y + r }),
                         col.brighter (0.7f), col.darker (0.6f));
    g.fillEllipse ({ c.x - 4.2f, c.y - 4.6f, 3.4f, 2.6f }, palette::white.withAlpha (0.75f));
}

// Yarn, not wire: a soft halo, a twisted ply, and loose fibres.
void paintString (Canvas& g, Point a, Point b, Colour col, uint32_t seed, bool live, float slack)
{
    const auto sag = Sag::between (a, b, slack);
    if (live) col = col.withAlpha (0.75f);

    const Point drop { 2.5f, 4.0f };
    g.strokeSag ({ sag.a + drop, sag.control + drop, sag.b + drop }, palette::black.withAlpha (0.28f), 3);
    g.strokeSag (sag, col.withMultipliedAlpha (0.16f), 6.5f);
    g.strokeSag (sag, col, 3);

    const float length = sag.roughLength();
    const bool pale = col.perceivedBrightness() > 0.7f;
    const auto ply = pale ? col.darker (0.35f) : col.darker (0.65f);
    const auto hair = col.mixedWith (pale ? Colour::argb (0xff8a8070) : palette::white, 0.5f);

    // the twist: short diagonal ticks across the strand
    const int ticks = std::max (2, (int) (length / 3.2f));
    for (int i = 1; i < ticks; ++i)
    {
        const float t = (float) i / (float) ticks;
        const auto p = sag.at (t), along = sag.direction (t), across = Point { -along.y, along.x };
        g.line (p - across * 1.4f - along * 1.1f, p + across * 1.4f + along * 1.1f, ply.withMultipliedAlpha (0.55f), 0.7f);
    }

    // the fuzz: stray fibres, mostly short, now and then a long one
    Random r (seed);
    const int hairs = (int) (length / 1.1f);
    for (int i = 0; i < hairs; ++i)
    {
        const float t = r.nextFloat();
        const auto p = sag.at (t), along = sag.direction (t);
        const float side = r.nextBool() ? 1.0f : -1.0f;
        const auto across = Point { -along.y, along.x } * side;
        const float lean = (r.nextFloat() - 0.5f) * 2.2f;
        const auto out = (across + along * lean) / std::sqrt (1 + lean * lean);
        const float len = r.nextFloat() < 0.1f ? 6 + r.nextFloat() * 5 : 1.5f + r.nextFloat() * 3.5f;

        const auto from = p + across * 1.1f;
        const auto bend = from + out * (len * 0.5f) + along * ((r.nextFloat() - 0.5f) * len * 0.6f);
        const auto to = from + out * len;
        const auto mid = from * 0.25f + bend * 0.5f + to * 0.25f;   // two short lines are plenty at this size
        const auto c = (r.nextBool() ? hair : col).withMultipliedAlpha (0.45f + r.nextFloat() * 0.45f);
        g.line (from, mid, c, 0.6f);
        g.line (mid, to, c, 0.6f);
    }
}

void paintTag (Canvas& g, const Board& board, const Yarn& y, std::vector<Rect>& taken)
{
    if (y.label.empty() || board.find (y.from) == nullptr || board.find (y.to) == nullptr) return;

    const auto font = fonts::body (12);
    const auto spot = tagSpot (board, y, graphics::textWidth (y.label, font) + 14, taken);
    if (! spot) return;

    const auto tag = *spot;
    taken.push_back (tag);
    g.fillRounded (tag.translated (1, 2), 3, palette::black.withAlpha (0.2f));
    g.fillRounded (tag, 3, palette::cream);
    g.strokeRounded (tag, 3, yarnColour (y.colour).darker (y.colour == L"white" ? 0.6f : 0.0f), 1);
    g.text (y.label, font, palette::ink, tag, Align::centre);
}

void paintFrame (Canvas& g, Rect bounds, float thickness)
{
    const auto inner = bounds.reduced (thickness);
    g.fillFrame (bounds, inner, 4, Colour::argb (0xff5a3a22), Colour::argb (0xff6a4529), Colour::argb (0xff3a2414));
    g.strokeRounded (inner, 4, palette::black.withAlpha (0.35f), 2);
    g.stroke (bounds.reduced (0.5f), palette::white.withAlpha (0.08f), 1);
}
