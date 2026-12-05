#include "GearRenderer.h"

#include <wrl/client.h>
#include <algorithm>
#include <cmath>

namespace rz {

// Renders ONLY the crisp minimal vector gear icon on a 100% transparent background
// (no background box, no border, no card frame). Uses a subtle dark outline halo around
// the gear strokes for legibility over bright skies, plus an invisible 1/255 alpha hit-disc
// inside the gear silhouette so Win32 UpdateLayeredWindow reliably catches clicks on the icon.
void GearRenderer::Render(ID2D1RenderTarget* rt, float width, float height, bool hovered, bool panelOpen) {
    if (!rt) return;

    rt->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);

    const float cx = width * 0.5f;
    const float cy = height * 0.5f;
    const float unit = std::min(width, height);

    const float outerR = unit * 0.40f;
    const float ringR  = unit * 0.25f;
    const float holeR  = unit * 0.11f;
    const float toothW = std::max(2.0f, unit * 0.105f);
    const float ringW  = std::max(2.0f, unit * 0.10f);

    // Invisible 1/255 alpha circular hit-target strictly within the gear silhouette
    // (visually indistinguishable from 0% alpha, ensures hollow center receives mouse hits)
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> hitBrush;
    if (SUCCEEDED(rt->CreateSolidColorBrush(D2D1::ColorF(0.0f, 0.0f, 0.0f, 1.0f / 255.0f), hitBrush.GetAddressOf()))) {
        rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), outerR + 2.0f, outerR + 2.0f), hitBrush.Get());
    }

    // Subtle dark contrast stroke directly behind the vector gear glyph (zero bounding box)
    const D2D1_COLOR_F haloColor = D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.55f);
    const D2D1_COLOR_F glyphColor = panelOpen
        ? D2D1::ColorF(0.22f, 0.95f, 0.58f, 1.0f)
        : (hovered ? D2D1::ColorF(1.0f, 1.0f, 1.0f, 1.0f) : D2D1::ColorF(0.90f, 0.93f, 0.98f, 1.0f));

    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> haloBrush;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> glyphBrush;
    Microsoft::WRL::ComPtr<ID2D1StrokeStyle> roundCapStyle;

    if (FAILED(rt->CreateSolidColorBrush(haloColor, haloBrush.GetAddressOf()))) return;
    if (FAILED(rt->CreateSolidColorBrush(glyphColor, glyphBrush.GetAddressOf()))) return;

    Microsoft::WRL::ComPtr<ID2D1Factory> factory;
    rt->GetFactory(factory.GetAddressOf());
    if (factory) {
        D2D1_STROKE_STYLE_PROPERTIES props = D2D1::StrokeStyleProperties(
            D2D1_CAP_STYLE_ROUND,
            D2D1_CAP_STYLE_ROUND,
            D2D1_CAP_STYLE_ROUND
        );
        factory->CreateStrokeStyle(props, nullptr, 0, roundCapStyle.GetAddressOf());
    }

    constexpr int kTeeth = 8;
    constexpr float kTwoPi = 6.28318530718f;

    auto drawGearPass = [&](ID2D1Brush* brush, float extraWidth) {
        for (int i = 0; i < kTeeth; ++i) {
            const float angle = (kTwoPi * static_cast<float>(i)) / static_cast<float>(kTeeth);
            const float cosA = std::cos(angle);
            const float sinA = std::sin(angle);
            const D2D1_POINT_2F p0 = D2D1::Point2F(cx + cosA * (ringR * 0.92f), cy + sinA * (ringR * 0.92f));
            const D2D1_POINT_2F p1 = D2D1::Point2F(cx + cosA * outerR, cy + sinA * outerR);
            rt->DrawLine(p0, p1, brush, toothW + extraWidth, roundCapStyle.Get());
        }
        rt->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), ringR, ringR), brush, ringW + extraWidth);
        rt->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), holeR, holeR), brush, 1.1f + extraWidth * 0.4f);
    };

    // Pass 1: Crisp 1.5px contrast halo strictly hugging the gear geometry
    drawGearPass(haloBrush.Get(), 2.2f);
    // Pass 2: Clean minimal vector gear icon
    drawGearPass(glyphBrush.Get(), 0.0f);
}

} // namespace rz
