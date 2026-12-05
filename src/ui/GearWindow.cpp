#include "GearWindow.h"
#include "../render/GearRenderer.h"

#include <dwmapi.h>
#include <algorithm>
#include <cmath>

namespace rz {

namespace {
constexpr wchar_t kGearClassName[] = L"ReticleZeroGearWindow";
constexpr DWORD kDwmwaBorderColor  = 34;
constexpr COLORREF kDwmColorNone   = 0xFFFFFFFE;
}

GearWindow::GearWindow(D2DContext& ctx)
    : ctx_(ctx) {}

GearWindow::~GearWindow() {
    Destroy();
}

bool GearWindow::Create(HINSTANCE hInstance, const MonitorInfo& monitor, std::function<void()> onClick) {
    onClick_ = std::move(onClick);

    WNDCLASSEXW wc{};
    wc.cbSize        = sizeof(wc);
    wc.style         = 0; // No CS_DROPSHADOW
    wc.lpfnWndProc   = WndProc;
    wc.hInstance     = hInstance;
    wc.hbrBackground = nullptr; // Pure transparent background
    wc.lpszClassName = kGearClassName;
    wc.hCursor       = LoadCursorW(nullptr, IDC_HAND);
    RegisterClassExW(&wc);

    monitor_ = monitor;

    // Tiny completely borderless transparent layered window (without WS_EX_TRANSPARENT so it receives clicks)
    const DWORD exStyle = WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
    hwnd_ = CreateWindowExW(
        exStyle,
        kGearClassName,
        L"",
        WS_POPUP,
        0, 0, kBaseSizeDip, kBaseSizeDip,
        nullptr,
        nullptr,
        hInstance,
        this
    );

    if (!hwnd_) return false;

    // Strip all Windows 10/11 non-client frames and borders
    const DWMNCRENDERINGPOLICY policy = DWMNCRP_DISABLED;
    DwmSetWindowAttribute(hwnd_, DWMWA_NCRENDERING_POLICY, &policy, sizeof(policy));
    const COLORREF noBorder = kDwmColorNone;
    DwmSetWindowAttribute(hwnd_, kDwmwaBorderColor, &noBorder, sizeof(noBorder));

    UpdatePlacement(monitor, GearCorner::TopRight, idleOpacity_);
    ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
    return true;
}

void GearWindow::Destroy() noexcept {
    if (hwnd_) {
        KillTimer(hwnd_, kAnimTimerId);
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
    surface_.Release();
}

void GearWindow::UpdatePlacement(const MonitorInfo& monitor, GearCorner corner, float idleOpacity) {
    monitor_     = monitor;
    corner_      = corner;
    idleOpacity_ = std::clamp(idleOpacity, 0.10f, 1.0f);

    const float scale = monitor_.DpiScale();
    sizePx_ = std::max(28, static_cast<int>(std::round(32.0f * scale)));
    const int marginPx = std::max(10, static_cast<int>(std::round(kMarginDip * scale)));

    if (corner_ == GearCorner::TopRight) {
        screenX_ = monitor_.bounds.right - sizePx_ - marginPx;
    } else {
        screenX_ = monitor_.bounds.left + marginPx;
    }
    screenY_ = monitor_.bounds.top + marginPx;

    targetOpacity_ = (hovered_ || panelOpen_) ? 1.0f : idleOpacity_;
    currentOpacity_ = targetOpacity_;

    if (hwnd_) {
        SetWindowPos(
            hwnd_,
            HWND_TOPMOST,
            screenX_,
            screenY_,
            sizePx_,
            sizePx_,
            SWP_NOACTIVATE | SWP_NOOWNERZORDER
        );
        Redraw();
    }
}

void GearWindow::SetVisible(bool visible) {
    visible_ = visible;
    if (!hwnd_) return;
    ShowWindow(hwnd_, visible_ ? SW_SHOWNOACTIVATE : SW_HIDE);
}

void GearWindow::SetPanelOpen(bool open) {
    panelOpen_ = open;
    targetOpacity_ = (hovered_ || panelOpen_) ? 1.0f : idleOpacity_;
    StartOpacityAnimation();
}

void GearWindow::EnsureTopMost() const {
    if (!hwnd_ || !visible_) return;
    SetWindowPos(hwnd_, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
}

RECT GearWindow::GetScreenRect() const noexcept {
    return RECT{ screenX_, screenY_, screenX_ + sizePx_, screenY_ + sizePx_ };
}

void GearWindow::StartOpacityAnimation() {
    if (!hwnd_) return;
    Redraw();
    SetTimer(hwnd_, kAnimTimerId, 16, nullptr);
}

void GearWindow::Redraw() {
    if (!hwnd_ || !visible_) return;
    if (!surface_.Resize(ctx_.D2D(), sizePx_, sizePx_)) return;

    ID2D1DCRenderTarget* rt = surface_.Target();
    if (!rt) return;

    surface_.ClearTransparent();
    rt->BeginDraw();
    rt->Clear(D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.0f));
    GearRenderer::Render(rt, static_cast<float>(sizePx_), static_cast<float>(sizePx_), hovered_, panelOpen_);
    const HRESULT hr = rt->EndDraw();
    if (hr == D2DERR_RECREATE_TARGET) {
        surface_.Release();
        return;
    }

    const BYTE alpha = static_cast<BYTE>(std::round(std::clamp(currentOpacity_, 0.05f, 1.0f) * 255.0f));
    surface_.CommitToWindow(hwnd_, screenX_, screenY_, alpha);
}

LRESULT CALLBACK GearWindow::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    GearWindow* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = static_cast<GearWindow*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        if (self) self->hwnd_ = hwnd;
    } else {
        self = reinterpret_cast<GearWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    return self ? self->HandleMessage(msg, wParam, lParam) : DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT GearWindow::HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_NCCALCSIZE:
            return 0;

        case WM_MOUSEACTIVATE:
            return MA_NOACTIVATE;

        case WM_MOUSEMOVE: {
            if (!hovered_) {
                hovered_ = true;
                TRACKMOUSEEVENT tme{};
                tme.cbSize    = sizeof(tme);
                tme.dwFlags   = TME_LEAVE;
                tme.hwndTrack = hwnd_;
                TrackMouseEvent(&tme);

                targetOpacity_ = 1.0f;
                StartOpacityAnimation();
            }
            return 0;
        }

        case WM_MOUSELEAVE: {
            hovered_ = false;
            targetOpacity_ = panelOpen_ ? 1.0f : idleOpacity_;
            StartOpacityAnimation();
            return 0;
        }

        case WM_LBUTTONUP: {
            if (onClick_) {
                onClick_();
            }
            return 0;
        }

        case WM_TIMER: {
            if (wParam == kAnimTimerId) {
                const float diff = targetOpacity_ - currentOpacity_;
                if (std::fabs(diff) < 0.02f) {
                    currentOpacity_ = targetOpacity_;
                    KillTimer(hwnd_, kAnimTimerId);
                } else {
                    currentOpacity_ += diff * 0.28f;
                }
                Redraw();
                return 0;
            }
            break;
        }

        case WM_ERASEBKGND:
            return 1;
    }
    return DefWindowProcW(hwnd_, msg, wParam, lParam);
}

} // namespace rz
