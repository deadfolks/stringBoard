#include "board_view.h"
#include "file_dialog.h"
#include "paint.h"
#include "photos.h"
#include "sounds.h"
#include "str.h"

#include <shellapi.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <optional>
namespace
{
    // A tighter string rings higher: the loosest plays the tie as recorded, pulled tight it's a fifth up
    // (user 12-23: loose = the pitch in DEAD, up as the slider goes to tight).
    constexpr float tightestSemitones = 7;
    float tiePitch (float slack)
    {
        return std::pow (2.0f, tightestSemitones * (1 - std::clamp (slack / maxSlack, 0.0f, 1.0f)) / 12.0f);
    }

    // Links come from board files, which might come from anyone: a click
    // shouldn't be able to start a program.
    bool runsSomething (const fs::path& p)
    {
        static const wchar_t* risky[] { L".exe", L".com", L".bat", L".cmd", L".ps1", L".vbs", L".vbe", L".js",
                                        L".jse", L".wsf", L".wsh", L".msi", L".msp", L".scr", L".pif", L".lnk",
                                        L".url", L".hta", L".cpl", L".jar", L".reg" };
        const auto ext = str::lower (p.extension().wstring());
        return std::any_of (std::begin (risky), std::end (risky), [&] (const wchar_t* r) { return ext == r; });
    }

    void showInExplorer (const fs::path& p)
    {
        const auto args = L"/select,\"" + p.wstring() + L"\"";
        ShellExecuteW (nullptr, L"open", L"explorer.exe", args.c_str(), nullptr, SW_SHOWNORMAL);
    }
}

BoardView::BoardView (HWND w, Popup& p) : window (w), popup (p), panel (w), store (w != nullptr)
{
    panel.onChange  = [this] { applyInspector(); };
    panel.onClose   = [this] { closeInspector(); };
    panel.onDelete  = [this] { deleteSelected(); };
    panel.onRepaint = [this] { repaint(); };
}

BoardView::~BoardView()
{
    if (dirty) save();
}

void BoardView::setArea (Rect windowArea, float ppd)
{
    const bool first = area.w == 0;
    area = windowArea;
    pixelsPerDip = ppd;
    placeInspector();
    if (first) fitAll();
}

// Loading and saving

void BoardView::load (const fs::path& file)
{
    if (dirty) save();

    inkingOn.clear();
    store.load (file, board);
    board.findPhotos (file.parent_path());
    photos::retryMissing();
    layoutAll (board);
    undo.clear();
    selectedNote.clear();
    group.clear();
    selectedYarn = -1;
    panel.hide();
    fitAll();
    if (onBoardLoaded) onBoardLoaded();
    repaint();
}

void BoardView::save()
{
    if (store.save (board))
        dirty = false;
    else
        dirtyAt = GetTickCount64() + 2000;    // try again in a moment
    repaint();
}

void BoardView::tick()
{
    const auto now = GetTickCount64();
    if (dirty && now > dirtyAt + 600 && drag == Drag::none)
        save();

    // Changed on disk by something else (an editor, a script): reload, keeping the view.
    if (! dirty && now - lastCheck > 1000 && fs::exists (store.path()))
    {
        lastCheck = now;
        if (store.changedOnDisk() && ! panel.isVisible())
        {
            const auto keepScale = scale;
            const auto keepOffset = offset;
            load (store.path());
            scale = keepScale;
            offset = keepOffset;
            store.refreshMirror (board);
            repaint();
        }
    }
}

// The view

Point BoardView::toBoard (Point p) const
{
    return (p - Point { area.x, area.y } - offset) / scale;
}

void BoardView::fitAll()
{
    if (board.notes.empty() || area.w <= 0)
    {
        scale = 1;
        offset = { 40, 40 };
        repaint();
        return;
    }
    auto r = board.notes.front().bounds();
    for (auto& n : board.notes) r = r.unionWith (n.bounds());
    r = r.expanded (60);

    const Rect inside = Rect { 0, 0, area.w, area.h }.reduced (frame);
    scale = std::clamp (std::min (inside.w / r.w, inside.h / r.h), 0.25f, 1.5f);
    offset = inside.centre() - r.centre() * scale;
    repaint();
}

void BoardView::focusOn (const std::vector<std::wstring>& ids)
{
    std::optional<Rect> r;
    for (auto& n : board.notes)
    {
        const bool wanted = std::find (ids.begin(), ids.end(), n.tape ? n.on : n.id) != ids.end();
        if (wanted) r = r ? r->unionWith (n.bounds()) : n.bounds();
    }
    if (! r || area.w <= 0) return;

    const auto view = r->expanded (40);
    const Rect inside = Rect { 0, 0, area.w, area.h }.reduced (frame);
    scale = std::clamp (std::min (inside.w / view.w, inside.h / view.h), 0.25f, 3.0f);
    offset = inside.centre() - view.centre() * scale;
    repaint();
}

