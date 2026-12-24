// Everything inside the window: the top bar (board picker, new board, fit,
// strings, sound, help) and the board below it.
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
    void dropFiles (Point p, const std::vector<fs::path>& dropped);   // a board opens; anything else is pinned
    void openFile (const fs::path& file);   // a board from anywhere: Open with, the command line, a drop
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
    std::vector<fs::path> files;         // the boards in `folder`
    std::vector<fs::path> recent;        // boards opened from other folders, newest first
    Popup popup;
    BoardView view;
    HWND nameBox = nullptr;              // the "name the new board" field
    float width = 0, height = 0, pixelsPerDip = 1;

    static constexpr float barHeight = 46;
    static constexpr size_t maxRecent = 8;
    Rect pickerBounds() const            { return { 12, 8, 240, 30 }; }
    Rect newBoardBounds() const          { return { 260, 8, 100, 30 }; }
    Rect fitBounds() const               { return { 368, 8, 60, 30 }; }
    Rect stringsBounds() const           { return { 436, 8, 128, 30 }; }
    Rect soundBounds() const             { return { 572, 8, 104, 30 }; }
    Rect helpBounds() const              { return { width - 42, 8, 30, 30 }; }
    bool helpOpen = false;               // the "?" card listing what does what

    void paintHelp (Canvas& g);

    void refreshList();
    void open (const fs::path& file);
    bool inFolder (const fs::path& file) const;
    void remember (const fs::path& file);
    void askForBoard();
    void showBoardList();
    void startNaming();
    void finishNaming (bool make, bool refocus = true);
    void repaint();

    static LRESULT CALLBACK nameKeys (HWND, UINT, WPARAM, LPARAM, UINT_PTR, DWORD_PTR);
};
