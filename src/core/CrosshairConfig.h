#pragma once

#include <windows.h>
#include <d2d1.h>
#include <cstdint>
#include <cmath>
#include <string>
#include <vector>
#include <map>
#include <array>
#include <algorithm>
#include <cstdio>

namespace rz {

enum class PresetType : int {
    Classic   = 0,
    Dot       = 1,
    Circle    = 2,
    TShape    = 3,
    XShape    = 4,
    CircleDot = 5,
    CustomPng = 6
};

enum class GearCorner : int {
    TopRight = 0,
    TopLeft  = 1
};

enum class CrosshairMode : int {
    Normal = 0, // Single global crosshair across all weapons
    Pro    = 1  // Per-weapon auto-switch via Valve CS2 GSI
};

enum class AppLanguage : int {
    En = 0, // English (LTR)
    Fa = 1  // Persian / فارسی (RTL)
};

struct Cs2WeaponMeta {
    const char* key;
    const wchar_t* label;
};

inline constexpr std::array<Cs2WeaponMeta, 13> kCs2WeaponCatalog = {{
    { "weapon_ak47",          L"AK-47" },
    { "weapon_m4a1",          L"M4A4" },
    { "weapon_m4a1_silencer", L"M4A1-S" },
    { "weapon_awp",           L"AWP" },
    { "weapon_deagle",        L"Desert Eagle" },
    { "weapon_usp_silencer",  L"USP-S" },
    { "weapon_glock",         L"Glock-18" },
    { "weapon_ssg08",         L"SSG 08" },
    { "weapon_mp9",           L"MP9" },
    { "weapon_mac10",         L"MAC-10" },
    { "weapon_p90",           L"P90" },
    { "weapon_knife",         L"Knife" },
    { "default",              L"Default / Other" }
}};

inline std::string NormalizeCs2WeaponKey(const std::string& raw) {
    if (raw.empty()) return "default";
    std::string lower = raw;
    std::transform(lower.begin(), lower.end(), lower.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

    // Normalize all CS2 knife skins/variants (weapon_knife_karambit, weapon_bayonet, etc.)
    if (lower.rfind("weapon_knife", 0) == 0 || lower.rfind("weapon_bayonet", 0) == 0) {
        return "weapon_knife";
    }
    for (const auto& entry : kCs2WeaponCatalog) {
        if (lower == entry.key) {
            return entry.key;
        }
    }
    return "default";
}

inline std::wstring GetCs2WeaponLabel(const std::string& keyOrRaw) {
    const std::string norm = NormalizeCs2WeaponKey(keyOrRaw);
    for (const auto& entry : kCs2WeaponCatalog) {
        if (norm == entry.key) {
            return entry.label;
        }
    }
    return L"Default / Other";
}

struct ColorHSV {
    float h = 144.0f; // 0..360
    float s = 1.0f;   // 0..1
    float v = 1.0f;   // 0..1
};

struct ColorRGBA {
    uint8_t r = 0;
    uint8_t g = 255;
    uint8_t b = 102;
    uint8_t a = 255;

    D2D1_COLOR_F ToD2D(float opacityScale = 1.0f) const noexcept {
        const float clampedOpacity = std::clamp(opacityScale, 0.0f, 1.0f);
        return D2D1::ColorF(
            static_cast<float>(r) / 255.0f,
            static_cast<float>(g) / 255.0f,
            static_cast<float>(b) / 255.0f,
            (static_cast<float>(a) / 255.0f) * clampedOpacity
        );
    }

    ColorHSV ToHSV() const noexcept {
        const float rf = static_cast<float>(r) / 255.0f;
        const float gf = static_cast<float>(g) / 255.0f;
        const float bf = static_cast<float>(b) / 255.0f;
        const float maxC = std::max({ rf, gf, bf });
        const float minC = std::min({ rf, gf, bf });
        const float delta = maxC - minC;

        ColorHSV out{};
        out.v = maxC;
        out.s = (maxC > 0.0001f) ? (delta / maxC) : 0.0f;
        if (delta <= 0.0001f) {
            out.h = 0.0f;
        } else if (maxC == rf) {
            out.h = 60.0f * std::fmod(((gf - bf) / delta) + 6.0f, 6.0f);
        } else if (maxC == gf) {
            out.h = 60.0f * (((bf - rf) / delta) + 2.0f);
        } else {
            out.h = 60.0f * (((rf - gf) / delta) + 4.0f);
        }
        return out;
    }

    static ColorRGBA FromHSV(float h, float s, float v) noexcept {
        const float hue = std::fmod(std::fmod(h, 360.0f) + 360.0f, 360.0f);
        const float sat = std::clamp(s, 0.0f, 1.0f);
        const float val = std::clamp(v, 0.0f, 1.0f);

        const float c = val * sat;
        const float x = c * (1.0f - std::fabs(std::fmod(hue / 60.0f, 2.0f) - 1.0f));
        const float m = val - c;

        float rf = 0.0f, gf = 0.0f, bf = 0.0f;
        if (hue < 60.0f)       { rf = c; gf = x; bf = 0.0f; }
        else if (hue < 120.0f) { rf = x; gf = c; bf = 0.0f; }
        else if (hue < 180.0f) { rf = 0.0f; gf = c; bf = x; }
        else if (hue < 240.0f) { rf = 0.0f; gf = x; bf = c; }
        else if (hue < 300.0f) { rf = x; gf = 0.0f; bf = c; }
        else                   { rf = c; gf = 0.0f; bf = x; }

        return ColorRGBA{
            static_cast<uint8_t>(std::round(std::clamp(rf + m, 0.0f, 1.0f) * 255.0f)),
            static_cast<uint8_t>(std::round(std::clamp(gf + m, 0.0f, 1.0f) * 255.0f)),
            static_cast<uint8_t>(std::round(std::clamp(bf + m, 0.0f, 1.0f) * 255.0f)),
            255
        };
    }

    std::string ToHex() const {
        char buf[16]{};
        std::snprintf(buf, sizeof(buf), "#%02X%02X%02X", r, g, b);
        return std::string(buf);
    }

    static bool TryParseHex(const std::string& hex, ColorRGBA& out) noexcept {
        std::string s = hex;
        if (!s.empty() && s[0] == '#') {
            s.erase(s.begin());
        }
        if (s.size() != 6) {
            return false;
        }
        auto hexVal = [](char c) -> int {
            if (c >= '0' && c <= '9') return c - '0';
            if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
            if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
            return -1;
        };
        int vals[6]{};
        for (size_t i = 0; i < 6; ++i) {
            vals[i] = hexVal(s[i]);
            if (vals[i] < 0) return false;
        }
        out.r = static_cast<uint8_t>((vals[0] << 4) | vals[1]);
        out.g = static_cast<uint8_t>((vals[2] << 4) | vals[3]);
        out.b = static_cast<uint8_t>((vals[4] << 4) | vals[5]);
        out.a = 255;
        return true;
    }

    bool operator==(const ColorRGBA& o) const noexcept {
        return r == o.r && g == o.g && b == o.b && a == o.a;
    }
    bool operator!=(const ColorRGBA& o) const noexcept {
        return !(*this == o);
    }
};

struct CrosshairConfig {
    PresetType preset = PresetType::Classic;

    // Geometry (in physical pixels for crisp alignment)
    float lineLength    = 10.0f;  // 2..60
    float lineThickness = 2.0f;   // 1..12
    float centerGap     = 4.0f;   // 0..32
    float dotSize       = 3.0f;   // 1..16
    float circleRadius  = 14.0f;  // 4..64
    float rotationAngle = 0.0f;   // 0..360 degrees

    // Appearance
    ColorRGBA color{ 0, 255, 102, 255 };
    float opacity = 0.95f;        // 0.10..1.00

    // Independent Center Dot (overlayable on any preset with dedicated color & opacity)
    bool independentCenterDot = false;
    ColorRGBA centerDotColor{ 255, 59, 48, 255 };
    float centerDotOpacity = 1.0f; // 0.10..1.00

    // Outline (customizable color, thickness, and opacity)
    bool enableOutline     = true;
    float outlineThickness = 1.0f; // 1..4
    ColorRGBA outlineColor{ 0, 0, 0, 255 };
    float outlineOpacity   = 0.90f; // 0.10..1.00

    // Positioning offset from monitor center (pixels)
    int offsetX = 0;              // -200..200
    int offsetY = 0;              // -200..200

    // Custom PNG settings
    std::wstring customPngPath;
    float customPngScale = 1.0f;  // 0.15..4.0

    void Clamp() noexcept {
        lineLength       = std::clamp(lineLength, 2.0f, 60.0f);
        lineThickness    = std::clamp(lineThickness, 1.0f, 12.0f);
        centerGap        = std::clamp(centerGap, 0.0f, 32.0f);
        dotSize          = std::clamp(dotSize, 1.0f, 16.0f);
        circleRadius     = std::clamp(circleRadius, 4.0f, 64.0f);
        rotationAngle    = std::clamp(rotationAngle, 0.0f, 360.0f);
        opacity          = std::clamp(opacity, 0.10f, 1.0f);
        centerDotOpacity = std::clamp(centerDotOpacity, 0.10f, 1.0f);
        outlineThickness = std::clamp(outlineThickness, 1.0f, 4.0f);
        outlineOpacity   = std::clamp(outlineOpacity, 0.10f, 1.0f);
        offsetX          = std::clamp(offsetX, -200, 200);
        offsetY          = std::clamp(offsetY, -200, 200);
        customPngScale   = std::clamp(customPngScale, 0.15f, 4.0f);
        int presetVal = static_cast<int>(preset);
        if (presetVal < 0 || presetVal > static_cast<int>(PresetType::CustomPng)) {
            preset = PresetType::Classic;
        }
    }

    bool operator==(const CrosshairConfig& o) const noexcept {
        return preset == o.preset &&
               std::fabs(lineLength - o.lineLength) < 1e-3f &&
               std::fabs(lineThickness - o.lineThickness) < 1e-3f &&
               std::fabs(centerGap - o.centerGap) < 1e-3f &&
               std::fabs(dotSize - o.dotSize) < 1e-3f &&
               std::fabs(circleRadius - o.circleRadius) < 1e-3f &&
               std::fabs(rotationAngle - o.rotationAngle) < 1e-3f &&
               color == o.color &&
               std::fabs(opacity - o.opacity) < 1e-4f &&
               independentCenterDot == o.independentCenterDot &&
               centerDotColor == o.centerDotColor &&
               std::fabs(centerDotOpacity - o.centerDotOpacity) < 1e-4f &&
               enableOutline == o.enableOutline &&
               std::fabs(outlineThickness - o.outlineThickness) < 1e-3f &&
               outlineColor == o.outlineColor &&
               std::fabs(outlineOpacity - o.outlineOpacity) < 1e-4f &&
               offsetX == o.offsetX &&
               offsetY == o.offsetY &&
               customPngPath == o.customPngPath &&
               std::fabs(customPngScale - o.customPngScale) < 1e-4f;
    }

    bool operator!=(const CrosshairConfig& o) const noexcept {
        return !(*this == o);
    }
};

struct PerformanceHudConfig {
    bool showFps          = false;
    bool showCpuTemp      = false;
    bool showGpuTemp      = false;
    float opacity         = 0.85f; // 0.25..1.00
    int refreshIntervalMs = 1000;  // 500 or 1000

    bool IsAnyEnabled() const noexcept {
        return showFps || showCpuTemp || showGpuTemp;
    }

    void Clamp() noexcept {
        opacity = std::clamp(opacity, 0.25f, 1.0f);
        refreshIntervalMs = (refreshIntervalMs <= 500) ? 500 : 1000;
    }
};

struct HotkeyBinding {
    UINT modifiers = MOD_ALT | MOD_NOREPEAT;
    UINT vk        = 'X';

    std::wstring FormatLabel() const {
        std::wstring result;
        if (modifiers & MOD_CONTROL) result += L"Ctrl+";
        if (modifiers & MOD_ALT)     result += L"Alt+";
        if (modifiers & MOD_SHIFT)   result += L"Shift+";
        if (vk >= 'A' && vk <= 'Z') {
            result.push_back(static_cast<wchar_t>(vk));
        } else if (vk >= '0' && vk <= '9') {
            result.push_back(static_cast<wchar_t>(vk));
        } else if (vk >= VK_F1 && vk <= VK_F12) {
            result += L"F" + std::to_wstring(vk - VK_F1 + 1);
        } else {
            result += L"Key";
        }
        return result;
    }
};

struct Profile {
    std::wstring name = L"Rifle";
    CrosshairConfig config;
};

struct AppSettings {
    bool crosshairVisible = true;
    bool gearVisible      = true;
    bool launchAtStartup  = false;
    GearCorner gearCorner = GearCorner::TopRight;
    float gearIdleOpacity = 0.25f; // 0.10..1.00
    AppLanguage language  = AppLanguage::En;

    // Normal Mode vs. CS2 Pro Mode (Per-Weapon Auto-Switch)
    CrosshairMode mode = CrosshairMode::Normal;
    bool cs2HideWhenScoped = false;
    std::string selectedWeaponKey = "weapon_ak47";
    std::map<std::string, CrosshairConfig> weapons;

    PerformanceHudConfig hud;

    std::wstring targetMonitorDevice; // Empty = Primary monitor

    HotkeyBinding hkToggleCrosshair{ MOD_ALT | MOD_NOREPEAT, 'X' };
    HotkeyBinding hkToggleGear{ MOD_ALT | MOD_NOREPEAT, 'G' };
    HotkeyBinding hkCycleProfile{ MOD_ALT | MOD_NOREPEAT, 'P' };

    int activeProfileIndex = 0;
    std::vector<Profile> profiles;

    Profile& ActiveProfile() {
        if (profiles.empty()) {
            profiles.push_back(Profile{});
            activeProfileIndex = 0;
        }
        activeProfileIndex = std::clamp(activeProfileIndex, 0, static_cast<int>(profiles.size()) - 1);
        return profiles[static_cast<size_t>(activeProfileIndex)];
    }

    const Profile& ActiveProfile() const {
        return profiles[static_cast<size_t>(std::clamp(activeProfileIndex, 0, static_cast<int>(profiles.size()) - 1))];
    }

    // Returns the editable CrosshairConfig (Normal active profile OR currently selected CS2 weapon in Pro Mode)
    CrosshairConfig& ActiveEditConfig() {
        if (mode == CrosshairMode::Pro) {
            const std::string key = NormalizeCs2WeaponKey(selectedWeaponKey);
            auto it = weapons.find(key);
            if (it == weapons.end()) {
                weapons[key] = ActiveProfile().config;
            }
            return weapons[key];
        }
        return ActiveProfile().config;
    }

    // Resolves the live rendered crosshair config for the overlay window
    const CrosshairConfig& ResolveRenderConfig(const std::string& activeCs2Weapon, bool previewSelectedWeapon = false) const {
        if (mode != CrosshairMode::Pro) {
            return ActiveProfile().config;
        }
        const std::string lookupKey = previewSelectedWeapon
            ? NormalizeCs2WeaponKey(selectedWeaponKey)
            : NormalizeCs2WeaponKey(activeCs2Weapon.empty() ? selectedWeaponKey : activeCs2Weapon);

        if (auto it = weapons.find(lookupKey); it != weapons.end()) {
            return it->second;
        }
        if (auto defIt = weapons.find("default"); defIt != weapons.end()) {
            return defIt->second;
        }
        return ActiveProfile().config;
    }

    static std::map<std::string, CrosshairConfig> CreateDefaultWeapons() {
        std::map<std::string, CrosshairConfig> map;

        // Rifles: Classic pro esports green / cyan
        CrosshairConfig ak;
        ak.preset = PresetType::Classic;
        ak.lineLength = 9.0f; ak.lineThickness = 2.0f; ak.centerGap = 3.0f;
        ak.color = { 0, 255, 102, 255 }; ak.enableOutline = true; ak.outlineThickness = 1.0f;
        map["weapon_ak47"] = ak;

        CrosshairConfig m4;
        m4.preset = PresetType::Classic;
        m4.lineLength = 8.0f; m4.lineThickness = 2.0f; m4.centerGap = 3.0f;
        m4.color = { 0, 229, 255, 255 }; m4.enableOutline = true; m4.outlineThickness = 1.0f;
        map["weapon_m4a1"] = m4;

        CrosshairConfig m4s = m4;
        m4s.lineLength = 7.0f; m4s.centerGap = 2.0f;
        m4s.color = { 52, 211, 153, 255 };
        map["weapon_m4a1_silencer"] = m4s;

        // Snipers: Crisp center dot for noscope / quick-scope alignment
        CrosshairConfig awp;
        awp.preset = PresetType::Dot;
        awp.dotSize = 3.0f;
        awp.color = { 255, 59, 48, 255 }; awp.opacity = 1.0f;
        awp.enableOutline = true; awp.outlineThickness = 1.0f;
        map["weapon_awp"] = awp;

        CrosshairConfig scout = awp;
        scout.dotSize = 2.0f;
        scout.color = { 255, 45, 149, 255 };
        map["weapon_ssg08"] = scout;

        // Precision pistols: Tight head-level dots / compact T-shape
        CrosshairConfig deagle;
        deagle.preset = PresetType::Dot;
        deagle.dotSize = 2.0f;
        deagle.color = { 255, 230, 0, 255 }; deagle.opacity = 1.0f;
        deagle.enableOutline = true; deagle.outlineThickness = 1.0f;
        map["weapon_deagle"] = deagle;

        CrosshairConfig usp = deagle;
        usp.color = { 0, 255, 102, 255 };
        map["weapon_usp_silencer"] = usp;

        CrosshairConfig glock;
        glock.preset = PresetType::TShape;
        glock.lineLength = 7.0f; glock.lineThickness = 2.0f; glock.centerGap = 3.0f;
        glock.color = { 0, 229, 255, 255 }; glock.enableOutline = true;
        map["weapon_glock"] = glock;

        // SMGs: Run-and-gun circle + dot
        CrosshairConfig smg;
        smg.preset = PresetType::CircleDot;
        smg.circleRadius = 14.0f; smg.lineThickness = 2.0f; smg.dotSize = 2.0f;
        smg.color = { 255, 179, 0, 255 }; smg.enableOutline = true;
        map["weapon_mp9"] = smg;

        CrosshairConfig mac10 = smg;
        mac10.color = { 255, 109, 0, 255 };
        map["weapon_mac10"] = mac10;

        CrosshairConfig p90 = smg;
        p90.circleRadius = 18.0f;
        p90.color = { 168, 85, 247, 255 };
        map["weapon_p90"] = p90;

        // Knife: Clean minimal ring
        CrosshairConfig knife;
        knife.preset = PresetType::Circle;
        knife.circleRadius = 11.0f; knife.lineThickness = 1.0f;
        knife.color = { 255, 255, 255, 255 }; knife.opacity = 0.65f;
        knife.enableOutline = true; knife.outlineOpacity = 0.55f;
        map["weapon_knife"] = knife;

        // Default fallback
        map["default"] = ak;
        return map;
    }

    static AppSettings CreateDefaults() {
        AppSettings s;
        Profile rifle;
        rifle.name = L"Rifle";
        rifle.config.preset = PresetType::Classic;
        rifle.config.lineLength = 10.0f;
        rifle.config.lineThickness = 2.0f;
        rifle.config.centerGap = 4.0f;
        rifle.config.rotationAngle = 0.0f;
        rifle.config.color = { 0, 255, 102, 255 };
        rifle.config.enableOutline = true;
        rifle.config.outlineThickness = 1.0f;
        rifle.config.outlineOpacity = 0.90f;

        Profile sniper;
        sniper.name = L"Sniper";
        sniper.config.preset = PresetType::Dot;
        sniper.config.dotSize = 3.0f;
        sniper.config.color = { 255, 59, 48, 255 };
        sniper.config.enableOutline = true;
        sniper.config.outlineThickness = 1.0f;

        Profile shotgun;
        shotgun.name = L"Shotgun";
        shotgun.config.preset = PresetType::CircleDot;
        shotgun.config.circleRadius = 18.0f;
        shotgun.config.lineThickness = 2.0f;
        shotgun.config.dotSize = 2.0f;
        shotgun.config.color = { 0, 229, 255, 255 };
        shotgun.config.enableOutline = true;
        shotgun.config.outlineThickness = 1.0f;

        s.profiles = { rifle, sniper, shotgun };
        s.activeProfileIndex = 0;
        s.weapons = CreateDefaultWeapons();
        return s;
    }
};

} // namespace rz