void BoardView::zoomBy (float factor)
{
    zoomAt (area.centre(), factor);
}

void BoardView::zoomAt (Point p, float factor)
{
    const auto b = toBoard (p);
    scale = std::clamp (scale * factor, 0.2f, 3.0f);
    offset = p - Point { area.x, area.y } - b * scale;
    repaint();
}

void BoardView::setStringsInFront (bool front)
{
    yarnOnTop = front;
    settings::set (L"stringsInFront", front);
    repaint();
}

void BoardView::paint (Canvas& g)
{
    const auto screen = g.transform();
    const auto boardToWindow = D2D1::Matrix3x2F::Scale (scale, scale)
                             * D2D1::Matrix3x2F::Translation (area.x + offset.x, area.y + offset.y);

    g.pushClip (area);
    paintCork (g, area, boardToWindow);

    // String runs over the paper like on a real board, or behind it (top bar switch) so
    // the cards stay readable; tape, pins and labels always sit on top.
    g.setTransform (boardToWindow * screen);
    auto strings = [&]
    {
        for (int i = 0; i < (int) board.yarns.size(); ++i)
        {
            auto& y = board.yarns[(size_t) i];
            const auto* a = board.find (y.from);
            const auto* b = board.find (y.to);
            if (a == nullptr || b == nullptr || a->tape || b->tape) continue;
            if (i == selectedYarn)
                g.strokeSag (Sag::between (a->pin(), b->pin(), y.slack), palette::lavender.withAlpha (0.85f), 7);
            paintString (g, a->pin(), b->pin(), yarnColour (y.colour), yarnSeed (y), false, y.slack);
        }
    };
    if (! yarnOnTop) strings();
    for (auto& n : board.notes)
        if (! n.tape) paintCard (g, n, picked (n.id));
    if (yarnOnTop) strings();
    for (auto& n : board.notes)
        if (n.tape) paintTape (g, n, picked (n.id));
    if (drag == Drag::yarn)
        if (auto* a = board.find (dragId))
            paintString (g, a->pin(), yarnEnd, yarnColour (lastYarnColour), 1, true);
    // pins go on top of the strings, except a pin a later card is lying over (piled photos)
    for (size_t i = 0; i < board.notes.size(); ++i)
    {
        const auto& n = board.notes[i];
        if (n.tape) continue;
        const auto pin = n.pin();
        const bool covered = std::any_of (board.notes.begin() + (std::ptrdiff_t) i + 1, board.notes.end(), [&] (const Note& above)
        {
            return ! above.tape && above.bounds().contains (straightened (above, pin));
        });
        if (! covered) paintPin (g, n);
    }
    std::vector<Rect> labels;
    for (auto& y : board.yarns)
        paintTag (g, board, y, labels);
    g.setTransform (screen);

    if (drag == Drag::box && moved)    // the selection box, drawn in window units so its edge stays thin
    {
        const auto a = boardToWindow.TransformPoint ({ boxStart.x, boxStart.y });
        const auto c = boardToWindow.TransformPoint ({ boxEnd.x, boxEnd.y });
        const Rect box { std::min (a.x, c.x), std::min (a.y, c.y), std::abs (c.x - a.x), std::abs (c.y - a.y) };
        g.fill (box, palette::lavender.withAlpha (0.14f));
        g.stroke (box, palette::lavender.withAlpha (0.9f), 1.5f);
    }

    paintFrame (g, area, frame);

    if (board.notes.empty() && store.readOk())
        g.text (L"double-click the cork to pin a note", fonts::title (24), palette::white.withAlpha (0.85f), area, Align::centre);

    panel.paint (g);
    g.popClip();
}

// What's under the mouse

Note* BoardView::noteAt (Point b)
{
    for (auto n = board.notes.rbegin(); n != board.notes.rend(); ++n)
        if (n->tape && n->bounds().contains (b)) return &*n;
    return cardAt (b);
}

Note* BoardView::cardAt (Point b)
{
    for (auto n = board.notes.rbegin(); n != board.notes.rend(); ++n)
        if (! n->tape && n->bounds().contains (b)) return &*n;
    return nullptr;
}

Note* BoardView::pinAt (Point b)
{
    const float reach = std::max (11.0f, 9.0f / scale);
    for (auto n = board.notes.rbegin(); n != board.notes.rend(); ++n)
        if (! n->tape && n->pin().distanceTo (b) < reach) return &*n;
    return nullptr;
}

int BoardView::yarnAt (Point b) const
{
    const float reach = std::max (6.0f, 5.0f / scale);
    for (int i = (int) board.yarns.size() - 1; i >= 0; --i)
    {
        auto& y = board.yarns[(size_t) i];
        const auto* na = board.find (y.from);
        const auto* nb = board.find (y.to);
        if (na != nullptr && nb != nullptr && ! na->tape && ! nb->tape && Sag::between (na->pin(), nb->pin(), y.slack).distanceTo (b) < reach)
            return i;
    }
    return -1;
}

