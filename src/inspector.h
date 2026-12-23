// The side panel for editing the picked note (title, text, links, colour),
// the picked string (label, colour) or the picked tape (what's written on it,
// colour). Edits apply live.
#pragma once

#include "board.h"
#include "canvas.h"

#include <functional>

class Inspector
{
public:
    std::function<void()> onChange, onClose, onDelete, onRepaint;

    explicit Inspector (HWND parent);     // null parent: nothing to type into (screenshots)
    ~Inspector();

    void showNote (const Note& n);
    void showYarn (const Yarn& y, const std::wstring& fromTitle, const std::wstring& toTitle);
    void showTape (const Note& t);
    void hide();
    bool isVisible() const       { return visible; }
    bool isOneLine() const       { return mode != Mode::note; }    // a string or tape: a small panel

    // Panel position in window DIPs; scale = pixels per DIP.
    void place (Rect panel, float scale);
    Rect panelBounds() const     { return panel; }

    void paint (Canvas& g) const;
    bool mouseDown (Point p);    // true when the click landed on the panel

    std::wstring title() const;
    std::wstring text() const;
    std::vector<std::wstring> links() const;
    const std::wstring& colour() const { return pickedColour; }

    // Messages the window passes on from the edit boxes.
    bool owns (HWND child) const;
    void editChanged();
    void focusChanged()          { if (onRepaint) onRepaint(); }
    HBRUSH editColours (HDC dc);

private:
    HWND parent = nullptr, titleBox = nullptr, textBox = nullptr, linksBox = nullptr;
    HBRUSH whiteBrush = nullptr;
    enum class Mode { note, yarn, tape };
    Mode mode = Mode::note;
    bool visible = false, loading = false;
    std::wstring pickedColour, between;
    Rect panel;
    float scale = 1;

    struct Layout { Rect title, text, links, done, remove; std::vector<Rect> swatches; float titleTop, textTop, linksTop; };
    Layout layout() const;

    void setText (HWND box, const std::wstring& s);
    std::wstring getText (HWND box) const;
    void showBoxes();
    void focusFirst (bool titleFirst);
    const std::vector<std::wstring>& colourNames() const;
    Colour swatch (const std::wstring& name) const;

    static LRESULT CALLBACK keys (HWND, UINT, WPARAM, LPARAM, UINT_PTR, DWORD_PTR);
};
