#include "popup.h"
#include "paint.h"
#include "sounds.h"

#include <algorithm>

namespace
{
    constexpr float rowH = 26, swatchRowH = 34, sliderRowH = 44, separatorH = 9, pad = 6, dot = 20, dotStep = 28;
    const Font menuFont = fonts::body (15);
}

void Popup::open (std::vector<PopupItem> newItems, Point at, Rect withinArea)
{
    items = std::move (newItems);
    rows.clear();
    closeSide();
    hover = -1;
    sliding = -1;
    within = withinArea;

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

// The side menu sits against the row's right edge, or its left one if there's no room.
void Popup::openSide (int row)
{
    if (sideOf == row) return;
    closeSide();
    sideItems = items[(size_t) row].side;
    sideOf = row;

    float w = 120;
    for (auto& item : sideItems) w = std::max (w, graphics::textWidth (item.label, menuFont) + 44);
    const float h = pad * 2 + rowH * (float) sideItems.size();
    const auto r = rows[(size_t) row];
    sideBounds = { r.right() + 2, r.y - pad, w, h };
    if (sideBounds.right() > within.right() - 4) sideBounds.x = bounds.x - w - 2;
    sideBounds.y = std::max (within.y + 4, std::min (sideBounds.y, within.bottom() - h - 4));
    for (size_t i = 0; i < sideItems.size(); ++i)
        sideRows.push_back ({ sideBounds.x, sideBounds.y + pad + rowH * (float) i, w, rowH });
}

int Popup::sideRowAt (Point p) const
{
    for (size_t i = 0; i < sideRows.size(); ++i)
        if (sideRows[i].contains (p)) return (int) i;
    return -1;
}

void Popup::paintRow (Canvas& g, const PopupItem& item, Rect r, bool lit) const
{
    if (lit) g.fillRounded (r.reduced (2), 4, palette::lavender);
    const auto ink = lit ? palette::white : palette::ink;
    if (item.ticked)
        g.text (L"\u2713", menuFont, ink, { r.x + 8, r.y, 20, r.h }, Align::centreLeft);
    g.text (item.label, menuFont, ink, { r.x + 28, r.y, r.w - 36, r.h }, Align::centreLeft);
    if (item.hasSide())
        g.text (L"\u203a", menuFont, ink, { r.right() - 24, r.y, 16, r.h }, Align::centre);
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

        paintRow (g, item, r, (int) i == hover || (int) i == sideOf);
    }

    if (sideOf < 0) return;
    g.fillRounded (sideBounds.translated (0, 3), 6, palette::black.withAlpha (0.25f));
    g.fillRounded (sideBounds, 6, palette::cream);
    for (size_t i = 0; i < sideItems.size(); ++i)
        paintRow (g, sideItems[i], sideRows[i], (int) i == sideHover);
}

void Popup::mouseMove (Point p, bool leftHeld)
{
    if (! isOpen()) return;
    if (sliding >= 0 && leftHeld) { slideTo (sliding, p); return; }
    if (sideOf >= 0 && sideBounds.contains (p)) { sideHover = sideRowAt (p); return; }
    sideHover = -1;
    const int row = rowAt (p);
    hover = row >= 0 && items[(size_t) row].swatches.empty() && ! items[(size_t) row].isSlider() ? row : -1;
    if (hover >= 0 && items[(size_t) hover].hasSide()) openSide (hover);
    else if (row >= 0) closeSide();    // another row; off the menu (on the way across) keeps it open
}

bool Popup::mouseDown (Point p)
{
    if (! isOpen()) return false;
    if (sideOf >= 0 && sideBounds.contains (p))
    {
        if (const int k = sideRowAt (p); k >= 0)
        {
            auto item = sideItems[(size_t) k];    // copy: closing clears the list
            close();
            sounds::play (sounds::Cue::click);
            if (item.action) item.action();
        }
        return true;
    }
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

    if (sideHover >= 0)    // the keys work the side menu while it has the highlight
    {
        const int n = (int) sideItems.size();
        switch (vk)
        {
            case VK_ESCAPE: close(); break;
            case VK_LEFT:   sideHover = -1; break;
            case VK_DOWN:   sideHover = (sideHover + 1) % n; break;
            case VK_UP:     sideHover = (sideHover + n - 1) % n; break;
            case VK_RETURN:
            {
                auto item = sideItems[(size_t) sideHover];
                close();
                sounds::play (sounds::Cue::click);
                if (item.action) item.action();
                break;
            }
            default: break;
        }
        return true;
    }

    switch (vk)
    {
        case VK_ESCAPE: close(); break;
        case VK_DOWN:   step (1); break;
        case VK_UP:     step (-1); break;
        case VK_RIGHT:  if (hover >= 0 && items[(size_t) hover].hasSide()) { openSide (hover); sideHover = 0; } break;
        case VK_RETURN: if (hover >= 0) activate (hover, rows[(size_t) hover].centre()); break;
        default: break;
    }
    if (! isOpen()) return true;
    if (hover >= 0 && items[(size_t) hover].hasSide()) openSide (hover);
    else closeSide();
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
        sounds::play (sounds::Cue::click);
        if (item.pickSwatch) item.pickSwatch (item.swatches[(size_t) k]);
        return;
    }
    if (item.hasSide()) { openSide (row); sideHover = 0; return; }    // a click opens it and steps in
    close();
    sounds::play (sounds::Cue::click);
    if (item.action) item.action();
}