int BoardView::linkAt (const Note& n, Point b) const
{
    for (size_t i = 0; i < n.linkRows.size(); ++i)
        if (n.linkRows[i].translated (n.pos.x, n.pos.y).contains (b)) return (int) i;
    return -1;
}

Yarn* BoardView::pickedYarn()
{
    return selectedYarn >= 0 && selectedYarn < (int) board.yarns.size() ? &board.yarns[(size_t) selectedYarn] : nullptr;
}

// Mouse and keys

void BoardView::mouseDown (Point p, bool rightButton)
{
    if (panel.mouseDown (p)) return;

    const auto b = toBoard (p);
    dragStart = p;
    moved = false;

    if (! inkingOn.empty())
    {
        if (rightButton) { popup.open (inkMenu(), p, area); repaint(); return; }
        if (inkAt (b)) return;
        stopInking();    // clicked away from the card: done drawing, and the click does what it normally would
    }

    if (rightButton) { showMenu (p, b); return; }

    // shift: pick several (click a card to add or drop it, drag on the cork for a box)
    if ((GetKeyState (VK_SHIFT) & 0x8000) != 0)
    {
        if (auto* n = noteAt (b)) { toggleInGroup (n->id); drag = Drag::none; return; }
        drag = Drag::box;
        boxStart = boxEnd = b;
        return;
    }

    if (auto* n = pinAt (b))
    {
        drag = Drag::yarn;
        dragId = n->id;
        yarnEnd = b;
        sounds::moving (sounds::Cue::pull);
        return;
    }
    if (auto* n = noteAt (b))
    {
        const auto id = n->id;
        const bool together = group.size() > 1 && picked (id);    // grabbed one of a group: they all go
        if (! together) pick (id);
        drag = Drag::move;
        dragId = id;
        notePosAtStart = n->pos;
        carried.clear();
        auto rides = [&] (const Note& t)    // moves along with the grabbed card
        {
            if (t.id == id) return false;
            if (together && picked (t.id)) return true;
            return t.tape && (t.on == id || (together && picked (t.on)));
        };
        for (auto& t : board.notes)
            if (rides (t)) carried.push_back ({ t.id, t.pos });

        // the card you grab comes to the front (a group keeps its own stacking, all on top)
        if (together)
            std::stable_partition (board.notes.begin(), board.notes.end(), [this] (const Note& t) { return ! picked (t.id); });
        const auto i = (ptrdiff_t) board.indexOf (id);
        std::rotate (board.notes.begin() + i, board.notes.begin() + i + 1, board.notes.end());
        return;
    }
    if (auto y = yarnAt (b); y >= 0)
    {
        pickYarn (y);
        drag = Drag::none;
        return;
    }
    pick ({});
    drag = Drag::pan;
    offsetAtStart = offset;
}

void BoardView::mouseMove (Point p, bool leftHeld)
{
    lastMouse = p;
    if (leftHeld && drag == Drag::ink)
    {
        auto* n = board.find (inkingOn);
        const auto b = toBoard (p);
        if (n != nullptr && ! n->ink.empty() && b.distanceTo (lastInk) * scale > 1.5f)    // every 1.5 screen pixels
        {
            const auto box = inkFrame (*n);
            const auto s = straightened (*n, b);
            const Point uv { (s.x - box.x) / box.w, (s.y - box.y) / box.h };
            Point from = lastInkUV, to = uv;
            if (clipToUnit (from, to))    // only the part of this move that's on the card
            {
                if (inkOffCard) n->ink.push_back ({ n->ink.back().colour, { from } });    // back on: a new line from the edge
                n->ink.back().points.push_back (to);
                sounds::moving (sounds::Cue::marker);
            }
            inkOffCard = uv.x < 0 || uv.x > 1 || uv.y < 0 || uv.y > 1;
            lastInkUV = uv;
            lastInk = b;
            repaint();
        }
        return;
    }
    if (leftHeld && drag != Drag::none)
    {
        if (p.distanceTo (dragStart) > 3) moved = true;
        if (! moved) return;
        switch (drag)
        {
            case Drag::pan:
                offset = offsetAtStart + (p - dragStart);
                cursorId = IDC_SIZEALL;
                break;
            case Drag::move:
                if (auto* n = board.find (dragId))
                {
                    if (! undoPushedForDrag) { pushUndo(); undoPushedForDrag = true; }
                    n->pos = notePosAtStart + (p - dragStart) / scale;
                    for (auto& [tapeId, start] : carried)
                        if (auto* t = board.find (tapeId)) t->pos = start + (p - dragStart) / scale;
                    if (! n->tape)    // sliding over the cork, louder the faster it goes
                    {
                        const auto at = std::chrono::steady_clock::now();
                        const float ms = std::max (1.0f, std::chrono::duration<float, std::milli> (at - lastMoveAt).count());
                        const float speed = p.distanceTo (lastMovePoint) / ms;    // window DIPs per millisecond
                        sounds::moving (sounds::Cue::move, std::clamp (speed / 1.2f, 0.2f, 1.0f));
                        lastMoveAt = at;
                        lastMovePoint = p;
                    }
                }
                break;
            case Drag::yarn:
                yarnEnd = toBoard (p);
                sounds::moving (sounds::Cue::pull);    // yarn drawn out across the board
                break;
            case Drag::box:
                boxEnd = toBoard (p);
                cursorId = IDC_CROSS;
                break;
            case Drag::none:
            case Drag::ink:
                break;
        }
        repaint();
        return;
    }

    const auto b = toBoard (p);
    cursorId = IDC_ARROW;
    if (panel.isVisible() && panel.panelBounds().contains (p)) return;
    if (auto* inking = board.find (inkingOn); inking != nullptr && inking->bounds().expanded (30).contains (straightened (*inking, b)))
        cursorId = IDC_CROSS;
    else if (pinAt (b) != nullptr)     cursorId = IDC_CROSS;
    else if (auto* n = noteAt (b))     cursorId = linkAt (*n, b) >= 0 ? IDC_HAND : IDC_SIZEALL;
}

