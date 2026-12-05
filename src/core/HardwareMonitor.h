#pragma once

#include <windows.h>
#include <atomic>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <optional>
#include <thread>

namespace rz {

struct TelemetrySnapshot {
    std::optional<int> fps;
    std::optional<int> cpuTempC;
    std::optional<int> gpuTempC;
};

// Zero-injection, anti-cheat-safe background hardware telemetry service.
// - GPU Temp: dynamically loaded nvml.dll (graceful N/A fallback on AMD/Intel or missing DLL)
// - CPU Temp: native Windows WMI thermal zone query on background thread (graceful N/A when restricted)
// - FPS: DWM composition frame rate estimation via DwmGetCompositionTimingInfo (no game hooks)
class HardwareMonitor {
public:
    using SnapshotCallback = std::function<void(const TelemetrySnapshot&)>;

    HardwareMonitor() = default;
    ~HardwareMonitor();

    HardwareMonitor(const HardwareMonitor&) = delete;
    HardwareMonitor& operator=(const HardwareMonitor&) = delete;

    void Start(SnapshotCallback callback);
    void Stop();

    // Controls active polling; sleeps indefinitely when all metrics are disabled (0% CPU)
    void Configure(bool wantFps, bool wantCpuTemp, bool wantGpuTemp, int intervalMs);

    TelemetrySnapshot GetLatest() const;

private:
    void WorkerLoop();
    std::optional<int> QueryFpsDwm();
    std::optional<int> QueryGpuTempNvml();
    std::optional<int> QueryCpuTempWmi();

    void TryInitNvml();
    void ShutdownNvml();
    void TryInitWmi();
    void ShutdownWmi();

    SnapshotCallback callback_;
    std::thread worker_;
    mutable std::mutex mutex_;
    std::condition_variable cv_;

    bool running_       = false;
    bool wantFps_       = false;
    bool wantCpuTemp_   = false;
    bool wantGpuTemp_   = false;
    int intervalMs_     = 1000;
    TelemetrySnapshot latest_{};

    // DWM FPS tracking state (worker-thread owned)
    UINT64 prevFramesComplete_ = 0;
    LARGE_INTEGER prevQpc_{};
    LARGE_INTEGER qpcFreq_{};
    bool hasDwmBaseline_ = false;

    // Dynamic NVML handles (worker-thread owned)
    bool nvmlAttempted_ = false;
    bool nvmlAvailable_ = false;
    HMODULE nvmlModule_ = nullptr;
    void* nvmlDevice0_  = nullptr;

    // WMI COM interfaces (worker-thread owned, MTA COM)
    bool wmiAttempted_ = false;
    void* wmiLocator_  = nullptr;
    void* wmiAcpiSvc_  = nullptr;
    void* wmiCimv2Svc_ = nullptr;
};

} // namespace rz
