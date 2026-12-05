#include "ConfigManager.h"

#include <windows.h>
#include <shlobj.h>
#include <cmath>
#include <cctype>
#include <iomanip>
#include <map>
#include <sstream>
#include <variant>
#include <vector>

namespace rz {

namespace {

struct JsonValue;
using JsonObject = std::map<std::string, JsonValue>;
using JsonArray  = std::vector<JsonValue>;

struct JsonValue {
    std::variant<std::nullptr_t, bool, double, std::string, JsonArray, JsonObject> data = nullptr;

    bool IsObject() const { return std::holds_alternative<JsonObject>(data); }
    bool IsArray()  const { return std::holds_alternative<JsonArray>(data); }
    bool IsString() const { return std::holds_alternative<std::string>(data); }
    bool IsNumber() const { return std::holds_alternative<double>(data); }
    bool IsBool()   const { return std::holds_alternative<bool>(data); }

    const JsonObject& AsObject() const { return std::get<JsonObject>(data); }
    const JsonArray&  AsArray()  const { return std::get<JsonArray>(data); }
    const std::string& AsString() const { return std::get<std::string>(data); }
    double AsNumber(double fallback = 0.0) const {
        return IsNumber() ? std::get<double>(data) : fallback;
    }
    bool AsBool(bool fallback = false) const {
        return IsBool() ? std::get<bool>(data) : fallback;
    }

    const JsonValue* Find(const std::string& key) const {
        if (!IsObject()) return nullptr;
        const auto& obj = AsObject();
        auto it = obj.find(key);
        return (it != obj.end()) ? &it->second : nullptr;
    }
};

class JsonParser {
public:
    explicit JsonParser(const std::string& src) : src_(src) {}

    bool Parse(JsonValue& out) {
        SkipWs();
        if (!ParseValue(out)) return false;
        SkipWs();
        return pos_ == src_.size();
    }

private:
    const std::string& src_;
    size_t pos_ = 0;

    void SkipWs() {
        while (pos_ < src_.size() && std::isspace(static_cast<unsigned char>(src_[pos_]))) {
            ++pos_;
        }
    }

    bool Match(char expected) {
        SkipWs();
        if (pos_ < src_.size() && src_[pos_] == expected) {
            ++pos_;
            return true;
        }
        return false;
    }

    bool ParseValue(JsonValue& out) {
        SkipWs();
        if (pos_ >= src_.size()) return false;
        const char c = src_[pos_];
        if (c == '{') return ParseObject(out);
        if (c == '[') return ParseArray(out);
        if (c == '"') {
            std::string str;
            if (!ParseString(str)) return false;
            out.data = std::move(str);
            return true;
        }
        if (c == 't' && src_.compare(pos_, 4, "true") == 0) {
            pos_ += 4;
            out.data = true;
            return true;
        }
        if (c == 'f' && src_.compare(pos_, 5, "false") == 0) {
            pos_ += 5;
            out.data = false;
            return true;
        }
        if (c == 'n' && src_.compare(pos_, 4, "null") == 0) {
            pos_ += 4;
            out.data = nullptr;
            return true;
        }
        if (c == '-' || std::isdigit(static_cast<unsigned char>(c))) {
            return ParseNumber(out);
        }
        return false;
    }

    bool ParseObject(JsonValue& out) {
        if (!Match('{')) return false;
        JsonObject obj;
        SkipWs();
        if (pos_ < src_.size() && src_[pos_] == '}') {
            ++pos_;
            out.data = std::move(obj);
            return true;
        }
        while (pos_ < src_.size()) {
            SkipWs();
            std::string key;
            if (!ParseString(key)) return false;
            if (!Match(':')) return false;
            JsonValue val;
            if (!ParseValue(val)) return false;
            obj.emplace(std::move(key), std::move(val));
            SkipWs();
            if (pos_ < src_.size() && src_[pos_] == ',') {
                ++pos_;
                continue;
            }
            if (Match('}')) {
                out.data = std::move(obj);
                return true;
            }
            return false;
        }
        return false;
    }

