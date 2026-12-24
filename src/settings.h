// Small yes/no choices remembered for this Windows user (not per board):
// HKCU\Software\DeadFolks\stringBoard, next to the "sounds" switch.
#pragma once

namespace settings
{
    bool get (const wchar_t* name, bool fallback);
    void set (const wchar_t* name, bool value);
}
