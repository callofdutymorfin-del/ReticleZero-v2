#include "HotkeyManager.h"

namespace rz {

HotkeyManager::~HotkeyManager() {
    UnregisterAll();
}

bool HotkeyManager::RegisterAll(HWND hwnd, const AppSettings& settings) {
    UnregisterAll();
    hwnd_ = hwnd;
    if (!hwnd_) return false;

    const UINT modCrosshair = (settings.hkToggleCrosshair.modifiers & (MOD_ALT | MOD_CONTROL | MOD_SHIFT | MOD_WIN)) | MOD_NOREPEAT;
    const UINT modGear      = (settings.hkToggleGear.modifiers      & (MOD_ALT | MOD_CONTROL | MOD_SHIFT | MOD_WIN)) | MOD_NOREPEAT;
    const UINT modCycle     = (settings.hkCycleProfile.modifiers    & (MOD_ALT | MOD_CONTROL | MOD_SHIFT | MOD_WIN)) | MOD_NOREPEAT;

    registeredCrosshair_ = RegisterHotKey(hwnd_, static_cast<int>(HotkeyAction::ToggleCrosshair), modCrosshair, settings.hkToggleCrosshair.vk) != 0;
    registeredGear_      = RegisterHotKey(hwnd_, static_cast<int>(HotkeyAction::ToggleGear),      modGear,      settings.hkToggleGear.vk) != 0;
    registeredCycle_     = RegisterHotKey(hwnd_, static_cast<int>(HotkeyAction::CycleProfile),    modCycle,     settings.hkCycleProfile.vk) != 0;

    return registeredCrosshair_ && registeredGear_ && registeredCycle_;
}

void HotkeyManager::UnregisterAll() {
    if (!hwnd_) return;
    if (registeredCrosshair_) {
        UnregisterHotKey(hwnd_, static_cast<int>(HotkeyAction::ToggleCrosshair));
        registeredCrosshair_ = false;
    }
    if (registeredGear_) {
        UnregisterHotKey(hwnd_, static_cast<int>(HotkeyAction::ToggleGear));
        registeredGear_ = false;
    }
    if (registeredCycle_) {
        UnregisterHotKey(hwnd_, static_cast<int>(HotkeyAction::CycleProfile));
        registeredCycle_ = false;
    }
    hwnd_ = nullptr;
}

} // namespace rz
