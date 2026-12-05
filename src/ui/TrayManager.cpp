#include "TrayManager.h"

#include <vector>

namespace rz {

TrayManager::~TrayManager() {
    Shutdown();
}

HICON TrayManager::CreateReticleIcon() {
    constexpr int size = 32;
    std::vector<DWORD> pixels(size * size, 0x00000000);

    auto setPx = [&](int x, int y, DWORD bgra) {
        if (x >= 0 && x < size && y >= 0 && y < size) {
            pixels[static_cast<size_t>(y * size + x)] = bgra;
        }
    };

    const DWORD green = 0xFF00FF66;
    const DWORD dark  = 0xFF0B0E14;

    // Dark badge circle background
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const int dx = x - 15;
            const int dy = y - 15;
            if (dx * dx + dy * dy <= 14 * 14) {
                setPx(x, y, dark);
            }
        }
    }

    // Crisp green crosshair bars
    for (int i = 5; i <= 11; ++i) {
        setPx(i, 15, green); setPx(i, 16, green);
        setPx(31 - i, 15, green); setPx(31 - i, 16, green);
        setPx(15, i, green); setPx(16, i, green);
        setPx(15, 31 - i, green); setPx(16, 31 - i, green);
    }

    BITMAPV5HEADER bi{};
    bi.bV5Size        = sizeof(bi);
    bi.bV5Width       = size;
    bi.bV5Height      = -size;
    bi.bV5Planes      = 1;
    bi.bV5BitCount    = 32;
    bi.bV5Compression = BI_BITFIELDS;
    bi.bV5RedMask     = 0x00FF0000;
    bi.bV5GreenMask   = 0x0000FF00;
    bi.bV5BlueMask    = 0x000000FF;
    bi.bV5AlphaMask   = 0xFF000000;

    HDC hdc = GetDC(nullptr);
    void* bits = nullptr;
    HBITMAP colorBmp = CreateDIBSection(hdc, reinterpret_cast<BITMAPINFO*>(&bi), DIB_RGB_COLORS, &bits, nullptr, 0);
    ReleaseDC(nullptr, hdc);

    if (!colorBmp || !bits) {
        if (colorBmp) DeleteObject(colorBmp);
        return LoadIconW(nullptr, IDI_APPLICATION);
    }

    memcpy(bits, pixels.data(), pixels.size() * sizeof(DWORD));
    HBITMAP maskBmp = CreateBitmap(size, size, 1, 1, nullptr);

    ICONINFO ii{};
    ii.fIcon    = TRUE;
    ii.hbmMask  = maskBmp;
    ii.hbmColor = colorBmp;
    HICON hIcon = CreateIconIndirect(&ii);

    DeleteObject(colorBmp);
    if (maskBmp) DeleteObject(maskBmp);

    return hIcon ? hIcon : LoadIconW(nullptr, IDI_APPLICATION);
}

bool TrayManager::Initialize(HWND ownerHwnd) {
    ownerHwnd_ = ownerHwnd;
    icon_ = CreateReticleIcon();

    nid_ = {};
    nid_.cbSize           = sizeof(nid_);
    nid_.hWnd             = ownerHwnd_;
    nid_.uID              = 1;
    nid_.uFlags           = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    nid_.uCallbackMessage = WM_TRAY_CALLBACK;
    nid_.hIcon            = icon_;
    wcscpy_s(nid_.szTip, L"ReticleZero Crosshair Overlay");

    added_ = Shell_NotifyIconW(NIM_ADD, &nid_) != 0;
    return added_;
}

void TrayManager::Shutdown() noexcept {
    if (added_) {
        Shell_NotifyIconW(NIM_DELETE, &nid_);
        added_ = false;
    }
    if (icon_) {
        DestroyIcon(icon_);
        icon_ = nullptr;
    }
    ownerHwnd_ = nullptr;
}

void TrayManager::ShowContextMenu(bool crosshairVisible, bool gearVisible) const {
    if (!ownerHwnd_) return;

    HMENU menu = CreatePopupMenu();
    if (!menu) return;

    AppendMenuW(menu, MF_STRING | (crosshairVisible ? MF_CHECKED : MF_UNCHECKED),
                IDM_TRAY_TOGGLE_CROSSHAIR, L"Toggle Crosshair");
    AppendMenuW(menu, MF_STRING,
                IDM_TRAY_OPEN_SETTINGS, L"Open Settings");
    AppendMenuW(menu, MF_STRING | (gearVisible ? MF_CHECKED : MF_UNCHECKED),
                IDM_TRAY_TOGGLE_GEAR, L"Show/Hide Gear Icon");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING,
                IDM_TRAY_EXIT, L"Exit");

    POINT pt{};
    GetCursorPos(&pt);
    SetForegroundWindow(ownerHwnd_);
    TrackPopupMenu(menu, TPM_RIGHTBUTTON | TPM_BOTTOMALIGN | TPM_LEFTALIGN, pt.x, pt.y, 0, ownerHwnd_, nullptr);
    PostMessageW(ownerHwnd_, WM_NULL, 0, 0);
    DestroyMenu(menu);
}

} // namespace rz
