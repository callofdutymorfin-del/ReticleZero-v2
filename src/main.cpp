#include "core/CrosshairConfig.h"
#include "core/ConfigManager.h"
#include "core/MonitorManager.h"
#include "core/HotkeyManager.h"
#include "core/StartupManager.h"
#include "core/HardwareMonitor.h"
#include "core/Cs2GsiConfig.h"
#include "core/Cs2GsiServer.h"
#include "render/D2DContext.h"
#include "ui/OverlayWindow.h"
#include "ui/GearWindow.h"
#include "ui/HudWindow.h"
#include "ui/SettingsPanel.h"
#include "ui/TrayManager.h"

#include <windows.h>
#include <objbase.h>
#include <memory>

namespace {

constexpr wchar_t kControllerClassName[] = L"ReticleZeroController";
constexpr wchar_t kSingleInstanceMutex[] = L"Global\\ReticleZero_SingleInstance_Mutex";
constexpr wchar_t kShowSettingsMsgName[] = L"ReticleZero_ShowSettingsPanel_Msg";
constexpr UINT WM_TELEMETRY_UPDATED      = WM_APP + 202;
constexpr UINT WM_CS2_GSI_UPDATED        = WM_APP + 203;
constexpr UINT_PTR kTimerAutoSave        = 2001;
constexpr UINT_PTR kTimerTopMostGuard    = 2002;
constexpr UINT kAutoSaveDebounceMs       = 300;

UINT gShowSettingsMessage = 0;

struct AppController {
    HINSTANCE hInstance = nullptr;
    HWND controllerHwnd = nullptr;

    rz::D2DContext d2d;
    rz::ConfigManager configManager;
    rz::MonitorManager monitorManager;
    rz::HotkeyManager hotkeyManager;
    rz::HardwareMonitor hardwareMonitor;
    rz::Cs2GsiServer cs2GsiServer;
    rz::TrayManager trayManager;
    rz::AppSettings settings;
    rz::Cs2AutoSetupStatus cs2Setup;

    std::unique_ptr<rz::OverlayWindow> overlay;
    std::unique_ptr<rz::GearWindow> gear;
    std::unique_ptr<rz::HudWindow> hud;
    std::unique_ptr<rz::SettingsPanel> panel;

    bool dirtyConfig = false;

    void ScheduleAutoSave() {
        dirtyConfig = true;
        if (controllerHwnd) {
            SetTimer(controllerHwnd, kTimerAutoSave, kAutoSaveDebounceMs, nullptr);
        }
    }

    void FlushAutoSave() {
        if (dirtyConfig) {
            configManager.Save(settings);
            dirtyConfig = false;
        }
    }

    void RunSilentCs2AutoSetup() {
        cs2Setup = rz::Cs2GsiConfig::EnsureAutoInstalled();
        if (panel) {
            panel->UpdateCs2Status(cs2Setup, cs2GsiServer.GetState());
        }
    }

    void ApplyOverlayState() {
        if (!overlay) return;

        const rz::Cs2LiveState live = cs2GsiServer.GetState();
        const bool scopedHidden = (settings.mode == rz::CrosshairMode::Pro) &&
                                  settings.cs2HideWhenScoped &&
                                  live.connected &&
                                  live.isScoped;
        const bool shouldShow = settings.crosshairVisible && !scopedHidden;

        overlay->SetVisible(shouldShow);
        if (shouldShow) {
            // While Settings Panel is open in Pro Mode, preview the weapon being edited;
            // once closed, follow live CS2 GSI active weapon instantly.
            const bool previewSelected = (panel && panel->IsVisible());
            const auto& activeCfg = settings.ResolveRenderConfig(live.normalizedWeapon, previewSelected);
            overlay->Redraw(activeCfg);
            overlay->EnsureTopMost();
        }
    }

    void ApplyGearState() {
        if (!gear) return;
        const auto& mon = monitorManager.ResolveTargetMonitor(settings.targetMonitorDevice);
        gear->UpdatePlacement(mon, settings.gearCorner, settings.gearIdleOpacity);
        gear->SetVisible(settings.gearVisible);
        if (panel && panel->IsVisible()) {
            panel->ReanchorToCorner(gear->GetScreenRect(), mon);
        }
        ApplyHudState();
    }

    void ApplyHudState() {
        settings.hud.Clamp();
        hardwareMonitor.Configure(
            settings.hud.showFps,
            settings.hud.showCpuTemp,
            settings.hud.showGpuTemp,
            settings.hud.refreshIntervalMs
        );
        if (!hud) return;
        const auto& mon = monitorManager.ResolveTargetMonitor(settings.targetMonitorDevice);
        hud->UpdatePlacement(mon, settings.gearCorner, settings.gearVisible, settings.hud);
        hud->UpdateTelemetry(hardwareMonitor.GetLatest(), settings.hud);
    }

