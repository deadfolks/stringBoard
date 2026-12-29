// stringBoard: a cork board of pinned notes tied together with red string.
//
//   stringBoard.exe [--boards <folder>] [<board.json>]   (a board file from anywhere: "Open with" passes one)
//   stringBoard.exe --shot out.png [--board <name>] [--zoom <factor>] [--focus <card id>,<card id>]
//                                                                    (renders a board to a PNG, no window)
//
// Boards are JSON files in the boards folder: --boards, else a "boards" folder
// beside the exe, else Documents\stringBoard.

#include "app.h"
#include "resource.h"
#include "screenshot.h"
#include "sounds.h"

#include <shellapi.h>
#include <shlobj.h>
#include <windowsx.h>

#include <algorithm>
#include <memory>

namespace
{
    const wchar_t* windowClass = L"DeadFolks.stringBoard";
    constexpr ULONG_PTR openBoardMessage = 0x5342;    // WM_COPYDATA tag: "open this board file"
    constexpr UINT_PTR soundTimer = 2;                // fast, only while a drag holds a sound (timer 1 is the slow one)
    constexpr float startWidth = 1400, startHeight = 900, minWidth = 700, minHeight = 450;

    struct Options
    {
        fs::path boards, shot, file;
        std::wstring board, focus;
        float zoom = 0;
    };

    Options readOptions()
    {
        Options o;
        int argc = 0;
        wchar_t** argv = CommandLineToArgvW (GetCommandLineW(), &argc);
        for (int i = 1; i < argc; ++i)
        {
            const std::wstring flag = argv[i], value = i + 1 < argc ? argv[i + 1] : L"";
            if (flag == L"--boards")      { o.boards = value; ++i; }
            else if (flag == L"--shot")   { o.shot = value; ++i; }
            else if (flag == L"--board")  { o.board = value; ++i; }
            else if (flag == L"--zoom")   { o.zoom = (float) _wtof (value.c_str()); ++i; }
            else if (flag == L"--focus")  { o.focus = value; ++i; }
            else if (flag.rfind (L"--", 0) != 0) o.file = fs::absolute (flag);
        }
        LocalFree (argv);
        return o;
    }

    fs::path defaultBoardsFolder()
    {
        wchar_t exe[MAX_PATH] {};
        GetModuleFileNameW (nullptr, exe, MAX_PATH);
        const auto beside = fs::path (exe).parent_path() / L"boards";
        if (fs::is_directory (beside)) return beside;

        PWSTR documents = nullptr;
        fs::path folder = beside;
        if (SUCCEEDED (SHGetKnownFolderPath (FOLDERID_Documents, 0, nullptr, &documents)))
            folder = fs::path (documents) / L"stringBoard";
        CoTaskMemFree (documents);
        return folder;
    }

    struct Window
    {
        HWND hwnd = nullptr;
        std::unique_ptr<App> app;
        ComPtr<ID2D1HwndRenderTarget> target;
        std::unique_ptr<Canvas> canvas;
        float scale = 1;     // pixels per DIP

        Point dips (LPARAM lp) const { return { (float) GET_X_LPARAM (lp) / scale, (float) GET_Y_LPARAM (lp) / scale }; }

        void layout()
        {
            RECT r;
            GetClientRect (hwnd, &r);
            if (target != nullptr) target->Resize (D2D1::SizeU ((UINT32) r.right, (UINT32) r.bottom));
            app->resize ((float) r.right / scale, (float) r.bottom / scale, scale);
        }

        void render()
        {
            if (target == nullptr)
            {
                RECT r;
                GetClientRect (hwnd, &r);
                const float dpi = 96 * scale;
                if (FAILED (graphics::d2d().CreateHwndRenderTarget (
                        D2D1::RenderTargetProperties (D2D1_RENDER_TARGET_TYPE_DEFAULT, D2D1::PixelFormat(), dpi, dpi),
                        D2D1::HwndRenderTargetProperties (hwnd, D2D1::SizeU ((UINT32) r.right, (UINT32) r.bottom)),
                        &target)))
                    return;
                canvas = std::make_unique<Canvas> (*target.Get());
            }

            target->BeginDraw();
            target->SetTransform (D2D1::Matrix3x2F::Identity());
            app->paint (*canvas);
            if (target->EndDraw() == D2DERR_RECREATE_TARGET)
            {
                canvas.reset();
                target.Reset();     // the graphics device went away; build it again next paint
            }
        }

