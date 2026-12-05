#pragma once

namespace rz {

// Manages Launch at Windows Startup via HKCU\Software\Microsoft\Windows\CurrentVersion\Run.
// Zero admin privileges required.
class StartupManager {
public:
    static bool IsEnabled();
    static bool SetEnabled(bool enable);
};

} // namespace rz
