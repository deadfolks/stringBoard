#include "inspector.h"
#include "paint.h"
#include "str.h"

#include <commctrl.h>

#include <algorithm>
#include <cmath>

namespace
{
    const Font labelFont = fonts::body (12), titleFont = fonts::title (18), textFont = fonts::body (14),
               linksFont = fonts::body (13), buttonFont = fonts::body (14);
    constexpr float swatchW = 28, swatchH = 24, swatchStep = 36;
}

Inspector::Inspector (HWND parentWindow) : parent (parentWindow)
{
    if (parent == nullptr) return;

    auto make = [this] (DWORD style)
    {
        HWND box = CreateWindowExW (0, L"EDIT", L"", WS_CHILD | style, 0, 0, 10, 10, parent, nullptr,
                                    GetModuleHandleW (nullptr), nullptr);
        SetWindowSubclass (box, keys, 0, (DWORD_PTR) this);
        return box;
    };
    titleBox = make (ES_AUTOHSCROLL);
    textBox  = make (ES_MULTILINE | ES_WANTRETURN | ES_AUTOVSCROLL | WS_VSCROLL);
    linksBox = make (ES_MULTILINE | ES_WANTRETURN | ES_AUTOVSCROLL | WS_VSCROLL);
    whiteBrush = CreateSolidBrush (palette::white.gdi());
}

Inspector::~Inspector()
{
    if (whiteBrush != nullptr) DeleteObject (whiteBrush);
}

void Inspector::showNote (const Note& n)
{
    mode = Mode::note;
    loading = true;
    setText (titleBox, n.title);
    setText (textBox, n.text);
    setText (linksBox, str::join (n.links, L"\n"));
    loading = false;
    pickedColour = n.colour;
    visible = true;
    showBoxes();

    // a fresh note wants a title; an old one, more text
    focusFirst (n.title.empty());
    if (! n.title.empty() && textBox != nullptr)
        SendMessageW (textBox, EM_SETSEL, (WPARAM) -1, -1);
}

void Inspector::showYarn (const Yarn& y, const std::wstring& fromTitle, const std::wstring& toTitle)
{
    mode = Mode::yarn;
    loading = true;
    setText (titleBox, y.label);
    loading = false;
    pickedColour = y.colour;
    between = fromTitle + L"  to  " + toTitle;
    visible = true;
    showBoxes();
    focusFirst (true);
    if (titleBox != nullptr)
        SendMessageW (titleBox, EM_SETSEL, 0, -1);
}

void Inspector::showTape (const Note& t)
{
    mode = Mode::tape;
    loading = true;
    setText (titleBox, t.text);
    loading = false;
    pickedColour = t.colour;
    visible = true;
    showBoxes();
    focusFirst (true);
    if (titleBox != nullptr)
        SendMessageW (titleBox, EM_SETSEL, 0, -1);
}

const std::vector<std::wstring>& Inspector::colourNames() const
{
    return mode == Mode::yarn ? yarnColourNames : mode == Mode::tape ? tapeColourNames : cardColourNames;
}

Colour Inspector::swatch (const std::wstring& name) const
{
    return mode == Mode::yarn ? yarnColour (name) : mode == Mode::tape ? tapeColour (name) : cardColour (name);
}

void Inspector::hide()
{
    visible = false;
    showBoxes();
    if (parent != nullptr && owns (GetFocus()))
        SetFocus (parent);
}

void Inspector::focusFirst (bool titleFirst)
{
    if (parent != nullptr)
        SetFocus (titleFirst || isOneLine() ? titleBox : textBox);
}

void Inspector::showBoxes()
{
    if (parent == nullptr) return;
    place (panel, scale);
    ShowWindow (titleBox, visible ? SW_SHOW : SW_HIDE);
    ShowWindow (textBox, visible && ! isOneLine() ? SW_SHOW : SW_HIDE);
    ShowWindow (linksBox, visible && ! isOneLine() ? SW_SHOW : SW_HIDE);
}

