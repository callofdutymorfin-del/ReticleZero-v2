#include "HardwareMonitor.h"

#include <dwmapi.h>
#include <comdef.h>
#include <wbemidl.h>
#include <algorithm>
#include <chrono>
#include <cmath>

namespace rz {

namespace {

// Minimal NVML ABI signatures resolved dynamically via GetProcAddress (zero link dependency)
constexpr int kNvmlSuccess        = 0;
constexpr unsigned int kNvmlTempGpu = 0;

using NvmlInitV2Fn             = int (*)(void);
using NvmlShutdownFn           = int (*)(void);
using NvmlDeviceGetByIndexV2Fn = int (*)(unsigned int, void**);
using NvmlDeviceGetTempFn      = int (*)(void*, unsigned int, unsigned int*);

NvmlShutdownFn gNvmlShutdown = nullptr;
NvmlDeviceGetTempFn gNvmlGetTemp = nullptr;

std::optional<int> QuerySingleWmiScalar(IWbemServices* svc, const wchar_t* query, const wchar_t* prop, bool tenthsOfKelvin) {
    if (!svc) return std::nullopt;

    IEnumWbemClassObject* enumerator = nullptr;
    BSTR lang = SysAllocString(L"WQL");
    BSTR qStr = SysAllocString(query);
    HRESULT hr = svc->ExecQuery(
        lang,
        qStr,
        WBEM_FLAG_FORWARD_ONLY | WBEM_FLAG_RETURN_IMMEDIATELY,
        nullptr,
        &enumerator
    );
    SysFreeString(lang);
    SysFreeString(qStr);

    if (FAILED(hr) || !enumerator) {
        return std::nullopt;
    }

    IWbemClassObject* obj = nullptr;
    ULONG returned = 0;
    std::optional<int> bestCelsius;

    while (SUCCEEDED(enumerator->Next(150, 1, &obj, &returned)) && returned == 1 && obj) {
        VARIANT vtProp;
        VariantInit(&vtProp);
        if (SUCCEEDED(obj->Get(prop, 0, &vtProp, nullptr, nullptr))) {
            double rawVal = 0.0;
            bool validNum = false;
            if (vtProp.vt == VT_I4) { rawVal = static_cast<double>(vtProp.lVal); validNum = true; }
            else if (vtProp.vt == VT_UI4) { rawVal = static_cast<double>(vtProp.ulVal); validNum = true; }
            else if (vtProp.vt == VT_I2) { rawVal = static_cast<double>(vtProp.iVal); validNum = true; }
            else if (vtProp.vt == VT_UI2) { rawVal = static_cast<double>(vtProp.uiVal); validNum = true; }
            else if (vtProp.vt == VT_BSTR && vtProp.bstrVal) {
                rawVal = _wtof(vtProp.bstrVal);
                validNum = true;
            }

            if (validNum && rawVal > 0.0) {
                const double celsius = tenthsOfKelvin ? ((rawVal / 10.0) - 273.15) : (rawVal - 273.15);
                if (celsius >= 10.0 && celsius <= 120.0) {
                    const int rounded = static_cast<int>(std::round(celsius));
                    if (!bestCelsius.has_value() || rounded > *bestCelsius) {
                        bestCelsius = rounded;
                    }
                }
            }
        }
        VariantClear(&vtProp);
        obj->Release();
        obj = nullptr;
    }

    enumerator->Release();
    return bestCelsius;
}

} // namespace

HardwareMonitor::~HardwareMonitor() {
    Stop();
}

void HardwareMonitor::Start(SnapshotCallback callback) {
    Stop();
    {
        std::lock_guard<std::mutex> lock(mutex_);
        callback_ = std::move(callback);
        running_ = true;
    }
    worker_ = std::thread(&HardwareMonitor::WorkerLoop, this);
}

void HardwareMonitor::Stop() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!running_) return;
        running_ = false;
    }
    cv_.notify_all();
    if (worker_.joinable()) {
        worker_.join();
    }
}

void HardwareMonitor::Configure(bool wantFps, bool wantCpuTemp, bool wantGpuTemp, int intervalMs) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        wantFps_     = wantFps;
        wantCpuTemp_ = wantCpuTemp;
        wantGpuTemp_ = wantGpuTemp;
        intervalMs_  = (intervalMs <= 500) ? 500 : 1000;
    }
    cv_.notify_all();
}

TelemetrySnapshot HardwareMonitor::GetLatest() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return latest_;
}

