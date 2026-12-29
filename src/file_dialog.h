// The Windows "open" dialog, for pictures and for boards.
#pragma once

#include <filesystem>
#include <vector>

#include <windows.h>

// `patterns` like L"*.jpg;*.png". Empty if cancelled.
std::vector<std::filesystem::path> askForFiles (HWND owner, const wchar_t* title, const wchar_t* kindName,
                                                const wchar_t* patterns, bool several);