Inspector::Layout Inspector::layout() const
{
    Layout l;
    const float x = panel.x + 16, w = panel.w - 32;
    const auto names = colourNames().size();

    if (isOneLine())
    {
        l.titleTop = panel.y + 40;
        l.title = { x, l.titleTop + 16, w, 30 };
        for (size_t i = 0; i < names; ++i)
            l.swatches.push_back ({ x + (float) i * swatchStep, l.titleTop + 58, swatchW, swatchH });
        l.done = { x, l.titleTop + 100, 80, 28 };
        l.remove = { panel.right() - 96, l.titleTop + 100, 80, 28 };
        return l;
    }

    l.titleTop = panel.y + 8;
    l.title = { x, l.titleTop + 16, w, 32 };
    l.textTop = l.titleTop + 56;
    const float bottom = panel.bottom() - 52;
    const float textH = std::max (80.0f, std::floor ((bottom - l.textTop - 16) * 2 / 3) - 16);
    l.text = { x, l.textTop + 16, w, textH };
    l.linksTop = l.text.bottom() + 6;
    l.links = { x, l.linksTop + 16, w, bottom - l.linksTop - 16 - 40 };
    for (size_t i = 0; i < names; ++i)
        l.swatches.push_back ({ x + (float) i * swatchStep, bottom - 30, swatchW, swatchH });
    l.done = { x, bottom + 8, 80, 28 };
    l.remove = { panel.right() - 96, bottom + 8, 80, 28 };
    return l;
}

void Inspector::place (Rect newPanel, float newScale)
{
    panel = newPanel;
    scale = newScale;
    if (parent == nullptr || ! visible) return;

    const auto l = layout();
    auto put = [this] (HWND box, Rect r, Font f, bool singleLine)
    {
        // a single line sits in the middle of its box; the others fill theirs
        const float lineH = f.height + 6;
        const Rect inside = singleLine ? Rect { r.x + 6, r.centre().y - lineH * 0.5f, r.w - 12, lineH } : r.reduced (3);
        MoveWindow (box, (int) std::lround (inside.x * scale), (int) std::lround (inside.y * scale),
                    (int) std::lround (inside.w * scale), (int) std::lround (inside.h * scale), TRUE);
        SendMessageW (box, WM_SETFONT, (WPARAM) graphics::gdiFont (f.face, f.height * scale), TRUE);
        if (! singleLine)
            SendMessageW (box, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM (3 * scale, 3 * scale));
    };
    put (titleBox, l.title, mode == Mode::tape ? fonts::marker (19) : titleFont, true);
    if (! isOneLine())
    {
        put (textBox, l.text, textFont, false);
        put (linksBox, l.links, linksFont, false);
    }
}

void Inspector::paint (Canvas& g) const
{
    if (! visible) return;

    g.fillRounded (panel.translated (0, 3), 10, palette::black.withAlpha (0.25f));
    g.fillRounded ({ panel.x, panel.y, panel.w, panel.h - 3 }, 10, palette::cream);

    const auto l = layout();
    const auto labelColour = palette::ink.withAlpha (0.55f);
    auto label = [&] (const wchar_t* s, float top)
    {
        g.text (s, labelFont, labelColour, { panel.x + 16, top, panel.w - 32, 15 }, Align::bottomLeft);
    };
    auto box = [&] (Rect r, HWND edit)
    {
        g.fill (r, palette::white);
        const bool focused = edit != nullptr && GetFocus() == edit;
        g.stroke (r.reduced (0.5f), focused ? palette::lavender : palette::ink.withAlpha (0.25f), 1);
    };

    if (mode == Mode::tape)
    {
        label (L"written on the tape", l.titleTop);
        box (l.title, titleBox);
    }
    else if (mode == Mode::yarn)
    {
        g.text (between, fonts::body (13), labelColour, { panel.x + 16, panel.y + 14, panel.w - 32, 20 }, Align::centreLeft);
        label (L"string label", l.titleTop);
        box (l.title, titleBox);
    }
    else
    {
        label (L"title", l.titleTop);
        label (L"notes", l.textTop);
        label (L"links (one per line: web or file path)", l.linksTop);
        box (l.title, titleBox);
        box (l.text, textBox);
        box (l.links, linksBox);
    }

    const auto& names = colourNames();
    for (size_t i = 0; i < names.size(); ++i)
    {
        const auto r = l.swatches[i];
        g.fillRounded (r, 4, swatch (names[i]));
        g.strokeRounded (r, 4, palette::ink.withAlpha (0.25f), 1);
        if (names[i] == pickedColour)
            g.strokeRounded (r.expanded (2.5f), 5, palette::ink, 1.6f);
    }

    auto button = [&] (Rect r, const wchar_t* s)
    {
        g.fillRounded (r, 4, palette::white);
        g.strokeRounded (r, 4, palette::ink.withAlpha (0.25f), 1);
        g.text (s, buttonFont, palette::ink, r, Align::centre);
    };
    button (l.done, L"done");
    button (l.remove, mode == Mode::yarn ? L"cut" : mode == Mode::tape ? L"peel off" : L"unpin");
}