    void ResetAllSettings() {
        settings = rz::AppSettings::CreateDefaults();
        settings.launchAtStartup = false;
        rz::StartupManager::SetEnabled(false);
        hotkeyManager.RegisterAll(controllerHwnd, settings);
        HandleDisplayChange();
        if (panel) {
            panel->ClearHistory();
            panel->UpdateCs2Status(cs2Setup, cs2GsiServer.GetState());
            panel->Refresh();
        }
        FlushAutoSave();
        configManager.Save(settings);
    }

    void ShowSettingsPanel() {
        if (!panel || !gear) return;
        monitorManager.Refresh();
        const auto& mon = monitorManager.ResolveTargetMonitor(settings.targetMonitorDevice);
        panel->UpdateCs2Status(cs2Setup, cs2GsiServer.GetState());
        panel->ShowAnchoredTo(gear->GetScreenRect(), mon);
        gear->SetPanelOpen(true);
        ApplyOverlayState();
    }

    void ToggleSettingsPanel() {
        if (!panel || !gear) return;
        if (panel->IsVisible()) {
            panel->Hide();
            gear->SetPanelOpen(false);
        } else {
            ShowSettingsPanel();
        }
    }

    void HandleDisplayChange() {
        monitorManager.Refresh();
        const auto& mon = monitorManager.ResolveTargetMonitor(settings.targetMonitorDevice);
        if (overlay) {
            overlay->MoveToMonitor(mon);
            ApplyOverlayState();
        }
        if (gear) {
            gear->UpdatePlacement(mon, settings.gearCorner, settings.gearIdleOpacity);
            gear->SetVisible(settings.gearVisible);
        }
        ApplyHudState();
        if (panel && panel->IsVisible()) {
            panel->ShowAnchoredTo(gear->GetScreenRect(), mon);
        }
    }

    void CycleNextProfile() {
        if (settings.profiles.size() <= 1) return;
        settings.activeProfileIndex = (settings.activeProfileIndex + 1) % static_cast<int>(settings.profiles.size());
        ApplyOverlayState();
        if (panel) panel->Refresh();
        ScheduleAutoSave();
    }
};

LRESULT CALLBACK ControllerWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    AppController* app = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        app = static_cast<AppController*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(app));
    } else {
        app = reinterpret_cast<AppController*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }

    if (!app) {
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    // Second launch activation: open the Settings Panel of the already-running instance
    if (gShowSettingsMessage != 0 && msg == gShowSettingsMessage) {
        app->ShowSettingsPanel();
        return 0;
    }

    switch (msg) {
        case WM_TELEMETRY_UPDATED: {
            if (app->hud) {
                app->hud->UpdateTelemetry(app->hardwareMonitor.GetLatest(), app->settings.hud);
            }
            return 0;
        }

        case WM_CS2_GSI_UPDATED: {
            const rz::Cs2LiveState live = app->cs2GsiServer.GetState();
            if (app->panel) {
                app->panel->UpdateCs2Status(app->cs2Setup, live);
            }
            app->ApplyOverlayState();
            return 0;
        }

        case WM_HOTKEY: {
            const auto action = static_cast<rz::HotkeyAction>(wParam);
            if (action == rz::HotkeyAction::ToggleCrosshair) {
                app->settings.crosshairVisible = !app->settings.crosshairVisible;
                app->ApplyOverlayState();
                if (app->panel) app->panel->Refresh();
                app->ScheduleAutoSave();
            } else if (action == rz::HotkeyAction::ToggleGear) {
                app->settings.gearVisible = !app->settings.gearVisible;
                app->ApplyGearState();
                if (app->panel) app->panel->Refresh();
                app->ScheduleAutoSave();
            } else if (action == rz::HotkeyAction::CycleProfile) {
                app->CycleNextProfile();
            }
            return 0;
        }

        case rz::WM_TRAY_CALLBACK: {
            if (lParam == WM_RBUTTONUP) {
                app->trayManager.ShowContextMenu(app->settings.crosshairVisible, app->settings.gearVisible);
            } else if (lParam == WM_LBUTTONDBLCLK) {
                app->ToggleSettingsPanel();
            }
            return 0;
        }

        case WM_COMMAND: {
            switch (LOWORD(wParam)) {
                case rz::IDM_TRAY_TOGGLE_CROSSHAIR:
                    app->settings.crosshairVisible = !app->settings.crosshairVisible;
                    app->ApplyOverlayState();
                    app->ScheduleAutoSave();
                    break;
                case rz::IDM_TRAY_OPEN_SETTINGS:
                    app->ToggleSettingsPanel();
                    break;
                case rz::IDM_TRAY_TOGGLE_GEAR:
                    app->settings.gearVisible = !app->settings.gearVisible;
                    app->ApplyGearState();
                    app->ScheduleAutoSave();
                    break;
                case rz::IDM_TRAY_EXIT:
                    PostQuitMessage(0);
                    break;
            }
            return 0;
        }

        case WM_DISPLAYCHANGE:
        case WM_DPICHANGED: {
            app->HandleDisplayChange();
            return 0;
        }

        case WM_TIMER: {
            if (wParam == kTimerAutoSave) {
                KillTimer(hwnd, kTimerAutoSave);
                app->FlushAutoSave();
                return 0;
            }
            if (wParam == kTimerTopMostGuard) {
                if (app->overlay) app->overlay->EnsureTopMost();
                if (app->hud) app->hud->EnsureTopMost();
                if (app->gear && (!app->panel || !app->panel->IsVisible())) app->gear->EnsureTopMost();
                return 0;
            }
            break;
        }

        case WM_CLOSE:
            app->dirtyConfig = true;
            app->FlushAutoSave();
            DestroyWindow(hwnd);
            return 0;

        case WM_ENDSESSION:
            if (wParam) {
                app->dirtyConfig = true;
                app->FlushAutoSave();
            }
            return 0;

        case WM_DESTROY:
            app->dirtyConfig = true;
            app->FlushAutoSave();
            PostQuitMessage(0);
            return 0;
    }

    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

} // namespace