void BoardView::mouseUp (Point p)
{
    const auto b = toBoard (p);
    sounds::stop (sounds::Cue::move);
    sounds::stop (sounds::Cue::pull);
    sounds::stop (sounds::Cue::marker);
    if (drag == Drag::ink)
        changed();
    else if (drag == Drag::yarn)
    {
        auto* target = cardAt (b);
        if (target == nullptr) target = pinAt (b);
        if (target != nullptr && target->id != dragId && ! board.tied (dragId, target->id))
        {
            const auto to = target->id;
            pushUndo();
            board.yarns.push_back ({ dragId, to, {}, lastYarnColour });
            sounds::play (sounds::Cue::tie, tiePitch (board.yarns.back().slack));
            changed();
        }
    }
    else if (drag == Drag::box)
    {
        // everything the box touches; tape riding on a card in it comes along anyway
        const Rect box { std::min (boxStart.x, boxEnd.x), std::min (boxStart.y, boxEnd.y),
                         std::abs (boxEnd.x - boxStart.x), std::abs (boxEnd.y - boxStart.y) };
        std::vector<std::wstring> ids;
        if (moved)
            for (auto& n : board.notes)
                if (n.bounds().intersects (box)) ids.push_back (n.id);
        pickGroup (std::move (ids));
    }
    else if (drag == Drag::move && moved)
    {
        if (auto* n = board.find (dragId); n != nullptr && n->tape && carried.empty()) stick (*n);
        else sounds::play (sounds::Cue::place);    // put back down on the cork
        changed();
    }
    else if (drag == Drag::move && ! secondClick)
    {
        if (group.size() > 1) pick (dragId);    // a click on one of a group: just that one now
        // a click (not a drag, and not the second half of a double-click) on a link opens it
        if (auto* n = board.find (dragId))
            if (auto i = linkAt (*n, b); i >= 0)
                openLink (n->links[(size_t) i]);
    }

    drag = Drag::none;
    undoPushedForDrag = false;
    secondClick = false;
    mouseMove (p, false);
    repaint();
}

void BoardView::doubleClick (Point p)
{
    secondClick = true;
    if (panel.isVisible() && panel.panelBounds().contains (p)) return;

    const auto b = toBoard (p);
    if (auto* n = noteAt (b))
    {
        if (linkAt (*n, b) < 0) { pick (n->id); openInspector(); }
        return;
    }
    if (auto y = yarnAt (b); y >= 0) { pickYarn (y); openInspector(); return; }
    addNote (b);
}

void BoardView::wheel (Point p, float notches)
{
    zoomAt (p, std::exp (notches * 0.21f));
}

bool BoardView::keyDown (unsigned vk, bool ctrl)
{
    switch (vk)
    {
        case VK_DELETE:
        case VK_BACK:   deleteSelected(); return true;
        case VK_ESCAPE:
            if (! inkingOn.empty()) { stopInking(); return true; }
            closeInspector(); pick ({}); return true;
        case VK_RETURN:
            if (selectedNote.empty() && selectedYarn < 0) return false;
            openInspector();
            return true;
        case 'Z': if (! ctrl) return false; undoOnce(); return true;
        case '0': if (! ctrl) return false; fitAll(); return true;
        case 'F': if (ctrl) return false; fitAll(); return true;
        case 'N': if (ctrl) return false; addNote (toBoard (lastMouse)); return true;
        case 'P': if (ctrl) return false; addPhotos (toBoard (lastMouse)); return true;
        case 'T': if (ctrl) return false; addTape (toBoard (lastMouse), {}); return true;
        default:  return false;
    }
}

