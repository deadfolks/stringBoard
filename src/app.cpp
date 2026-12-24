#include "app.h"
#include "file_dialog.h"
#include "paint.h"
#include "sounds.h"
#include "str.h"

#include <commctrl.h>

#include <algorithm>
#include <cmath>
#include <fstream>

namespace
{
    // what the "?" button shows: do this, to
    const std::pair<const wchar_t*, const wchar_t*> helpRows[] {
        { L"double-click the cork, or N",       L"pin a note" },
        { L"drag pictures in, or P",            L"pin photos" },
        { L"drag a pin onto a card",            L"tie a string" },
        { L"double-click a card, or Enter",     L"edit it" },
        { L"right-click a card",                L"tape, marker, photo size, border, colours" },
        { L"right-click a string",              L"tight / loose, colour, cut" },
        { L"T",                                 L"tape at the mouse" },
        { L"Shift+drag the cork, Shift+click",  L"pick several, drag one to move them all" },
        { L"drag the cork, mouse wheel",        L"move around, zoom" },
        { L"F",                                 L"fit everything on screen" },
        { L"Delete",                            L"unpin, cut, peel" },
        { L"Esc",                               L"let go, close panels" },
        { L"Ctrl+Z",                            L"undo" },
    };

    void barButton (Canvas& g, Rect r, const std::wstring& label, Font f, Align align)
    {
        g.fillRounded (r, 4, palette::darkWood);
        g.strokeRounded (r.reduced (0.5f), 4, palette::white.withAlpha (0.2f), 1);
        g.text (label, f, palette::white, align == Align::centre ? r : Rect { r.x + 10, r.y, r.w - 34, r.h }, align);
    }
}

App::App (HWND w, fs::path boardsFolder, const std::wstring& startBoard)
    : window (w), folder (std::move (boardsFolder)), view (w, popup)
{
    view.onRepaint = [this] { repaint(); };
    view.onBoardLoaded = [this]
    {
        if (window != nullptr)
            SetWindowTextW (window, (L"stringBoard  -  " + view.name()).c_str());
    };

    std::error_code ec;
    fs::create_directories (folder, ec);
    refreshList();

    if (std::ifstream list (folder / L".recent"); list)
        for (std::string line; std::getline (list, line);)
            if (auto path = str::trim (str::widen (line)); ! path.empty() && recent.size() < maxRecent)
                recent.emplace_back (path);

    // Start on the board asked for, else the one open last time, else any.
    fs::path start;
    if (! startBoard.empty())
        start = folder / (startBoard + L".json");
    else if (std::ifstream last (folder / L".last"); last)
    {
        std::string line;
        std::getline (last, line);
        if (auto name = str::trim (str::widen (line)); ! name.empty())
            start = folder / name;    // a board from elsewhere is saved as its full path, which wins here
    }
    if (start.empty() || ! fs::exists (start))
        start = files.empty() ? folder / L"my-board.json" : files.front();
    open (start);
}

void App::repaint()
{
    if (window != nullptr) InvalidateRect (window, nullptr, FALSE);
}

void App::resize (float w, float h, float ppd)
{
    width = w;
    height = h;
    pixelsPerDip = ppd;
    view.setArea ({ 0, barHeight, w, h - barHeight }, ppd);
    repaint();
}

void App::refreshList()
{
    files.clear();
    std::error_code ec;
    for (auto& entry : fs::directory_iterator (folder, ec))
        if (entry.is_regular_file() && str::lower (entry.path().extension().wstring()) == L".json")
            files.push_back (entry.path());
    std::sort (files.begin(), files.end(), [] (const fs::path& a, const fs::path& b)
    {
        return str::lower (a.filename().wstring()) < str::lower (b.filename().wstring());
    });
}

