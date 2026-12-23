// The right-click menu, drawn on the board in the board's own colours.
#pragma once

#include "canvas.h"

#include <functional>
#include <string>
#include <vector>

struct PopupItem
{
    std::wstring label;
    std::function<void()> action;
    bool ticked = false;

    // A row of colour dots instead of a label, e.g. a card's colours.
    std::vector<std::wstring> swatches;
    std::function<Colour (const std::wstring&)> swatchColour;
    std::wstring currentSwatch;
    std::function<void (const std::wstring&)> pickSwatch;

    static PopupItem separator() { return {}; }
    bool isSeparator() const     { return label.empty() && swatches.empty(); }
};

class Popup
{
public:
    void open (std::vector<PopupItem> items, Point at, Rect within);
    void close()                 { items.clear(); }
    bool isOpen() const          { return ! items.empty(); }

    void paint (Canvas& g) const;

    void mouseMove (Point p);
    // These return true when the popup used the event (a click outside just closes it).
    bool mouseDown (Point p);
    bool keyDown (unsigned vk);

private:
    std::vector<PopupItem> items;
    std::vector<Rect> rows;
    Rect bounds;
    int hover = -1;

    int rowAt (Point p) const;
    int swatchAt (int row, Point p) const;
    void activate (int row, Point p);
};
