#pragma once

#include "../core/CrosshairConfig.h"
#include "../core/MonitorManager.h"
#include "../render/D2DContext.h"
#include "../render/LayeredSurface.h"
#include "../render/CrosshairRenderer.h"
#include <windows.h>

namespace rz {

// Borderless fullscreen click-through transparent topmost window covering the target monitor.
// Uses WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE.
class OverlayWindow {
public:
    explicit OverlayWindow(D2DContext& ctx);
    ~OverlayWindow();

    OverlayWindow(const OverlayWindow&) = delete;
    OverlayWindow& operator=(const OverlayWindow&) = delete;

    bool Create(HINSTANCE hInstance, const MonitorInfo& monitor);
    void Destroy() noexcept;

    void MoveToMonitor(const MonitorInfo& monitor);
    void SetVisible(bool visible);
    void Redraw(const CrosshairConfig& config);
    void EnsureTopMost() const;

    HWND Handle() const noexcept { return hwnd_; }

private:
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

    D2DContext& ctx_;
    CrosshairRenderer renderer_;
    LayeredSurface surface_;
    HWND hwnd_ = nullptr;
    MonitorInfo monitor_{};
    bool visible_ = true;
};

} // namespace rz
