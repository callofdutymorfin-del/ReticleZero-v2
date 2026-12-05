#pragma once

#include "D2DContext.h"
#include <windows.h>
#include <d2d1.h>
#include <wrl/client.h>
#include <cstring>

namespace rz {

// RAII off-screen 32-bit premultiplied BGRA surface bound to an ID2D1DCRenderTarget.
// Every pixel starts at 0x00000000 (100% transparent) and commits via UpdateLayeredWindow
// with AC_SRC_ALPHA so zero window frame, background box, or bounding artifacts ever appear.
class LayeredSurface {
public:
    LayeredSurface() = default;
    ~LayeredSurface() { Release(); }

    LayeredSurface(const LayeredSurface&) = delete;
    LayeredSurface& operator=(const LayeredSurface&) = delete;

    bool Resize(ID2D1Factory* factory, int width, int height) {
        if (!factory || width <= 0 || height <= 0) return false;
        if (width == width_ && height == height_ && memDC_ && dib_ && renderTarget_) {
            return true;
        }

        Release();

        HDC screenDC = GetDC(nullptr);
        memDC_ = CreateCompatibleDC(screenDC);
        ReleaseDC(nullptr, screenDC);
        if (!memDC_) return false;

        BITMAPINFO bmi{};
        bmi.bmiHeader.biSize        = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth       = width;
        bmi.bmiHeader.biHeight      = -height; // Top-down 32bpp BGRA DIB
        bmi.bmiHeader.biPlanes      = 1;
        bmi.bmiHeader.biBitCount    = 32;
        bmi.bmiHeader.biCompression = BI_RGB;

        void* rawBits = nullptr;
        dib_ = CreateDIBSection(memDC_, &bmi, DIB_RGB_COLORS, &rawBits, nullptr, 0);
        if (!dib_ || !rawBits) {
            Release();
            return false;
        }
        bits_ = rawBits;
        oldBitmap_ = static_cast<HBITMAP>(SelectObject(memDC_, dib_));

        D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(
            D2D1_RENDER_TARGET_TYPE_DEFAULT,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
            96.0f,
            96.0f,
            D2D1_RENDER_TARGET_USAGE_NONE,
            D2D1_FEATURE_LEVEL_DEFAULT
        );

        HRESULT hr = factory->CreateDCRenderTarget(&props, renderTarget_.ReleaseAndGetAddressOf());
        if (FAILED(hr)) {
            Release();
            return false;
        }

        RECT rc{ 0, 0, width, height };
        hr = renderTarget_->BindDC(memDC_, &rc);
        if (FAILED(hr)) {
            Release();
            return false;
        }

        width_  = width;
        height_ = height;
        ClearTransparent();
        return true;
    }

    // Explicitly zeroes all premultiplied BGRA pixels to 0x00000000 (100% invisible)
    void ClearTransparent() noexcept {
        if (bits_ && width_ > 0 && height_ > 0) {
            std::memset(bits_, 0, static_cast<size_t>(width_) * static_cast<size_t>(height_) * 4);
        }
    }

    bool CommitToWindow(HWND hwnd, int screenX, int screenY, BYTE masterAlpha = 255) const {
        if (!hwnd || !memDC_ || width_ <= 0 || height_ <= 0) return false;
        POINT ptDst{ screenX, screenY };
        SIZE  szWnd{ width_, height_ };
        POINT ptSrc{ 0, 0 };
        BLENDFUNCTION blend{};
        blend.BlendOp             = AC_SRC_OVER;
        blend.BlendFlags          = 0;
        blend.SourceConstantAlpha = masterAlpha;
        blend.AlphaFormat         = AC_SRC_ALPHA;
        return UpdateLayeredWindow(hwnd, nullptr, &ptDst, &szWnd, memDC_, &ptSrc, 0, &blend, ULW_ALPHA) != 0;
    }

    ID2D1DCRenderTarget* Target() const noexcept { return renderTarget_.Get(); }
    int Width() const noexcept { return width_; }
    int Height() const noexcept { return height_; }

    void Release() noexcept {
        renderTarget_.Reset();
        if (memDC_) {
            if (oldBitmap_) {
                SelectObject(memDC_, oldBitmap_);
                oldBitmap_ = nullptr;
            }
            if (dib_) {
                DeleteObject(dib_);
                dib_ = nullptr;
            }
            DeleteDC(memDC_);
            memDC_ = nullptr;
        }
        bits_ = nullptr;
        width_ = 0;
        height_ = 0;
    }

private:
    HDC     memDC_     = nullptr;
    HBITMAP dib_       = nullptr;
    HBITMAP oldBitmap_ = nullptr;
    void*   bits_      = nullptr;
    int     width_     = 0;
    int     height_    = 0;
    Microsoft::WRL::ComPtr<ID2D1DCRenderTarget> renderTarget_;
};

} // namespace rz
