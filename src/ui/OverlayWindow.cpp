#include "OverlayWindow.h"

#include <dwmapi.h>

namespace rz {

namespace {
constexpr wchar_t kOverlayClassName[] = L"ReticleZeroOverlayWindow";
constexpr DWORD kDwmwaBorderColor     = 34;
constexpr COLORREF kDwmColorNone      = 0xFFFFFFFE;

void StripDwmFrameAndShadow(HWND hwnd) {
    // Disable DWM non-client rendering and Windows 11 1px accent/gray border completely
    const DWMNCRENDERINGPOLICY policy = DWMNCRP_DISABLED;
    DwmSetWindowAttribute(hwnd, DWMWA_NCRENDERING_POLICY, &policy, sizeof(policy));

    const COLORREF noBorder = kDwmColorNone;
    DwmSetWindowAttribute(hwnd, kDwmwaBorderColor, &noBorder, sizeof(noBorder));

    // Extend transparent glass margins across full client area for clean DWM composition
    const MARGINS margins{ -1, -1, -1, -1 };
    DwmExtendFrameIntoClientArea(hwnd, &margins);
}
} // namespace

OverlayWindow::OverlayWindow(D2DContext& ctx)
    : ctx_(ctx), renderer_(ctx) {}

OverlayWindow::~OverlayWindow() {
    Destroy();
}

bool OverlayWindow::Create(HINSTANCE hInstance, const MonitorInfo& monitor) {
    WNDCLASSEXW wc{};
    wc.cbSize        = sizeof(wc);
    wc.style         = 0; // Explicitly no CS_DROPSHADOW
    wc.lpfnWndProc   = WndProc;
    wc.hInstance     = hInstance;
    wc.hbrBackground = nullptr; // Zero GDI background brush
    wc.lpszClassName = kOverlayClassName;
    wc.hCursor       = LoadCursorW(nullptr, IDC_ARROW);
    RegisterClassExW(&wc);

    monitor_ = monitor;

    // 100% invisible, borderless, click-through topmost popup window
    const DWORD exStyle = WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
    const DWORD style   = WS_POPUP;

    hwnd_ = CreateWindowExW(
        exStyle,
        kOverlayClassName,
        L"",
        style,
        monitor.bounds.left,
        monitor.bounds.top,
        monitor.Width(),
        monitor.Height(),
        nullptr,
        nullptr,
        hInstance,
        this
    );

    if (!hwnd_) return false;

    StripDwmFrameAndShadow(hwnd_);
    surface_.Resize(ctx_.D2D(), monitor.Width(), monitor.Height());
    ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
    return true;
}

void OverlayWindow::Destroy() noexcept {
    renderer_.InvalidateCache();
    surface_.Release();
    if (hwnd_) {
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
}

void OverlayWindow::MoveToMonitor(const MonitorInfo& monitor) {
    monitor_ = monitor;
    if (!hwnd_) return;

    renderer_.InvalidateCache();
    SetWindowPos(
        hwnd_,
        HWND_TOPMOST,
        monitor.bounds.left,
        monitor.bounds.top,
        monitor.Width(),
        monitor.Height(),
        SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_FRAMECHANGED
    );
    surface_.Resize(ctx_.D2D(), monitor.Width(), monitor.Height());
}

void OverlayWindow::SetVisible(bool visible) {
    visible_ = visible;
    if (!hwnd_) return;
    ShowWindow(hwnd_, visible_ ? SW_SHOWNOACTIVATE : SW_HIDE);
}

void OverlayWindow::EnsureTopMost() const {
    if (!hwnd_ || !visible_) return;
    SetWindowPos(
        hwnd_,
        HWND_TOPMOST,
        0, 0, 0, 0,
        SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER
    );
}

void OverlayWindow::Redraw(const CrosshairConfig& config) {
    if (!hwnd_ || !visible_) return;
    if (!surface_.Resize(ctx_.D2D(), monitor_.Width(), monitor_.Height())) return;

    ID2D1DCRenderTarget* rt = surface_.Target();
    if (!rt) return;

    // Zero all DIB pixels and clear D2D target to pure premultiplied transparent alpha (0,0,0,0)
    surface_.ClearTransparent();
    rt->BeginDraw();
    rt->Clear(D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.0f));

    const float centerX = static_cast<float>(monitor_.Width()) * 0.5f;
    const float centerY = static_cast<float>(monitor_.Height()) * 0.5f;
    renderer_.Render(rt, centerX, centerY, config);

    const HRESULT hr = rt->EndDraw();
    if (hr == D2DERR_RECREATE_TARGET) {
        renderer_.InvalidateCache();
        surface_.Release();
        return;
    }

    // Commit per-pixel alpha directly via UpdateLayeredWindow (AC_SRC_ALPHA)
    surface_.CommitToWindow(hwnd_, monitor_.bounds.left, monitor_.bounds.top, 255);
}

LRESULT CALLBACK OverlayWindow::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_NCCALCSIZE:
            return 0; // Zero non-client frame area
        case WM_NCHITTEST:
            return HTTRANSPARENT;
        case WM_MOUSEACTIVATE:
            return MA_NOACTIVATE;
        case WM_ERASEBKGND:
            return 1;
        default:
            return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
}

} // namespace rz
