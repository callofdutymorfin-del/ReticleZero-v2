#pragma once

#include "CrosshairConfig.h"
#include <string>

namespace rz {

enum class StrKey : int {
    // Header
    AppTitle,
    ModeBadgeNormal,
    ModeBadgePro,
    Exit,
    Undo,
    Redo,
    UndoTooltip,
    RedoTooltip,

    // 4-Tab Icon/Text Bar (Strict Normal vs Pro separation, 1:1 with Preview)
    TabNormal,
    TabCs2Pro,
    TabHud,
    TabApp,

    // Crosshair Tab Accordions
    SecShapeSize,
    SecColor,
    SecDotOutline,
    SecPosition,
    EditingWeaponPrefix,

    // Presets
    PresetClassic,
    PresetDot,
    PresetCircle,
    PresetTShape,
    PresetXShape,
    PresetCircleDot,
    PresetCustomPng,
    LoadPng,

    // Geometry Sliders
    PngScale,
    LineLength,
    Thickness,
    CenterGap,
    CircleRadius,
    RotationAngle,
    MainOpacity,

    // Color Section
    ColorChannel,
    ChannelMain,
    ChannelDot,
    ChannelOutline,
    QuickColors,
    FullPaletteTitle,
    ModeRgb,
    ModeHsv,
    RedChannel,
    GreenChannel,
    BlueChannel,
    HueChannel,
    SatChannel,
    ValChannel,
    ChannelOpacity,

    // Dot & Outline Section
    IndependentCenterDot,
    CenterDotSize,
    ContrastOutline,
    OutlineThickness,
    EditColor,

    // Position Section
    OffsetX,
    OffsetY,
    ResetCenter,

    // CS2 Pro Tab
    NormalMode,
    ProModeCs2,
    WeaponLabel,
    SaveWeapon,
    CopyNormal,
    HideWhenScoped,
    EditWeaponCrosshair,
    SelectCs2Folder,
    Cs2ConnectedActive,
    Cs2InMenu,
    Cs2ReadyAuto,
    Cs2Waiting,
    Cs2NotDetected,
    Cs2RestartTip,

    // HUD Tab Accordions
    SecPerfHud,
    SecCornerGear,
    HudShowFps,
    HudShowCpu,
    HudShowGpu,
    HudOpacity,
    RefreshRate,
    ShowCornerGear,
    GearCornerLabel,
    CornerTopRight,
    CornerTopLeft,
    GearIdleOpacity,

    // App Tab Accordions
    SecProfilesDisplay,
    SecGlobalHotkeys,
    SecStartupReset,
    ProfileLabel,
    NewProfile,
    DeleteProfile,
    TargetDisplay,
    HotkeyToggleCrosshair,
    HotkeyToggleGear,
    HotkeyNextProfile,
    PressKeyCombo,
    LaunchStartup,
    ExportConfig,
    ResetAllSettings,