void BoardView::dropFiles (Point p, const std::vector<fs::path>& files)
{
    pinFiles (toBoard (area.contains (p) ? p : area.centre()), files);
}

// Picking and editing

void BoardView::pick (const std::wstring& id)
{
    selectedNote = id;
    group.clear();
    selectedYarn = -1;
    if (panel.isVisible() && ! id.empty()) openInspector();
    else if (id.empty()) panel.hide();
    repaint();
}

bool BoardView::picked (const std::wstring& id) const
{
    if (id.empty()) return false;
    if (group.empty()) return id == selectedNote;
    return std::find (group.begin(), group.end(), id) != group.end();
}

void BoardView::toggleInGroup (const std::wstring& id)
{
    auto ids = group;
    if (ids.empty() && ! selectedNote.empty()) ids.push_back (selectedNote);
    if (auto at = std::find (ids.begin(), ids.end(), id); at != ids.end()) ids.erase (at);
    else ids.push_back (id);
    pickGroup (std::move (ids));
}

void BoardView::pickGroup (std::vector<std::wstring> ids)
{
    if (ids.size() < 2) { pick (ids.empty() ? std::wstring() : ids.front()); return; }
    selectedNote = ids.back();
    group = std::move (ids);
    selectedYarn = -1;
    panel.hide();    // the inspector edits one card
    sounds::play (sounds::Cue::click);
    repaint();
}

void BoardView::pickYarn (int index)
{
    selectedNote.clear();
    group.clear();
    selectedYarn = index;
    if (panel.isVisible()) openInspector();
    repaint();
}

void BoardView::openInspector()
{
    editUndoPending = true;    // the first change made in the panel is one undo step
    if (auto* n = board.find (selectedNote))
    {
        if (n->tape) panel.showTape (*n);
        else panel.showNote (*n);
    }
    else if (auto* y = pickedYarn())
    {
        const auto* a = board.find (y->from);
        const auto* b = board.find (y->to);
        panel.showYarn (*y, a != nullptr ? a->title : y->from, b != nullptr ? b->title : y->to);
    }
    placeInspector();
    repaint();
}

void BoardView::placeInspector()
{
    const float w = 330;
    const float h = panel.isOneLine() ? 190 : std::min (620.0f, area.h - frame * 2 - 24);
    panel.place ({ area.right() - w - frame - 12, area.y + frame + 12, w, h }, pixelsPerDip);
}

void BoardView::closeInspector()
{
    panel.hide();
    repaint();
}

void BoardView::applyInspector()
{
    if (editUndoPending)
    {
        pushUndo();
        editUndoPending = false;
    }
    if (auto* n = board.find (selectedNote))
    {
        if (n->tape)
        {
            n->text = panel.title();
            n->colour = lastTapeColour = panel.colour();
        }
        else
        {
            n->title = panel.title();
            n->text = panel.text();
            n->links = panel.links();
            n->colour = panel.colour();
        }
        const float centreX = n->pos.x + n->w * 0.5f;
        layoutNote (*n);
        n->pos.x = centreX - n->w * 0.5f;    // grow around the pin (or both ways along the tape)
    }
    else if (auto* y = pickedYarn())
    {
        y->label = panel.title();
        y->colour = lastYarnColour = panel.colour();
    }
    changed();
}

void BoardView::addNote (Point b)
{
    pushUndo();
    Note n;
    n.id = board.freshId (L"note");
    layoutNote (n);
    n.pos = b - Point { n.w * 0.5f, 13 };
    board.notes.push_back (n);
    sounds::play (sounds::Cue::pin);
    pick (n.id);
    openInspector();
    changed();
}

void BoardView::addPhotos (Point b)
{
    const auto files = askForPictures (true);
    if (! files.empty()) pinFiles (b, files);
}

std::vector<fs::path> BoardView::askForPictures (bool several)
{
    return askForFiles (window, several ? L"Pin photos" : L"Pick a picture", L"Pictures", photos::filePatterns(), several);
}

