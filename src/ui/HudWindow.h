#pragma once

#include "../core/CrosshairConfig.h"
#include "../core/MonitorManager.h"
#include "../core/HardwareMonitor.h"
#include "../render/D2DContext.h"
#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wrl/client.h>

namespace rz {

// Minimal glassmorphic (Windows 10/11 Acrylic) Performance HUD bar anchored at top-left.
// Borderless, rounded, 100% click-through (WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW).
// Automatically hides when all telemetry checkboxes are unchecked.
class HudWindow {
public:
    explicit HudWindow(D2DContext& ctx);
    ~HudWindow();

    HudWindow(const HudWindow&) = delete;
    HudWindow& operator=(const HudWindow&) = delete;

    bool Create(HINSTANCE hInstance, const MonitorInfo& monitor);
    void Destroy() noexcept;

    void UpdatePlacement(const MonitorInfo& monitor, GearCorner gearCorner, bool gearVisible, const PerformanceHudConfig& cfg);
    void UpdateTelemetry(const TelemetrySnapshot& snapshot, const PerformanceHudConfig& cfg);
    void EnsureTopMost() const;

    HWND Handle() const noexcept { return hwnd_; }

private:
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam);

    void ApplyAcrylicBackdrop();
    bool EnsureRenderResources();
    void DiscardRenderResources() noexcept;
    void Render();
    std::wstring BuildMetricsLine() const;

    D2DContext& ctx_;
    HWND hwnd_ = nullptr;
    MonitorInfo monitor_{};
    PerformanceHudConfig hudCfg_{};
    TelemetrySnapshot snapshot_{};
    GearCorner gearCorner_ = GearCorner::TopRight;
    bool gearVisible_      = true;
    bool visible_          = false;
    bool nativeRounded_    = false;
    float dpiScale_        = 1.0f;

    Microsoft::WRL::ComPtr<ID2D1HwndRenderTarget> rt_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat> fontMono_;
};

} // namespace rz