    // Footer & Notices
    FooterAutoSaved,
    Save,
    Saved,
    Done
};

inline bool IsRtlLanguage(AppLanguage lang) noexcept {
    return lang == AppLanguage::Fa;
}

inline const wchar_t* GetLanguageLocaleName(AppLanguage lang) noexcept {
    return (lang == AppLanguage::Fa) ? L"fa-ir" : L"en-us";
}

inline const wchar_t* Tr(AppLanguage lang, StrKey key) noexcept {
    const bool fa = (lang == AppLanguage::Fa);
    switch (key) {
        case StrKey::AppTitle:              return fa ? L"تنظیمات نشانه" : L"ReticleZero";
        case StrKey::ModeBadgeNormal:       return fa ? L"عادی" : L"Normal";
        case StrKey::ModeBadgePro:          return fa ? L"حرفه‌ای" : L"Pro";
        case StrKey::Exit:                  return fa ? L"خروج" : L"Exit";
        case StrKey::Undo:                  return fa ? L"برگشت" : L"Undo";
        case StrKey::Redo:                  return fa ? L"جلو" : L"Redo";
        case StrKey::UndoTooltip:           return fa ? L"برگشت (Ctrl+Z)" : L"Undo (Ctrl+Z)";
        case StrKey::RedoTooltip:           return fa ? L"جلو (Ctrl+Y)" : L"Redo (Ctrl+Y)";

        case StrKey::TabNormal:             return fa ? L"عادی" : L"Normal";
        case StrKey::TabCs2Pro:             return fa ? L"حرفه‌ای" : L"Pro (CS2)";
        case StrKey::TabHud:                return fa ? L"عملکرد" : L"HUD";
        case StrKey::TabApp:                return fa ? L"برنامه" : L"App";

        case StrKey::SecShapeSize:          return fa ? L"شکل و اندازه" : L"Shape & Size";
        case StrKey::SecColor:              return fa ? L"رنگ" : L"Color";
        case StrKey::SecDotOutline:         return fa ? L"نقطه و حاشیه" : L"Dot & Outline";
        case StrKey::SecPosition:           return fa ? L"موقعیت" : L"Position";
        case StrKey::EditingWeaponPrefix:   return fa ? L"ویرایش سلاح: " : L"Editing: ";

        case StrKey::PresetClassic:         return fa ? L"کلاسیک +" : L"Classic +";
        case StrKey::PresetDot:             return fa ? L"نقطه" : L"Dot";
        case StrKey::PresetCircle:          return fa ? L"دایره" : L"Circle";
        case StrKey::PresetTShape:          return fa ? L"شکل T" : L"T-Shape";
        case StrKey::PresetXShape:          return fa ? L"ضربدر X" : L"X-Shape";
        case StrKey::PresetCircleDot:       return fa ? L"دایره+نقطه" : L"Circle+Dot";
        case StrKey::PresetCustomPng:       return fa ? L"PNG" : L"PNG";
        case StrKey::LoadPng:               return fa ? L"آپلود" : L"Upload";

        case StrKey::PngScale:              return fa ? L"مقیاس PNG" : L"PNG Scale";
        case StrKey::LineLength:            return fa ? L"طول خط" : L"Line Length";
        case StrKey::Thickness:             return fa ? L"ضخامت" : L"Thickness";
        case StrKey::CenterGap:             return fa ? L"فاصله مرکز" : L"Center Gap";
        case StrKey::CircleRadius:          return fa ? L"شعاع دایره" : L"Circle Radius";
        case StrKey::RotationAngle:         return fa ? L"زاویه چرخش" : L"Rotation";
        case StrKey::MainOpacity:           return fa ? L"شفافیت" : L"Opacity";

        case StrKey::ColorChannel:          return fa ? L"کانال" : L"Channel";
        case StrKey::ChannelMain:           return fa ? L"اصلی" : L"Main";
        case StrKey::ChannelDot:            return fa ? L"نقطه" : L"Dot";
        case StrKey::ChannelOutline:        return fa ? L"حاشیه" : L"Outline";
        case StrKey::QuickColors:           return fa ? L"رنگ‌های سریع" : L"Quick Colors";
        case StrKey::FullPaletteTitle:      return fa ? L"پالت کامل رنگ" : L"Full Color Palette";
        case StrKey::ModeRgb:               return L"RGB";
        case StrKey::ModeHsv:               return L"HSV";
        case StrKey::RedChannel:            return fa ? L"قرمز (R)" : L"Red (R)";
        case StrKey::GreenChannel:          return fa ? L"سبز (G)" : L"Green (G)";
        case StrKey::BlueChannel:           return fa ? L"آبی (B)" : L"Blue (B)";
        case StrKey::HueChannel:            return fa ? L"فام (H)" : L"Hue (H)";
        case StrKey::SatChannel:            return fa ? L"اشباع (S)" : L"Sat (S)";
        case StrKey::ValChannel:            return fa ? L"روشنایی (V)" : L"Val (V)";
        case StrKey::ChannelOpacity:        return fa ? L"شفافیت کانال" : L"Channel Opacity";

        case StrKey::IndependentCenterDot:  return fa ? L"نقطه مرکزی مستقل" : L"Independent Center Dot";
        case StrKey::CenterDotSize:         return fa ? L"اندازه نقطه" : L"Dot Size";
        case StrKey::ContrastOutline:       return fa ? L"حاشیه کنتراست" : L"Contrast Outline";
        case StrKey::OutlineThickness:      return fa ? L"ضخامت حاشیه" : L"Outline Width";
        case StrKey::EditColor:             return fa ? L"تغییر رنگ" : L"Color";

        case StrKey::OffsetX:               return fa ? L"افقی X" : L"Offset X";
        case StrKey::OffsetY:               return fa ? L"عمودی Y" : L"Offset Y";
        case StrKey::ResetCenter:           return fa ? L"مرکز" : L"Reset";

        case StrKey::NormalMode:            return fa ? L"حالت عادی" : L"Normal Mode";
        case StrKey::ProModeCs2:            return fa ? L"حالت حرفه‌ای CS2" : L"Pro Mode (CS2)";
        case StrKey::WeaponLabel:           return fa ? L"سلاح فعال" : L"Weapon Profile";
        case StrKey::SaveWeapon:            return fa ? L"ذخیره سلاح" : L"Save";
        case StrKey::CopyNormal:            return fa ? L"کپی از عادی" : L"Copy Normal";
        case StrKey::HideWhenScoped:        return fa ? L"مخفی هنگام اسکوپ (AWP)" : L"Hide when Scoped (AWP)";
        case StrKey::EditWeaponCrosshair:   return fa ? L"ویرایش نشانه این سلاح" : L"Edit Weapon Crosshair";
        case StrKey::SelectCs2Folder:       return fa ? L"انتخاب پوشه CS2" : L"Select CS2 Folder";
        case StrKey::Cs2ConnectedActive:    return fa ? L"متصل · فعال: " : L"Connected · Active: ";
        case StrKey::Cs2InMenu:             return fa ? L"در منو" : L"In Menu";
        case StrKey::Cs2ReadyAuto:          return fa ? L"CS2 آماده (خودکار)" : L"CS2 Ready (Auto)";
        case StrKey::Cs2Waiting:            return fa ? L"در انتظار CS2..." : L"Waiting for CS2...";
        case StrKey::Cs2NotDetected:        return fa ? L"CS2 پیدا نشد" : L"CS2 Not Found";
        case StrKey::Cs2RestartTip:         return fa ? L"برای فعال‌سازی، یک بار CS2 را ری‌استارت کنید." : L"Restart CS2 once to activate auto-switch.";

        case StrKey::SecPerfHud:            return fa ? L"نوار عملکرد (بالا-چپ)" : L"Performance HUD";
        case StrKey::SecCornerGear:         return fa ? L"آیکون گوشه صفحه" : L"Corner Gear Icon";
        case StrKey::HudShowFps:            return fa ? L"نمایش فریم‌ریت (FPS)" : L"Show FPS";
        case StrKey::HudShowCpu:            return fa ? L"دمای پردازنده (CPU)" : L"CPU Temp (°C)";
        case StrKey::HudShowGpu:            return fa ? L"دمای گرافیک (GPU)" : L"GPU Temp (°C)";
        case StrKey::HudOpacity:            return fa ? L"شفافیت نوار" : L"HUD Opacity";
        case StrKey::RefreshRate:           return fa ? L"بازه بروزرسانی" : L"Refresh Rate";
        case StrKey::ShowCornerGear:        return fa ? L"نمایش آیکون چرخ‌دنده" : L"Show Corner Gear";
        case StrKey::GearCornerLabel:       return fa ? L"گوشه صفحه" : L"Corner";
        case StrKey::CornerTopRight:        return fa ? L"بالا راست" : L"Top-Right";
        case StrKey::CornerTopLeft:         return fa ? L"بالا چپ" : L"Top-Left";
        case StrKey::GearIdleOpacity:       return fa ? L"شفافیت عادی" : L"Idle Opacity";

        case StrKey::SecProfilesDisplay:    return fa ? L"پروفایل و نمایشگر" : L"Profiles & Display";
        case StrKey::SecGlobalHotkeys:      return fa ? L"کلیدهای میانبر" : L"Global Hotkeys";
        case StrKey::SecStartupReset:       return fa ? L"شروع و بازنشانی" : L"Startup & Reset";
        case StrKey::ProfileLabel:          return fa ? L"پروفایل" : L"Profile";
        case StrKey::NewProfile:            return fa ? L"+ جدید" : L"+ New";
        case StrKey::DeleteProfile:         return fa ? L"حذف" : L"Delete";
        case StrKey::TargetDisplay:         return fa ? L"مانیتور هدف" : L"Target Display";
        case StrKey::HotkeyToggleCrosshair: return fa ? L"تغییر وضعیت نشانه" : L"Toggle Crosshair";
        case StrKey::HotkeyToggleGear:      return fa ? L"نمایش/مخفی آیکون" : L"Show/Hide Gear";
        case StrKey::HotkeyNextProfile:     return fa ? L"پروفایل بعدی" : L"Next Profile";
        case StrKey::PressKeyCombo:         return fa ? L"کلید بزنید..." : L"Press keys...";
        case StrKey::LaunchStartup:         return fa ? L"اجرای خودکار با ویندوز" : L"Launch at Startup";
        case StrKey::ExportConfig:          return fa ? L"فایل config.json" : L"Export config.json";
        case StrKey::ResetAllSettings:      return fa ? L"بازنشانی تنظیمات" : L"Reset All";

        case StrKey::FooterAutoSaved:       return fa ? L"ذخیره خودکار · ESC" : L"Auto-saved · ESC";
        case StrKey::Save:                  return fa ? L"ذخیره" : L"Save";
        case StrKey::Saved:                 return fa ? L"ذخیره شد" : L"Saved";
        case StrKey::Done:                  return fa ? L"بستن" : L"Done";
    }
    return L"";
}

} // namespace rz
