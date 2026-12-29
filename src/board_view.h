// The cork area: shows one board, handles the mouse and keys on it, saves it,
// and reloads it when something else edits the file.
#pragma once

#include "board.h"
#include "board_file.h"
#include "canvas.h"
#include "inspector.h"
#include "popup.h"
#include "settings.h"

#include <chrono>
#include <functional>

class BoardView
{
public:
    std::function<void()> onRepaint, onBoardLoaded;

    // With no window (screenshots) the view only reads: it never saves.
    BoardView (HWND window, Popup& popup);
    ~BoardView();

    void setArea (Rect windowArea, float pixelsPerDip);

    void load (const fs::path& file);
    void save();
    void refreshMirror()                  { store.refreshMirror (board); }
    const fs::path& file() const          { return store.path(); }
    const std::wstring& name() const      { return board.name; }
    const std::wstring& problem() const   { return store.problem(); }
    bool readOk() const                   { return store.readOk(); }

    void fitAll();
    void focusOn (const std::vector<std::wstring>& ids);   // frame just these cards (and their tape)
    void zoomBy (float factor);

    // Yarn over the cards (like a real board) or tucked behind them; remembered for this Windows user.
    bool stringsInFront() const           { return yarnOnTop; }
    void setStringsInFront (bool front);

    void paint (Canvas& g);

    // All points are window DIPs.
    void mouseDown (Point p, bool rightButton);
    void mouseMove (Point p, bool leftHeld);
    void mouseUp (Point p);
    void doubleClick (Point p);
    void wheel (Point p, float notches);
    bool keyDown (unsigned vk, bool ctrl);
    void dropFiles (Point p, const std::vector<fs::path>& files);   // dragged in from Explorer
    void tick();                           // about four times a second

    const wchar_t* cursor() const         { return cursorId; }
    std::wstring status() const;           // for the top bar while drawing
    Inspector& inspector()                { return panel; }

private:
    enum class Drag { none, pan, move, yarn, ink, box };

    HWND window;
    Popup& popup;
    Inspector panel;

    Board board;
    BoardFile store;
    std::vector<Board> undo;
    bool dirty = false, editUndoPending = false;
    unsigned long long dirtyAt = 0, lastCheck = 0;

    Rect area;
    float pixelsPerDip = 1, scale = 1;
    Point offset { 40, 40 };               // board origin, relative to the area
    static constexpr float frame = 12;

    Drag drag = Drag::none;
    bool moved = false, undoPushedForDrag = false, secondClick = false;
    Point dragStart, offsetAtStart, notePosAtStart, yarnEnd, lastMouse;
    std::wstring dragId, selectedNote;
    std::vector<std::wstring> group;       // several picked at once (shift+drag a box, shift+click); empty = just selectedNote
    Point boxStart, boxEnd;                // the box being drawn, board units
    int selectedYarn = -1;
    std::wstring lastYarnColour = L"red";  // new strings take the colour last picked
    std::wstring lastTapeColour = L"masking";
    std::wstring inkingOn, inkColourNow = L"red";   // the card being drawn on (empty = not drawing), and the marker in hand
    Point lastInk;
    Point lastInkUV;           // where the pen was on the card (0..1), even when off it
    bool inkOffCard = false;   // the pen has left the card: the next stroke back on starts a new line
    bool yarnOnTop = settings::get (L"stringsInFront", true);
    std::chrono::steady_clock::time_point lastMoveAt;    // a dragged card's last move, for its sliding sound's speed
    Point lastMovePoint;
    std::vector<std::pair<std::wstring, Point>> carried;   // tape riding on the card being dragged, and where it started
    const wchar_t* cursorId = IDC_ARROW;

    Point toBoard (Point window) const;
    void zoomAt (Point window, float factor);

    Note* noteAt (Point b);    // tape first: it's on top
    Note* cardAt (Point b);    // cards only
    Note* pinAt (Point b);
    int yarnAt (Point b) const;
    int linkAt (const Note& n, Point b) const;
    Yarn* pickedYarn();

    void pick (const std::wstring& id);
    void pickYarn (int index);
    bool picked (const std::wstring& id) const;   // selected alone or in the group
    void toggleInGroup (const std::wstring& id);
    void pickGroup (std::vector<std::wstring> ids);
    void openInspector();
    void placeInspector();
    void closeInspector();
    void applyInspector();
    void addNote (Point b);
    void addPhotos (Point b);                                       // asks which, with the open dialog
    std::vector<fs::path> askForPictures (bool several);
    void pinFiles (Point b, const std::vector<fs::path>& files);    // pictures become photos, anything else a linked note
    void setPhoto (const std::wstring& id, const fs::path& file);   // empty file = take it off
    void setPhotoSize (const std::wstring& id, const std::wstring& size);
    void setPhotoBorder (const std::wstring& id, bool framed);      // false = just the picture
    void addTape (Point b, const std::wstring& onCard);   // onCard: across that card's top edge
    void stick (Note& tape);                              // onto whichever card it now overlaps
    void startInking (const std::wstring& id);
    void stopInking();
    bool inkAt (Point b);                                 // starts a line if b is on the card being drawn on
    void wipeInk (const std::wstring& id);
    void deleteSelected();
    void undoOnce();

    void showMenu (Point window, Point b);
    std::vector<PopupItem> noteMenu (const Note& n);
    std::vector<PopupItem> yarnMenu (int index);
    std::vector<PopupItem> tapeMenu (const Note& t);
    std::vector<PopupItem> inkMenu();
    std::vector<PopupItem> corkMenu (Point b);

    void pushUndo();
    void changed();
    void repaint()                        { if (onRepaint) onRepaint(); }
    void openLink (const std::wstring& link) const;
};
