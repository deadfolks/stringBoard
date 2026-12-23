#include "photos.h"
#include "str.h"

#include <shobjidl.h>
#include <wrl/client.h>

#include <algorithm>
#include <fstream>
#include <map>

using Microsoft::WRL::ComPtr;

namespace photos
{
    namespace
    {
        // Big enough to stay sharp on a zoomed-in card on a hi-DPI screen,
        // small enough that a board of phone photos doesn't eat memory.
        constexpr unsigned longestSide = 1024;

        struct Decoded
        {
            ComPtr<IWICBitmap> bitmap;    // null = couldn't read it
            unsigned w = 0, h = 0;
        };

        std::map<std::wstring, Decoded> decoded;

        IWICImagingFactory* wic()
        {
            static ComPtr<IWICImagingFactory> factory;
            if (factory == nullptr)
                CoCreateInstance (CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS (&factory));
            return factory.Get();
        }

        // Cameras and phones save the picture sideways and note which way is
        // up (EXIF orientation, 1-8). This is the turn that undoes it.
        WICBitmapTransformOptions uprightTurn (IWICBitmapFrameDecode* frame)
        {
            ComPtr<IWICMetadataQueryReader> reader;
            if (FAILED (frame->GetMetadataQueryReader (&reader))) return WICBitmapTransformRotate0;

            unsigned orientation = 1;
            for (const wchar_t* query : { L"System.Photo.Orientation", L"/app1/ifd/{ushort=274}", L"/ifd/{ushort=274}" })
            {
                PROPVARIANT v;
                PropVariantInit (&v);
                const bool found = SUCCEEDED (reader->GetMetadataByName (query, &v)) && v.vt == VT_UI2;
                if (found) orientation = v.uiVal;
                PropVariantClear (&v);
                if (found) break;
            }

            switch (orientation)
            {
                case 2:  return WICBitmapTransformFlipHorizontal;
                case 3:  return WICBitmapTransformRotate180;
                case 4:  return WICBitmapTransformFlipVertical;
                case 5:  return (WICBitmapTransformOptions) (WICBitmapTransformRotate90 | WICBitmapTransformFlipHorizontal);
                case 6:  return WICBitmapTransformRotate90;
                case 7:  return (WICBitmapTransformOptions) (WICBitmapTransformRotate270 | WICBitmapTransformFlipHorizontal);
                case 8:  return WICBitmapTransformRotate270;
                default: return WICBitmapTransformRotate0;
            }
        }

        Decoded decode (const fs::path& file)
        {
            Decoded out;
            auto* factory = wic();
            ComPtr<IWICBitmapDecoder> decoder;
            ComPtr<IWICBitmapFrameDecode> frame;
            UINT w = 0, h = 0;
            if (factory == nullptr
                || FAILED (factory->CreateDecoderFromFilename (file.c_str(), nullptr, GENERIC_READ,
                                                               WICDecodeMetadataCacheOnDemand, &decoder))
                || FAILED (decoder->GetFrame (0, &frame))
                || FAILED (frame->GetSize (&w, &h)) || w == 0 || h == 0)
                return out;

            ComPtr<IWICBitmapSource> source = frame;

            // shrink first, so the rest works on fewer pixels
            if (std::max (w, h) > longestSide)
            {
                const double k = (double) longestSide / (double) std::max (w, h);
                const auto sw = std::max (1u, (UINT) (w * k + 0.5)), sh = std::max (1u, (UINT) (h * k + 0.5));
                ComPtr<IWICBitmapScaler> scaler;
                if (FAILED (factory->CreateBitmapScaler (&scaler))
                    || FAILED (scaler->Initialize (source.Get(), sw, sh, WICBitmapInterpolationModeFant)))
                    return out;
                source = scaler;
            }

            if (const auto turn = uprightTurn (frame.Get()); turn != WICBitmapTransformRotate0)
            {
                ComPtr<IWICBitmapFlipRotator> rotator;
                if (SUCCEEDED (factory->CreateBitmapFlipRotator (&rotator))
                    && SUCCEEDED (rotator->Initialize (source.Get(), turn)))
                    source = rotator;
            }

            ComPtr<IWICFormatConverter> converter;
            if (FAILED (factory->CreateFormatConverter (&converter))
                || FAILED (converter->Initialize (source.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone,
                                                  nullptr, 0, WICBitmapPaletteTypeCustom))
                || FAILED (factory->CreateBitmapFromSource (converter.Get(), WICBitmapCacheOnLoad, &out.bitmap))
                || FAILED (out.bitmap->GetSize (&w, &h)))
                return {};

            out.w = w;
            out.h = h;
            return out;
        }

