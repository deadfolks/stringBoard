// How a board looks: cork, paper cards, pushpins, yarn and the wooden frame.
#pragma once

#include "board.h"
#include "canvas.h"

#include <optional>

namespace palette
{
    inline constexpr Colour ink      = Colour::argb (0xff181818);
    inline constexpr Colour white    = Colour::argb (0xfffefefe);
    inline constexpr Colour yellow   = Colour::argb (0xfff0b604);
    inline constexpr Colour red      = Colour::argb (0xffc83a00);
    inline constexpr Colour lavender = Colour::argb (0xff8e82b5);
    inline constexpr Colour green    = Colour::argb (0xff425a36);
    inline constexpr Colour cream    = Colour::argb (0xffe3dbd3);
    inline constexpr Colour link     = Colour::argb (0xff3a5a8c);
    inline constexpr Colour black    = Colour::argb (0xff000000);
    inline constexpr Colour bar      = Colour::argb (0xff2a1a0e);   // behind the top bar
    inline constexpr Colour darkWood = Colour::argb (0xff3a2414);
}

namespace fonts
{
    inline Font body (float h)  { return { Face::body, h }; }
    inline Font title (float h) { return { Face::title, h }; }
    inline Font marker (float h) { return { Face::marker, h }; }   // the sharpie on tape
}

Colour cardColour (const std::wstring& name);
Colour yarnColour (const std::wstring& name);
Colour tapeColour (const std::wstring& name);
Colour inkColour (const std::wstring& name);   // marker colours, a little see-through

// What ink points are fractions of: the picture, or the whole card without one
// (in the card's own straight frame, board units).
Rect inkFrame (const Note& n);
inline constexpr float markerWidth = 6.5f;   // a sharpie, at the card's own size
// A board point in the card's own frame, its tilt undone.
Point straightened (const Note& n, Point board);

std::wstring linkLabel (const std::wstring& link);   // short form shown on the card

void layoutNote (Note& n);
void layoutAll (Board& b);

void paintCork (Canvas& g, Rect area, const D2D1::Matrix3x2F& boardToScreen);
void paintCard (Canvas& g, const Note& n, bool selected);
void paintPin (Canvas& g, const Note& n);
void paintTape (Canvas& g, const Note& t, bool selected);
void paintString (Canvas& g, Point a, Point b, Colour c, uint32_t seed, bool live, float slack = 1);
// `taken`: labels already placed this paint, so they don't land on each other.
void paintTag (Canvas& g, const Board& board, const Yarn& y, std::vector<Rect>& taken);
void paintFrame (Canvas& g, Rect bounds, float thickness);

uint32_t yarnSeed (const Yarn& y);
