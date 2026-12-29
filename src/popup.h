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

    // A slider instead of a label: 0..1, named at each end, told every move.
    std::function<void (float)> slide;
    float sliderValue = 0;
    std::wstring sliderLeft, sliderRight;

    // A row that opens a small menu beside it (plain rows only), e.g. a photo's sizes.
    std::vector<PopupItem> side;

    static PopupItem separator() { return {}; }
    bool hasSide() const         { return ! side.empty(); }
    bool isSlider() const        { return slide != nullptr; }
    bool isSeparator() const     { return label.empty() && swatches.empty() && ! isSlider(); }
};

class Popup
{
public:
    void open (std::vector<PopupItem> items, Point at, Rect within);
    void close()                 { items.clear(); closeSide(); }
    bool isOpen() const          { return ! items.empty(); }

    void paint (Canvas& g) const;

    void mouseMove (Point p, bool leftHeld);
    // These return true when the popup used the event (a click outside just closes it).
    bool mouseDown (Point p);
    bool mouseUp();
    bool keyDown (unsigned vk);

private:
    std::vector<PopupItem> items;
    std::vector<Rect> rows;
    Rect bounds;
    int hover = -1, sliding = -1;
    Rect within;

    // the menu open beside a row, if any
    std::vector<PopupItem> sideItems;
    std::vector<Rect> sideRows;
    Rect sideBounds;
    int sideOf = -1, sideHover = -1;

    void openSide (int row);
    void closeSide()             { sideItems.clear(); sideRows.clear(); sideBounds = {}; sideOf = sideHover = -1; }
    int sideRowAt (Point p) const;
    void paintRow (Canvas& g, const PopupItem& item, Rect r, bool lit) const;

    int rowAt (Point p) const;
    int swatchAt (int row, Point p) const;
    void activate (int row, Point p);
    Rect track (int row) const;
    void slideTo (int row, Point p);
};