// Each picture is copied in beside the board and pinned as a photo, a little
// crooked. Several land in a loose pile: the first pinned where they were
// dropped, the rest around it, later ones on top.
void BoardView::pinFiles (Point b, const std::vector<fs::path>& files)
{
    const auto folder = store.path().parent_path();
    pushUndo();    // one undo takes them all off together
    std::vector<Note> pinned;
    for (auto& file : files)
    {
        Note n;
        if (photos::isImage (file))
        {
            n.photo = photos::bringIn (file, store.path());
            if (n.photo.empty()) continue;    // couldn't copy it
            n.photoFile = (folder / n.photo).lexically_normal();
        }
        else
        {
            n.title = file.filename().wstring();
            std::error_code ec;
            const auto inside = fs::weakly_canonical (file, ec).lexically_relative (fs::weakly_canonical (folder, ec));
            n.links.push_back (! inside.empty() && *inside.begin() != L".." ? inside.generic_wstring() : file.wstring());
        }
        n.id = board.freshId (file.stem().wstring());
        layoutNote (n);
        const auto landing = photos::scatter ((int) pinned.size(), stableHash (pinned.empty() ? n.id : pinned.front().id),
                                              stableHash (n.id));
        n.pos = b - Point { n.w * 0.5f, 13 } + landing.offset;
        if (! n.photo.empty()) n.extra.set ("tilt", std::round (landing.degrees * 10) / 10.0);    // saved with the note
        board.notes.push_back (n);    // pushed one by one so freshId sees the ones before
        pinned.push_back (n);
    }
    if (pinned.empty()) { undo.pop_back(); return; }
    sounds::play (sounds::Cue::pin);

    pick (pinned.back().id);
    changed();
}

void BoardView::setPhoto (const std::wstring& id, const fs::path& file)
{
    auto* n = board.find (id);
    if (n == nullptr) return;

    std::wstring photo;
    if (! file.empty())
    {
        photo = photos::bringIn (file, store.path());
        if (photo.empty()) return;
    }
    pushUndo();
    n = board.find (id);
    n->photo = photo;
    n->photoFile = photo.empty() ? fs::path() : (store.path().parent_path() / photo).lexically_normal();
    const float centreX = n->pos.x + n->w * 0.5f;
    layoutNote (*n);
    n->pos.x = centreX - n->w * 0.5f;    // keep the pin where it was
    changed();
}

void BoardView::setPhotoSize (const std::wstring& id, const std::wstring& size)
{
    auto* n = board.find (id);
    if (n == nullptr || n->photoSize == size) return;
    pushUndo();
    n = board.find (id);
    n->photoSize = size;
    const float centreX = n->pos.x + n->w * 0.5f;
    layoutNote (*n);
    n->pos.x = centreX - n->w * 0.5f;    // grows and shrinks around the pin
    changed();
}

void BoardView::setPhotoBorder (const std::wstring& id, bool framed)
{
    auto* n = board.find (id);
    if (n == nullptr || n->border == framed) return;
    pushUndo();
    n = board.find (id);
    n->border = framed;
    const float centreX = n->pos.x + n->w * 0.5f;
    layoutNote (*n);
    n->pos.x = centreX - n->w * 0.5f;    // around the pin, like a resize
    changed();
}

void BoardView::addTape (Point b, const std::wstring& onCard)
{
    pushUndo();
    Note t;
    t.tape = true;
    t.id = board.freshId (L"tape");
    t.colour = lastTapeColour;
    layoutNote (t);
    if (const auto* card = board.find (onCard))
    {
        // across the card's top edge, mostly above it, beside the pin
        t.on = card->id;
        t.pos = { card->pos.x + card->w * 0.5f - t.w * 0.5f, card->pos.y - t.h + 9 };
    }
    else
    {
        t.pos = b - Point { t.w * 0.5f, t.h * 0.5f };
        stick (t);
    }
    board.notes.push_back (t);
    sounds::play (sounds::Cue::tape);
    pick (t.id);
    openInspector();
    changed();
}

// Tape belongs to the topmost card it overlaps, and rides along when that
// card moves. Tape on bare cork belongs to nothing.
void BoardView::stick (Note& tape)
{
    tape.on.clear();
    const auto strip = tape.bounds().reduced (4);
    for (auto n = board.notes.rbegin(); n != board.notes.rend(); ++n)
        if (! n->tape && n->bounds().intersects (strip)) { tape.on = n->id; return; }
}

// Drawing on a card with a marker

void BoardView::startInking (const std::wstring& id)
{
    closeInspector();
    pick (id);
    inkingOn = id;
    repaint();
}

void BoardView::stopInking()
{
    inkingOn.clear();
    cursorId = IDC_ARROW;
    repaint();
}

bool BoardView::inkAt (Point b)
{
    auto* n = board.find (inkingOn);
    if (n == nullptr) { inkingOn.clear(); return false; }
    const auto s = straightened (*n, b);
    if (! n->bounds().expanded (30).contains (s)) return false;    // a little past the edge still counts

    pushUndo();    // one undo per line
    n = board.find (inkingOn);
    const auto box = inkFrame (*n);
    // a press just past the edge starts the line on the edge
    lastInkUV = { std::clamp ((s.x - box.x) / box.w, 0.0f, 1.0f), std::clamp ((s.y - box.y) / box.h, 0.0f, 1.0f) };
    inkOffCard = false;
    n->ink.push_back ({ inkColourNow, { lastInkUV } });
    lastInk = b;
    drag = Drag::ink;
    repaint();
    return true;
}