void App::open (const fs::path& file)
{
    const bool isNew = ! fs::exists (file);
    view.load (file);
    auto mirror = file;
    mirror.replace_extension (L".md");
    if (isNew)
        view.save();
    else if (! fs::exists (mirror))
        view.refreshMirror();    // written by hand, no .md yet
    refreshList();

    // Screenshots open boards too; they shouldn't change which board the app reopens.
    if (window != nullptr)
    {
        // a file from elsewhere that turned out not to be a board isn't worth coming back to
        const bool home = inFolder (file);
        if (home || view.readOk())
        {
            if (! home) remember (file);
            std::ofstream last (folder / L".last", std::ios::binary | std::ios::trunc);
            last << str::narrow (home ? file.filename().wstring() : file.wstring());
        }
        SetFocus (window);
    }
}

bool App::inFolder (const fs::path& file) const
{
    std::error_code ec;
    return str::lower (fs::weakly_canonical (file.parent_path(), ec).wstring())
        == str::lower (fs::weakly_canonical (folder, ec).wstring());
}

void App::remember (const fs::path& file)
{
    const auto key = str::lower (file.wstring());
    std::erase_if (recent, [&] (const fs::path& p) { return str::lower (p.wstring()) == key; });
    recent.insert (recent.begin(), file);
    if (recent.size() > maxRecent) recent.resize (maxRecent);

    std::ofstream list (folder / L".recent", std::ios::binary | std::ios::trunc);
    for (auto& p : recent) list << str::narrow (p.wstring()) << "\n";
}

void App::openFile (const fs::path& file)
{
    std::error_code ec;
    const auto full = fs::absolute (file, ec);
    if (! fs::exists (full)) return;
    finishNaming (false);
    popup.close();
    open (full);
}

void App::askForBoard()
{
    const auto chosen = askForFiles (window, L"Open a board", L"stringBoard boards", L"*.json", false);
    if (! chosen.empty()) openFile (chosen.front());
}

void App::dropFiles (Point p, const std::vector<fs::path>& dropped)
{
    popup.close();
    if (dropped.size() == 1 && BoardFile::isBoard (dropped.front()))
        openFile (dropped.front());
    else
        view.dropFiles (p, dropped);
}

void App::showBoardList()
{
    const auto current = str::lower (view.file().wstring());
    auto add = [&] (std::vector<PopupItem>& list, const fs::path& f, std::wstring label)
    {
        PopupItem item { std::move (label), [this, f] { open (f); } };
        item.ticked = str::lower (f.wstring()) == current;
        list.push_back (std::move (item));
    };

    std::vector<PopupItem> items;
    for (auto& f : files)
        add (items, f, nameFromFile (f));

    // boards from other folders, with the folder they're in
    bool first = true;
    for (auto& f : recent)
    {
        if (! fs::exists (f) || inFolder (f)) continue;
        if (first) { items.push_back (PopupItem::separator()); first = false; }
        add (items, f, nameFromFile (f) + L"   (" + f.parent_path().filename().wstring() + L")");
    }
    items.push_back (PopupItem::separator());
    items.push_back ({ L"open board...", [this] { askForBoard(); } });
    const auto picker = pickerBounds();
    popup.open (std::move (items), { picker.x, picker.bottom() + 2 }, { 0, 0, width, height });
    repaint();
}

void App::paint (Canvas& g)
{
    g.fill ({ 0, 0, width, barHeight }, palette::bar);

    barButton (g, pickerBounds(), view.name(), fonts::title (17), Align::centreLeft);
    const auto picker = pickerBounds();
    g.text (L"\u25be", fonts::body (20), palette::white, { picker.right() - 26, picker.y, 20, picker.h }, Align::centre);
    barButton (g, newBoardBounds(), L"+ new board", fonts::body (14), Align::centre);
    barButton (g, fitBounds(), L"fit", fonts::body (14), Align::centre);
    barButton (g, stringsBounds(), view.stringsInFront() ? L"strings: in front" : L"strings: behind", fonts::body (14), Align::centre);
    barButton (g, soundBounds(), sounds::on() ? L"sound: on" : L"sound: off", fonts::body (14), Align::centre);

    barButton (g, helpBounds(), L"?", fonts::title (17), Align::centre);

    const float rightX = soundBounds().right() + 16;
    const Rect right { rightX, 0, std::max (0.0f, helpBounds().x - rightX - 12), barHeight };
    if (! view.problem().empty())
        g.text (view.problem(), fonts::body (13), palette::yellow, right, Align::centreRight);
    else if (const auto status = view.status(); ! status.empty())
        g.text (status, fonts::body (13), palette::white, right, Align::centreRight);

    view.paint (g);
    if (helpOpen) paintHelp (g);
    popup.paint (g);
}