    bool ParseArray(JsonValue& out) {
        if (!Match('[')) return false;
        JsonArray arr;
        SkipWs();
        if (pos_ < src_.size() && src_[pos_] == ']') {
            ++pos_;
            out.data = std::move(arr);
            return true;
        }
        while (pos_ < src_.size()) {
            JsonValue val;
            if (!ParseValue(val)) return false;
            arr.push_back(std::move(val));
            SkipWs();
            if (pos_ < src_.size() && src_[pos_] == ',') {
                ++pos_;
                continue;
            }
            if (Match(']')) {
                out.data = std::move(arr);
                return true;
            }
            return false;
        }
        return false;
    }

    bool ParseString(std::string& out) {
        if (pos_ >= src_.size() || src_[pos_] != '"') return false;
        ++pos_;
        out.clear();
        while (pos_ < src_.size()) {
            char c = src_[pos_++];
            if (c == '"') return true;
            if (c == '\\') {
                if (pos_ >= src_.size()) return false;
                char esc = src_[pos_++];
                switch (esc) {
                    case '"':  out.push_back('"');  break;
                    case '\\': out.push_back('\\'); break;
                    case '/':  out.push_back('/');  break;
                    case 'b':  out.push_back('\b'); break;
                    case 'f':  out.push_back('\f'); break;
                    case 'n':  out.push_back('\n'); break;
                    case 'r':  out.push_back('\r'); break;
                    case 't':  out.push_back('\t'); break;
                    default:   out.push_back(esc);  break;
                }
            } else {
                out.push_back(c);
            }
        }
        return false;
    }

