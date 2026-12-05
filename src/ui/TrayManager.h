#pragma once

#include <windows.h>
#include <shellapi.h>

namespace rz {

constexpr UINT WM_TRAY_CALLBACK = WM_APP + 101;

enum TrayMenuCommand : UINT {
    IDM_TRAY_TOGGLE_CROSSHAIR = 4001,
    IDM_TRAY_OPEN_SETTINGS    = 4002,
    IDM_TRAY_TOGGLE_GEAR      = 4003,
    IDM_TRAY_EXIT             = 4004
};

// Manages the Windows System Tray (Notification Area) icon and context menu.
class TrayManager {
public:
    TrayManager() = default;
    ~TrayManager();

    TrayManager(const TrayManager&) = delete;
    TrayManager& operator=(const TrayManager&) = delete;

    bool Initialize(HWND ownerHwnd);
    void Shutdown() noexcept;

    void ShowContextMenu(bool crosshairVisible, bool gearVisible) const;

private:
    static HICON CreateReticleIcon();

    HWND ownerHwnd_ = nullptr;
    HICON icon_ = nullptr;
    bool added_ = false;
    NOTIFYICONDATAW nid_{};
};

} // namespace rz
