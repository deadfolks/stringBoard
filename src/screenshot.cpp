#include "screenshot.h"
#include "app.h"

#include <wincodec.h>

int screenshot (const fs::path& boards, const std::wstring& board, float zoom, const fs::path& png, float width, float height)
{
    App app (nullptr, boards, board);
    app.resize (width, height, 1);
    if (zoom > 0) app.boardView().zoomBy (zoom);

    ComPtr<IWICImagingFactory> wic;
    ComPtr<IWICBitmap> bitmap;
    ComPtr<ID2D1RenderTarget> target;
    if (FAILED (CoCreateInstance (CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS (&wic)))
        || FAILED (wic->CreateBitmap ((UINT) width, (UINT) height, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &bitmap))
        || FAILED (graphics::d2d().CreateWicBitmapRenderTarget (bitmap.Get(), D2D1::RenderTargetProperties(), &target)))
        return 1;

    target->BeginDraw();
    Canvas canvas (*target.Get());
    app.paint (canvas);
    if (FAILED (target->EndDraw())) return 1;

    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapEncoder> encoder;
    ComPtr<IWICBitmapFrameEncode> frame;
    const bool ok = SUCCEEDED (wic->CreateStream (&stream))
                 && SUCCEEDED (stream->InitializeFromFilename (png.c_str(), GENERIC_WRITE))
                 && SUCCEEDED (wic->CreateEncoder (GUID_ContainerFormatPng, nullptr, &encoder))
                 && SUCCEEDED (encoder->Initialize (stream.Get(), WICBitmapEncoderNoCache))
                 && SUCCEEDED (encoder->CreateNewFrame (&frame, nullptr))
                 && SUCCEEDED (frame->Initialize (nullptr))
                 && SUCCEEDED (frame->WriteSource (bitmap.Get(), nullptr))
                 && SUCCEEDED (frame->Commit())
                 && SUCCEEDED (encoder->Commit());
    return ok ? 0 : 1;
}
