#include "HudWindow.h"

#include <dwmapi.h>
#include <algorithm>
#include <cmath>
#include <vector>

namespace rz {

namespace {
constexpr wchar_t kHudClassName[] = L"ReticleZeroPerfHudWindow";
constexpr float kHudHeightDip     = 32.0f;
constexpr float kHudMarginDip     = 14.0f;
constexpr float kHudRadiusDip     = 10.0f;

constexpr DWORD kDwmwaUseImmersiveDarkMode   = 20;
constexpr DWORD kDwmwaWindowCornerPreference = 33;
constexpr DWORD kDwmwaBorderColor            = 34;
constexpr DWORD kDwmwaSystemBackdropType     = 38;
constexpr DWORD kDwmwcpRound                 = 2;
constexpr DWORD kDwmsbtTransientWindow       = 3;

struct HudAccentPolicy {
    DWORD accentState;
    DWORD accentFlags;
    DWORD gradientColor;
    DWORD animationId;
};

struct HudWindowCompData {
    DWORD attrib;
    PVOID pvData;
    SIZE_T cbData;
};

using HudSetCompAttrFn = BOOL(WINAPI*)(HWND, HudWindowCompData*);
} // namespace

HudWindow::HudWindow(D2DContext& ctx)
    : ctx_(ctx) {}

HudWindow::~HudWindow() {
    Destroy();
}

void HudWindow::ApplyAcrylicBackdrop() {
    if (!hwnd_) return;

    const MARGINS margins{ -1, -1, -1, -1 };
    DwmExtendFrameIntoClientArea(hwnd_, &margins);

    const BOOL darkMode = TRUE;
    DwmSetWindowAttribute(hwnd_, kDwmwaUseImmersiveDarkMode, &darkMode, sizeof(darkMode));

    const DWORD roundPref = kDwmwcpRound;
    nativeRounded_ = SUCCEEDED(
        DwmSetWindowAttribute(hwnd_, kDwmwaWindowCornerPreference, &roundPref, sizeof(roundPref))
    );

    const COLORREF subtleBorder = RGB(74, 88, 108);
    DwmSetWindowAttribute(hwnd_, kDwmwaBorderColor, &subtleBorder, sizeof(subtleBorder));

    const DWORD acrylicBackdrop = kDwmsbtTransientWindow;
    const HRESULT hr = DwmSetWindowAttribute(
        hwnd_, kDwmwaSystemBackdropType, &acrylicBackdrop, sizeof(acrylicBackdrop)
    );

    if (FAILED(hr)) {
        if (HMODULE user32 = GetModuleHandleW(L"user32.dll")) {
            auto setCompAttr = reinterpret_cast<HudSetCompAttrFn>(
                GetProcAddress(user32, "SetWindowCompositionAttribute")
            );
            if (setCompAttr) {
                HudAccentPolicy policy{ 4, 2, 0xAA14100C, 0 }; // ACCENT_ENABLE_ACRYLICBLURBEHIND
                HudWindowCompData data{ 19, &policy, sizeof(policy) };
                setCompAttr(hwnd_, &data);
            }
        }
    }
}

bool HudWindow::Create(HINSTANCE hInstance, const MonitorInfo& monitor) {
    WNDCLASSEXW wc{};
    wc.cbSize        = sizeof(wc);
    wc.style         = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc   = WndProc;
    wc.hInstance     = hInstance;
    wc.hbrBackground = nullptr;
    wc.lpszClassName = kHudClassName;
    wc.hCursor       = LoadCursorW(nullptr, IDC_ARROW);
    RegisterClassExW(&wc);

    monitor_ = monitor;
    dpiScale_ = monitor.DpiScale();

    // 100% click-through, borderless, topmost Acrylic bar hidden from Taskbar & Alt+Tab
    const DWORD exStyle = WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
    hwnd_ = CreateWindowExW(
        exStyle,
        kHudClassName,
        L"",
        WS_POPUP,
        monitor.bounds.left + 14,
        monitor.bounds.top + 14,
        240,
        static_cast<int>(kHudHeightDip),
        nullptr,
        nullptr,
        hInstance,
        this
    );

    if (!hwnd_) return false;

    ApplyAcrylicBackdrop();
    SetLayeredWindowAttributes(hwnd_, 0, 216, LWA_ALPHA);
    ShowWindow(hwnd_, SW_HIDE);
    return true;
}

void HudWindow::Destroy() noexcept {
    DiscardRenderResources();
    if (hwnd_) {
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
}

std::wstring HudWindow::BuildMetricsLine() const {
    std::vector<std::wstring> parts;
    if (hudCfg_.showFps) {
        parts.push_back(L"FPS: " + (snapshot_.fps.has_value() ? std::to_wstring(*snapshot_.fps) : L"N/A"));
    }
    if (hudCfg_.showCpuTemp) {
        parts.push_back(L"CPU: " + (snapshot_.cpuTempC.has_value() ? (std::to_wstring(*snapshot_.cpuTempC) + L"\u00B0C") : L"N/A"));
    }
    if (hudCfg_.showGpuTemp) {
        parts.push_back(L"GPU: " + (snapshot_.gpuTempC.has_value() ? (std::to_wstring(*snapshot_.gpuTempC) + L"\u00B0C") : L"N/A"));
    }

    std::wstring line;
    for (size_t i = 0; i < parts.size(); ++i) {
        if (i > 0) line += L"  |  ";
        line += parts[i];
    }
    return line;
}

void HudWindow::UpdatePlacement(const MonitorInfo& monitor, GearCorner gearCorner, bool gearVisible, const PerformanceHudConfig& cfg) {
    monitor_     = monitor;
    gearCorner_  = gearCorner;
    gearVisible_ = gearVisible;
    hudCfg_      = cfg;
    hudCfg_.Clamp();
    dpiScale_    = monitor_.DpiScale();

    if (!hwnd_) return;

    if (!hudCfg_.IsAnyEnabled()) {
        visible_ = false;
        ShowWindow(hwnd_, SW_HIDE);
        return;
    }

    const int metricCount = (hudCfg_.showFps ? 1 : 0) + (hudCfg_.showCpuTemp ? 1 : 0) + (hudCfg_.showGpuTemp ? 1 : 0);
    const float widthDip = 28.0f + static_cast<float>(metricCount) * 92.0f + static_cast<float>(std::max(0, metricCount - 1)) * 18.0f;
    const int widthPx  = static_cast<int>(std::round(widthDip * dpiScale_));
    const int heightPx = static_cast<int>(std::round(kHudHeightDip * dpiScale_));
    const int marginPx = static_cast<int>(std::round(kHudMarginDip * dpiScale_));

    // Stay cleanly to the right of the minimal gear icon if user placed the gear at Top-Left
    const int extraLeftPx = (gearVisible_ && gearCorner_ == GearCorner::TopLeft)
        ? static_cast<int>(std::round(44.0f * dpiScale_))
        : 0;

    const int x = monitor_.bounds.left + marginPx + extraLeftPx;
    const int y = monitor_.bounds.top + marginPx;

    if (!nativeRounded_) {
        const int rPx = static_cast<int>(std::round(kHudRadiusDip * dpiScale_));
        HRGN rgn = CreateRoundRectRgn(0, 0, widthPx + 1, heightPx + 1, rPx * 2, rPx * 2);
        SetWindowRgn(hwnd_, rgn, TRUE);
    }

    const BYTE alpha = static_cast<BYTE>(std::round(std::clamp(hudCfg_.opacity, 0.25f, 1.0f) * 255.0f));
    SetLayeredWindowAttributes(hwnd_, 0, alpha, LWA_ALPHA);

    SetWindowPos(
        hwnd_,
        HWND_TOPMOST,
        x, y, widthPx, heightPx,
        SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_SHOWWINDOW | SWP_FRAMECHANGED
    );

    if (rt_) {
        rt_->Resize(D2D1::SizeU(static_cast<UINT32>(widthPx), static_cast<UINT32>(heightPx)));
        rt_->SetDpi(96.0f * dpiScale_, 96.0f * dpiScale_);
    }

    visible_ = true;
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void HudWindow::UpdateTelemetry(const TelemetrySnapshot& snapshot, const PerformanceHudConfig& cfg) {
    snapshot_ = snapshot;
    hudCfg_   = cfg;
    if (hwnd_ && visible_ && hudCfg_.IsAnyEnabled()) {
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

void HudWindow::EnsureTopMost() const {
    if (!hwnd_ || !visible_) return;
    SetWindowPos(hwnd_, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
}

bool HudWindow::EnsureRenderResources() {
    if (!hwnd_ || !ctx_.D2D() || !ctx_.DWrite()) return false;

    if (!rt_) {
        RECT rc{};
        GetClientRect(hwnd_, &rc);
        D2D1_SIZE_U size = D2D1::SizeU(
            static_cast<UINT32>(std::max<LONG>(1, rc.right - rc.left)),
            static_cast<UINT32>(std::max<LONG>(1, rc.bottom - rc.top))
        );
        D2D1_RENDER_TARGET_PROPERTIES rtProps = D2D1::RenderTargetProperties(
            D2D1_RENDER_TARGET_TYPE_DEFAULT,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED)
        );
        if (FAILED(ctx_.D2D()->CreateHwndRenderTarget(
                rtProps,
                D2D1::HwndRenderTargetProperties(hwnd_, size),
                rt_.ReleaseAndGetAddressOf()))) {
            return false;
        }
        rt_->SetDpi(96.0f * dpiScale_, 96.0f * dpiScale_);
    }

    if (!fontMono_) {
        ctx_.DWrite()->CreateTextFormat(
            L"Consolas", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD,
            DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
            12.0f, L"en-us", fontMono_.GetAddressOf()
        );
        if (fontMono_) {
            fontMono_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
            fontMono_->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        }
    }
    return rt_ && fontMono_;
}

void HudWindow::DiscardRenderResources() noexcept {
    rt_.Reset();
    fontMono_.Reset();
}

void HudWindow::Render() {
    if (!visible_ || !EnsureRenderResources()) return;

    const D2D1_SIZE_F sz = rt_->GetSize();
    const std::wstring text = BuildMetricsLine();

    rt_->BeginDraw();
    rt_->Clear(D2D1::ColorF(0.04f, 0.055f, 0.085f, 0.56f));

    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> borderBrush;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> textBrush;
    rt_->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.12f), borderBrush.GetAddressOf());
    rt_->CreateSolidColorBrush(D2D1::ColorF(0.95f, 0.98f, 1.0f, 0.96f), textBrush.GetAddressOf());

    if (borderBrush) {
        rt_->DrawRoundedRectangle(
            D2D1::RoundedRect(D2D1::RectF(0.5f, 0.5f, sz.width - 0.5f, sz.height - 0.5f), kHudRadiusDip, kHudRadiusDip),
            borderBrush.Get(),
            1.0f
        );
    }

    if (textBrush && !text.empty()) {
        rt_->DrawTextW(
            text.c_str(),
            static_cast<UINT32>(text.size()),
            fontMono_.Get(),
            D2D1::RectF(8.0f, 0.0f, sz.width - 8.0f, sz.height),
            textBrush.Get()
        );
    }

    const HRESULT hr = rt_->EndDraw();
    if (hr == D2DERR_RECREATE_TARGET) {
        DiscardRenderResources();
    }
}

LRESULT CALLBACK HudWindow::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    HudWindow* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = static_cast<HudWindow*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        if (self) self->hwnd_ = hwnd;
    } else {
        self = reinterpret_cast<HudWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    return self ? self->HandleMessage(msg, wParam, lParam) : DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT HudWindow::HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_NCCALCSIZE:
            return 0;
        case WM_NCHITTEST:
            return HTTRANSPARENT;
        case WM_MOUSEACTIVATE:
            return MA_NOACTIVATE;
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            BeginPaint(hwnd_, &ps);
            Render();
            EndPaint(hwnd_, &ps);
            return 0;
        }
    }
    return DefWindowProcW(hwnd_, msg, wParam, lParam);
}

} // namespace rz
