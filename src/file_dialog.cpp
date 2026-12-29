#include "file_dialog.h"

#include <shobjidl.h>
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;

std::vector<std::filesystem::path> askForFiles (HWND owner, const wchar_t* title, const wchar_t* kindName,
                                                const wchar_t* patterns, bool several)
{
    std::vector<std::filesystem::path> chosen;
    ReleaseCapture();    // often asked for from a menu mid-click: the dialog needs the mouse
    ComPtr<IFileOpenDialog> dialog;
    if (FAILED (CoCreateInstance (CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS (&dialog))))
        return chosen;

    const COMDLG_FILTERSPEC kinds[] { { kindName, patterns }, { L"All files", L"*.*" } };
    FILEOPENDIALOGOPTIONS options = 0;
    dialog->GetOptions (&options);
    dialog->SetOptions (options | FOS_FILEMUSTEXIST | FOS_FORCEFILESYSTEM | (several ? FOS_ALLOWMULTISELECT : 0));
    dialog->SetFileTypes (2, kinds);
    dialog->SetTitle (title);

    ComPtr<IShellItemArray> results;
    DWORD count = 0;
    if (FAILED (dialog->Show (owner)) || FAILED (dialog->GetResults (&results)) || FAILED (results->GetCount (&count)))
        return chosen;

    for (DWORD i = 0; i < count; ++i)
    {
        ComPtr<IShellItem> item;
        PWSTR path = nullptr;
        if (SUCCEEDED (results->GetItemAt (i, &item)) && SUCCEEDED (item->GetDisplayName (SIGDN_FILESYSPATH, &path)))
        {
            chosen.emplace_back (path);
            CoTaskMemFree (path);
        }
    }
    return chosen;
}
