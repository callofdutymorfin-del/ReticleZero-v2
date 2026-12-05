#pragma once

#include "D2DContext.h"
#include "../core/CrosshairConfig.h"
#include <d2d1.h>
#include <wrl/client.h>
#include <string>

namespace rz {

// Pixel-aligned Direct2D crosshair renderer with cached WIC PNG decoding.
class CrosshairRenderer {
public:
    explicit CrosshairRenderer(D2DContext& ctx);

    // Draws the configured crosshair centered at (centerX, centerY) in physical pixels.
    void Render(ID2D1RenderTarget* rt, float centerX, float centerY, const CrosshairConfig& cfg);

    // Invalidates cached WIC bitmap (call when render target is recreated or PNG path changes).
    void InvalidateCache() noexcept;

private:
    bool EnsurePngLoaded(ID2D1RenderTarget* rt, const std::wstring& path);
    void DrawPixelRect(ID2D1RenderTarget* rt, const D2D1_RECT_F& rect, ID2D1Brush* fillBrush,
                       ID2D1Brush* outlineBrush, bool outline, float outlineWidth) const;

    D2DContext& ctx_;
    std::wstring cachedPngPath_;
    ID2D1RenderTarget* cachedTargetPtr_ = nullptr;
    Microsoft::WRL::ComPtr<ID2D1Bitmap> cachedPngBitmap_;
    bool lastLoadFailed_ = false;
};

} // namespace rz
