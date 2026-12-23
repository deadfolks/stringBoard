#pragma once

#include <filesystem>
#include <string>

// Draws the whole window for `board` into a PNG without opening a window,
// and without writing to the boards folder. Returns the process exit code.
int screenshot (const std::filesystem::path& boards, const std::wstring& board, float zoom,
                const std::filesystem::path& png, float width, float height);