        LRESULT handle (UINT msg, WPARAM wp, LPARAM lp)
        {
            switch (msg)
            {
                case WM_PAINT:
                {
                    PAINTSTRUCT ps;
                    BeginPaint (hwnd, &ps);
                    render();
                    EndPaint (hwnd, &ps);
                    return 0;
                }
                case WM_ERASEBKGND: return 1;
                case WM_SIZE:       layout(); return 0;

                case WM_DPICHANGED:
                {
                    scale = (float) HIWORD (wp) / 96.0f;
                    if (target != nullptr) target->SetDpi (96 * scale, 96 * scale);
                    const auto* r = reinterpret_cast<const RECT*> (lp);
                    SetWindowPos (hwnd, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top,
                                  SWP_NOZORDER | SWP_NOACTIVATE);
                    layout();
                    return 0;
                }
                case WM_GETMINMAXINFO:
                {
                    RECT r { 0, 0, (LONG) (minWidth * scale), (LONG) (minHeight * scale) };
                    AdjustWindowRectExForDpi (&r, WS_OVERLAPPEDWINDOW, FALSE, 0, (UINT) (96 * scale));
                    reinterpret_cast<MINMAXINFO*> (lp)->ptMinTrackSize = { r.right - r.left, r.bottom - r.top };
                    return 0;
                }

                case WM_LBUTTONDOWN:   SetCapture (hwnd); app->mouseDown (dips (lp), false); return 0;
                case WM_LBUTTONDBLCLK: SetCapture (hwnd); app->doubleClick (dips (lp)); return 0;
                case WM_RBUTTONDOWN:   app->mouseDown (dips (lp), true); return 0;
                case WM_LBUTTONUP:     ReleaseCapture(); app->mouseUp (dips (lp)); return 0;
                case WM_MOUSEMOVE:
                    app->mouseMove (dips (lp), (wp & MK_LBUTTON) != 0);
                    if (wp & MK_LBUTTON) SetTimer (hwnd, soundTimer, 40, nullptr);    // a drag may be holding a sound
                    return 0;
                case WM_MOUSEWHEEL:
                {
                    POINT p { GET_X_LPARAM (lp), GET_Y_LPARAM (lp) };    // screen pixels, unlike the others
                    ScreenToClient (hwnd, &p);
                    app->wheel ({ (float) p.x / scale, (float) p.y / scale }, (float) GET_WHEEL_DELTA_WPARAM (wp) / WHEEL_DELTA);
                    return 0;
                }
                case WM_SETCURSOR:
                    if (LOWORD (lp) == HTCLIENT && (HWND) wp == hwnd)
                    {
                        SetCursor (LoadCursorW (nullptr, app->cursor()));
                        return TRUE;
                    }
                    break;

                case WM_KEYDOWN:
                    app->keyDown ((unsigned) wp, (GetKeyState (VK_CONTROL) & 0x8000) != 0);
                    return 0;

                case WM_COPYDATA:     // a second launch passing on a board to open
                {
                    const auto* data = reinterpret_cast<const COPYDATASTRUCT*> (lp);
                    if (data->dwData != openBoardMessage || data->cbData < sizeof (wchar_t)) return FALSE;
                    const std::wstring path (static_cast<const wchar_t*> (data->lpData), data->cbData / sizeof (wchar_t) - 1);
                    app->openFile (path);
                    return TRUE;
                }

                case WM_DROPFILES:    // files dragged in from Explorer
                {
                    auto drop = (HDROP) wp;
                    POINT at {};
                    DragQueryPoint (drop, &at);    // client pixels
                    std::vector<fs::path> files;
                    const UINT count = DragQueryFileW (drop, 0xffffffff, nullptr, 0);
                    for (UINT i = 0; i < count; ++i)
                    {
                        std::wstring name (DragQueryFileW (drop, i, nullptr, 0) + 1, L'\0');
                        name.resize (DragQueryFileW (drop, i, name.data(), (UINT) name.size()));
                        files.emplace_back (name);
                    }
                    DragFinish (drop);
                    app->dropFiles ({ (float) at.x / scale, (float) at.y / scale }, files);
                    SetForegroundWindow (hwnd);
                    return 0;
                }
                case WM_TIMER:
                    if (wp == soundTimer)
                    {
                        if (! sounds::tick()) KillTimer (hwnd, soundTimer);    // nothing held: back to the slow tick
                        return 0;
                    }
                    app->tick();
                    sounds::tick();
                    return 0;

                case WM_COMMAND:
                    if (lp != 0) app->editCommand ((HWND) lp, HIWORD (wp));
                    return 0;
                case WM_CTLCOLOREDIT:
                    return (LRESULT) app->editColours ((HWND) lp, (HDC) wp);

                case WM_QUERYENDSESSION:    // Windows is shutting down: save now, there may be no WM_CLOSE
                    app->closing();
                    return TRUE;
                case WM_CLOSE:
                    app->closing();
                    DestroyWindow (hwnd);
                    return 0;
                case WM_DESTROY:
                    PostQuitMessage (0);
                    return 0;
                default:
                    break;
            }
            return DefWindowProcW (hwnd, msg, wp, lp);
        }

