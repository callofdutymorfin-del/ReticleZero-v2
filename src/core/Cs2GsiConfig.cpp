#include "Cs2GsiConfig.h"

#include <shobjidl.h>
#include <tlhelp32.h>
#include <wrl/client.h>
#include <algorithm>
#include <cwctype>
#include <vector>

namespace rz {

namespace {

constexpr wchar_t kGsiFileName[] = L"gamestate_integration_crosshair.cfg";

bool DirectoryExists(const std::wstring& path) {
    const DWORD attrs = GetFileAttributesW(path.c_str());
    return (attrs != INVALID_FILE_ATTRIBUTES) && ((attrs & FILE_ATTRIBUTE_DIRECTORY) != 0);
}

std::wstring NormalizeSlashes(std::wstring path) {
    std::replace(path.begin(), path.end(), L'/', L'\\');
    while (path.size() > 3 && path.back() == L'\\') {
        path.pop_back();
    }
    return path;
}

std::wstring ReadRegistryString(HKEY root, const wchar_t* subKey, const wchar_t* valueName) {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(root, subKey, 0, KEY_QUERY_VALUE, &hKey) != ERROR_SUCCESS) {
        return {};
    }
    DWORD type = 0;
    DWORD byteSize = 0;
    std::wstring result;
    if (RegQueryValueExW(hKey, valueName, nullptr, &type, nullptr, &byteSize) == ERROR_SUCCESS &&
        (type == REG_SZ || type == REG_EXPAND_SZ) && byteSize >= sizeof(wchar_t)) {
        result.resize(byteSize / sizeof(wchar_t), L'\0');
        if (RegQueryValueExW(hKey, valueName, nullptr, &type, reinterpret_cast<LPBYTE>(result.data()), &byteSize) == ERROR_SUCCESS) {
            while (!result.empty() && result.back() == L'\0') {
                result.pop_back();
            }
        } else {
            result.clear();
        }
    }
    RegCloseKey(hKey);
    return NormalizeSlashes(result);
}

std::string ReadWholeFileUtf8(const std::wstring& path) {
    HANDLE hFile = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hFile == INVALID_HANDLE_VALUE) {
        return {};
    }
    LARGE_INTEGER sz{};
    if (!GetFileSizeEx(hFile, &sz) || sz.QuadPart <= 0 || sz.QuadPart > 2 * 1024 * 1024) {
        CloseHandle(hFile);
        return {};
    }
    std::string content(static_cast<size_t>(sz.QuadPart), '\0');
    DWORD bytesRead = 0;
    const BOOL ok = ReadFile(hFile, content.data(), static_cast<DWORD>(content.size()), &bytesRead, nullptr);
    CloseHandle(hFile);
    if (!ok) return {};
    content.resize(bytesRead);
    return content;
}

bool WriteWholeFileUtf8(const std::wstring& path, const std::string& content) {
    HANDLE hFile = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hFile == INVALID_HANDLE_VALUE) {
        return false;
    }
    DWORD written = 0;
    const BOOL ok = WriteFile(hFile, content.data(), static_cast<DWORD>(content.size()), &written, nullptr);
    FlushFileBuffers(hFile);
    CloseHandle(hFile);
    return ok && written == content.size();
}

std::wstring Utf8ToWideLocal(const std::string& utf8) {
    if (utf8.empty()) return {};
    int needed = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), static_cast<int>(utf8.size()), nullptr, 0);
    if (needed <= 0) return {};
    std::wstring out(static_cast<size_t>(needed), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), static_cast<int>(utf8.size()), out.data(), needed);
    return out;
}

std::string UnescapeVdfString(const std::string& raw) {
    std::string out;
    out.reserve(raw.size());
    for (size_t i = 0; i < raw.size(); ++i) {
        if (raw[i] == '\\' && i + 1 < raw.size() && raw[i + 1] == '\\') {
            out.push_back('\\');
            ++i;
        } else {
            out.push_back(raw[i]);
        }
    }
    return out;
}