bool Inspector::mouseDown (Point p)
{
    if (! visible || ! panel.contains (p)) return false;

    const auto l = layout();
    const auto& names = colourNames();
    for (size_t i = 0; i < names.size(); ++i)
        if (l.swatches[i].contains (p))
        {
            pickedColour = names[i];
            if (onRepaint) onRepaint();
            if (onChange) onChange();
            return true;
        }

    if (l.done.contains (p) && onClose) onClose();
    else if (l.remove.contains (p) && onDelete) onDelete();
    return true;
}

std::wstring Inspector::title() const { return str::trim (getText (titleBox)); }
std::wstring Inspector::text() const  { return str::trimEnd (getText (textBox)); }

std::vector<std::wstring> Inspector::links() const
{
    std::vector<std::wstring> out;
    for (auto& line : str::lines (getText (linksBox)))
        if (auto l = str::trim (line); ! l.empty())
            out.push_back (l);
    return out;
}

bool Inspector::owns (HWND child) const
{
    return child != nullptr && (child == titleBox || child == textBox || child == linksBox);
}

void Inspector::editChanged()
{
    if (! loading && onChange) onChange();
}

HBRUSH Inspector::editColours (HDC dc)
{
    SetTextColor (dc, palette::ink.gdi());
    SetBkColor (dc, palette::white.gdi());
    return whiteBrush;
}

void Inspector::setText (HWND box, const std::wstring& s)
{
    if (box != nullptr) SetWindowTextW (box, str::toCrLf (s).c_str());
}

std::wstring Inspector::getText (HWND box) const
{
    if (box == nullptr) return {};
    std::wstring s ((size_t) GetWindowTextLengthW (box) + 1, L'\0');
    s.resize ((size_t) GetWindowTextW (box, s.data(), (int) s.size()));
    return str::toLf (s);
}

// Esc closes, Enter in the title moves on, Tab walks the boxes, Ctrl+A selects all.
LRESULT CALLBACK Inspector::keys (HWND box, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR data)
{
    auto* self = reinterpret_cast<Inspector*> (data);
    const bool ctrl = (GetKeyState (VK_CONTROL) & 0x8000) != 0;

    if (msg == WM_KEYDOWN)
    {
        if (wp == VK_ESCAPE) { if (self->onClose) self->onClose(); return 0; }
        if (wp == 'A' && ctrl) { SendMessageW (box, EM_SETSEL, 0, -1); return 0; }
        if (wp == VK_RETURN && box == self->titleBox)
        {
            if (self->isOneLine()) { if (self->onClose) self->onClose(); }
            else SetFocus (self->textBox);
            return 0;
        }
        if (wp == VK_TAB)
        {
            std::vector<HWND> order { self->titleBox };
            if (! self->isOneLine()) { order.push_back (self->textBox); order.push_back (self->linksBox); }
            const auto at = std::find (order.begin(), order.end(), box) - order.begin();
            const auto n = (ptrdiff_t) order.size();
            const bool back = (GetKeyState (VK_SHIFT) & 0x8000) != 0;
            SetFocus (order[(size_t) ((at + (back ? n - 1 : 1)) % n)]);
            return 0;
        }
    }
    else if (msg == WM_CHAR)
    {
        // swallow the characters handled above, or the box beeps or types them
        if (wp == 27 || wp == L'\t' || wp == 1 || (wp == L'\r' && box == self->titleBox)) return 0;
    }
    else if (msg == WM_NCDESTROY)
    {
        RemoveWindowSubclass (box, keys, 0);
    }
    return DefSubclassProc (box, msg, wp, lp);
}