        const Decoded& lookUp (const fs::path& file)
        {
            const auto key = file.lexically_normal().wstring();
            auto it = decoded.find (key);
            if (it == decoded.end())
                it = decoded.emplace (key, decode (file)).first;
            return it->second;
        }

        bool sameBytes (const fs::path& a, const fs::path& b)
        {
            std::error_code ec;
            if (fs::file_size (a, ec) != fs::file_size (b, ec) || ec) return false;
            std::ifstream fa (a, std::ios::binary), fb (b, std::ios::binary);
            std::vector<char> ba (1 << 16), bb (1 << 16);
            while (fa && fb)
            {
                fa.read (ba.data(), (std::streamsize) ba.size());
                fb.read (bb.data(), (std::streamsize) bb.size());
                if (fa.gcount() != fb.gcount() || ! std::equal (ba.begin(), ba.begin() + fa.gcount(), bb.begin()))
                    return false;
            }
            return true;
        }
    }

    bool isImage (const fs::path& file)
    {
        static const wchar_t* kinds[] { L".jpg", L".jpeg", L".jpe", L".jfif", L".png", L".bmp", L".gif",
                                        L".tif", L".tiff", L".webp", L".heic", L".heif" };
        const auto ext = str::lower (file.extension().wstring());
        return std::any_of (std::begin (kinds), std::end (kinds), [&] (const wchar_t* k) { return ext == k; });
    }

    IWICBitmapSource* pixels (const fs::path& file)
    {
        return lookUp (file).bitmap.Get();
    }

    std::optional<std::pair<unsigned, unsigned>> size (const fs::path& file)
    {
        const auto& d = lookUp (file);
        if (d.bitmap == nullptr) return std::nullopt;
        return std::make_pair (d.w, d.h);
    }

    void retryMissing()
    {
        std::erase_if (decoded, [] (const auto& entry) { return entry.second.bitmap == nullptr; });
    }

    std::wstring bringIn (const fs::path& source, const fs::path& boardFile)
    {
        std::error_code ec;
        const auto folder = fs::weakly_canonical (boardFile.parent_path(), ec);

        // already somewhere under the board's folder: point at it where it is
        const auto inside = fs::weakly_canonical (source, ec).lexically_relative (folder);
        if (! inside.empty() && *inside.begin() != L"..")
            return inside.generic_wstring();

        const auto shelf = fs::path (L"photos") / boardFile.stem();
        fs::create_directories (folder / shelf, ec);
        const auto stem = source.stem().wstring(), ext = str::lower (source.extension().wstring());
        for (int i = 1; i < 1000; ++i)
        {
            const auto name = shelf / (i == 1 ? stem + ext : stem + L"-" + std::to_wstring (i) + ext);
            const auto target = folder / name;
            if (! fs::exists (target))
                return fs::copy_file (source, target, ec) && ! ec ? name.generic_wstring() : std::wstring();
            if (sameBytes (source, target))
                return name.generic_wstring();    // dropped the same picture twice: one copy is enough
        }
        return {};
    }

    std::vector<fs::path> pick (HWND owner)
    {
        std::vector<fs::path> chosen;
        ReleaseCapture();    // picked from the menu mid-click: the dialog needs the mouse
        ComPtr<IFileOpenDialog> dialog;
        if (FAILED (CoCreateInstance (CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS (&dialog))))
            return chosen;

        const COMDLG_FILTERSPEC kinds[] {
            { L"Pictures", L"*.jpg;*.jpeg;*.jpe;*.jfif;*.png;*.bmp;*.gif;*.tif;*.tiff;*.webp;*.heic;*.heif" },
            { L"All files", L"*.*" },
        };
        FILEOPENDIALOGOPTIONS options = 0;
        dialog->GetOptions (&options);
        dialog->SetOptions (options | FOS_ALLOWMULTISELECT | FOS_FILEMUSTEXIST | FOS_FORCEFILESYSTEM);
        dialog->SetFileTypes (2, kinds);
        dialog->SetTitle (L"Pin a photo");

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
}