// Parses Valve KeyValues <SteamPath>\steamapps\libraryfolders.vdf to collect all Steam library roots
std::vector<std::wstring> ParseSteamLibraryFolders(const std::wstring& steamRoot) {
    std::vector<std::wstring> libraries;
    auto pushUnique = [&](const std::wstring& p) {
        const std::wstring norm = NormalizeSlashes(p);
        if (norm.empty()) return;
        for (const auto& existing : libraries) {
            if (_wcsicmp(existing.c_str(), norm.c_str()) == 0) return;
        }
        libraries.push_back(norm);
    };

    pushUnique(steamRoot);

    const std::wstring vdfPath = steamRoot + L"\\steamapps\\libraryfolders.vdf";
    const std::string vdf = ReadWholeFileUtf8(vdfPath);
    if (vdf.empty()) {
        return libraries;
    }

    // Tokenize quoted strings in VDF: whenever key == "path" (or legacy numeric key followed by drive path), extract value
    std::vector<std::string> tokens;
    size_t pos = 0;
    while (pos < vdf.size()) {
        if (vdf[pos] == '"') {
            ++pos;
            std::string tok;
            while (pos < vdf.size() && vdf[pos] != '"') {
                if (vdf[pos] == '\\' && pos + 1 < vdf.size()) {
                    tok.push_back(vdf[pos]);
                    tok.push_back(vdf[pos + 1]);
                    pos += 2;
                } else {
                    tok.push_back(vdf[pos++]);
                }
            }
            if (pos < vdf.size() && vdf[pos] == '"') ++pos;
            tokens.push_back(std::move(tok));
        } else {
            ++pos;
        }
    }

    for (size_t i = 0; i + 1 < tokens.size(); ++i) {
        std::string keyLower = tokens[i];
        std::transform(keyLower.begin(), keyLower.end(), keyLower.begin(),
            [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (keyLower == "path") {
            const std::string unescaped = UnescapeVdfString(tokens[i + 1]);
            pushUnique(Utf8ToWideLocal(unescaped));
            ++i;
        }
    }

    return libraries;
}

std::wstring FindSteamInstallPath() {
    std::wstring path = ReadRegistryString(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath");
    if (!path.empty() && DirectoryExists(path)) return path;

    path = ReadRegistryString(HKEY_LOCAL_MACHINE, L"SOFTWARE\\WOW6432Node\\Valve\\Steam", L"InstallPath");
    if (!path.empty() && DirectoryExists(path)) return path;

    path = ReadRegistryString(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Valve\\Steam", L"InstallPath");
    if (!path.empty() && DirectoryExists(path)) return path;

    // Standard fallback location if registry keys are absent
    const std::wstring defaultSteam = L"C:\\Program Files (x86)\\Steam";
    if (DirectoryExists(defaultSteam)) return defaultSteam;

    return {};
}

std::wstring ResolveCfgDirectoryFromCandidate(const std::wstring& folder) {
    const std::wstring base = NormalizeSlashes(folder);
    if (base.empty()) return {};

    // Check common suffix combinations from Steam root, CS2 root, game/csgo, or direct cfg folder
    const std::wstring candidates[] = {
        base + L"\\steamapps\\common\\Counter-Strike Global Offensive\\game\\csgo\\cfg",
        base + L"\\Counter-Strike Global Offensive\\game\\csgo\\cfg",
        base + L"\\game\\csgo\\cfg",
        base + L"\\csgo\\cfg",
        base + L"\\cfg",
        base
    };

    for (const auto& cand : candidates) {
        if (DirectoryExists(cand)) {
            // Confirm it ends with \cfg (or is an existing user-selected cfg directory)
            if (cand.size() >= 4 && _wcsicmp(cand.c_str() + cand.size() - 4, L"\\cfg") == 0) {
                return cand;
            }
        }
    }
    return DirectoryExists(base) ? base : std::wstring{};
}

Cs2AutoSetupStatus WriteGsiFileToCfgDir(const std::wstring& cfgDir, bool autoDetected) {
    Cs2AutoSetupStatus status;
    status.autoDetected = autoDetected;

    if (cfgDir.empty() || !DirectoryExists(cfgDir)) {
        status.cfgInstalled = false;
        status.statusMessage = L"CS2 folder not found automatically";
        return status;
    }

    const std::wstring targetPath = NormalizeSlashes(cfgDir) + L"\\" + kGsiFileName;
    const std::string canonical = Cs2GsiConfig::GetCanonicalConfigContent();
    const std::string existing = ReadWholeFileUtf8(targetPath);

    status.cfgFilePath = targetPath;

    if (existing == canonical) {
        status.cfgInstalled = true;
        status.newlyInstalledOrUpdated = false;
        status.statusMessage = autoDetected ? L"CS2 Ready (Auto-Detected)" : L"CS2 Ready";
        return status;
    }

    if (WriteWholeFileUtf8(targetPath, canonical)) {
        status.cfgInstalled = true;
        status.newlyInstalledOrUpdated = true;
        status.cs2RunningWhenInstalled = Cs2GsiConfig::IsCs2ProcessRunning();
        status.statusMessage = autoDetected ? L"CS2 Ready (Auto-Detected)" : L"CS2 Ready";
    } else {
        status.cfgInstalled = false;
        status.statusMessage = L"Failed to write GSI cfg file";
    }
    return status;
}

} // namespace

std::string Cs2GsiConfig::GetCanonicalConfigContent() {
    return
        "\"ReticleZero CS2 Crosshair Auto-Switch\"\n"
        "{\n"
        "\t\"uri\" \"http://127.0.0.1:59873\"\n"
        "\t\"timeout\" \"5.0\"\n"
        "\t\"buffer\" \"0.05\"\n"
        "\t\"throttle\" \"0.05\"\n"
        "\t\"heartbeat\" \"30.0\"\n"
        "\t\"data\"\n"
        "\t{\n"
        "\t\t\"provider\" \"1\"\n"
        "\t\t\"player_id\" \"1\"\n"
        "\t\t\"player_state\" \"1\"\n"
        "\t\t\"player_weapons\" \"1\"\n"
        "\t}\n"
        "}\n";
}

bool Cs2GsiConfig::IsCs2ProcessRunning() {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) {
        return false;
    }

    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    bool found = false;
    if (Process32FirstW(snap, &entry)) {
        do {
            if (_wcsicmp(entry.szExeFile, L"cs2.exe") == 0) {
                found = true;
                break;
            }
        } while (Process32NextW(snap, &entry));
    }
    CloseHandle(snap);
    return found;
}

Cs2AutoSetupStatus Cs2GsiConfig::EnsureAutoInstalled() {
    const std::wstring steamRoot = FindSteamInstallPath();
    if (!steamRoot.empty()) {
        const auto libraries = ParseSteamLibraryFolders(steamRoot);
        for (const auto& lib : libraries) {
            const std::wstring cfgDir = lib + L"\\steamapps\\common\\Counter-Strike Global Offensive\\game\\csgo\\cfg";
            if (DirectoryExists(cfgDir)) {
                return WriteGsiFileToCfgDir(cfgDir, true);
            }
        }
    }

    Cs2AutoSetupStatus notFound;
    notFound.cfgInstalled = false;
    notFound.autoDetected = false;
    notFound.statusMessage = L"CS2 not auto-detected — select folder";
    return notFound;
}

Cs2AutoSetupStatus Cs2GsiConfig::InstallToUserFolder(const std::wstring& selectedFolder) {
    const std::wstring cfgDir = ResolveCfgDirectoryFromCandidate(selectedFolder);
    return WriteGsiFileToCfgDir(cfgDir, false);
}

bool Cs2GsiConfig::PickCs2FolderDialog(HWND owner, std::wstring& outFolder) {
    Microsoft::WRL::ComPtr<IFileOpenDialog> dialog;
    HRESULT hr = CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog));
    if (FAILED(hr) || !dialog) {
        return false;
    }

    DWORD options = 0;
    if (SUCCEEDED(dialog->GetOptions(&options))) {
        dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_PATHMUSTEXIST | FOS_FORCEFILESYSTEM);
    }
    dialog->SetTitle(L"Select CS2 Folder (or game\\csgo\\cfg)");

    hr = dialog->Show(owner);
    if (FAILED(hr)) {
        return false;
    }

    Microsoft::WRL::ComPtr<IShellItem> item;
    if (FAILED(dialog->GetResult(&item)) || !item) {
        return false;
    }

    PWSTR rawPath = nullptr;
    if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &rawPath)) && rawPath) {
        outFolder = rawPath;
        CoTaskMemFree(rawPath);
        return true;
    }
    return false;
}

} // namespace rz
