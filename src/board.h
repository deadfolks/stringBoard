// A board: notes pinned to cork, and strings tied between their pins.
// Saved as JSON (the real file) with a Markdown copy beside it for reading.
#pragma once

#include "geometry.h"
#include "json.h"

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

inline const std::vector<std::wstring> cardColourNames { L"paper", L"yellow", L"red", L"lavender", L"green" };
inline const std::vector<std::wstring> yarnColourNames { L"red", L"yellow", L"lavender", L"green", L"black", L"white" };
inline const std::vector<std::wstring> photoSizeNames { L"small", L"medium", L"large" };
inline const std::vector<std::wstring> tapeColourNames { L"masking", L"white", L"yellow", L"red", L"lavender", L"green" };
inline const std::vector<std::wstring> inkColourNames { L"red", L"yellow", L"green", L"blue", L"black", L"white" };

// One marker line drawn on a card. Points are fractions of the card's picture
// (or of the card, without one), so the drawing stays put when it's resized.
struct Ink
{
    std::wstring colour = L"red";
    std::vector<Point> points;
};

struct Note
{
    std::wstring id, title, text, colour = L"paper";
    std::vector<std::wstring> links;
    std::wstring photo;  // a picture on the card, as the file has it: relative to the board's folder, or a full path
    std::wstring photoSize = L"small";   // small / medium / large
    bool border = true;                  // a photo's white frame and caption; false = just the picture
    std::vector<Ink> ink;                // drawn on it with markers
    Point pos;      // top-left on the board
    json::Value extra;   // keys this version doesn't know, kept so saving doesn't lose them

    std::filesystem::path photoFile;   // `photo` made a full path by Board::findPhotos(); not saved

    // A strip of tape with writing on it (in `text`) instead of a card. Saved
    // under "tapes"; no pin, so strings don't tie to it. `on` is the card it's
    // stuck to, which carries it along when moved.
    bool tape = false;
    std::wstring on;

    // Size and inner layout, filled in by layoutNote() in paint.cpp.
    float w = 200, h = 80, titleH = 0, textH = 0, bodyTop = 28;
    Rect photoBox;                // relative to pos; empty without a photo
    std::vector<Rect> linkRows;   // relative to pos

    Rect bounds() const { return { pos.x, pos.y, w, h }; }
    Point pin() const   { return { pos.x + w * 0.5f, pos.y + 13.0f }; }
};

inline constexpr float maxSlack = 2.5f;

// A "string" in the app and the file; "yarn" in code, so it isn't confused with std::string.
struct Yarn
{
    std::wstring from, to, label, colour = L"red";
    float slack = 1;    // 0 = pulled tight, 1 = the usual droop, up to 2.5 = hanging loose
    json::Value extra;
};

struct Board
{
    std::wstring name;
    std::vector<Note> notes;   // cards and tape, bottom to top
    std::vector<Yarn> yarns;
    json::Value extra;

    Note* find (const std::wstring& id);
    const Note* find (const std::wstring& id) const;
    int indexOf (const std::wstring& id) const;
    bool tied (const std::wstring& a, const std::wstring& b) const;
    std::wstring freshId (const std::wstring& title) const;
    void findPhotos (const std::filesystem::path& boardFolder);   // fills each note's photoFile

    json::Value toJson() const;
    bool fromJson (const json::Value& root);   // false if it isn't a board; notes come back un-laid-out
    std::string toMarkdown (const std::wstring& jsonFileName) const;
};

// Same hash for the same text on every run, so each card keeps its tilt and pin colour.
uint32_t stableHash (const std::wstring& s);

// "the-last-biscuit.json" -> "the last biscuit"
std::wstring nameFromFile (const std::filesystem::path& file);
