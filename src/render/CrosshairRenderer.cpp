#include "CrosshairRenderer.h"

#include <cmath>
#include <algorithm>

namespace rz {

CrosshairRenderer::CrosshairRenderer(D2DContext& ctx)
    : ctx_(ctx) {}

void CrosshairRenderer::InvalidateCache() noexcept {
    cachedPngBitmap_.Reset();
    cachedPngPath_.clear();
    cachedTargetPtr_ = nullptr;
    lastLoadFailed_ = false;
}

bool CrosshairRenderer::EnsurePngLoaded(ID2D1RenderTarget* rt, const std::wstring& path) {
    if (!rt || !ctx_.WIC() || path.empty()) {
        InvalidateCache();
        return false;
    }

    if (cachedTargetPtr_ == rt && cachedPngPath_ == path) {
        return !lastLoadFailed_ && cachedPngBitmap_ != nullptr;
    }

    cachedPngBitmap_.Reset();
    cachedPngPath_   = path;
    cachedTargetPtr_ = rt;
    lastLoadFailed_  = true;

    const DWORD attrs = GetFileAttributesW(path.c_str());
    if (attrs == INVALID_FILE_ATTRIBUTES || (attrs & FILE_ATTRIBUTE_DIRECTORY)) {
        return false;
    }

    Microsoft::WRL::ComPtr<IWICBitmapDecoder> decoder;
    HRESULT hr = ctx_.WIC()->CreateDecoderFromFilename(
        path.c_str(),
        nullptr,
        GENERIC_READ,
        WICDecodeMetadataCacheOnLoad,
        decoder.GetAddressOf()
    );
    if (FAILED(hr)) return false;

    Microsoft::WRL::ComPtr<IWICBitmapFrameDecode> frame;
    hr = decoder->GetFrame(0, frame.GetAddressOf());
    if (FAILED(hr)) return false;

    Microsoft::WRL::ComPtr<IWICFormatConverter> converter;
    hr = ctx_.WIC()->CreateFormatConverter(converter.GetAddressOf());
    if (FAILED(hr)) return false;

    hr = converter->Initialize(
        frame.Get(),
        GUID_WICPixelFormat32bppPBGRA,
        WICBitmapDitherTypeNone,
        nullptr,
        0.0,
        WICBitmapPaletteTypeMedianCut
    );
    if (FAILED(hr)) return false;

    hr = rt->CreateBitmapFromWicBitmap(converter.Get(), nullptr, cachedPngBitmap_.ReleaseAndGetAddressOf());
    if (FAILED(hr)) {
        cachedPngBitmap_.Reset();
        return false;
    }

    lastLoadFailed_ = false;
    return true;
}

void CrosshairRenderer::DrawPixelRect(
    ID2D1RenderTarget* rt,
    const D2D1_RECT_F& rect,
    ID2D1Brush* fillBrush,
    ID2D1Brush* outlineBrush,
    bool outline,
    float outlineWidth) const
{
    if (outline && outlineBrush && outlineWidth > 0.0f) {
        const float ow = std::round(outlineWidth);
        const D2D1_RECT_F outer = D2D1::RectF(
            rect.left - ow,
            rect.top - ow,
            rect.right + ow,
            rect.bottom + ow
        );
        rt->FillRectangle(outer, outlineBrush);
    }
    rt->FillRectangle(rect, fillBrush);
}

void CrosshairRenderer::Render(ID2D1RenderTarget* rt, float centerX, float centerY, const CrosshairConfig& rawCfg) {
    if (!rt) return;

    CrosshairConfig cfg = rawCfg;
    cfg.Clamp();

    const float cx = std::floor(centerX) + static_cast<float>(cfg.offsetX);
    const float cy = std::floor(centerY) + static_cast<float>(cfg.offsetY);
    const bool hasRotation = std::fabs(std::fmod(cfg.rotationAngle, 360.0f)) > 0.01f;

    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> mainBrush;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> outlineBrush;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> dotBrush;

    if (FAILED(rt->CreateSolidColorBrush(cfg.color.ToD2D(cfg.opacity), mainBrush.GetAddressOf()))) {
        return;
    }
    if (cfg.enableOutline) {
        if (FAILED(rt->CreateSolidColorBrush(cfg.outlineColor.ToD2D(cfg.outlineOpacity), outlineBrush.GetAddressOf()))) {
            return;
        }
    }
    if (cfg.independentCenterDot) {
        if (FAILED(rt->CreateSolidColorBrush(cfg.centerDotColor.ToD2D(cfg.centerDotOpacity), dotBrush.GetAddressOf()))) {
            return;
        }
    }

    if (hasRotation) {
        rt->SetTransform(D2D1::Matrix3x2F::Rotation(cfg.rotationAngle, D2D1::Point2F(cx + 0.5f, cy + 0.5f)));
    } else {
        rt->SetTransform(D2D1::Matrix3x2F::Identity());
    }

    PresetType activePreset = cfg.preset;
    bool drewCustomPng = false;

    if (activePreset == PresetType::CustomPng) {
        if (EnsurePngLoaded(rt, cfg.customPngPath) && cachedPngBitmap_) {
            const D2D1_SIZE_F bmpSize = cachedPngBitmap_->GetSize();
            const float drawW = bmpSize.width * cfg.customPngScale;
            const float drawH = bmpSize.height * cfg.customPngScale;
            const D2D1_RECT_F dest = D2D1::RectF(
                std::round(cx - drawW * 0.5f),
                std::round(cy - drawH * 0.5f),
                std::round(cx + drawW * 0.5f),
                std::round(cy + drawH * 0.5f)
            );
            rt->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
            rt->DrawBitmap(cachedPngBitmap_.Get(), dest, cfg.opacity, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
            drewCustomPng = true;
        } else {
            activePreset = PresetType::Dot;
        }
    }

    const float len = std::round(cfg.lineLength);
    const float t   = std::max(1.0f, std::round(cfg.lineThickness));
    const float gap = std::round(cfg.centerGap);
    const float halfTLeft  = std::floor(t * 0.5f);
    const float halfTRight = t - halfTLeft;

    auto drawDotEllipse = [&](ID2D1Brush* fill, float radius) {
        rt->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        const D2D1_ELLIPSE dot = D2D1::Ellipse(D2D1::Point2F(cx + 0.5f, cy + 0.5f), radius, radius);
        if (cfg.enableOutline && outlineBrush) {
            const D2D1_ELLIPSE outerDot = D2D1::Ellipse(
                D2D1::Point2F(cx + 0.5f, cy + 0.5f),
                radius + cfg.outlineThickness,
                radius + cfg.outlineThickness
            );
            rt->FillEllipse(outerDot, outlineBrush.Get());
        }
        rt->FillEllipse(dot, fill);
    };

    if (!drewCustomPng) {
        switch (activePreset) {
            case PresetType::Classic:
            case PresetType::TShape: {
                // Keep razor-sharp aliased pixels when unrotated; smooth AA when rotated
                rt->SetAntialiasMode(hasRotation ? D2D1_ANTIALIAS_MODE_PER_PRIMITIVE : D2D1_ANTIALIAS_MODE_ALIASED);

                const D2D1_RECT_F leftRect   = D2D1::RectF(cx - gap - len, cy - halfTLeft, cx - gap, cy + halfTRight);
                const D2D1_RECT_F rightRect  = D2D1::RectF(cx + gap, cy - halfTLeft, cx + gap + len, cy + halfTRight);
                const D2D1_RECT_F bottomRect = D2D1::RectF(cx - halfTLeft, cy + gap, cx + halfTRight, cy + gap + len);

                DrawPixelRect(rt, leftRect, mainBrush.Get(), outlineBrush.Get(), cfg.enableOutline, cfg.outlineThickness);
                DrawPixelRect(rt, rightRect, mainBrush.Get(), outlineBrush.Get(), cfg.enableOutline, cfg.outlineThickness);
                DrawPixelRect(rt, bottomRect, mainBrush.Get(), outlineBrush.Get(), cfg.enableOutline, cfg.outlineThickness);

                if (activePreset == PresetType::Classic) {
                    const D2D1_RECT_F topRect = D2D1::RectF(cx - halfTLeft, cy - gap - len, cx + halfTRight, cy - gap);
                    DrawPixelRect(rt, topRect, mainBrush.Get(), outlineBrush.Get(), cfg.enableOutline, cfg.outlineThickness);
                }
                break;
            }

            case PresetType::Dot: {
                drawDotEllipse(mainBrush.Get(), std::max(1.0f, cfg.dotSize));
                break;
            }

            case PresetType::Circle:
            case PresetType::CircleDot: {
                rt->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
                const D2D1_ELLIPSE ring = D2D1::Ellipse(D2D1::Point2F(cx + 0.5f, cy + 0.5f), cfg.circleRadius, cfg.circleRadius);
                if (cfg.enableOutline && outlineBrush) {
                    rt->DrawEllipse(ring, outlineBrush.Get(), t + cfg.outlineThickness * 2.0f);
                }
                rt->DrawEllipse(ring, mainBrush.Get(), t);

                if (activePreset == PresetType::CircleDot && !cfg.independentCenterDot) {
                    drawDotEllipse(mainBrush.Get(), std::max(1.0f, cfg.dotSize));
                }
                break;
            }

            case PresetType::XShape: {
                rt->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
                constexpr float kInvSqrt2 = 0.70710678f;
                const float g = gap * kInvSqrt2;
                const float l = (gap + len) * kInvSqrt2;

                const D2D1_POINT_2F segments[4][2] = {
                    { D2D1::Point2F(cx - g, cy - g), D2D1::Point2F(cx - l, cy - l) },
                    { D2D1::Point2F(cx + g, cy - g), D2D1::Point2F(cx + l, cy - l) },
                    { D2D1::Point2F(cx - g, cy + g), D2D1::Point2F(cx - l, cy + l) },
                    { D2D1::Point2F(cx + g, cy + g), D2D1::Point2F(cx + l, cy + l) }
                };

                if (cfg.enableOutline && outlineBrush) {
                    for (const auto& seg : segments) {
                        rt->DrawLine(seg[0], seg[1], outlineBrush.Get(), t + cfg.outlineThickness * 2.0f);
                    }
                }
                for (const auto& seg : segments) {
                    rt->DrawLine(seg[0], seg[1], mainBrush.Get(), t);
                }
                break;
            }

            case PresetType::CustomPng:
                break;
        }
    }

    // Reset rotation before drawing independent center dot
    rt->SetTransform(D2D1::Matrix3x2F::Identity());

    if (cfg.independentCenterDot && dotBrush) {
        drawDotEllipse(dotBrush.Get(), std::max(1.0f, cfg.dotSize));
    }
}

} // namespace rz
