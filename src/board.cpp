#include "board.h"
#include "str.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

using str::narrow;
using str::widen;

uint32_t stableHash (const std::wstring& s)
{
    uint32_t h = 0;
    for (size_t i = 0; i < s.size(); ++i)
    {
        uint32_t c = s[i];
        if (c >= 0xd800 && c < 0xdc00 && i + 1 < s.size())     // whole code points, not halves
            c = 0x10000 + ((c - 0xd800) << 10) + ((uint32_t) s[++i] - 0xdc00);
        h = h * 31 + c;
    }
    return h;
}

Note* Board::find (const std::wstring& id)
{
    for (auto& n : notes)
        if (n.id == id) return &n;
    return nullptr;
}

std::wstring nameFromFile (const std::filesystem::path& file)
{
    auto s = file.stem().wstring();
    std::replace (s.begin(), s.end(), L'-', L' ');
    return s;
}

const Note* Board::find (const std::wstring& id) const
{
    return const_cast<Board*> (this)->find (id);
}

int Board::indexOf (const std::wstring& id) const
{
    for (size_t i = 0; i < notes.size(); ++i)
        if (notes[i].id == id) return (int) i;
    return -1;
}

bool Board::tied (const std::wstring& a, const std::wstring& b) const
{
    return std::any_of (yarns.begin(), yarns.end(), [&] (const Yarn& y)
    {
        return (y.from == a && y.to == b) || (y.from == b && y.to == a);
    });
}

std::wstring Board::freshId (const std::wstring& title) const
{
    auto base = str::slug (title).substr (0, 24);
    if (base.empty()) base = L"note";
    auto id = base;
    for (int i = 2; find (id) != nullptr; ++i)
        id = base + L"-" + std::to_wstring (i);
    return id;
}

void Board::findPhotos (const std::filesystem::path& boardFolder)
{
    for (auto& n : notes)
    {
        if (n.photo.empty()) { n.photoFile.clear(); continue; }
        std::filesystem::path p (n.photo);
        n.photoFile = (p.is_relative() ? boardFolder / p : p).lexically_normal();
    }
}

// Ink points as one short string, "x,y x,y ...", three decimals each: a drawn
// line has hundreds of points, and a JSON list would put each on its own line.
static std::string inkPointsText (const std::vector<Point>& points)
{
    std::string out;
    char pair[48];
    for (auto& p : points)
    {
        std::snprintf (pair, sizeof pair, "%s%.3f,%.3f", out.empty() ? "" : " ", p.x, p.y);
        out += pair;
    }
    return out;
}

static std::vector<Point> inkPointsFrom (const std::string& text)
{
    std::vector<Point> points;
    const char* s = text.c_str();
    while (*s != 0)
    {
        char* end = nullptr;
        const float x = std::strtof (s, &end);
        if (end == s || *end != ',') break;
        s = end + 1;
        const float y = std::strtof (s, &end);
        if (end == s) break;
        points.push_back ({ x, y });
        s = end;
        while (*s == ' ') ++s;
    }
    return points;
}

// Written into each file as a key, so anyone editing it by hand can see the format.
static const char* formatNote =
    "stringBoard v1. notes: id (unique, used by strings), title, text (free text, newlines ok), "
    "links (URLs or file paths), colour (paper/yellow/red/lavender/green), x/y (top-left on the board), "
    "photo optional (an image file, relative to this file's folder; the card shows it like a pinned photograph), "
    "photoSize optional (small/medium/large, small if left out), "
    "border optional (false = just the picture: no white frame, no caption), "
    "tilt optional (degrees the card hangs crooked, + = clockwise; a small tilt from its id if left out), "
    "ink optional (marker lines drawn on it: colour red/yellow/green/blue/black/white, points = \"x,y x,y ...\" "
    "as fractions of the picture, or of the card without one). "
    "tapes: id, text (what's written on it), colour (masking/white/yellow/red/lavender/green), "
    "on (the note it's stuck to, optional), x/y. "
    "strings: from/to = note ids, label optional, colour optional (red/yellow/lavender/green/black/white, "
    "red if left out), slack optional (0 = tight, 1 = the usual, 2.5 = loose). The .md beside this file is rewritten from it on every save.";

// Copies the keys `known` doesn't list from `from` into `to`, or back out again.
static void keepUnknown (const json::Value& from, json::Value& to, std::initializer_list<const char*> known)
{
    for (auto& [key, value] : from.members)
        if (std::none_of (known.begin(), known.end(), [&] (const char* k) { return key == k; }))
            to.set (key, value);
}

static const std::initializer_list<const char*> rootKeys { "board", "_format", "notes", "tapes", "strings" },
    tapeKeys { "id", "text", "colour", "on", "x", "y" },
    noteKeys { "id", "title", "text", "links", "colour", "photo", "photoSize", "border", "ink", "x", "y" },
    yarnKeys { "from", "to", "label", "colour", "slack" };