void BoardView::wipeInk (const std::wstring& id)
{
    auto* n = board.find (id);
    if (n == nullptr || n->ink.empty()) return;
    pushUndo();
    board.find (id)->ink.clear();
    changed();
}

std::wstring BoardView::status() const
{
    if (inkingOn.empty()) return {};
    return L"drawing: drag on the card    right-click: marker colour, wipe    Esc or click away: done";
}

void BoardView::deleteSelected()
{
    if (group.size() > 1)
    {
        pushUndo();
        sounds::play (sounds::Cue::click);
        const auto gone = [this] (const std::wstring& id) { return picked (id); };
        std::erase_if (board.yarns, [&] (const Yarn& y) { return gone (y.from) || gone (y.to); });
        std::erase_if (board.notes, [&] (const Note& t) { return gone (t.id) || (t.tape && gone (t.on)); });
    }
    else if (auto* n = board.find (selectedNote))
    {
        pushUndo();
        const auto id = n->id;
        sounds::play (n->tape ? sounds::Cue::peel : sounds::Cue::click);
        std::erase_if (board.yarns, [&] (const Yarn& y) { return y.from == id || y.to == id; });
        std::erase_if (board.notes, [&] (const Note& t) { return t.id == id || (t.tape && t.on == id); });
    }
    else if (pickedYarn() != nullptr)
    {
        pushUndo();
        sounds::play (sounds::Cue::cut);
        board.yarns.erase (board.yarns.begin() + selectedYarn);
    }
    else return;

    closeInspector();
    pick ({});
    changed();
}

void BoardView::undoOnce()
{
    if (undo.empty()) return;
    board = std::move (undo.back());
    undo.pop_back();
    closeInspector();
    pick ({});
    changed();
}

void BoardView::pushUndo()
{
    undo.push_back (board);
    if (undo.size() > 200) undo.erase (undo.begin());
}

void BoardView::changed()
{
    dirty = true;
    dirtyAt = GetTickCount64();
    repaint();
}

// The right-click menu

void BoardView::showMenu (Point p, Point b)
{
    std::vector<PopupItem> items;
    if (auto* n = noteAt (b))
    {
        pick (n->id);
        items = n->tape ? tapeMenu (*n) : noteMenu (*n);
    }
    else if (auto y = yarnAt (b); y >= 0)
    {
        pickYarn (y);
        items = yarnMenu (y);
    }
    else
        items = corkMenu (b);

    popup.open (std::move (items), p, area);
    repaint();
}

std::vector<PopupItem> BoardView::noteMenu (const Note& n)
{
    const auto id = n.id;
    std::vector<PopupItem> items;
    items.push_back ({ L"edit", [this] { openInspector(); } });

    PopupItem colours;
    colours.swatches = cardColourNames;
    colours.swatchColour = cardColour;
    colours.currentSwatch = n.colour;
    colours.pickSwatch = [this, id] (const std::wstring& c)
    {
        if (auto* note = board.find (id)) { pushUndo(); note->colour = c; changed(); }
    };
    items.push_back (std::move (colours));

    if (n.photo.empty())
        items.push_back ({ L"add a picture...", [this, id] {
            if (auto files = askForPictures (false); ! files.empty()) setPhoto (id, files.front()); } });
    else
    {
        const auto file = n.photoFile;
        items.push_back ({ L"open picture", [file] {
            if (fs::exists (file)) ShellExecuteW (nullptr, L"open", file.c_str(), nullptr, nullptr, SW_SHOWNORMAL); } });
        items.push_back ({ L"change picture...", [this, id] {
            if (auto files = askForPictures (false); ! files.empty()) setPhoto (id, files.front()); } });
        items.push_back ({ L"take picture off", [this, id] { setPhoto (id, {}); } });
        items.push_back (PopupItem::separator());
        PopupItem sizes { L"size" };    // one row; the sizes open beside it
        for (auto& size : photoSizeNames)
        {
            PopupItem item { size, [this, id, size] { setPhotoSize (id, size); } };
            item.ticked = n.photoSize == size;
            sizes.side.push_back (std::move (item));
        }
        items.push_back (std::move (sizes));
        for (const bool framed : { true, false })    // one or the other, ticked like a radio button
        {
            PopupItem item { framed ? L"border" : L"no border", [this, id, framed] { setPhotoBorder (id, framed); } };
            item.ticked = n.border == framed;
            items.push_back (std::move (item));
        }
    }

    items.push_back ({ L"tape a label on", [this, id] { addTape ({}, id); } });
    items.push_back ({ L"draw on it", [this, id] { startInking (id); } });
    if (! n.ink.empty())
        items.push_back ({ L"wipe the drawing", [this, id] { wipeInk (id); } });

    for (auto& l : n.links)
        items.push_back ({ L"open " + linkLabel (l), [this, l] { openLink (l); } });
    items.push_back (PopupItem::separator());
    items.push_back ({ L"unpin (delete)", [this] { deleteSelected(); } });
    return items;
}

