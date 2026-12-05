#pragma once

#include "CrosshairConfig.h"
#include <windows.h>

namespace rz {

enum class HotkeyAction : int {
    ToggleCrosshair = 1001,
    ToggleGear      = 1002,
    CycleProfile    = 1003
};

class HotkeyManager {
public:
    HotkeyManager() = default;
    ~HotkeyManager();

    HotkeyManager(const HotkeyManager&) = delete;
    HotkeyManager& operator=(const HotkeyManager&) = delete;

    // Registers all configured global hotkeys against the target message HWND.
    bool RegisterAll(HWND hwnd, const AppSettings& settings);
    void UnregisterAll();

private:
    HWND hwnd_ = nullptr;
    bool registeredCrosshair_ = false;
    bool registeredGear_ = false;
    bool registeredCycle_ = false;
};

} // namespace rz