    bool ParseNumber(JsonValue& out) {
        const size_t start = pos_;
        if (src_[pos_] == '-') ++pos_;
        while (pos_ < src_.size() && std::isdigit(static_cast<unsigned char>(src_[pos_]))) ++pos_;
        if (pos_ < src_.size() && src_[pos_] == '.') {
            ++pos_;
            while (pos_ < src_.size() && std::isdigit(static_cast<unsigned char>(src_[pos_]))) ++pos_;
        }
        if (pos_ < src_.size() && (src_[pos_] == 'e' || src_[pos_] == 'E')) {
            ++pos_;
            if (pos_ < src_.size() && (src_[pos_] == '+' || src_[pos_] == '-')) ++pos_;
            while (pos_ < src_.size() && std::isdigit(static_cast<unsigned char>(src_[pos_]))) ++pos_;
        }
        try {
            double num = std::stod(src_.substr(start, pos_ - start));
            if (!std::isfinite(num)) return false;
            out.data = num;
            return true;
        } catch (...) {
            return false;
        }
    }
};

std::string EscapeJson(const std::string& input) {
    std::string out;
    out.reserve(input.size() + 8);
    for (unsigned char c : input) {
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b";  break;
            case '\f': out += "\\f";  break;
            case '\n': out += "\\n";  break;
            case '\r': out += "\\r";  break;
            case '\t': out += "\\t";  break;
            default:
                if (c >= 0x20) out.push_back(static_cast<char>(c));
                break;
        }
    }
    return out;
}

std::wstring GetExecutableDirectory() {
    wchar_t pathBuf[MAX_PATH * 4]{};
    DWORD len = GetModuleFileNameW(nullptr, pathBuf, static_cast<DWORD>(std::size(pathBuf)));
    if (len == 0 || len >= std::size(pathBuf)) {
        return L".";
    }
    std::wstring full(pathBuf, len);
    const size_t sep = full.find_last_of(L"\\/");
    return (sep != std::wstring::npos) ? full.substr(0, sep) : L".";
}

void EnsureParentDirectoryExists(const std::wstring& filePath) {
    const size_t sep = filePath.find_last_of(L"\\/");
    if (sep == std::wstring::npos) return;
    const std::wstring dir = filePath.substr(0, sep);
    SHCreateDirectoryExW(nullptr, dir.c_str(), nullptr);
}

void ReadCrosshairConfig(const JsonValue& item, CrosshairConfig& c) {
    if (const auto* v = item.Find("preset"))               c.preset = static_cast<PresetType>(static_cast<int>(v->AsNumber(0)));
    if (const auto* v = item.Find("lineLength"))           c.lineLength = static_cast<float>(v->AsNumber(10.0));
    if (const auto* v = item.Find("lineThickness"))        c.lineThickness = static_cast<float>(v->AsNumber(2.0));
    if (const auto* v = item.Find("centerGap"))            c.centerGap = static_cast<float>(v->AsNumber(4.0));
    if (const auto* v = item.Find("dotSize"))              c.dotSize = static_cast<float>(v->AsNumber(3.0));
    if (const auto* v = item.Find("circleRadius"))         c.circleRadius = static_cast<float>(v->AsNumber(14.0));
    if (const auto* v = item.Find("rotationAngle"))        c.rotationAngle = static_cast<float>(v->AsNumber(0.0));
    if (const auto* v = item.Find("opacity"))              c.opacity = static_cast<float>(v->AsNumber(0.95));
    if (const auto* v = item.Find("independentCenterDot")) c.independentCenterDot = v->AsBool(false);
    if (const auto* v = item.Find("centerDotOpacity"))     c.centerDotOpacity = static_cast<float>(v->AsNumber(1.0));
    if (const auto* v = item.Find("enableOutline"))        c.enableOutline = v->AsBool(true);
    if (const auto* v = item.Find("outlineThickness"))     c.outlineThickness = static_cast<float>(v->AsNumber(1.0));
    if (const auto* v = item.Find("outlineOpacity"))       c.outlineOpacity = static_cast<float>(v->AsNumber(0.90));
    if (const auto* v = item.Find("offsetX"))              c.offsetX = static_cast<int>(v->AsNumber(0));
    if (const auto* v = item.Find("offsetY"))              c.offsetY = static_cast<int>(v->AsNumber(0));
    if (const auto* v = item.Find("customPngScale"))       c.customPngScale = static_cast<float>(v->AsNumber(1.0));
    if (const auto* v = item.Find("color"); v && v->IsString()) {
        ColorRGBA::TryParseHex(v->AsString(), c.color);
    }
    if (const auto* v = item.Find("centerDotColor"); v && v->IsString()) {
        ColorRGBA::TryParseHex(v->AsString(), c.centerDotColor);
    }
    if (const auto* v = item.Find("outlineColor"); v && v->IsString()) {
        ColorRGBA::TryParseHex(v->AsString(), c.outlineColor);
    }
    if (const auto* v = item.Find("customPngPath"); v && v->IsString()) {
        c.customPngPath = ConfigManager::Utf8ToWide(v->AsString());
    }
    c.Clamp();
}

void WriteCrosshairConfigFields(std::ostringstream& ss, const CrosshairConfig& c, const char* indent) {
    ss << indent << "\"preset\": " << static_cast<int>(c.preset) << ",\n";
    ss << indent << "\"lineLength\": " << c.lineLength << ",\n";
    ss << indent << "\"lineThickness\": " << c.lineThickness << ",\n";
    ss << indent << "\"centerGap\": " << c.centerGap << ",\n";
    ss << indent << "\"dotSize\": " << c.dotSize << ",\n";
    ss << indent << "\"circleRadius\": " << c.circleRadius << ",\n";
    ss << indent << "\"rotationAngle\": " << c.rotationAngle << ",\n";
    ss << indent << "\"color\": \"" << c.color.ToHex() << "\",\n";
    ss << indent << "\"opacity\": " << c.opacity << ",\n";
    ss << indent << "\"independentCenterDot\": " << (c.independentCenterDot ? "true" : "false") << ",\n";
    ss << indent << "\"centerDotColor\": \"" << c.centerDotColor.ToHex() << "\",\n";
    ss << indent << "\"centerDotOpacity\": " << c.centerDotOpacity << ",\n";
    ss << indent << "\"enableOutline\": " << (c.enableOutline ? "true" : "false") << ",\n";
    ss << indent << "\"outlineThickness\": " << c.outlineThickness << ",\n";
    ss << indent << "\"outlineColor\": \"" << c.outlineColor.ToHex() << "\",\n";
    ss << indent << "\"outlineOpacity\": " << c.outlineOpacity << ",\n";
    ss << indent << "\"offsetX\": " << c.offsetX << ",\n";
    ss << indent << "\"offsetY\": " << c.offsetY << ",\n";
    ss << indent << "\"customPngPath\": \"" << EscapeJson(ConfigManager::WideToUtf8(c.customPngPath)) << "\",\n";
    ss << indent << "\"customPngScale\": " << c.customPngScale << "\n";
}

} // namespace

