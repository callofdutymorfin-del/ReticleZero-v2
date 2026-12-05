#include "StartupManager.h"

#include <windows.h>
#include <string>

namespace rz {

namespace {
constexpr wchar_t kRunSubKey[]   = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t kValueName[]   = L"ReticleZero";

std::wstring GetQuotedExecutablePath() {
    wchar_t buf[MAX_PATH * 4]{};
    DWORD len = GetModuleFileNameW(nullptr, buf, static_cast<DWORD>(std::size(buf)));
    if (len == 0 || len >= std::size(buf)) {
        return {};
    }
    return L"\"" + std::wstring(buf, len) + L"\"";
}
} // namespace

bool StartupManager::IsEnabled() {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunSubKey, 0, KEY_READ, &key) != ERROR_SUCCESS) {
        return false;
    }
    DWORD type = 0;
    DWORD size = 0;
    const LONG rc = RegQueryValueExW(key, kValueName, nullptr, &type, nullptr, &size);
    RegCloseKey(key);
    return (rc == ERROR_SUCCESS && type == REG_SZ && size > sizeof(wchar_t));
}

bool StartupManager::SetEnabled(bool enable) {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunSubKey, 0, KEY_SET_VALUE, &key) != ERROR_SUCCESS) {
        return false;
    }

    LONG rc = ERROR_SUCCESS;
    if (enable) {
        const std::wstring exeCmd = GetQuotedExecutablePath();
        if (exeCmd.empty()) {
            RegCloseKey(key);
            return false;
        }
        const DWORD bytes = static_cast<DWORD>((exeCmd.size() + 1) * sizeof(wchar_t));
        rc = RegSetValueExW(key, kValueName, 0, REG_SZ, reinterpret_cast<const BYTE*>(exeCmd.c_str()), bytes);
    } else {
        rc = RegDeleteValueW(key, kValueName);
        if (rc == ERROR_FILE_NOT_FOUND) {
            rc = ERROR_SUCCESS;
        }
    }

    RegCloseKey(key);
    return rc == ERROR_SUCCESS;
}

} // namespace rz
