#include "settings.h"

#include <windows.h>

namespace
{
    const wchar_t* key = L"Software\\DeadFolks\\stringBoard";
}

namespace settings
{
    bool get (const wchar_t* name, bool fallback)
    {
        DWORD value = 0, size = sizeof value;
        if (RegGetValueW (HKEY_CURRENT_USER, key, name, RRF_RT_REG_DWORD, nullptr, &value, &size) != ERROR_SUCCESS)
            return fallback;
        return value != 0;
    }

    void set (const wchar_t* name, bool value)
    {
        const DWORD v = value ? 1 : 0;
        RegSetKeyValueW (HKEY_CURRENT_USER, key, name, REG_DWORD, &v, sizeof v);
    }
}
