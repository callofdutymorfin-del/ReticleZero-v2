#pragma once

#include <windows.h>
#include <string>
#include <vector>

namespace rz {

struct MonitorInfo {
    HMONITOR handle = nullptr;
    RECT bounds{};
    RECT workArea{};
    UINT dpi = 96;
    bool isPrimary = false;
    std::wstring deviceName;
    std::wstring displayLabel;

    int Width() const noexcept { return bounds.right - bounds.left; }
    int Height() const noexcept { return bounds.bottom - bounds.top; }
    float DpiScale() const noexcept { return static_cast<float>(dpi) / 96.0f; }
};

class MonitorManager {
public:
    void Refresh();
    const std::vector<MonitorInfo>& GetMonitors() const noexcept { return monitors_; }

    // Finds monitor by device name; gracefully falls back to primary monitor if disconnected.
    const MonitorInfo& ResolveTargetMonitor(const std::wstring& deviceName) const;

    // Index helper for UI dropdowns
    int FindIndexByDevice(const std::wstring& deviceName) const;

private:
    std::vector<MonitorInfo> monitors_;
    MonitorInfo fallbackPrimary_;
};

} // namespace rz