void HardwareMonitor::TryInitNvml() {
    if (nvmlAttempted_) return;
    nvmlAttempted_ = true;

    nvmlModule_ = LoadLibraryW(L"nvml.dll");
    if (!nvmlModule_) {
        wchar_t pfPath[MAX_PATH]{};
        if (GetEnvironmentVariableW(L"ProgramFiles", pfPath, MAX_PATH) > 0) {
            std::wstring fallback = std::wstring(pfPath) + L"\\NVIDIA Corporation\\NVSMI\\nvml.dll";
            nvmlModule_ = LoadLibraryW(fallback.c_str());
        }
    }
    if (!nvmlModule_) return;

    auto initFn     = reinterpret_cast<NvmlInitV2Fn>(GetProcAddress(nvmlModule_, "nvmlInit_v2"));
    auto shutdownFn = reinterpret_cast<NvmlShutdownFn>(GetProcAddress(nvmlModule_, "nvmlShutdown"));
    auto getDevFn   = reinterpret_cast<NvmlDeviceGetByIndexV2Fn>(GetProcAddress(nvmlModule_, "nvmlDeviceGetHandleByIndex_v2"));
    auto getTempFn  = reinterpret_cast<NvmlDeviceGetTempFn>(GetProcAddress(nvmlModule_, "nvmlDeviceGetTemperature"));

    if (!initFn || !shutdownFn || !getDevFn || !getTempFn) {
        FreeLibrary(nvmlModule_);
        nvmlModule_ = nullptr;
        return;
    }

    if (initFn() != kNvmlSuccess) {
        FreeLibrary(nvmlModule_);
        nvmlModule_ = nullptr;
        return;
    }

    void* dev0 = nullptr;
    if (getDevFn(0, &dev0) != kNvmlSuccess || !dev0) {
        shutdownFn();
        FreeLibrary(nvmlModule_);
        nvmlModule_ = nullptr;
        return;
    }

    nvmlDevice0_   = dev0;
    gNvmlShutdown  = shutdownFn;
    gNvmlGetTemp   = getTempFn;
    nvmlAvailable_ = true;
}

void HardwareMonitor::ShutdownNvml() {
    if (nvmlAvailable_ && gNvmlShutdown) {
        gNvmlShutdown();
    }
    nvmlAvailable_ = false;
    nvmlDevice0_   = nullptr;
    gNvmlShutdown  = nullptr;
    gNvmlGetTemp   = nullptr;
    if (nvmlModule_) {
        FreeLibrary(nvmlModule_);
        nvmlModule_ = nullptr;
    }
    nvmlAttempted_ = false;
}

void HardwareMonitor::TryInitWmi() {
    if (wmiAttempted_) return;
    wmiAttempted_ = true;

    IWbemLocator* locator = nullptr;
    HRESULT hr = CoCreateInstance(
        CLSID_WbemLocator,
        nullptr,
        CLSCTX_INPROC_SERVER,
        IID_IWbemLocator,
        reinterpret_cast<void**>(&locator)
    );
    if (FAILED(hr) || !locator) return;
    wmiLocator_ = locator;

    auto connectNs = [&](const wchar_t* ns) -> IWbemServices* {
        IWbemServices* svc = nullptr;
        BSTR bstrNs = SysAllocString(ns);
        HRESULT connHr = locator->ConnectServer(bstrNs, nullptr, nullptr, nullptr, 0, nullptr, nullptr, &svc);
        SysFreeString(bstrNs);
        if (FAILED(connHr) || !svc) return nullptr;

        CoSetProxyBlanket(
            svc,
            RPC_C_AUTHN_WINNT,
            RPC_C_AUTHZ_NONE,
            nullptr,
            RPC_C_AUTHN_LEVEL_CALL,
            RPC_C_IMP_LEVEL_IMPERSONATE,
            nullptr,
            EOAC_NONE
        );
        return svc;
    };

    wmiAcpiSvc_  = connectNs(L"ROOT\\WMI");
    wmiCimv2Svc_ = connectNs(L"ROOT\\CIMV2");
}

void HardwareMonitor::ShutdownWmi() {
    if (wmiAcpiSvc_) {
        static_cast<IWbemServices*>(wmiAcpiSvc_)->Release();
        wmiAcpiSvc_ = nullptr;
    }
    if (wmiCimv2Svc_) {
        static_cast<IWbemServices*>(wmiCimv2Svc_)->Release();
        wmiCimv2Svc_ = nullptr;
    }
    if (wmiLocator_) {
        static_cast<IWbemLocator*>(wmiLocator_)->Release();
        wmiLocator_ = nullptr;
    }
    wmiAttempted_ = false;
}