bool ConfigManager::IsDirectoryWritable(const std::wstring& dirPath) {
    const std::wstring probe = dirPath + L"\\.rz_write_probe.tmp";
    HANDLE h = CreateFileW(probe.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        return false;
    }
    CloseHandle(h);
    return true;
}

std::wstring ConfigManager::GetAppDataConfigPath() {
    PWSTR appDataRaw = nullptr;
    std::wstring baseDir;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &appDataRaw)) && appDataRaw) {
        baseDir = appDataRaw;
        CoTaskMemFree(appDataRaw);
    } else {
        wchar_t envBuf[MAX_PATH * 2]{};
        DWORD len = GetEnvironmentVariableW(L"APPDATA", envBuf, static_cast<DWORD>(std::size(envBuf)));
        if (len > 0 && len < std::size(envBuf)) {
            baseDir.assign(envBuf, len);
        }
    }
    if (baseDir.empty()) {
        return GetExecutableDirectory() + L"\\config.json";
    }
    return baseDir + L"\\CrosshairOverlay\\config.json";
}

ConfigManager::ConfigManager() {
    const std::wstring exeDir = GetExecutableDirectory();
    primaryConfigPath_  = exeDir + L"\\config.json";
    fallbackConfigPath_ = GetAppDataConfigPath();
    configPath_ = IsDirectoryWritable(exeDir) ? primaryConfigPath_ : fallbackConfigPath_;
}

std::string ConfigManager::WideToUtf8(const std::wstring& wide) {
    if (wide.empty()) return {};
    int needed = WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
    if (needed <= 0) return {};
    std::string out(static_cast<size_t>(needed), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), static_cast<int>(wide.size()), out.data(), needed, nullptr, nullptr);
    return out;
}

std::wstring ConfigManager::Utf8ToWide(const std::string& utf8) {
    if (utf8.empty()) return {};
    int needed = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), static_cast<int>(utf8.size()), nullptr, 0);
    if (needed <= 0) return {};
    std::wstring out(static_cast<size_t>(needed), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), static_cast<int>(utf8.size()), out.data(), needed);
    return out;
}

bool ConfigManager::ReadFileUtf8(const std::wstring& path, std::string& outContent) {
    HANDLE hFile = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hFile == INVALID_HANDLE_VALUE) {
        return false;
    }

    LARGE_INTEGER fileSize{};
    if (!GetFileSizeEx(hFile, &fileSize) || fileSize.QuadPart <= 0 || fileSize.QuadPart > 4 * 1024 * 1024) {
        CloseHandle(hFile);
        return false;
    }

    std::string content(static_cast<size_t>(fileSize.QuadPart), '\0');
    DWORD bytesRead = 0;
    const BOOL ok = ReadFile(hFile, content.data(), static_cast<DWORD>(content.size()), &bytesRead, nullptr);
    CloseHandle(hFile);
    if (!ok || bytesRead == 0) {
        return false;
    }
    content.resize(bytesRead);
    outContent = std::move(content);
    return true;
}

