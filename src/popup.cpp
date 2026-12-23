#include "popup.h"
#include "paint.h"

#include <algorithm>

namespace
{
    constexpr float rowH = 26, swatchRowH = 34, sliderRowH = 44, separatorH = 9, pad = 6, dot = 20, dotStep = 28;
    const Font menuFont = fonts::body (15);
}

void Popup::open (std::vector<PopupItem> newItems, Point at, Rect within)
{
    items = std::move (newItems);
    rows.clear();
    hover = -1;
    sliding = -1;

    float w = 160, h = pad;
    for (auto& item : items)
    {
        if (! item.swatches.empty()) w = std::max (w, (float) item.swatches.size() * dotStep + 24);
        else if (! item.isSeparator()) w = std::max (w, graphics::textWidth (item.label, menuFont) + 44);
        if (item.isSlider()) w = std::max (w, 200.0f);
        const float rh = item.isSlider() ? sliderRowH : ! item.swatches.empty() ? swatchRowH : item.isSeparator() ? separatorH : rowH;
        rows.push_back ({ 0, h, w, rh });
        h += rh;
    }
    h += pad;

    // open at the mouse, pushed back inside the window if it would hang off
    bounds = { at.x, at.y, w, h };
    bounds.x = std::min (bounds.x, within.right() - w - 4);
    bounds.y = std::min (bounds.y, within.bottom() - h - 4);
    bounds.x = std::max (bounds.x, within.x + 4);
    bounds.y = std::max (bounds.y, within.y + 4);
    for (auto& r : rows) r = { bounds.x, bounds.y + r.y, w, r.h };
}

int Popup::rowAt (Point p) const
{
    for (size_t i = 0; i < rows.size(); ++i)
        if (rows[i].contains (p) && ! items[i].isSeparator()) return (int) i;
    return -1;
}

int Popup::swatchAt (int row, Point p) const
{
    auto& item = items[(size_t) row];
    for (size_t k = 0; k < item.swatches.size(); ++k)
    {
        const Rect hit { rows[(size_t) row].x + 12 + (float) k * dotStep - 4, rows[(size_t) row].y, dotStep, swatchRowH };
        if (hit.contains (p)) return (int) k;
    }
    return -1;
}

void Popup::paint (Canvas& g) const
{
    if (! isOpen()) return;

    g.fillRounded (bounds.translated (0, 3), 6, palette::black.withAlpha (0.25f));
    g.fillRounded (bounds, 6, palette::cream);

    for (size_t i = 0; i < items.size(); ++i)
    {
        auto& item = items[i];
        const auto r = rows[i];

        if (item.isSeparator())
        {
            g.fill ({ r.x + 10, r.centre().y, r.w - 20, 1 }, palette::ink.withAlpha (0.15f));
            continue;
        }

        if (item.isSlider())
        {
            const auto t = track ((int) i);
            const auto endFont = fonts::body (12);
            const auto faint = palette::ink.withAlpha (0.55f);
            g.text (item.sliderLeft, endFont, faint, { t.x, r.y + 4, t.w * 0.5f, 14 }, Align::centreLeft);
            g.text (item.sliderRight, endFont, faint, { t.x + t.w * 0.5f, r.y + 4, t.w * 0.5f, 14 }, Align::centreRight);
            g.fillRounded (t, t.h * 0.5f, palette::ink.withAlpha (0.18f));
            const float x = t.x + t.w * std::clamp (item.sliderValue, 0.0f, 1.0f);
            g.fillRounded ({ t.x, t.y, x - t.x, t.h }, t.h * 0.5f, palette::red.withAlpha (0.7f));
            g.fillEllipse ({ x - 8, t.centre().y - 8, 16, 16 }, (int) i == sliding ? palette::lavender : palette::white);
            g.strokeRounded ({ x - 8, t.centre().y - 8, 16, 16 }, 8, palette::ink.withAlpha (0.45f), 1.2f);
            continue;
        }

        if (! item.swatches.empty())
        {
            for (size_t k = 0; k < item.swatches.size(); ++k)
            {
                const Rect d { r.x + 12 + (float) k * dotStep, r.centre().y - dot * 0.5f, dot, dot };
                g.fillEllipse (d, item.swatchColour (item.swatches[k]));
                g.strokeRounded (d, dot * 0.5f, palette::ink.withAlpha (0.3f), 1);
                if (item.swatches[k] == item.currentSwatch)
                    g.strokeRounded (d.expanded (3), dot * 0.5f + 3, palette::ink, 1.6f);
            }
            continue;
        }

        const bool lit = (int) i == hover;
        if (lit) g.fillRounded (r.reduced (2), 4, palette::lavender);
        const auto ink = lit ? palette::white : palette::ink;
        if (item.ticked)
            g.text (L"\u2713", menuFont, ink, { r.x + 8, r.y, 20, r.h }, Align::centreLeft);
        g.text (item.label, menuFont, ink, { r.x + 28, r.y, r.w - 36, r.h }, Align::centreLeft);
    }
}

void Popup::mouseMove (Point p, bool leftHeld)
{
    if (! isOpen()) return;
    if (sliding >= 0 && leftHeld) { slideTo (sliding, p); return; }
    const int row = rowAt (p);
    hover = row >= 0 && items[(size_t) row].swatches.empty() && ! items[(size_t) row].isSlider() ? row : -1;
}

bool Popup::mouseDown (Point p)
{
    if (! isOpen()) return false;
    const int row = rowAt (p);
    if (row >= 0 && items[(size_t) row].isSlider()) { sliding = row; slideTo (row, p); }    // stays open
    else if (row >= 0) activate (row, p);
    else if (! bounds.contains (p)) close();
    return true;
}

bool Popup::mouseUp()
{
    if (sliding < 0) return false;
    sliding = -1;
    return true;
}

Rect Popup::track (int row) const
{
    const auto r = rows[(size_t) row];
    return { r.x + 16, r.y + 26, r.w - 32, 6 };
}

void Popup::slideTo (int row, Point p)
{
    auto& item = items[(size_t) row];
    const auto t = track (row);
    item.sliderValue = std::clamp ((p.x - t.x) / t.w, 0.0f, 1.0f);
    item.slide (item.sliderValue);
}

bool Popup::keyDown (unsigned vk)
{
    if (! isOpen()) return false;

    auto step = [this] (int dir)
    {
        const int n = (int) items.size();
        int i = hover;
        for (int tries = 0; tries < n; ++tries)
        {
            i = (i + dir + n) % n;
            auto& it = items[(size_t) i];
            if (! it.isSeparator() && it.swatches.empty() && ! it.isSlider()) { hover = i; return; }
        }
    };

    switch (vk)
    {
        case VK_ESCAPE: close(); break;
        case VK_DOWN:   step (1); break;
        case VK_UP:     step (-1); break;
        case VK_RETURN: if (hover >= 0) activate (hover, rows[(size_t) hover].centre()); break;
        default: break;
    }
    return true;
}

void Popup::activate (int row, Point p)
{
    auto item = items[(size_t) row];    // copy: closing clears the list
    if (! item.swatches.empty())
    {
        const int k = swatchAt (row, p);
        if (k < 0) return;
        close();
        if (item.pickSwatch) item.pickSwatch (item.swatches[(size_t) k]);
        return;
    }
    close();
    if (item.action) item.action();
}
