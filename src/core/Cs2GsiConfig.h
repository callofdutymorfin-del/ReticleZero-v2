#pragma once

#include <windows.h>
#include <string>

namespace rz {

struct Cs2AutoSetupStatus {
    bool cfgInstalled = false;
    bool autoDetected = false;
    bool newlyInstalledOrUpdated = false;
    bool cs2RunningWhenInstalled = false;
    std::wstring cfgFilePath;
    std::wstring statusMessage;
};

// Zero-configuration CS2 Game State Integration installer:
// 1. Reads Steam path from HKCU / HKLM registry
// 2. Parses <SteamPath>\steamapps\libraryfolders.vdf across all drives
// 3. Locates steamapps\common\Counter-Strike Global Offensive\game\csgo\cfg
// 4. Writes gamestate_integration_crosshair.cfg automatically if missing or outdated
class Cs2GsiConfig {
public:
    static std::string GetCanonicalConfigContent();

    // Silent auto-detection + auto-installation (never prompts the user)
    static Cs2AutoSetupStatus EnsureAutoInstalled();

    // Manual folder fallback (only needed if Steam is portable/non-standard)
    static Cs2AutoSetupStatus InstallToUserFolder(const std::wstring& selectedFolder);

    // Opens a native Windows folder picker (IFileOpenDialog FOS_PICKFOLDERS)
    static bool PickCs2FolderDialog(HWND owner, std::wstring& outFolder);

    // Safe read-only check whether cs2.exe is currently running (no OpenProcess)
    static bool IsCs2ProcessRunning();
};

} // namespace rz