void App::paintHelp (Canvas& g)
{
    const Rect board { 0, barHeight, width, height - barHeight };
    g.fill (board, palette::black.withAlpha (0.4f));

    constexpr float rowH = 27, pad = 26, titleH = 46;
    const float w = std::min (560.0f, width - 24);
    const float h = std::min (titleH + rowH * ((float) std::size (helpRows) + 1.4f) + pad * 2 - 10, board.h - 24);
    const Rect card { (width - w) / 2, board.y + (board.h - h) / 2, w, h };
    g.fillRounded (card, 8, palette::bar);
    g.strokeRounded (card.reduced (0.5f), 8, palette::white.withAlpha (0.2f), 1);

    g.text (L"how it works", fonts::title (20), palette::white, { card.x + pad, card.y + pad - 6, w - pad * 2, titleH - 10 }, Align::centreLeft);
    const float split = card.x + pad + (w - pad * 2) * 0.47f;
    float y = card.y + pad + titleH - 10;
    for (const auto& [doThis, to] : helpRows)
    {
        if (y + rowH > card.bottom() - pad - rowH + 6) break;    // a short window: as many as fit above the last line
        g.text (doThis, fonts::body (14), palette::white.withAlpha (0.6f), { card.x + pad, y, split - card.x - pad - 10, rowH }, Align::centreLeft);
        g.text (to, fonts::body (14), palette::white, { split, y, card.right() - pad - split, rowH }, Align::centreLeft);
        y += rowH;
    }
    g.text (L"the ? button or F1 opens this; any click or key puts it away", fonts::body (12), palette::white.withAlpha (0.4f),
            { card.x + pad, card.bottom() - pad - rowH + 6, w - pad * 2, rowH }, Align::centreLeft);
}

void App::mouseDown (Point p, bool rightButton)
{
    if (popup.mouseDown (p)) { repaint(); return; }
    if (window != nullptr) SetFocus (window);

    if (helpOpen && ! helpBounds().contains (p))    // any click puts the help card away
    {
        helpOpen = false;
        repaint();
        return;
    }
    if (p.y < barHeight)
    {
        if (rightButton) return;
        for (const auto& r : { pickerBounds(), newBoardBounds(), fitBounds(), stringsBounds(), soundBounds(), helpBounds() })
            if (r.contains (p)) sounds::play (sounds::Cue::click);    // (sound: off says nothing, it's off)
        if (helpBounds().contains (p))          { helpOpen = ! helpOpen; repaint(); }
        else if (pickerBounds().contains (p))   showBoardList();
        else if (newBoardBounds().contains (p)) startNaming();
        else if (fitBounds().contains (p))      view.fitAll();
        else if (stringsBounds().contains (p))  view.setStringsInFront (! view.stringsInFront());
        else if (soundBounds().contains (p))    { sounds::setOn (! sounds::on()); repaint(); }
        return;
    }
    view.mouseDown (p, rightButton);
}

void App::doubleClick (Point p)
{
    if (p.y < barHeight || popup.isOpen()) return;
    if (helpOpen) { mouseDown (p, false); return; }
    mouseDown (p, false);
    view.doubleClick (p);
}

void App::mouseMove (Point p, bool leftHeld)
{
    if (popup.isOpen())
    {
        popup.mouseMove (p, leftHeld);
        repaint();
        return;
    }
    if (helpOpen) return;
    view.mouseMove (p, leftHeld);
}

