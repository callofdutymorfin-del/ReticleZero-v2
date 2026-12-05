#pragma once

#include <d2d1.h>

namespace rz {

// Renders a crisp vector gear icon in Direct2D for the floating corner trigger window.
class GearRenderer {
public:
    static void Render(ID2D1RenderTarget* rt, float width, float height, bool hovered, bool panelOpen);
};

} // namespace rz
