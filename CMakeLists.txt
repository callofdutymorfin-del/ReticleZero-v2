cmake_minimum_required(VERSION 3.20)
project(ReticleZero VERSION 1.3.0 LANGUAGES CXX)

# Enforce C++20 without compiler-specific extensions
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Force static MSVC C/C++ runtime (/MT in Release, /MTd in Debug)
# Zero Visual C++ Redistributable dependency on target Windows 10/11 machines.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

set(SOURCES
    src/main.cpp
    src/core/ConfigManager.cpp
    src/core/MonitorManager.cpp
    src/core/HotkeyManager.cpp
    src/core/StartupManager.cpp
    src/core/HardwareMonitor.cpp
    src/core/Cs2GsiConfig.cpp
    src/core/Cs2GsiServer.cpp
    src/render/CrosshairRenderer.cpp
    src/render/GearRenderer.cpp
    src/ui/OverlayWindow.cpp
    src/ui/GearWindow.cpp
    src/ui/HudWindow.cpp
    src/ui/SettingsPanel.cpp
    src/ui/TrayManager.cpp
    resources/app.rc
)

set(HEADERS
    src/core/CrosshairConfig.h
    src/core/Localization.h
    src/core/ConfigManager.h
    src/core/MonitorManager.h
    src/core/HotkeyManager.h
    src/core/StartupManager.h
    src/core/HardwareMonitor.h
    src/core/Cs2GsiConfig.h
    src/core/Cs2GsiServer.h
    src/render/D2DContext.h
    src/render/LayeredSurface.h
    src/render/CrosshairRenderer.h
    src/render/GearRenderer.h
    src/ui/OverlayWindow.h
    src/ui/GearWindow.h
    src/ui/HudWindow.h
    src/ui/SettingsPanel.h
    src/ui/TrayManager.h
)

# WIN32 creates a pure GUI subsystem executable (wWinMain entry point, no console window)
add_executable(ReticleZero WIN32 ${SOURCES} ${HEADERS})

target_include_directories(ReticleZero PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)

target_compile_definitions(ReticleZero PRIVATE
    UNICODE
    _UNICODE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    WINVER=0x0A00
    _WIN32_WINNT=0x0A00
)

if(MSVC)
    target_compile_options(ReticleZero PRIVATE
        /W4
        /permissive-
        /Zc:__cplusplus
        /utf-8
        $<$<CONFIG:Release>:/O2 /GL /Gy /Oi>
    )
    target_link_options(ReticleZero PRIVATE
        $<$<CONFIG:Release>:/LTCG /OPT:REF /OPT:ICF>
        /MANIFEST:NO
    )
endif()

# Native Windows SDK system libraries only (zero third-party runtime dependencies)
target_link_libraries(ReticleZero PRIVATE
    d2d1.lib
    dwrite.lib
    windowscodecs.lib
    user32.lib
    gdi32.lib
    shell32.lib
    comdlg32.lib
    ole32.lib
    oleaut32.lib
    wbemuuid.lib
    advapi32.lib
    shcore.lib
    dwmapi.lib
    ws2_32.lib
)