json::Value Board::toJson() const
{
    auto root = json::Value::object();
    root.set ("board", narrow (name));
    root.set ("_format", formatNote);

    auto ns = json::Value::array(), ts = json::Value::array();
    for (auto& n : notes)
    {
        auto o = json::Value::object();
        if (n.tape)
        {
            o.set ("id", narrow (n.id));
            o.set ("text", narrow (n.text));
            o.set ("colour", narrow (n.colour));
            if (! n.on.empty()) o.set ("on", narrow (n.on));
            o.set ("x", (int) std::lround (n.pos.x));
            o.set ("y", (int) std::lround (n.pos.y));
            keepUnknown (n.extra, o, tapeKeys);
            ts.push (std::move (o));
            continue;
        }
        o.set ("id", narrow (n.id));
        o.set ("title", narrow (n.title));
        o.set ("text", narrow (n.text));
        auto links = json::Value::array();
        for (auto& l : n.links) links.push (narrow (l));
        o.set ("links", std::move (links));
        o.set ("colour", narrow (n.colour));
        if (! n.photo.empty()) o.set ("photo", narrow (n.photo));
        if (! n.photo.empty() && n.photoSize != L"small") o.set ("photoSize", narrow (n.photoSize));
        if (! n.photo.empty() && ! n.border) o.set ("border", false);
        if (! n.ink.empty())
        {
            auto lines = json::Value::array();
            for (auto& line : n.ink)
            {
                auto l = json::Value::object();
                l.set ("colour", narrow (line.colour));
                l.set ("points", inkPointsText (line.points));
                lines.push (std::move (l));
            }
            o.set ("ink", std::move (lines));
        }
        o.set ("x", (int) std::lround (n.pos.x));
        o.set ("y", (int) std::lround (n.pos.y));
        keepUnknown (n.extra, o, noteKeys);
        ns.push (std::move (o));
    }
    root.set ("notes", std::move (ns));
    root.set ("tapes", std::move (ts));

    auto ys = json::Value::array();
    for (auto& y : yarns)
    {
        auto o = json::Value::object();
        o.set ("from", narrow (y.from));
        o.set ("to", narrow (y.to));
        if (! y.label.empty())  o.set ("label", narrow (y.label));
        if (y.colour != L"red") o.set ("colour", narrow (y.colour));
        if (std::abs (y.slack - 1) > 0.005f) o.set ("slack", std::round (y.slack * 100) / 100.0);
        keepUnknown (y.extra, o, yarnKeys);
        ys.push (std::move (o));
    }
    root.set ("strings", std::move (ys));
    keepUnknown (extra, root, rootKeys);
    return root;
}

bool Board::fromJson (const json::Value& root)
{
    auto* noteList = root.find ("notes");
    if (! root.isObject() || noteList == nullptr || ! noteList->isArray())
        return false;

    notes.clear();
    yarns.clear();
    extra = json::Value::object();
    keepUnknown (root, extra, rootKeys);
    if (auto* v = root.find ("board"); v != nullptr && v->isString())
        name = widen (v->string);

    // Notes typed in by hand without x/y get dealt onto a loose grid.
    int unplaced = 0;
    for (auto& o : noteList->items)
    {
        Note n;
        n.id = widen (o.text ("id"));
        n.title = widen (o.text ("title"));
        n.text = widen (o.text ("text"));
        if (auto* ls = o.find ("links"))
        {
            if (ls->isArray())
                for (auto& l : ls->items) { if (l.isString()) n.links.push_back (widen (l.string)); }
            else if (ls->isString())
                n.links.push_back (widen (ls->string));
        }
        if (auto* c = o.find ("colour"); c != nullptr && c->isString())
            n.colour = widen (c->string);
        n.photo = widen (o.text ("photo"));
        if (auto* lines = o.find ("ink"); lines != nullptr && lines->isArray())
            for (auto& l : lines->items)
            {
                Ink line;
                const auto colour = widen (l.text ("colour"));
                if (std::find (inkColourNames.begin(), inkColourNames.end(), colour) != inkColourNames.end())
                    line.colour = colour;
                line.points = inkPointsFrom (l.text ("points"));
                if (! line.points.empty()) n.ink.push_back (std::move (line));
            }
        if (const auto size = widen (o.text ("photoSize"));
            std::find (photoSizeNames.begin(), photoSizeNames.end(), size) != photoSizeNames.end())
            n.photoSize = size;
        if (auto* b = o.find ("border"); b != nullptr && b->type == json::Value::Type::boolean)
            n.border = b->boolean;

        auto* x = o.find ("x");
        auto* y = o.find ("y");
        if (x != nullptr && x->isNumber())
            n.pos = { (float) x->number, y != nullptr && y->isNumber() ? (float) y->number : 0.0f };
        else
        {
            n.pos = { 60.0f + (float) (unplaced % 5) * 260.0f, 60.0f + (float) (unplaced / 5) * 220.0f };
            ++unplaced;
        }
        if (n.id.empty()) n.id = freshId (n.title);
        n.extra = json::Value::object();
        keepUnknown (o, n.extra, noteKeys);
        notes.push_back (std::move (n));
    }

    // Tape goes on top of the cards, in the order written.
    if (auto* arr = root.find ("tapes"); arr != nullptr && arr->isArray())
        for (auto& o : arr->items)
        {
            Note t;
            t.tape = true;
            t.id = widen (o.text ("id"));
            t.text = widen (o.text ("text"));
            t.on = widen (o.text ("on"));
            const auto colour = widen (o.text ("colour"));
            t.colour = std::find (tapeColourNames.begin(), tapeColourNames.end(), colour) != tapeColourNames.end()
                     ? colour : L"masking";
            auto* x = o.find ("x");
            auto* y = o.find ("y");
            t.pos = { x != nullptr && x->isNumber() ? (float) x->number : 60.0f,
                      y != nullptr && y->isNumber() ? (float) y->number : 30.0f };
            if (t.id.empty() || find (t.id) != nullptr) t.id = freshId (L"tape");
            t.extra = json::Value::object();
            keepUnknown (o, t.extra, tapeKeys);
            notes.push_back (std::move (t));
        }

    // A string to a note that isn't there (a typo in the file, say) is kept but not drawn.
    if (auto* arr = root.find ("strings"); arr != nullptr && arr->isArray())
        for (auto& o : arr->items)
        {
            Yarn y { widen (o.text ("from")), widen (o.text ("to")), widen (o.text ("label")) };
            const auto colour = widen (o.text ("colour"));
            if (std::find (yarnColourNames.begin(), yarnColourNames.end(), colour) != yarnColourNames.end())
                y.colour = colour;
            if (auto* s = o.find ("slack"); s != nullptr && s->isNumber())
                y.slack = std::clamp ((float) s->number, 0.0f, maxSlack);
            y.extra = json::Value::object();
            keepUnknown (o, y.extra, yarnKeys);
            yarns.push_back (std::move (y));
        }
    return true;
}