int WINAPI wWinMain(_In_ HINSTANCE hInstance, _In_opt_ HINSTANCE, _In_ LPWSTR, _In_ int) {
    gShowSettingsMessage = RegisterWindowMessageW(kShowSettingsMsgName);

    // Single-Instance Guard: if already running, bring up the existing instance's Settings Panel
    HANDLE singleMutex = CreateMutexW(nullptr, TRUE, kSingleInstanceMutex);
    if (!singleMutex || GetLastError() == ERROR_ALREADY_EXISTS) {
        if (HWND existing = FindWindowW(kControllerClassName, nullptr)) {
            PostMessageW(existing, gShowSettingsMessage, 0, 0);
        }
        if (singleMutex) CloseHandle(singleMutex);
        return 0;
    }

    // Per-Monitor V2 DPI Awareness before creating any HWND
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    const HRESULT comHr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    if (FAILED(comHr)) {
        CloseHandle(singleMutex);
        return 1;
    }

    {
        AppController app;
        app.hInstance = hInstance;

        if (!app.d2d.Initialize()) {
            CoUninitialize();
            CloseHandle(singleMutex);
            return 1;
        }

        app.settings = app.configManager.Load();
        app.settings.launchAtStartup = rz::StartupManager::IsEnabled();
        app.monitorManager.Refresh();
        const auto& activeMonitor = app.monitorManager.ResolveTargetMonitor(app.settings.targetMonitorDevice);

        // Silent Zero-Configuration CS2 GSI Auto-Setup on startup
        app.cs2Setup = rz::Cs2GsiConfig::EnsureAutoInstalled();

        WNDCLASSEXW wc{};
        wc.cbSize        = sizeof(wc);
        wc.lpfnWndProc   = ControllerWndProc;
        wc.hInstance     = hInstance;
        wc.lpszClassName = kControllerClassName;
        RegisterClassExW(&wc);

        app.controllerHwnd = CreateWindowExW(
            0, kControllerClassName, L"ReticleZeroHost", WS_POPUP,
            0, 0, 0, 0, nullptr, nullptr, hInstance, &app
        );

        app.overlay = std::make_unique<rz::OverlayWindow>(app.d2d);
        app.gear    = std::make_unique<rz::GearWindow>(app.d2d);
        app.hud     = std::make_unique<rz::HudWindow>(app.d2d);

        rz::SettingsCallbacks cbs;
        cbs.onConfigChanged = [&app]() {
            app.ApplyOverlayState();
            app.ScheduleAutoSave();
        };
        cbs.onSaveExplicitRequested = [&app]() {
            app.dirtyConfig = true;
            app.FlushAutoSave();
        };
        cbs.onModeChanged = [&app]() {
            if (app.settings.mode == rz::CrosshairMode::Pro) {
                app.RunSilentCs2AutoSetup();
            }
            app.ApplyOverlayState();
            app.ScheduleAutoSave();
        };
        cbs.onLanguageChanged = [&app]() {
            app.dirtyConfig = true;
            app.FlushAutoSave();
            if (app.panel) app.panel->Refresh();
        };
        cbs.onManualCs2FolderRequested = [&app]() {
            if (!app.panel) return;
            std::wstring picked;
            app.panel->SetModalDialogActive(true);
            const bool ok = rz::Cs2GsiConfig::PickCs2FolderDialog(app.panel->Handle(), picked);
            app.panel->SetModalDialogActive(false);
            if (ok && !picked.empty()) {
                app.cs2Setup = rz::Cs2GsiConfig::InstallToUserFolder(picked);
                app.panel->UpdateCs2Status(app.cs2Setup, app.cs2GsiServer.GetState());
            }
            SetForegroundWindow(app.panel->Handle());
        };
        cbs.onMonitorChanged = [&app]() {
            app.HandleDisplayChange();
            app.ScheduleAutoSave();
        };
        cbs.onHotkeysChanged = [&app]() {
            app.hotkeyManager.RegisterAll(app.controllerHwnd, app.settings);
            app.ScheduleAutoSave();
        };
        cbs.onGearSettingsChanged = [&app]() {
            app.ApplyGearState();
            app.ScheduleAutoSave();
        };
        cbs.onHudSettingsChanged = [&app]() {
            app.ApplyHudState();
            app.ScheduleAutoSave();
        };
        cbs.onStartupChanged = [&app](bool enabled) {
            rz::StartupManager::SetEnabled(enabled);
            app.ScheduleAutoSave();
        };
        cbs.onResetAllRequested = [&app]() {
            app.ResetAllSettings();
        };
        cbs.onPanelClosed = [&app]() {
            if (app.gear) app.gear->SetPanelOpen(false);
            app.FlushAutoSave();
            app.ApplyOverlayState();
        };
        cbs.onExitRequested = [&app]() {
            app.dirtyConfig = true;
            app.FlushAutoSave();
            PostQuitMessage(0);
        };

        app.panel = std::make_unique<rz::SettingsPanel>(app.d2d, app.settings, app.monitorManager, std::move(cbs));

        if (!app.controllerHwnd ||
            !app.overlay->Create(hInstance, activeMonitor) ||
            !app.gear->Create(hInstance, activeMonitor, [&app]() { app.ToggleSettingsPanel(); }) ||
            !app.hud->Create(hInstance, activeMonitor) ||
            !app.panel->Create(hInstance)) {
            if (app.controllerHwnd) DestroyWindow(app.controllerHwnd);
            CoUninitialize();
            CloseHandle(singleMutex);
            return 1;
        }

        app.panel->UpdateCs2Status(app.cs2Setup, app.cs2GsiServer.GetState());
        app.trayManager.Initialize(app.controllerHwnd);
        app.hotkeyManager.RegisterAll(app.controllerHwnd, app.settings);

        // Background hardware telemetry thread
        app.hardwareMonitor.Start([hwnd = app.controllerHwnd](const rz::TelemetrySnapshot&) {
            if (hwnd) {
                PostMessageW(hwnd, WM_TELEMETRY_UPDATED, 0, 0);
            }
        });

        // Background WinSock2 CS2 GSI listener on 127.0.0.1:59873 (VAC-safe external HTTP POST)
        app.cs2GsiServer.Start([hwnd = app.controllerHwnd](const rz::Cs2LiveState&) {
            if (hwnd) {
                PostMessageW(hwnd, WM_CS2_GSI_UPDATED, 0, 0);
            }
        }, rz::Cs2GsiServer::kDefaultPort);

        app.ApplyOverlayState();
        app.ApplyGearState();
        app.ApplyHudState();

        SetTimer(app.controllerHwnd, kTimerTopMostGuard, 2000, nullptr);

        MSG msg{};
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }

        KillTimer(app.controllerHwnd, kTimerAutoSave);
        KillTimer(app.controllerHwnd, kTimerTopMostGuard);
        app.cs2GsiServer.Stop();
        app.hardwareMonitor.Stop();
        app.FlushAutoSave();

        app.hotkeyManager.UnregisterAll();
        app.trayManager.Shutdown();
        app.panel->Destroy();
        app.hud->Destroy();
        app.gear->Destroy();
        app.overlay->Destroy();
        DestroyWindow(app.controllerHwnd);
    }

    CoUninitialize();
    CloseHandle(singleMutex);
    return 0;
}
