// Small string helpers. The app keeps text as UTF-16 (what Windows wants);
// files on disk are UTF-8.
#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace str
{
    std::wstring widen (std::string_view utf8);
    std::string narrow (std::wstring_view utf16);

    std::wstring trim (std::wstring_view s);
    std::wstring trimEnd (std::wstring_view s);
    std::wstring lower (std::wstring_view s);
    bool startsWith (std::wstring_view s, std::wstring_view prefix);
    bool contains (std::wstring_view s, std::wstring_view part);

    std::vector<std::wstring> lines (std::wstring_view s);   // splits on \n, drops \r
    std::wstring join (const std::vector<std::wstring>& parts, std::wstring_view sep);

    // "My Board 2!" -> "my-board-2": safe for ids and file names.
    std::wstring slug (std::wstring_view s);

    std::wstring toCrLf (std::wstring_view s);   // for Windows edit boxes
    std::wstring toLf (std::wstring_view s);
}