std::vector<PopupItem> BoardView::yarnMenu (int index)
{
    std::vector<PopupItem> items;

    PopupItem tightness;
    tightness.sliderLeft = L"tight";
    tightness.sliderRight = L"loose";
    tightness.sliderValue = board.yarns[(size_t) index].slack / maxSlack;
    tightness.slide = [this, index, first = std::make_shared<bool> (true), lastPluck = std::make_shared<ULONGLONG> (0)] (float v)
    {
        if (index >= (int) board.yarns.size()) return;
        if (*first) { pushUndo(); *first = false; }    // one undo for the whole slide
        board.yarns[(size_t) index].slack = v * maxSlack;
        // the string plucked as it's tightened or let out, ringing higher the tighter it gets
        if (const auto now = GetTickCount64(); now - *lastPluck >= 110)
        {
            sounds::replay (sounds::Cue::tie, tiePitch (v * maxSlack));
            *lastPluck = now;
        }
        changed();
    };
    items.push_back (std::move (tightness));
    items.push_back ({ L"label", [this] { openInspector(); } });

    PopupItem colours;
    colours.swatches = yarnColourNames;
    colours.swatchColour = yarnColour;
    colours.currentSwatch = board.yarns[(size_t) index].colour;
    colours.pickSwatch = [this, index] (const std::wstring& c)
    {
        if (index < (int) board.yarns.size())
        {
            pushUndo();
            board.yarns[(size_t) index].colour = lastYarnColour = c;
            changed();
        }
    };
    items.push_back (std::move (colours));
    items.push_back ({ L"cut string", [this] { deleteSelected(); } });
    return items;
}

std::vector<PopupItem> BoardView::tapeMenu (const Note& t)
{
    const auto id = t.id;
    std::vector<PopupItem> items;
    items.push_back ({ L"write on it", [this] { openInspector(); } });

    PopupItem colours;
    colours.swatches = tapeColourNames;
    colours.swatchColour = tapeColour;
    colours.currentSwatch = t.colour;
    colours.pickSwatch = [this, id] (const std::wstring& c)
    {
        if (auto* tape = board.find (id)) { pushUndo(); tape->colour = lastTapeColour = c; changed(); }
    };
    items.push_back (std::move (colours));
    items.push_back (PopupItem::separator());
    items.push_back ({ L"peel off", [this] { deleteSelected(); } });
    return items;
}

std::vector<PopupItem> BoardView::inkMenu()
{
    std::vector<PopupItem> items;
    PopupItem markers;
    markers.swatches = inkColourNames;
    markers.swatchColour = [] (const std::wstring& c) { return inkColour (c).withAlpha (1); };
    markers.currentSwatch = inkColourNow;
    markers.pickSwatch = [this] (const std::wstring& c) { inkColourNow = c; repaint(); };
    items.push_back (std::move (markers));
    items.push_back ({ L"wipe the drawing", [this] { wipeInk (inkingOn); } });
    items.push_back (PopupItem::separator());
    items.push_back ({ L"done drawing (Esc)", [this] { stopInking(); } });
    return items;
}

std::vector<PopupItem> BoardView::corkMenu (Point b)
{
    return {
        { L"add note (N)", [this, b] { addNote (b); } },
        { L"add photo... (P)", [this, b] { addPhotos (b); } },
        { L"add tape (T)", [this, b] { addTape (b, {}); } },
        { L"fit everything (F)", [this] { fitAll(); } },
        { L"sounds", [this] { sounds::setOn (! sounds::on()); }, sounds::on() },
        { L"open board folder", [this] { showInExplorer (store.path()); } },
    };
}

// Web links open in the browser. Anything else is a file or folder, relative
// to the board's folder; programs and scripts are shown in Explorer, not run.
void BoardView::openLink (const std::wstring& link) const
{
    const auto lower = str::lower (link);
    if (str::startsWith (lower, L"http://") || str::startsWith (lower, L"https://") || str::startsWith (lower, L"www."))
    {
        const auto url = str::startsWith (lower, L"www.") ? L"https://" + link : link;
        ShellExecuteW (nullptr, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        return;
    }
    if (str::contains (link, L"://")) return;    // other schemes could launch anything

    fs::path target (link);
    if (target.is_relative()) target = store.path().parent_path() / target;
    if (! fs::exists (target)) return;
    if (runsSomething (target)) showInExplorer (target);
    else ShellExecuteW (nullptr, L"open", target.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}