        static LRESULT CALLBACK proc (HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
        {
            if (msg == WM_NCCREATE)
            {
                auto* w = static_cast<Window*> (reinterpret_cast<CREATESTRUCTW*> (lp)->lpCreateParams);
                w->hwnd = hwnd;
                SetWindowLongPtrW (hwnd, GWLP_USERDATA, (LONG_PTR) w);
            }
            auto* w = reinterpret_cast<Window*> (GetWindowLongPtrW (hwnd, GWLP_USERDATA));
            if (w == nullptr || w->app == nullptr) return DefWindowProcW (hwnd, msg, wp, lp);
            return w->handle (msg, wp, lp);
        }
    };

    int runWindow (const Options& o, const fs::path& boards, HINSTANCE instance, int show)
    {
        // One board app at a time: a second launch brings the first one forward,
        // handing it the board file it was asked to open, if any.
        CreateMutexW (nullptr, TRUE, L"DeadFolks.stringBoard.running");
        if (GetLastError() == ERROR_ALREADY_EXISTS)
        {
            if (HWND other = FindWindowW (windowClass, nullptr))
            {
                if (IsIconic (other)) ShowWindow (other, SW_RESTORE);
                SetForegroundWindow (other);
                if (! o.file.empty())
                {
                    const auto path = o.file.wstring();
                    COPYDATASTRUCT data { openBoardMessage, (DWORD) ((path.size() + 1) * sizeof (wchar_t)), (void*) path.c_str() };
                    DWORD_PTR ignored = 0;
                    SendMessageTimeoutW (other, WM_COPYDATA, 0, (LPARAM) &data, SMTO_ABORTIFHUNG, 5000, &ignored);
                }
            }
            return 0;
        }

        WNDCLASSEXW wc { sizeof wc };
        wc.style = CS_DBLCLKS;
        wc.lpfnWndProc = Window::proc;
        wc.hInstance = instance;
        wc.hIcon = LoadIconW (instance, MAKEINTRESOURCEW (IDI_APP));
        wc.hCursor = LoadCursorW (nullptr, IDC_ARROW);
        wc.lpszClassName = windowClass;
        RegisterClassExW (&wc);

        Window w;
        w.scale = (float) GetDpiForSystem() / 96.0f;
        RECT r { 0, 0, (LONG) (startWidth * w.scale), (LONG) (startHeight * w.scale) };
        AdjustWindowRectExForDpi (&r, WS_OVERLAPPEDWINDOW, FALSE, 0, GetDpiForSystem());

        // centred, and no bigger than the screen (1400 x 900 at 150% won't fit a 1080p one)
        RECT work;
        SystemParametersInfoW (SPI_GETWORKAREA, 0, &work, 0);
        const int width = (int) std::min (r.right - r.left, work.right - work.left);
        const int height = (int) std::min (r.bottom - r.top, work.bottom - work.top);

        HWND hwnd = CreateWindowExW (0, windowClass, L"stringBoard", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                                     work.left + (work.right - work.left - width) / 2, work.top + (work.bottom - work.top - height) / 2,
                                     width, height, nullptr, nullptr, instance, &w);
        if (hwnd == nullptr) return 1;

        // The window may have opened on a monitor with a different scale.
        w.scale = (float) GetDpiForWindow (hwnd) / 96.0f;
        w.app = std::make_unique<App> (hwnd, boards, o.board);
        w.layout();
        if (! o.file.empty()) w.app->openFile (o.file);
        SetTimer (hwnd, 1, 250, nullptr);
        DragAcceptFiles (hwnd, TRUE);
        sounds::init();
        ShowWindow (hwnd, show);

        MSG msg;
        while (GetMessageW (&msg, nullptr, 0, 0) > 0)
        {
            TranslateMessage (&msg);
            DispatchMessageW (&msg);
        }
        w.app.reset();
        sounds::shutdown();
        return 0;
    }
}

int WINAPI wWinMain (HINSTANCE instance, HINSTANCE, PWSTR, int show)
{
    CoInitializeEx (nullptr, COINIT_APARTMENTTHREADED);
    if (! graphics::init())
    {
        MessageBoxW (nullptr, L"Couldn't start Direct2D / DirectWrite.", L"stringBoard", MB_ICONERROR);
        return 1;
    }

    const auto options = readOptions();
    const auto boards = options.boards.empty() ? defaultBoardsFolder() : options.boards;
    const int result = options.shot.empty() ? runWindow (options, boards, instance, show)
                                            : screenshot (boards, options.board, options.zoom, options.focus, options.shot, startWidth, startHeight);
    CoUninitialize();
    return result;
}
