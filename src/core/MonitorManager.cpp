#include "MonitorManager.h"

#include <shellscalingapi.h>
#include <algorithm>

namespace rz {

namespace {

BOOL CALLBACK EnumMonitorsProc(HMONITOR hMonitor, HDC, LPRECT, LPARAM lParam) {
    auto* list = reinterpret_cast<std::vector<MonitorInfo>*>(lParam);
    if (!list) return FALSE;

    MONITORINFOEXW mi{};
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(hMonitor, &mi)) {
        return TRUE;
    }

    UINT dpiX = 96;
    UINT dpiY = 96;
    if (FAILED(GetDpiForMonitor(hMonitor, MDT_EFFECTIVE_DPI, &dpiX, &dpiY))) {
        dpiX = 96;
    }

    MonitorInfo info;
    info.handle     = hMonitor;
    info.bounds     = mi.rcMonitor;
    info.workArea   = mi.rcWork;
    info.dpi        = (dpiX > 0) ? dpiX : 96;
    info.isPrimary  = (mi.dwFlags & MONITORINFOF_PRIMARY) != 0;
    info.deviceName = mi.szDevice;

    const int w = info.Width();
    const int h = info.Height();
    const int idx = static_cast<int>(list->size()) + 1;
    info.displayLabel = L"Display " + std::to_wstring(idx) +
                        L" (" + std::to_wstring(w) + L"x" + std::to_wstring(h) + L")" +
                        (info.isPrimary ? L" [Primary]" : L"");

    list->push_back(std::move(info));
    return TRUE;
}

} // namespace

void MonitorManager::Refresh() {
    monitors_.clear();
    EnumDisplayMonitors(nullptr, nullptr, EnumMonitorsProc, reinterpret_cast<LPARAM>(&monitors_));

    // Keep primary display first for intuitive UI ordering
    std::stable_sort(monitors_.begin(), monitors_.end(), [](const MonitorInfo& a, const MonitorInfo& b) {
        return a.isPrimary && !b.isPrimary;
    });

    // Recompute clean 1-based display labels after sorting
    for (size_t i = 0; i < monitors_.size(); ++i) {
        auto& m = monitors_[i];
        m.displayLabel = L"Display " + std::to_wstring(i + 1) +
                         L" (" + std::to_wstring(m.Width()) + L"x" + std::to_wstring(m.Height()) + L")" +
                         (m.isPrimary ? L" [Primary]" : L"");
    }

    fallbackPrimary_.bounds = { 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN) };
    fallbackPrimary_.workArea = fallbackPrimary_.bounds;
    fallbackPrimary_.dpi = 96;
    fallbackPrimary_.isPrimary = true;
    fallbackPrimary_.deviceName = L"\\\\.\\DISPLAY1";
    fallbackPrimary_.displayLabel = L"Display 1 [Primary]";
}

const MonitorInfo& MonitorManager::ResolveTargetMonitor(const std::wstring& deviceName) const {
    if (monitors_.empty()) {
        return fallbackPrimary_;
    }
    if (!deviceName.empty()) {
        for (const auto& m : monitors_) {
            if (m.deviceName == deviceName) {
                return m;
            }
        }
    }
    for (const auto& m : monitors_) {
        if (m.isPrimary) return m;
    }
    return monitors_.front();
}

int MonitorManager::FindIndexByDevice(const std::wstring& deviceName) const {
    if (monitors_.empty()) return 0;
    for (size_t i = 0; i < monitors_.size(); ++i) {
        if (monitors_[i].deviceName == deviceName) {
            return static_cast<int>(i);
        }
    }
    return 0;
}

} // namespace rz
