#pragma once

#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wincodec.h>
#include <wrl/client.h>

namespace rz {

// Shared singleton COM factories (Direct2D, DirectWrite, WIC) managed with ComPtr.
// Created once on startup, automatically released in reverse order on shutdown.
class D2DContext {
public:
    bool Initialize() {
        HRESULT hr = D2D1CreateFactory(
            D2D1_FACTORY_TYPE_SINGLE_THREADED,
            d2dFactory_.ReleaseAndGetAddressOf()
        );
        if (FAILED(hr)) return false;

        hr = DWriteCreateFactory(
            DWRITE_FACTORY_TYPE_SHARED,
            __uuidof(IDWriteFactory),
            reinterpret_cast<IUnknown**>(dwriteFactory_.ReleaseAndGetAddressOf())
        );
        if (FAILED(hr)) return false;

        hr = CoCreateInstance(
            CLSID_WICImagingFactory,
            nullptr,
            CLSCTX_INPROC_SERVER,
            IID_PPV_ARGS(wicFactory_.ReleaseAndGetAddressOf())
        );
        return SUCCEEDED(hr);
    }

    ID2D1Factory*      D2D()    const noexcept { return d2dFactory_.Get(); }
    IDWriteFactory*    DWrite() const noexcept { return dwriteFactory_.Get(); }
    IWICImagingFactory* WIC()   const noexcept { return wicFactory_.Get(); }

private:
    Microsoft::WRL::ComPtr<ID2D1Factory>       d2dFactory_;
    Microsoft::WRL::ComPtr<IDWriteFactory>     dwriteFactory_;
    Microsoft::WRL::ComPtr<IWICImagingFactory> wicFactory_;
};

} // namespace rz