void App::mouseUp (Point p)
{
    if (popup.mouseUp()) { repaint(); return; }
    view.mouseUp (p);
}

void App::wheel (Point p, float notches)
{
    if (! popup.isOpen() && ! helpOpen) view.wheel (p, notches);
}

void App::keyDown (unsigned vk, bool ctrl)
{
    if (popup.keyDown (vk)) { repaint(); return; }
    if (vk == VK_F1) { helpOpen = ! helpOpen; repaint(); return; }
    if (helpOpen)    // any key puts the help card away
    {
        helpOpen = false;
        repaint();
        return;
    }
    view.keyDown (vk, ctrl);
}

void App::startNaming()
{
    if (window == nullptr) return;
    if (nameBox == nullptr)
    {
        nameBox = CreateWindowExW (0, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL, 0, 0, 10, 10, window, nullptr,
                                   GetModuleHandleW (nullptr), nullptr);
        SetWindowSubclass (nameBox, nameKeys, 0, (DWORD_PTR) this);
        SendMessageW (nameBox, EM_SETCUEBANNER, TRUE, (LPARAM) L"name it, then Enter");
    }
    const auto r = pickerBounds().reduced (3);
    MoveWindow (nameBox, (int) std::lround (r.x * pixelsPerDip), (int) std::lround (r.y * pixelsPerDip),
                (int) std::lround (r.w * pixelsPerDip), (int) std::lround (r.h * pixelsPerDip), TRUE);
    SendMessageW (nameBox, WM_SETFONT, (WPARAM) graphics::gdiFont (Face::body, 15 * pixelsPerDip), TRUE);
    SetWindowTextW (nameBox, L"");
    ShowWindow (nameBox, SW_SHOW);
    SetFocus (nameBox);
}

void App::finishNaming (bool make, bool refocus)
{
    if (nameBox == nullptr || ! IsWindowVisible (nameBox)) return;

    std::wstring name ((size_t) GetWindowTextLengthW (nameBox) + 1, L'\0');
    name.resize ((size_t) GetWindowTextW (nameBox, name.data(), (int) name.size()));
    ShowWindow (nameBox, SW_HIDE);    // first, so the focus change below doesn't land back here
    if (refocus) SetFocus (window);

    name = str::trim (name);
    if (! make || name.empty()) return;

    auto stem = str::slug (name);
    if (stem.empty()) stem = L"board";
    auto file = folder / (stem + L".json");
    for (int i = 2; fs::exists (file); ++i)
        file = folder / (stem + L"-" + std::to_wstring (i) + L".json");
    open (file);
}

LRESULT CALLBACK App::nameKeys (HWND box, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR data)
{
    auto* self = reinterpret_cast<App*> (data);
    switch (msg)
    {
        case WM_KEYDOWN:
            if (wp == VK_RETURN) { self->finishNaming (true); return 0; }
            if (wp == VK_ESCAPE) { self->finishNaming (false); return 0; }
            break;
        case WM_CHAR:
            if (wp == L'\r' || wp == 27) return 0;
            break;
        case WM_KILLFOCUS:
            self->finishNaming (false, false);
            break;
        case WM_NCDESTROY:
            RemoveWindowSubclass (box, nameKeys, 0);
            break;
        default:
            break;
    }
    return DefSubclassProc (box, msg, wp, lp);
}

void App::editCommand (HWND box, int code)
{
    auto& panel = view.inspector();
    if (! panel.owns (box)) return;
    if (code == EN_CHANGE) panel.editChanged();
    else if (code == EN_SETFOCUS || code == EN_KILLFOCUS) panel.focusChanged();
}

HBRUSH App::editColours (HWND box, HDC dc)
{
    if (view.inspector().owns (box)) return view.inspector().editColours (dc);
    SetTextColor (dc, palette::ink.gdi());
    SetBkColor (dc, RGB (255, 255, 255));
    return (HBRUSH) GetStockObject (WHITE_BRUSH);
}
