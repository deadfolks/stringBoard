// Everything inside the window: the top bar (board picker, new board, fit)
// and the board below it.
#pragma once

#include "board_view.h"
#include "popup.h"

class App
{
public:
    // window may be null when rendering a screenshot with no window.
    App (HWND window, fs::path boardsFolder, const std::wstring& startBoard);

    void resize (float widthDips, float heightDips, float pixelsPerDip);
    void paint (Canvas& g);

    void mouseDown (Point p, bool rightButton);
    void doubleClick (Point p);
    void mouseMove (Point p, bool leftHeld);
    void mouseUp (Point p);
    void wheel (Point p, float notches);
    void keyDown (unsigned vk, bool ctrl);
    void dropFiles (Point p, const std::vector<fs::path>& dropped) { popup.close(); view.dropFiles (p, dropped); }
    void tick()                          { view.tick(); }
    void closing()                       { view.save(); }

    const wchar_t* cursor() const        { return view.cursor(); }
    BoardView& boardView()               { return view; }

    // Passed on from the window's edit-box messages.
    void editCommand (HWND box, int code);
    HBRUSH editColours (HWND box, HDC dc);

private:
    HWND window;
    fs::path folder;
    std::vector<fs::path> files;
    Popup popup;
    BoardView view;
    HWND nameBox = nullptr;              // the "name the new board" field
    float width = 0, height = 0, pixelsPerDip = 1;

    static constexpr float barHeight = 46;
    Rect pickerBounds() const            { return { 12, 8, 240, 30 }; }
    Rect newBoardBounds() const          { return { 260, 8, 100, 30 }; }
    Rect fitBounds() const               { return { 368, 8, 60, 30 }; }

    void refreshList();
    void open (const fs::path& file);
    void showBoardList();
    void startNaming();
    void finishNaming (bool make, bool refocus = true);
    void repaint();

    static LRESULT CALLBACK nameKeys (HWND, UINT, WPARAM, LPARAM, UINT_PTR, DWORD_PTR);
};