std::optional<int> HardwareMonitor::QueryFpsDwm() {
    DWM_TIMING_INFO timing{};
    timing.cbSize = sizeof(timing);
    if (FAILED(DwmGetCompositionTimingInfo(nullptr, &timing))) {
        return std::nullopt;
    }

    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);

    if (!hasDwmBaseline_ || qpcFreq_.QuadPart <= 0) {
        prevFramesComplete_ = timing.cFramesDisplayed;
        prevQpc_ = now;
        hasDwmBaseline_ = true;
        if (timing.rateRefresh.uiDenominator > 0) {
            const double refresh = static_cast<double>(timing.rateRefresh.uiNumerator) /
                                   static_cast<double>(timing.rateRefresh.uiDenominator);
            return static_cast<int>(std::round(std::clamp(refresh, 1.0, 1000.0)));
        }
        return std::nullopt;
    }

    const double elapsedSec = static_cast<double>(now.QuadPart - prevQpc_.QuadPart) /
                              static_cast<double>(qpcFreq_.QuadPart);
    const UINT64 curFrames = timing.cFramesDisplayed;
    const UINT64 deltaFrames = (curFrames >= prevFramesComplete_) ? (curFrames - prevFramesComplete_) : 0;

    prevFramesComplete_ = curFrames;
    prevQpc_ = now;

    if (elapsedSec <= 0.05) {
        return std::nullopt;
    }

    int estimatedFps = static_cast<int>(std::round(static_cast<double>(deltaFrames) / elapsedSec));
    if (estimatedFps <= 0 && timing.rateRefresh.uiDenominator > 0) {
        estimatedFps = static_cast<int>(std::round(
            static_cast<double>(timing.rateRefresh.uiNumerator) /
            static_cast<double>(timing.rateRefresh.uiDenominator)
        ));
    }
    return std::clamp(estimatedFps, 1, 999);
}

std::optional<int> HardwareMonitor::QueryGpuTempNvml() {
    TryInitNvml();
    if (!nvmlAvailable_ || !nvmlDevice0_ || !gNvmlGetTemp) {
        return std::nullopt;
    }
    unsigned int temp = 0;
    if (gNvmlGetTemp(nvmlDevice0_, kNvmlTempGpu, &temp) == kNvmlSuccess && temp > 0 && temp < 130) {
        return static_cast<int>(temp);
    }
    return std::nullopt;
}

std::optional<int> HardwareMonitor::QueryCpuTempWmi() {
    TryInitWmi();
    if (auto acpi = QuerySingleWmiScalar(
            static_cast<IWbemServices*>(wmiAcpiSvc_),
            L"SELECT CurrentTemperature FROM MSAcpi_ThermalZoneTemperature",
            L"CurrentTemperature",
            true)) {
        return acpi;
    }
    return QuerySingleWmiScalar(
        static_cast<IWbemServices*>(wmiCimv2Svc_),
        L"SELECT Temperature FROM Win32_PerfFormattedData_Counters_ThermalZoneInformation",
        L"Temperature",
        false
    );
}

void HardwareMonitor::WorkerLoop() {
    const HRESULT comHr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    QueryPerformanceFrequency(&qpcFreq_);

    while (true) {
        bool wantFps = false;
        bool wantCpu = false;
        bool wantGpu = false;
        int intervalMs = 1000;
        SnapshotCallback cb;

        {
            std::unique_lock<std::mutex> lock(mutex_);
            cv_.wait(lock, [this]() {
                return !running_ || wantFps_ || wantCpuTemp_ || wantGpuTemp_;
            });
            if (!running_) break;

            wantFps    = wantFps_;
            wantCpu    = wantCpuTemp_;
            wantGpu    = wantGpuTemp_;
            intervalMs = intervalMs_;
            cb         = callback_;
        }

        TelemetrySnapshot snap{};
        if (wantFps) snap.fps      = QueryFpsDwm();
        if (wantCpu) snap.cpuTempC = QueryCpuTempWmi();
        if (wantGpu) snap.gpuTempC = QueryGpuTempNvml();

        {
            std::lock_guard<std::mutex> lock(mutex_);
            latest_ = snap;
        }
        if (cb) {
            cb(snap);
        }

        std::unique_lock<std::mutex> lock(mutex_);
        cv_.wait_for(lock, std::chrono::milliseconds(intervalMs), [this]() {
            return !running_;
        });
        if (!running_) break;
    }

    ShutdownWmi();
    ShutdownNvml();
    if (SUCCEEDED(comHr)) {
        CoUninitialize();
    }
}

} // namespace rz
