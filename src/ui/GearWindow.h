#pragma once

#include "../core/CrosshairConfig.h"
#include "../core/MonitorManager.h"
#include "../render/D2DContext.h"
#include "../render/LayeredSurface.h"
#include <windows.h>
#include <functional>

namespace rz {

// Small layered topmost corner trigger window without WS_EX_TRANSPARENT so it receives clicks.
// Smoothly transitions opacity between idleOpacity (e.g., 25%) and 100% on hover via self-stopping timer.
class GearWindow {
public:
    explicit GearWindow(D2DContext& ctx);
    ~GearWindow();

    GearWindow(const GearWindow&) = delete;
    GearWindow& operator=(const GearWindow&) = delete;

    bool Create(HINSTANCE hInstance, const MonitorInfo& monitor, std::function<void()> onClick);
    void Destroy() noexcept;

    void UpdatePlacement(const MonitorInfo& monitor, GearCorner corner, float idleOpacity);
    void SetVisible(bool visible);
    void SetPanelOpen(bool open);
    void EnsureTopMost() const;

    RECT GetScreenRect() const noexcept;
    HWND Handle() const noexcept { return hwnd_; }

private:
    static constexpr UINT_PTR kAnimTimerId = 1;
    static constexpr int kBaseSizeDip = 40;
    static constexpr int kMarginDip   = 16;

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam);

    void StartOpacityAnimation();
    void Redraw();

    D2DContext& ctx_;
    LayeredSurface surface_;
    HWND hwnd_ = nullptr;
    std::function<void()> onClick_;

    MonitorInfo monitor_{};
    GearCorner corner_ = GearCorner::TopRight;
    float idleOpacity_    = 0.25f;
    float currentOpacity_ = 0.25f;
    float targetOpacity_  = 0.25f;
    bool hovered_    = false;
    bool panelOpen_  = false;
    bool visible_    = true;
    int screenX_     = 0;
    int screenY_     = 0;
    int sizePx_      = 40;
};

} // namespace rz