bool ConfigManager::WriteAtomicToPath(const std::wstring& targetPath, const std::string& payload) {
    EnsureParentDirectoryExists(targetPath);
    const std::wstring tempPath = targetPath + L".tmp";

    HANDLE hFile = CreateFileW(tempPath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hFile == INVALID_HANDLE_VALUE) {
        return false;
    }

    DWORD written = 0;
    const BOOL ok = WriteFile(hFile, payload.data(), static_cast<DWORD>(payload.size()), &written, nullptr);
    FlushFileBuffers(hFile);
    CloseHandle(hFile);

    if (!ok || written != payload.size()) {
        DeleteFileW(tempPath.c_str());
        return false;
    }

    if (MoveFileExW(tempPath.c_str(), targetPath.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0) {
        return true;
    }

    DeleteFileW(tempPath.c_str());
    return false;
}

AppSettings ConfigManager::Load() const {
    AppSettings settings = AppSettings::CreateDefaults();

    // Try active configPath_ first, then check primary/fallback in case user moved the .exe
    std::string content;
    if (!ReadFileUtf8(configPath_, content)) {
        const std::wstring& altPath = (configPath_ == primaryConfigPath_) ? fallbackConfigPath_ : primaryConfigPath_;
        if (!ReadFileUtf8(altPath, content)) {
            return settings;
        }
    }

    JsonValue root;
    JsonParser parser(content);
    if (!parser.Parse(root) || !root.IsObject()) {
        return settings;
    }

    if (const auto* v = root.Find("crosshairVisible")) settings.crosshairVisible = v->AsBool(true);
    if (const auto* v = root.Find("launchAtStartup"))  settings.launchAtStartup = v->AsBool(false);

    // Language ("en" or "fa")
    if (const auto* v = root.Find("language"); v && v->IsString()) {
        settings.language = (v->AsString() == "fa") ? AppLanguage::Fa : AppLanguage::En;
    }

    // Active mode ("activeMode" canonical, with legacy "mode" fallback)
    const JsonValue* modeVal = root.Find("activeMode");
    if (!modeVal) modeVal = root.Find("mode");
    if (modeVal) {
        if (modeVal->IsString()) {
            settings.mode = (modeVal->AsString() == "pro") ? CrosshairMode::Pro : CrosshairMode::Normal;
        } else {
            settings.mode = (static_cast<int>(modeVal->AsNumber(0)) == 1) ? CrosshairMode::Pro : CrosshairMode::Normal;
        }
    }

    if (const auto* v = root.Find("cs2HideWhenScoped")) settings.cs2HideWhenScoped = v->AsBool(false);
    if (const auto* v = root.Find("selectedWeaponKey"); v && v->IsString() && !v->AsString().empty()) {
        settings.selectedWeaponKey = NormalizeCs2WeaponKey(v->AsString());
    }

    // Gear settings ("gearSettings" canonical object, with legacy flat keys fallback)
    if (const auto* gs = root.Find("gearSettings"); gs && gs->IsObject()) {
        if (const auto* v = gs->Find("visible"))     settings.gearVisible = v->AsBool(true);
        if (const auto* v = gs->Find("corner")) {
            if (v->IsString()) {
                settings.gearCorner = (v->AsString() == "top-left") ? GearCorner::TopLeft : GearCorner::TopRight;
            } else {
                settings.gearCorner = (static_cast<int>(v->AsNumber(0)) == 1) ? GearCorner::TopLeft : GearCorner::TopRight;
            }
        }
        if (const auto* v = gs->Find("idleOpacity")) settings.gearIdleOpacity = std::clamp(static_cast<float>(v->AsNumber(0.25)), 0.10f, 1.0f);
    } else {
        if (const auto* v = root.Find("gearVisible"))     settings.gearVisible = v->AsBool(true);
        if (const auto* v = root.Find("gearCorner"))      settings.gearCorner = (static_cast<int>(v->AsNumber(0)) == 1) ? GearCorner::TopLeft : GearCorner::TopRight;
        if (const auto* v = root.Find("gearIdleOpacity")) settings.gearIdleOpacity = std::clamp(static_cast<float>(v->AsNumber(0.25)), 0.10f, 1.0f);
    }

    if (const auto* v = root.Find("targetMonitorDevice"); v && v->IsString()) {
        settings.targetMonitorDevice = Utf8ToWide(v->AsString());
    }
    if (const auto* v = root.Find("activeProfileIndex")) {
        settings.activeProfileIndex = static_cast<int>(v->AsNumber(0));
    }

    // Performance HUD settings ("hudSettings" canonical, with legacy "hud" fallback)
    const JsonValue* hud = root.Find("hudSettings");
    if (!hud) hud = root.Find("hud");
    if (hud && hud->IsObject()) {
        if (const auto* v = hud->Find("showFps"))           settings.hud.showFps = v->AsBool(false);
        if (const auto* v = hud->Find("showCpuTemp"))       settings.hud.showCpuTemp = v->AsBool(false);
        if (const auto* v = hud->Find("showGpuTemp"))       settings.hud.showGpuTemp = v->AsBool(false);
        if (const auto* v = hud->Find("opacity"))           settings.hud.opacity = static_cast<float>(v->AsNumber(0.85));
        if (const auto* v = hud->Find("refreshIntervalMs")) settings.hud.refreshIntervalMs = static_cast<int>(v->AsNumber(1000));
        settings.hud.Clamp();
    }

    auto readHotkey = [&](const char* key, HotkeyBinding& target) {
        const auto* hk = root.Find(key);
        if (!hk || !hk->IsObject()) return;
        if (const auto* m = hk->Find("modifiers")) target.modifiers = static_cast<UINT>(m->AsNumber(target.modifiers)) | MOD_NOREPEAT;
        if (const auto* k = hk->Find("vk"))        target.vk = static_cast<UINT>(k->AsNumber(target.vk));
    };
    readHotkey("hkToggleCrosshair", settings.hkToggleCrosshair);
    readHotkey("hkToggleGear", settings.hkToggleGear);
    readHotkey("hkCycleProfile", settings.hkCycleProfile);

    if (const auto* profilesVal = root.Find("profiles"); profilesVal && profilesVal->IsArray() && !profilesVal->AsArray().empty()) {
        std::vector<Profile> parsedProfiles;
        for (const auto& item : profilesVal->AsArray()) {
            if (!item.IsObject()) continue;
            Profile p;
            if (const auto* n = item.Find("name"); n && n->IsString() && !n->AsString().empty()) {
                p.name = Utf8ToWide(n->AsString());
            }
            ReadCrosshairConfig(item, p.config);
            parsedProfiles.push_back(std::move(p));
        }
        if (!parsedProfiles.empty()) {
            settings.profiles = std::move(parsedProfiles);
        }
    }

    settings.activeProfileIndex = std::clamp(settings.activeProfileIndex, 0, static_cast<int>(settings.profiles.size()) - 1);

    // Explicit canonical "normalConfig" always restores the exact Normal Mode crosshair without reset
    if (const auto* normalVal = root.Find("normalConfig"); normalVal && normalVal->IsObject()) {
        ReadCrosshairConfig(*normalVal, settings.ActiveProfile().config);
    }

    // Per-weapon Pro Mode map ("proWeapons" canonical, with legacy "weapons" fallback)
    const JsonValue* weaponsVal = root.Find("proWeapons");
    if (!weaponsVal) weaponsVal = root.Find("weapons");
    if (weaponsVal && weaponsVal->IsObject()) {
        for (const auto& [weaponKey, val] : weaponsVal->AsObject()) {
            if (!val.IsObject()) continue;
            CrosshairConfig wc;
            if (auto it = settings.weapons.find(weaponKey); it != settings.weapons.end()) {
                wc = it->second;
            }
            ReadCrosshairConfig(val, wc);
            settings.weapons[NormalizeCs2WeaponKey(weaponKey)] = std::move(wc);
        }
    }

    return settings;
}

bool ConfigManager::Save(const AppSettings& settings) const {
    const CrosshairConfig& normalCfg = settings.ActiveProfile().config;

    std::ostringstream ss;
    ss << std::fixed << std::setprecision(2);
    ss << "{\n";
    ss << "  \"activeMode\": \"" << (settings.mode == CrosshairMode::Pro ? "pro" : "normal") << "\",\n";
    ss << "  \"language\": \"" << (settings.language == AppLanguage::Fa ? "fa" : "en") << "\",\n";
    ss << "  \"crosshairVisible\": " << (settings.crosshairVisible ? "true" : "false") << ",\n";
    ss << "  \"launchAtStartup\": " << (settings.launchAtStartup ? "true" : "false") << ",\n";
    ss << "  \"cs2HideWhenScoped\": " << (settings.cs2HideWhenScoped ? "true" : "false") << ",\n";
    ss << "  \"selectedWeaponKey\": \"" << EscapeJson(settings.selectedWeaponKey) << "\",\n";
    ss << "  \"targetMonitorDevice\": \"" << EscapeJson(WideToUtf8(settings.targetMonitorDevice)) << "\",\n";
    ss << "  \"activeProfileIndex\": " << settings.activeProfileIndex << ",\n";

    ss << "  \"normalConfig\": {\n";
    WriteCrosshairConfigFields(ss, normalCfg, "    ");
    ss << "  },\n";

    ss << "  \"hudSettings\": {\n";
    ss << "    \"showFps\": " << (settings.hud.showFps ? "true" : "false") << ",\n";
    ss << "    \"showCpuTemp\": " << (settings.hud.showCpuTemp ? "true" : "false") << ",\n";
    ss << "    \"showGpuTemp\": " << (settings.hud.showGpuTemp ? "true" : "false") << ",\n";
    ss << "    \"opacity\": " << settings.hud.opacity << ",\n";
    ss << "    \"refreshIntervalMs\": " << settings.hud.refreshIntervalMs << "\n";
    ss << "  },\n";

    ss << "  \"gearSettings\": {\n";
    ss << "    \"visible\": " << (settings.gearVisible ? "true" : "false") << ",\n";
    ss << "    \"corner\": \"" << (settings.gearCorner == GearCorner::TopLeft ? "top-left" : "top-right") << "\",\n";
    ss << "    \"idleOpacity\": " << settings.gearIdleOpacity << "\n";
    ss << "  },\n";

    ss << "  \"hkToggleCrosshair\": { \"modifiers\": " << settings.hkToggleCrosshair.modifiers << ", \"vk\": " << settings.hkToggleCrosshair.vk << " },\n";
    ss << "  \"hkToggleGear\": { \"modifiers\": " << settings.hkToggleGear.modifiers << ", \"vk\": " << settings.hkToggleGear.vk << " },\n";
    ss << "  \"hkCycleProfile\": { \"modifiers\": " << settings.hkCycleProfile.modifiers << ", \"vk\": " << settings.hkCycleProfile.vk << " },\n";

    ss << "  \"profiles\": [\n";
    for (size_t i = 0; i < settings.profiles.size(); ++i) {
        const auto& p = settings.profiles[i];
        ss << "    {\n";
        ss << "      \"name\": \"" << EscapeJson(WideToUtf8(p.name)) << "\",\n";
        WriteCrosshairConfigFields(ss, p.config, "      ");
        ss << "    }" << (i + 1 < settings.profiles.size() ? "," : "") << "\n";
    }
    ss << "  ],\n";

    ss << "  \"proWeapons\": {\n";
    size_t wIdx = 0;
    for (const auto& [weaponKey, weaponCfg] : settings.weapons) {
        ss << "    \"" << EscapeJson(weaponKey) << "\": {\n";
        WriteCrosshairConfigFields(ss, weaponCfg, "      ");
        ss << "    }" << (++wIdx < settings.weapons.size() ? "," : "") << "\n";
    }
    ss << "  }\n";
    ss << "}\n";

    const std::string payload = ss.str();

    if (WriteAtomicToPath(configPath_, payload)) {
        return true;
    }

    // If primary directory became read-only, transparently fall back to %AppData%\CrosshairOverlay\config.json
    if (configPath_ != fallbackConfigPath_) {
        if (WriteAtomicToPath(fallbackConfigPath_, payload)) {
            configPath_ = fallbackConfigPath_;
            return true;
        }
    }
    return false;
}

} // namespace rz
