#pragma once

#include <algorithm>
#include <cmath>

struct Point
{
    float x = 0, y = 0;

    Point operator+ (Point o) const  { return { x + o.x, y + o.y }; }
    Point operator- (Point o) const  { return { x - o.x, y - o.y }; }
    Point operator* (float k) const  { return { x * k, y * k }; }
    Point operator/ (float k) const  { return { x / k, y / k }; }
    float length() const             { return std::sqrt (x * x + y * y); }
    float distanceTo (Point o) const { return (*this - o).length(); }
};

struct Rect
{
    float x = 0, y = 0, w = 0, h = 0;

    float right() const              { return x + w; }
    float bottom() const             { return y + h; }
    Point centre() const             { return { x + w * 0.5f, y + h * 0.5f }; }

    bool contains (Point p) const    { return p.x >= x && p.x < right() && p.y >= y && p.y < bottom(); }
    bool intersects (const Rect& o) const
    {
        return x < o.right() && o.x < right() && y < o.bottom() && o.y < bottom();
    }

    Rect translated (float dx, float dy) const { return { x + dx, y + dy, w, h }; }
    Rect expanded (float d) const    { return { x - d, y - d, w + d * 2, h + d * 2 }; }
    Rect reduced (float d) const     { return expanded (-d); }

    Rect unionWith (const Rect& o) const
    {
        const float l = std::min (x, o.x), t = std::min (y, o.y);
        return { l, t, std::max (right(), o.right()) - l, std::max (bottom(), o.bottom()) - t };
    }
};

// The sagging curve a string makes between two pins: a quadratic with its
// control point dropped below the middle. slack 1 is the usual droop, 0 pulls
// it dead straight, more hangs it lower.
struct Sag
{
    Point a, control, b;

    static Sag between (Point a, Point b, float slack = 1)
    {
        const float sag = (std::min (90.0f, a.distanceTo (b) * 0.16f) + 8.0f) * slack;
        return { a, (a + b) * 0.5f + Point { 0, sag }, b };
    }

    Point at (float t) const
    {
        const float u = 1 - t;
        return a * (u * u) + control * (2 * u * t) + b * (t * t);
    }

    Point direction (float t) const
    {
        const Point d = (control - a) * (2 * (1 - t)) + (b - control) * (2 * t);
        return d / std::max (0.001f, d.length());
    }

    float roughLength() const { return a.distanceTo (control) + control.distanceTo (b); }

    // Near enough for hit-testing: the curve walked as short straight pieces.
    float distanceTo (Point p) const
    {
        float best = 1e30f;
        Point prev = a;
        for (int k = 1; k <= 48; ++k)
        {
            const Point next = at ((float) k / 48.0f), seg = next - prev;
            const float len2 = seg.x * seg.x + seg.y * seg.y;
            const float t = len2 > 0 ? std::clamp (((p.x - prev.x) * seg.x + (p.y - prev.y) * seg.y) / len2, 0.0f, 1.0f) : 0.0f;
            best = std::min (best, (prev + seg * t).distanceTo (p));
            prev = next;
        }
        return best;
    }
};

// Cuts the line a-b down to the part inside the unit square (0..1 both ways),
// where marker lines live on a card. False when none of it is inside.
inline bool clipToUnit (Point& a, Point& b)
{
    float t0 = 0, t1 = 1;
    const float dx = b.x - a.x, dy = b.y - a.y;
    const float p[] { -dx, dx, -dy, dy }, q[] { a.x, 1 - a.x, a.y, 1 - a.y };
    for (int i = 0; i < 4; ++i)
    {
        if (p[i] == 0) { if (q[i] < 0) return false; continue; }
        const float t = q[i] / p[i];
        if (p[i] < 0) t0 = std::max (t0, t);
        else          t1 = std::min (t1, t);
        if (t0 > t1) return false;
    }
    const Point s = a;
    a = { s.x + dx * t0, s.y + dy * t0 };
    b = { s.x + dx * t1, s.y + dy * t1 };
    return true;
}