std::string Board::toMarkdown (const std::wstring& jsonFileName) const
{
    std::wstring md;
    md += L"# " + name + L"\n\n";
    md += L"*stringBoard mirror of `" + jsonFileName + L"`, rewritten on every save. "
          L"Change the board (in the app or the JSON), not this file.*\n\n";

    auto titleOf = [this] (const std::wstring& id) -> std::wstring
    {
        auto* n = find (id);
        return n != nullptr && ! n->title.empty() ? n->title : id;
    };

    auto taped = [this] (const std::wstring& on)
    {
        std::vector<std::wstring> words;
        for (auto& t : notes)
            if (t.tape && t.on == on && ! t.text.empty()) words.push_back (L"\"" + t.text + L"\"");
        return words;
    };

    for (auto& n : notes)
    {
        if (n.tape) continue;
        md += L"## " + (n.title.empty() ? n.id : n.title) + L"\n\n";
        if (auto words = taped (n.id); ! words.empty())
            md += L"Tape: " + str::join (words, L", ") + L"\n\n";
        if (! n.photo.empty())
            md += L"![" + n.title + L"](<" + n.photo + L">)\n\n";
        if (! n.text.empty())
            md += str::trim (n.text) + L"\n\n";
        for (auto& l : n.links)
            md += L"- " + (str::contains (l, L"://") ? L"<" + l + L">" : L"`" + l + L"`") + L"\n";
        if (! n.links.empty()) md += L"\n";

        std::vector<std::wstring> tied;
        for (auto& y : yarns)
        {
            std::wstring other;
            if (y.from == n.id)    other = y.to;
            else if (y.to == n.id) other = y.from;
            else continue;
            tied.push_back (L"**" + titleOf (other) + L"**" + (y.label.empty() ? L"" : L" (" + y.label + L")"));
        }
        if (! tied.empty())
            md += L"Strung to: " + str::join (tied, L", ") + L"\n\n";
    }

    // tape stuck to nothing (or to a card that's gone)
    std::vector<std::wstring> loose;
    for (auto& t : notes)
        if (t.tape && ! t.text.empty() && (t.on.empty() || find (t.on) == nullptr))
            loose.push_back (L"- \"" + t.text + L"\"\n");
    if (! loose.empty())
        md += L"## Tape on the cork\n\n" + str::join (loose, L"") + L"\n";

    if (! yarns.empty())
    {
        md += L"## All strings\n\n| from | to | label | colour |\n|---|---|---|---|\n";
        for (auto& y : yarns)
            md += L"| " + titleOf (y.from) + L" | " + titleOf (y.to) + L" | " + y.label + L" | " + y.colour + L" |\n";
    }
    return narrow (md);
}
