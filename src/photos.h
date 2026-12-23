// Pictures on cards: reading image files (shrunk once, turned the right way
// up) and copying them in beside the board.
#pragma once

#include <filesystem>
#include <optional>
#include <string>

#include <windows.h>
#include <wincodec.h>

namespace fs = std::filesystem;

namespace photos
{
    // By extension: the formats Windows can open without extras.
    bool isImage (const fs::path& file);

    // The decoded picture (32-bit premultiplied BGRA, long side at most 1024
    // pixels), kept for the life of the app. Null if the file can't be read.
    IWICBitmapSource* pixels (const fs::path& file);

    // Width and height in pixels, after turning it upright. Nothing if unreadable.
    std::optional<std::pair<unsigned, unsigned>> size (const fs::path& file);

    // Files that couldn't be read are tried again (say, after the board reloads).
    void retryMissing();

    // Copies `source` into "photos/<board name>/" beside the board unless it is
    // already inside the board's folder, and gives back the path to write in
    // the board file (relative, forward slashes). Empty if the copy failed.
    std::wstring bringIn (const fs::path& source, const fs::path& boardFile);

    // For the open dialog: L"*.jpg;*.jpeg;..."
    const wchar_t* filePatterns();
}
