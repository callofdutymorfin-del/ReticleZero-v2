#pragma once

#include "CrosshairConfig.h"
#include <string>

namespace rz {

// Portable JSON configuration persistence stored alongside ReticleZero.exe (config.json),
// automatically falling back to %AppData%\CrosshairOverlay\config.json if the .exe directory is read-only.
// Self-contained zero-dependency UTF-8 JSON parser and atomic file writer.
class ConfigManager {
public:
    ConfigManager();

    // Returns the active writable path to config.json (portable .exe folder or %AppData% fallback)
    const std::wstring& GetConfigPath() const noexcept { return configPath_; }

    // Loads config.json immediately on startup; checks primary path then %AppData% fallback.
    // Falls back cleanly to factory defaults if missing or corrupted.
    AppSettings Load() const;

    // Atomically writes config.json via temp file + MoveFileExW.
    // Automatically falls back to %AppData%\CrosshairOverlay\config.json if primary folder is read-only.
    bool Save(const AppSettings& settings) const;

    // UTF-8 / UTF-16 helpers
    static std::string WideToUtf8(const std::wstring& wide);
    static std::wstring Utf8ToWide(const std::string& utf8);

private:
    static bool IsDirectoryWritable(const std::wstring& dirPath);
    static std::wstring GetAppDataConfigPath();
    static bool WriteAtomicToPath(const std::wstring& targetPath, const std::string& payload);
    static bool ReadFileUtf8(const std::wstring& path, std::string& outContent);

    std::wstring primaryConfigPath_;
    std::wstring fallbackConfigPath_;
    mutable std::wstring configPath_;
};

} // namespace rz
