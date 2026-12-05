#include "SettingsPanel.h"
#include "../core/ConfigManager.h"

#include <commdlg.h>
#include <dwmapi.h>
#include <windowsx.h>
#include <algorithm>
#include <cmath>
#include <cwctype>

namespace rz {

namespace {
constexpr wchar_t kSettingsClassName[] = L"ReticleZeroSettingsPanel";

// Spacious dimensions matching React Preview 1:1 (400x640 DIP default, dynamically sized to monitor)
constexpr float kDefaultPanelWidthDip  = 400.0f;
constexpr float kDefaultPanelHeightDip = 640.0f;
constexpr float kCornerRadiusDip       = 14.0f;

constexpr float kHeaderHeight    = 48.0f;
constexpr float kTabBarTop       = 48.0f;
constexpr float kTabBarHeight    = 38.0f;
constexpr float kBodyTop         = 86.0f;
constexpr float kFooterHeight    = 40.0f;
constexpr size_t kMaxUndoSteps   = 30;

constexpr int kIdHexField         = 9001;
constexpr int kIdProfileNameField = 9002;

constexpr DWORD kDwmwaUseImmersiveDarkMode   = 20;
constexpr DWORD kDwmwaWindowCornerPreference = 33;
constexpr DWORD kDwmwaBorderColor            = 34;
constexpr DWORD kDwmwaSystemBackdropType     = 38;
constexpr DWORD kDwmwcpRound                 = 2;
constexpr DWORD kDwmsbtTransientWindow       = 3;

enum AccentState : DWORD {
    ACCENT_DISABLED                 = 0,
    ACCENT_ENABLE_BLURBEHIND        = 3,
    ACCENT_ENABLE_ACRYLICBLURBEHIND = 4
};

struct AccentPolicy {
    DWORD accentState;
    DWORD accentFlags;
    DWORD gradientColor;
    DWORD animationId;
};

struct WindowCompositionAttribData {
    DWORD attrib;
    PVOID pvData;
    SIZE_T cbData;
};

using SetWindowCompositionAttributeFn = BOOL(WINAPI*)(HWND, WindowCompositionAttribData*);

// 9 most popular esports quick circular color dots (single tidy row + multicolor '+' expand button)
constexpr ColorRGBA kQuickColorDots[9] = {
    {   0, 255, 102, 255 }, // Esports Neon Green
    {   0, 229, 255, 255 }, // Electric Cyan
    {  41, 121, 255, 255 }, // Electric Blue
    { 255,  59,  48, 255 }, // Tactical Red
    { 255,  45, 149, 255 }, // Hot Pink
    { 255,   0, 255, 255 }, // Vivid Magenta
    { 255, 230,   0, 255 }, // Solar Yellow
    { 255, 109,   0, 255 }, // Blaze Orange
    { 255, 255, 255, 255 }  // Pure White
};

// Full 24 swatches inside the collapsible frosted-glass palette popover
constexpr ColorRGBA kPaletteSwatches[24] = {
    {   0, 255, 102, 255 }, { 163, 255,  18, 255 }, {   0, 229, 255, 255 }, { 100, 255, 218, 255 },
    {  41, 121, 255, 255 }, {  59, 130, 246, 255 }, { 139,  92, 246, 255 }, { 168,  85, 247, 255 },
    { 255,   0, 255, 255 }, { 255,  45, 149, 255 }, { 255,  92, 138, 255 }, { 255,  59,  48, 255 },
    { 225,  29,  72, 255 }, { 255, 109,   0, 255 }, { 255, 179,   0, 255 }, { 255, 230,   0, 255 },
    { 255, 255, 255, 255 }, { 203, 213, 225, 255 }, {  11,  14,  20, 255 }, { 152, 245, 177, 255 },
    { 147, 197, 253, 255 }, { 216, 180, 254, 255 }, { 253, 186, 116, 255 }, { 253, 164, 175, 255 }
};

bool PointInRect(const D2D1_RECT_F& r, float x, float y) noexcept {
    return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom;
}

std::wstring FormatInt(float v) {
    wchar_t buf[32]{};
    swprintf_s(buf, L"%.0f", v);
    return buf;
}

std::wstring FormatScale(float v) {
    wchar_t buf[32]{};
    swprintf_s(buf, L"%.2fx", v);
    return buf;
}

std::wstring FormatSignedPx(float v) {
    const int iv = static_cast<int>(std::round(v));
    wchar_t buf[32]{};
    if (iv > 0) swprintf_s(buf, L"+%d px", iv);
    else swprintf_s(buf, L"%d px", iv);
    return buf;
}

std::wstring ColorToHexW(const ColorRGBA& c) {
    const std::string hex = c.ToHex();
    return std::wstring(hex.begin(), hex.end());
}

bool TryParseHexW(const std::wstring& w, ColorRGBA& out) noexcept {
    std::string ascii;
    ascii.reserve(w.size());
    for (wchar_t ch : w) {
        if (ch > 127) return false;
        ascii.push_back(static_cast<char>(ch));
    }
    return ColorRGBA::TryParseHex(ascii, out);
}

const wchar_t* PresetShortLabel(AppLanguage lang, PresetType p) noexcept {
    switch (p) {
        case PresetType::Classic:   return Tr(lang, StrKey::PresetClassic);
        case PresetType::Dot:       return Tr(lang, StrKey::PresetDot);
        case PresetType::Circle:    return Tr(lang, StrKey::PresetCircle);
        case PresetType::TShape:    return Tr(lang, StrKey::PresetTShape);
        case PresetType::XShape:    return Tr(lang, StrKey::PresetXShape);
        case PresetType::CircleDot: return Tr(lang, StrKey::PresetCircleDot);
        case PresetType::CustomPng: return Tr(lang, StrKey::PresetCustomPng);
    }
    return Tr(lang, StrKey::PresetClassic);
}

} // namespace

SettingsPanel::SettingsPanel(D2DContext& ctx, AppSettings& settings, MonitorManager& monitors, SettingsCallbacks callbacks)
    : ctx_(ctx), settings_(settings), monitors_(monitors), callbacks_(std::move(callbacks)) {}

SettingsPanel::~SettingsPanel() {
    Destroy();
}

void SettingsPanel::UpdateCs2Status(const Cs2AutoSetupStatus& setupStatus, const Cs2LiveState& liveState) {
    cs2Setup_ = setupStatus;
    cs2Live_ = liveState;
    Refresh();
}

int SettingsPanel::FindSelectedWeaponIndex() const noexcept {
    const std::string key = NormalizeCs2WeaponKey(settings_.selectedWeaponKey);
    for (size_t i = 0; i < kCs2WeaponCatalog.size(); ++i) {
        if (key == kCs2WeaponCatalog[i].key) {
            return static_cast<int>(i);
        }
    }
    return 0;
}

ColorRGBA& SettingsPanel::ActiveColorTarget() {
    auto& cfg = settings_.ActiveEditConfig();
    if (colorTarget_ == 1) return cfg.centerDotColor;
    if (colorTarget_ == 2) return cfg.outlineColor;
    return cfg.color;
}

float& SettingsPanel::ActiveOpacityTarget() {
    auto& cfg = settings_.ActiveEditConfig();
    if (colorTarget_ == 1) return cfg.centerDotOpacity;
    if (colorTarget_ == 2) return cfg.outlineOpacity;
    return cfg.opacity;
}

std::string SettingsPanel::ActiveHistoryScopeKey() const {
    if (settings_.mode == CrosshairMode::Pro) {
        return "pro:" + NormalizeCs2WeaponKey(settings_.selectedWeaponKey);
    }
    return "normal:" + std::to_string(settings_.activeProfileIndex);
}

bool SettingsPanel::CanUndo() const noexcept {
    auto it = historyByScope_.find(ActiveHistoryScopeKey());
    return it != historyByScope_.end() && !it->second.undo.empty();
}

bool SettingsPanel::CanRedo() const noexcept {
    auto it = historyByScope_.find(ActiveHistoryScopeKey());
    return it != historyByScope_.end() && !it->second.redo.empty();
}

void SettingsPanel::PushHistorySnapshot(const CrosshairConfig& before, const CrosshairConfig& after) {
    if (before == after) return;
    auto& stack = historyByScope_[ActiveHistoryScopeKey()];
    stack.undo.push_back(before);
    if (stack.undo.size() > kMaxUndoSteps) {
        stack.undo.erase(stack.undo.begin(), stack.undo.begin() + (stack.undo.size() - kMaxUndoSteps));
    }
    stack.redo.clear();
}

void SettingsPanel::RecordConfigMutation(const std::function<void(CrosshairConfig&)>& mutator) {
    auto& cfg = settings_.ActiveEditConfig();
    const CrosshairConfig before = cfg;
    mutator(cfg);
    cfg.Clamp();
    PushHistorySnapshot(before, cfg);
    if (callbacks_.onConfigChanged) callbacks_.onConfigChanged();
}

void SettingsPanel::CommitActiveSliderDrag() {
    if (!hasSliderDragSnapshot_) return;
    hasSliderDragSnapshot_ = false;
    const auto& current = settings_.ActiveEditConfig();
    PushHistorySnapshot(sliderDragBeforeSnapshot_, current);
}

void SettingsPanel::Undo() {
    CommitActiveSliderDrag();
    auto it = historyByScope_.find(ActiveHistoryScopeKey());
    if (it == historyByScope_.end() || it->second.undo.empty()) return;

    auto& cfg = settings_.ActiveEditConfig();
    it->second.redo.push_back(cfg);
    if (it->second.redo.size() > kMaxUndoSteps) {
        it->second.redo.erase(it->second.redo.begin());
    }
    cfg = it->second.undo.back();
    it->second.undo.pop_back();

    if (callbacks_.onConfigChanged) callbacks_.onConfigChanged();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void SettingsPanel::Redo() {
    CommitActiveSliderDrag();
    auto it = historyByScope_.find(ActiveHistoryScopeKey());
    if (it == historyByScope_.end() || it->second.redo.empty()) return;

    auto& cfg = settings_.ActiveEditConfig();
    it->second.undo.push_back(cfg);
    if (it->second.undo.size() > kMaxUndoSteps) {
        it->second.undo.erase(it->second.undo.begin());
    }
    cfg = it->second.redo.back();
    it->second.redo.pop_back();

    if (callbacks_.onConfigChanged) callbacks_.onConfigChanged();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void SettingsPanel::ClearHistory() noexcept {
    hasSliderDragSnapshot_ = false;
    historyByScope_.clear();
}

D2D1_RECT_F SettingsPanel::PlaceRect(D2D1_RECT_F ltrRect) const noexcept {
    if (!IsRtl()) return ltrRect;
    return D2D1::RectF(
        panelWidthDip_ - ltrRect.right,
        ltrRect.top,
        panelWidthDip_ - ltrRect.left,
        ltrRect.bottom
    );
}

D2D1_RECT_F SettingsPanel::OffsetScroll(const D2D1_RECT_F& r, bool scrollable) const noexcept {
    if (!scrollable) return r;
    return D2D1::RectF(r.left, r.top - scrollY_, r.right, r.bottom - scrollY_);
}

float SettingsPanel::MeasureTextWidth(const std::wstring& text, IDWriteTextFormat* format) const noexcept {
    if (!ctx_.DWrite() || !format || text.empty()) return 0.0f;
    Microsoft::WRL::ComPtr<IDWriteTextLayout> layout;
    if (FAILED(ctx_.DWrite()->CreateTextLayout(
            text.c_str(),
            static_cast<UINT32>(text.size()),
            format,
            1000.0f,
            40.0f,
            layout.GetAddressOf())) || !layout) {
        return static_cast<float>(text.size()) * 6.5f;
    }
    layout->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    DWRITE_TEXT_METRICS metrics{};
    if (SUCCEEDED(layout->GetMetrics(&metrics))) {
        return std::ceil(metrics.widthIncludingTrailingWhitespace);
    }
    return static_cast<float>(text.size()) * 6.5f;
}

void SettingsPanel::DrawLocalizedText(
    const std::wstring& text,
    IDWriteTextFormat* format,
    const D2D1_RECT_F& rect,
    ID2D1Brush* brush,
    DWRITE_TEXT_ALIGNMENT align,
    DWRITE_PARAGRAPH_ALIGNMENT valign
) const {
    if (!rt_ || !ctx_.DWrite() || !format || !brush || text.empty()) return;

    const float maxW = std::max(1.0f, rect.right - rect.left);
    const float maxH = std::max(1.0f, rect.bottom - rect.top);

    Microsoft::WRL::ComPtr<IDWriteTextLayout> layout;
    if (FAILED(ctx_.DWrite()->CreateTextLayout(
            text.c_str(),
            static_cast<UINT32>(text.size()),
            format,
            maxW,
            maxH,
            layout.GetAddressOf())) || !layout) {
        return;
    }

    // Native DirectWrite cursive Persian (RTL) shaping & alignment
    layout->SetReadingDirection(IsRtl() ? DWRITE_READING_DIRECTION_RIGHT_TO_LEFT : DWRITE_READING_DIRECTION_LEFT_TO_RIGHT);
    layout->SetFlowDirection(DWRITE_FLOW_DIRECTION_TOP_TO_BOTTOM);
    layout->SetTextAlignment(align);
    layout->SetParagraphAlignment(valign);
    layout->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);

    DWRITE_TRIMMING trimming{};
    trimming.granularity = DWRITE_TRIMMING_GRANULARITY_CHARACTER;
    Microsoft::WRL::ComPtr<IDWriteInlineObject> ellipsis;
    if (SUCCEEDED(ctx_.DWrite()->CreateEllipsisTrimmingSign(format, ellipsis.GetAddressOf()))) {
        layout->SetTrimming(&trimming, ellipsis.Get());
    }

    rt_->DrawTextLayout(D2D1::Point2F(rect.left, rect.top), layout.Get(), brush, D2D1_DRAW_TEXT_OPTIONS_CLIP);
}

void SettingsPanel::DrawTabIcon(int iconIndex, float cx, float cy, ID2D1Brush* brush) const {
    if (!rt_ || !brush) return;
    switch (iconIndex) {
        case 0: // Crosshair reticle glyph
            rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), 4.0f, 4.0f), brush, 1.15f);
            rt_->DrawLine(D2D1::Point2F(cx - 6.0f, cy), D2D1::Point2F(cx - 2.5f, cy), brush, 1.15f);
            rt_->DrawLine(D2D1::Point2F(cx + 2.5f, cy), D2D1::Point2F(cx + 6.0f, cy), brush, 1.15f);
            rt_->DrawLine(D2D1::Point2F(cx, cy - 6.0f), D2D1::Point2F(cx, cy - 2.5f), brush, 1.15f);
            rt_->DrawLine(D2D1::Point2F(cx, cy + 2.5f), D2D1::Point2F(cx, cy + 6.0f), brush, 1.15f);
            break;
        case 1: // CS2 Pro target glyph
            rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), 5.2f, 5.2f), brush, 1.15f);
            rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), 2.3f, 2.3f), brush, 1.15f);
            rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), 0.9f, 0.9f), brush);
            break;
        case 2: // HUD pulse/activity glyph
            rt_->DrawLine(D2D1::Point2F(cx - 5.5f, cy + 0.5f), D2D1::Point2F(cx - 2.8f, cy + 0.5f), brush, 1.2f);
            rt_->DrawLine(D2D1::Point2F(cx - 2.8f, cy + 0.5f), D2D1::Point2F(cx - 1.2f, cy - 4.2f), brush, 1.2f);
            rt_->DrawLine(D2D1::Point2F(cx - 1.2f, cy - 4.2f), D2D1::Point2F(cx + 1.2f, cy + 4.2f), brush, 1.2f);
            rt_->DrawLine(D2D1::Point2F(cx + 1.2f, cy + 4.2f), D2D1::Point2F(cx + 2.8f, cy + 0.5f), brush, 1.2f);
            rt_->DrawLine(D2D1::Point2F(cx + 2.8f, cy + 0.5f), D2D1::Point2F(cx + 5.5f, cy + 0.5f), brush, 1.2f);
            break;
        case 3: // App sliders glyph
            rt_->DrawLine(D2D1::Point2F(cx - 5.0f, cy - 3.2f), D2D1::Point2F(cx + 5.0f, cy - 3.2f), brush, 1.1f);
            rt_->DrawLine(D2D1::Point2F(cx - 5.0f, cy),        D2D1::Point2F(cx + 5.0f, cy),        brush, 1.1f);
            rt_->DrawLine(D2D1::Point2F(cx - 5.0f, cy + 3.2f), D2D1::Point2F(cx + 5.0f, cy + 3.2f), brush, 1.1f);
            rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx - 1.8f, cy - 3.2f), 1.5f, 1.5f), brush);
            rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx + 2.2f, cy),        1.5f, 1.5f), brush);
            rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx - 0.5f, cy + 3.2f), 1.5f, 1.5f), brush);
            break;
        default:
            break;
    }
}

void SettingsPanel::DrawChevron(float cx, float cy, bool expanded, ID2D1Brush* brush) const {
    if (!rt_ || !brush) return;
    if (expanded) {
        // Down chevron
        rt_->DrawLine(D2D1::Point2F(cx - 3.2f, cy - 1.4f), D2D1::Point2F(cx, cy + 2.0f), brush, 1.35f);
        rt_->DrawLine(D2D1::Point2F(cx, cy + 2.0f), D2D1::Point2F(cx + 3.2f, cy - 1.4f), brush, 1.35f);
    } else if (IsRtl()) {
        // Left-pointing chevron for RTL collapsed section
        rt_->DrawLine(D2D1::Point2F(cx + 1.5f, cy - 3.2f), D2D1::Point2F(cx - 1.8f, cy), brush, 1.35f);
        rt_->DrawLine(D2D1::Point2F(cx - 1.8f, cy), D2D1::Point2F(cx + 1.5f, cy + 3.2f), brush, 1.35f);
    } else {
        // Right-pointing chevron for LTR collapsed section
        rt_->DrawLine(D2D1::Point2F(cx - 1.5f, cy - 3.2f), D2D1::Point2F(cx + 1.8f, cy), brush, 1.35f);
        rt_->DrawLine(D2D1::Point2F(cx + 1.8f, cy), D2D1::Point2F(cx - 1.5f, cy + 3.2f), brush, 1.35f);
    }
}

void SettingsPanel::DrawPowerIcon(float cx, float cy, ID2D1Brush* brush) const {
    if (!rt_ || !brush) return;
    rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy + 0.6f), 4.2f, 4.2f), brush, 1.3f);
    rt_->DrawLine(D2D1::Point2F(cx, cy - 4.8f), D2D1::Point2F(cx, cy - 0.6f), brush, 1.4f);
}

void SettingsPanel::DrawUndoRedoIcon(bool isRedo, float cx, float cy, ID2D1Brush* brush) const {
    if (!rt_ || !brush) return;
    const float dir = isRedo ? 1.0f : -1.0f;
    // Curved turn arrow shaft
    rt_->DrawLine(D2D1::Point2F(cx - dir * 4.2f, cy - 1.5f), D2D1::Point2F(cx + dir * 2.5f, cy - 1.5f), brush, 1.35f);
    rt_->DrawLine(D2D1::Point2F(cx - dir * 4.2f, cy - 1.5f), D2D1::Point2F(cx - dir * 4.2f, cy + 3.2f), brush, 1.35f);
    rt_->DrawLine(D2D1::Point2F(cx - dir * 4.2f, cy + 3.2f), D2D1::Point2F(cx + dir * 1.5f, cy + 3.2f), brush, 1.35f);
    // Arrowhead pointing in direction of Undo (left) or Redo (right)
    const float tipX = cx + dir * 3.8f;
    const float tipY = cy - 1.5f;
    rt_->DrawLine(D2D1::Point2F(tipX, tipY), D2D1::Point2F(tipX - dir * 2.8f, tipY - 2.6f), brush, 1.35f);
    rt_->DrawLine(D2D1::Point2F(tipX, tipY), D2D1::Point2F(tipX - dir * 2.8f, tipY + 2.6f), brush, 1.35f);
}

void SettingsPanel::ApplyFrostedGlassBackdrop() {
    if (!hwnd_) return;

    const MARGINS margins{ -1, -1, -1, -1 };
    DwmExtendFrameIntoClientArea(hwnd_, &margins);

    const BOOL darkMode = TRUE;
    DwmSetWindowAttribute(hwnd_, kDwmwaUseImmersiveDarkMode, &darkMode, sizeof(darkMode));

    const DWORD roundPref = kDwmwcpRound;
    nativeRoundedCorners_ = SUCCEEDED(
        DwmSetWindowAttribute(hwnd_, kDwmwaWindowCornerPreference, &roundPref, sizeof(roundPref))
    );

    const COLORREF subtleBorder = RGB(58, 70, 88);
    DwmSetWindowAttribute(hwnd_, kDwmwaBorderColor, &subtleBorder, sizeof(subtleBorder));

    const DWORD acrylicBackdrop = kDwmsbtTransientWindow;
    const HRESULT hrWin11Backdrop = DwmSetWindowAttribute(
        hwnd_, kDwmwaSystemBackdropType, &acrylicBackdrop, sizeof(acrylicBackdrop)
    );

    if (FAILED(hrWin11Backdrop)) {
        if (HMODULE user32 = GetModuleHandleW(L"user32.dll")) {
            auto setCompAttr = reinterpret_cast<SetWindowCompositionAttributeFn>(
                GetProcAddress(user32, "SetWindowCompositionAttribute")
            );
            if (setCompAttr) {
                AccentPolicy policy{ ACCENT_ENABLE_ACRYLICBLURBEHIND, 2, 0xC2170E0A, 0 };
                WindowCompositionAttribData data{ 19, &policy, sizeof(policy) };
                setCompAttr(hwnd_, &data);
            }
        }
    }
}

bool SettingsPanel::Create(HINSTANCE hInstance) {
    WNDCLASSEXW wc{};
    wc.cbSize        = sizeof(wc);
    wc.style         = CS_HREDRAW | CS_VREDRAW | CS_DBLCLKS;
    wc.lpfnWndProc   = WndProc;
    wc.hInstance     = hInstance;
    wc.hbrBackground = nullptr;
    wc.lpszClassName = kSettingsClassName;
    wc.hCursor       = LoadCursorW(nullptr, IDC_ARROW);
    RegisterClassExW(&wc);

    hwnd_ = CreateWindowExW(
        WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
        kSettingsClassName,
        L"ReticleZero",
        WS_POPUP,
        0, 0, static_cast<int>(panelWidthDip_), static_cast<int>(panelHeightDip_),
        nullptr,
        nullptr,
        hInstance,
        this
    );

    if (!hwnd_) return false;
    ApplyFrostedGlassBackdrop();
    return true;
}

void SettingsPanel::Destroy() noexcept {
    DiscardRenderResources();
    if (hwnd_) {
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
}

void SettingsPanel::ReanchorToCorner(const RECT& gearRect, const MonitorInfo& monitor) {
    hasUserDraggedPos_ = false;
    lastGearRect_ = gearRect;
    activeMonitor_ = monitor;
    lastTargetMonitor_ = monitor;
    if (visible_) {
        ShowAnchoredTo(gearRect, monitor);
    }
}

void SettingsPanel::ShowAnchoredTo(const RECT& gearRect, const MonitorInfo& monitor) {
    if (!hwnd_) return;

    activeMonitor_ = monitor;
    lastTargetMonitor_ = monitor;
    lastGearRect_ = gearRect;
    dpiScale_ = monitor.DpiScale();

    const float workWidthDip = std::max(360.0f, static_cast<float>(monitor.workArea.right - monitor.workArea.left) / dpiScale_);
    const float workHeightDip = std::max(420.0f, static_cast<float>(monitor.workArea.bottom - monitor.workArea.top) / dpiScale_);

    // Spacious 400 DIP width that never restricts or clips Persian/English text,
    // while keeping the panel strictly on its side of the center crosshair safe zone.
    const float maxSideWidthDip = std::floor(workWidthDip * 0.5f - 16.0f - 64.0f);
    const float hardCapWidthDip = std::max(280.0f, workWidthDip - 32.0f);
    const float minComfortableDip = std::min(368.0f, hardCapWidthDip);
    panelWidthDip_ = std::min({ kDefaultPanelWidthDip, hardCapWidthDip, std::max(minComfortableDip, maxSideWidthDip) });
    panelHeightDip_ = std::max(340.0f, std::min(kDefaultPanelHeightDip, workHeightDip - 64.0f));

    const int widthPx  = static_cast<int>(std::round(panelWidthDip_ * dpiScale_));
    const int heightPx = static_cast<int>(std::round(panelHeightDip_ * dpiScale_));
    const int edgePadPx = static_cast<int>(std::round(16.0f * dpiScale_));
    const int gapPx    = static_cast<int>(std::round(10.0f * dpiScale_));

    int x = 0;
    int y = 0;
    if (hasUserDraggedPos_) {
        x = userDraggedPosPx_.x;
        y = userDraggedPosPx_.y;
    } else {
        x = (settings_.gearCorner == GearCorner::TopRight)
            ? (monitor.workArea.right - edgePadPx - widthPx)
            : (monitor.workArea.left + edgePadPx);
        y = gearRect.bottom + gapPx;
    }

    const int minX = static_cast<int>(monitor.workArea.left + 8);
    const int maxX = std::max(minX, static_cast<int>(monitor.workArea.right - widthPx - 8));
    const int minY = static_cast<int>(monitor.workArea.top + 8);
    const int maxY = std::max(minY, static_cast<int>(monitor.workArea.bottom - heightPx - 8));
    x = std::clamp(x, minX, maxX);
    y = std::clamp(y, minY, maxY);

    editingFieldId_ = -1;
    capturingHotkeySlot_ = 0;
    if (activeTab_ == 0 || activeTab_ == 1) {
        activeTab_ = (settings_.mode == CrosshairMode::Pro) ? 1 : 0;
    }

    if (!nativeRoundedCorners_) {
        const int radiusPx = static_cast<int>(std::round(kCornerRadiusDip * dpiScale_));
        HRGN rgn = CreateRoundRectRgn(0, 0, widthPx + 1, heightPx + 1, radiusPx * 2, radiusPx * 2);
        SetWindowRgn(hwnd_, rgn, TRUE);
    }

    SetWindowPos(hwnd_, HWND_TOPMOST, x, y, widthPx, heightPx, SWP_SHOWWINDOW | SWP_FRAMECHANGED);
    if (rt_) {
        rt_->Resize(D2D1::SizeU(static_cast<UINT32>(widthPx), static_cast<UINT32>(heightPx)));
        rt_->SetDpi(96.0f * dpiScale_, 96.0f * dpiScale_);
    }

    visible_ = true;
    SetForegroundWindow(hwnd_);
    SetFocus(hwnd_);
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void SettingsPanel::Hide() {
    if (!hwnd_ || !visible_) return;
    CommitActiveSliderDrag();
    visible_ = false;
    draggingWindow_ = false;
    draggingControlId_ = -1;
    editingFieldId_ = -1;
    capturingHotkeySlot_ = 0;
    ShowWindow(hwnd_, SW_HIDE);
    if (callbacks_.onPanelClosed) {
        callbacks_.onPanelClosed();
    }
}

void SettingsPanel::Refresh() const {
    if (hwnd_ && visible_) {
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

bool SettingsPanel::EnsureRenderResources() {
    if (!hwnd_ || !ctx_.D2D() || !ctx_.DWrite()) return false;

    if (!rt_) {
        RECT rc{};
        GetClientRect(hwnd_, &rc);
        D2D1_SIZE_U size = D2D1::SizeU(
            static_cast<UINT32>(std::max<LONG>(1, rc.right - rc.left)),
            static_cast<UINT32>(std::max<LONG>(1, rc.bottom - rc.top))
        );
        D2D1_RENDER_TARGET_PROPERTIES rtProps = D2D1::RenderTargetProperties(
            D2D1_RENDER_TARGET_TYPE_DEFAULT,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED)
        );
        HRESULT hr = ctx_.D2D()->CreateHwndRenderTarget(
            rtProps,
            D2D1::HwndRenderTargetProperties(hwnd_, size),
            rt_.ReleaseAndGetAddressOf()
        );
        if (FAILED(hr)) return false;
        rt_->SetDpi(96.0f * dpiScale_, 96.0f * dpiScale_);
    }

    if (!fontTitle_ || fontLanguage_ != settings_.language) {
        fontTitle_.Reset();
        fontBody_.Reset();
        fontMono_.Reset();
        fontSmall_.Reset();

        const wchar_t* locale = GetLanguageLocaleName(settings_.language);
        const DWRITE_READING_DIRECTION dir = IsRtl()
            ? DWRITE_READING_DIRECTION_RIGHT_TO_LEFT
            : DWRITE_READING_DIRECTION_LEFT_TO_RIGHT;

        ctx_.DWrite()->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD,
            DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 12.5f, locale, fontTitle_.GetAddressOf());
        ctx_.DWrite()->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_MEDIUM,
            DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 11.0f, locale, fontBody_.GetAddressOf());
        ctx_.DWrite()->CreateTextFormat(L"Consolas", nullptr, DWRITE_FONT_WEIGHT_REGULAR,
            DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 10.0f, L"en-us", fontMono_.GetAddressOf());
        ctx_.DWrite()->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_MEDIUM,
            DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 9.8f, locale, fontSmall_.GetAddressOf());

        if (fontTitle_) fontTitle_->SetReadingDirection(dir);
        if (fontBody_)  fontBody_->SetReadingDirection(dir);
        if (fontSmall_) fontSmall_->SetReadingDirection(dir);
        fontLanguage_ = settings_.language;
    }

    return rt_ && fontTitle_ && fontBody_ && fontMono_ && fontSmall_;
}

void SettingsPanel::DiscardRenderResources() noexcept {
    rt_.Reset();
    fontTitle_.Reset();
    fontBody_.Reset();
    fontMono_.Reset();
    fontSmall_.Reset();
}

void SettingsPanel::OpenPngFileDialog() {
    wchar_t fileBuf[MAX_PATH]{};
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner   = hwnd_;
    ofn.lpstrFilter = L"PNG Images (*.png)\0*.png\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile   = fileBuf;
    ofn.nMaxFile    = MAX_PATH;
    ofn.Flags       = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;

    modalDialogOpen_ = true;
    const BOOL picked = GetOpenFileNameW(&ofn);
    modalDialogOpen_ = false;

    if (picked) {
        RecordConfigMutation([&](CrosshairConfig& cfg) {
            cfg.customPngPath = fileBuf;
            cfg.preset = PresetType::CustomPng;
        });
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
    SetForegroundWindow(hwnd_);
}

void SettingsPanel::RebuildLayout() {
    controls_.clear();
    cards_.clear();
    labels_.clear();

    int nextId = 1;
    const AppLanguage lang = settings_.language;
    auto& profile = settings_.ActiveProfile();
    auto& cfg = settings_.ActiveEditConfig();

    const float pad = 14.0f;
    const float w   = panelWidthDip_ - pad * 2.0f; // 372 DIP default
    const float inPad = 12.0f;
    const float inLeft = pad + inPad;
    const float inW = w - inPad * 2.0f;            // 348 DIP default
    const float bodyBottom = panelHeightDip_ - kFooterHeight;

    auto pushCtrl = [&](int id, ControlKind kind, D2D1_RECT_F ltrRect, std::wstring label,
                        std::wstring subLabel, bool active, bool scrollable,
                        float minV, float maxV, float val, ColorRGBA swatch,
                        std::function<void()> onClick, std::function<void(float)> onSlide,
                        int iconIndex = -1, bool hasSummaryDot = false,
                        bool disabled = false, std::wstring tooltip = L"") {
        Control c{};
        c.id = id;
        c.kind = kind;
        c.rect = PlaceRect(ltrRect);
        c.label = std::move(label);
        c.subLabel = std::move(subLabel);
        c.tooltip = std::move(tooltip);
        c.active = active;
        c.disabled = disabled;
        c.scrollable = scrollable;
        c.hasSummaryDot = hasSummaryDot;
        c.iconIndex = iconIndex;
        c.minVal = minV;
        c.maxVal = maxV;
        c.value = val;
        c.swatchColor = swatch;
        c.onClick = std::move(onClick);
        c.onSlide = std::move(onSlide);
        controls_.push_back(std::move(c));
    };

    auto pushLabel = [&](D2D1_RECT_F ltrRect, std::wstring text, bool scrollable,
                         bool mono = false, bool muted = false, bool accent = false, bool warning = false,
                         bool hasStatusDot = false, bool statusDotGreen = false,
                         DWRITE_TEXT_ALIGNMENT align = DWRITE_TEXT_ALIGNMENT_LEADING) {
        StaticLabel sl{};
        sl.rect = PlaceRect(ltrRect);
        sl.text = std::move(text);
        sl.scrollable = scrollable;
        sl.mono = mono;
        sl.muted = muted;
        sl.accent = accent;
        sl.warning = warning;
        sl.hasStatusDot = hasStatusDot;
        sl.statusDotGreen = statusDotGreen;
        sl.align = align;
        labels_.push_back(std::move(sl));
    };

    // =========================================================================
    // 1. SPACIOUS DRAGGABLE HEADER (Height: 48 DIP, fixed, Undo/Redo + FA/EN)
    // =========================================================================
    const float rEdge = panelWidthDip_ - pad;
    pushLabel(D2D1::RectF(pad, 7.0f, rEdge - 188.0f, 25.0f), Tr(lang, StrKey::AppTitle), false, false, false);
    const std::wstring ctxSub = (settings_.mode == CrosshairMode::Pro)
        ? (std::wstring(Tr(lang, StrKey::ModeBadgePro)) + L" · " + GetCs2WeaponLabel(settings_.selectedWeaponKey))
        : (std::wstring(Tr(lang, StrKey::ModeBadgeNormal)) + L" · " + ColorToHexW(cfg.color));
    pushLabel(D2D1::RectF(pad, 25.0f, rEdge - 188.0f, 41.0f), ctxSub, false, true, true);

    // Tiny Undo (↶) & Redo (↷) Icon Buttons (22x22)
    const bool canUndo = CanUndo();
    const bool canRedo = CanRedo();
    pushCtrl(nextId++, ControlKind::IconButton, D2D1::RectF(rEdge - 182.0f, 13.0f, rEdge - 160.0f, 35.0f),
        L"", L"", false, false, 0, 1, 0, {},
        [this]() { Undo(); }, nullptr, 0, false, !canUndo, Tr(lang, StrKey::UndoTooltip));

    pushCtrl(nextId++, ControlKind::IconButton, D2D1::RectF(rEdge - 157.0f, 13.0f, rEdge - 135.0f, 35.0f),
        L"", L"", false, false, 0, 1, 0, {},
        [this]() { Redo(); }, nullptr, 1, false, !canRedo, Tr(lang, StrKey::RedoTooltip));

    // Compact FA | EN language pill
    pushCtrl(nextId++, ControlKind::PillButton, D2D1::RectF(rEdge - 128.0f, 14.0f, rEdge - 102.0f, 34.0f),
        L"FA", L"", lang == AppLanguage::Fa, false, 0, 1, 0, {},
        [this]() {
            if (settings_.language != AppLanguage::Fa) {
                settings_.language = AppLanguage::Fa;
                if (callbacks_.onLanguageChanged) callbacks_.onLanguageChanged();
            }
        }, nullptr);

    pushCtrl(nextId++, ControlKind::PillButton, D2D1::RectF(rEdge - 100.0f, 14.0f, rEdge - 74.0f, 34.0f),
        L"EN", L"", lang == AppLanguage::En, false, 0, 1, 0, {},
        [this]() {
            if (settings_.language != AppLanguage::En) {
                settings_.language = AppLanguage::En;
                if (callbacks_.onLanguageChanged) callbacks_.onLanguageChanged();
            }
        }, nullptr);

    // Sleek Header Master Toggle Switch (34x18)
    pushCtrl(nextId++, ControlKind::HeaderSwitch, D2D1::RectF(rEdge - 66.0f, 15.0f, rEdge - 32.0f, 33.0f),
        L"", L"", settings_.crosshairVisible, false, 0, 1, 0, {},
        [this]() {
            settings_.crosshairVisible = !settings_.crosshairVisible;
            if (callbacks_.onConfigChanged) callbacks_.onConfigChanged();
        }, nullptr);

    // Tiny Power/Exit Icon Button (24x24)
    pushCtrl(nextId++, ControlKind::PowerButton, D2D1::RectF(rEdge - 24.0f, 12.0f, rEdge, 36.0f),
        L"", L"", false, false, 0, 1, 0, {},
        [this]() {
            if (callbacks_.onExitRequested) callbacks_.onExitRequested();
        }, nullptr);

    // =========================================================================
    // 2. CLEAN 4-TAB ICON + TEXT BAR (Height: 36 DIP, strict Normal vs Pro)
    //    Normal | Pro (CS2) | HUD | App
    // =========================================================================
    const wchar_t* tabLabels[4] = {
        Tr(lang, StrKey::TabNormal),
        Tr(lang, StrKey::TabCs2Pro),
        Tr(lang, StrKey::TabHud),
        Tr(lang, StrKey::TabApp)
    };
    const float tabWeights[4] = { 0.27f, 0.31f, 0.21f, 0.21f };
    const float availTabW = w - 9.0f;
    float tx = pad;
    for (int i = 0; i < 4; ++i) {
        const float tw = availTabW * tabWeights[i];
        const bool modeDot = (i == 0 && settings_.mode == CrosshairMode::Normal)
                          || (i == 1 && settings_.mode == CrosshairMode::Pro);
        pushCtrl(nextId++, ControlKind::TabButton, D2D1::RectF(tx, kTabBarTop + 5.0f, tx + tw, kTabBarTop + 31.0f),
            tabLabels[i], L"", activeTab_ == i, false, 0, 1, 0, {},
            [this, i]() {
                if (i == 0 && settings_.mode != CrosshairMode::Normal) {
                    settings_.mode = CrosshairMode::Normal;
                    if (callbacks_.onModeChanged) callbacks_.onModeChanged();
                } else if (i == 1 && settings_.mode != CrosshairMode::Pro) {
                    settings_.mode = CrosshairMode::Pro;
                    if (callbacks_.onModeChanged) callbacks_.onModeChanged();
                }
                if (activeTab_ != i) {
                    activeTab_ = i;
                    scrollY_ = 0.0f;
                    editingFieldId_ = -1;
                    capturingHotkeySlot_ = 0;
                }
            }, nullptr, i, modeDot);
        tx += tw + 3.0f;
    }

    // =========================================================================
    // 3. SCROLLABLE BODY (Single-Open Collapsible Accordions, Zero Clutter)
    // =========================================================================
    float y = kBodyTop + 10.0f;

    auto addSlider = [&](const std::wstring& label, const std::wstring& valuePill,
                         float minV, float maxV, float val, std::function<void(float)> fn) {
        pushCtrl(nextId++, ControlKind::Slider, D2D1::RectF(inLeft, y, inLeft + inW, y + 32.0f),
            label, valuePill, false, true, minV, maxV, val, {}, nullptr, std::move(fn));
        y += 35.0f;
    };

    auto addSwitch = [&](const std::wstring& label, bool checked, std::function<void()> onToggle) {
        pushCtrl(nextId++, ControlKind::Switch, D2D1::RectF(inLeft, y, inLeft + inW, y + 24.0f),
            label, L"", checked, true, 0, 1, 0, {}, std::move(onToggle), nullptr);
        y += 27.0f;
    };

    // Shared 4 single-open crosshair customization accordions:
    // - In Tab 0 (Normal): edits global Normal crosshair only (zero CS2/weapon UI).
    // - In Tab 1 (Pro CS2): edits currently selected CS2 weapon crosshair below the weapon card.
    auto buildCrosshairAccordions = [&]() {
        // --- Accordion 0: Shape & Size ---
        {
            const float cardTop = y;
            const bool open = (crosshairAccordion_ == 0);
            const std::wstring summary = std::wstring(PresetShortLabel(lang, cfg.preset)) + L" · " +
                (cfg.preset == PresetType::CustomPng ? FormatScale(cfg.customPngScale) : (FormatInt(cfg.lineLength) + L"px"));

            pushCtrl(nextId++, ControlKind::AccordionHeader, D2D1::RectF(pad, y, pad + w, y + 32.0f),
                Tr(lang, StrKey::SecShapeSize), summary, open, true, 0, 1, 0, {},
                [this]() { crosshairAccordion_ = (crosshairAccordion_ == 0) ? -1 : 0; scrollY_ = 0.0f; }, nullptr);
            y += 32.0f;

            if (open) {
                y += 6.0f;
                // Compact 4-column preset pills (2 neat rows: 7 presets + Load PNG)
                const std::pair<const wchar_t*, PresetType> presets[7] = {
                    { Tr(lang, StrKey::PresetClassic),   PresetType::Classic },
                    { Tr(lang, StrKey::PresetDot),       PresetType::Dot },
                    { Tr(lang, StrKey::PresetCircle),    PresetType::Circle },
                    { Tr(lang, StrKey::PresetTShape),    PresetType::TShape },
                    { Tr(lang, StrKey::PresetXShape),    PresetType::XShape },
                    { Tr(lang, StrKey::PresetCircleDot), PresetType::CircleDot },
                    { Tr(lang, StrKey::PresetCustomPng), PresetType::CustomPng }
                };
                const float colW = (inW - 12.0f) / 4.0f;
                for (int i = 0; i < 7; ++i) {
                    const int row = i / 4;
                    const int col = i % 4;
                    const float bx = inLeft + col * (colW + 4.0f);
                    const float by = y + row * 25.0f;
                    const PresetType pt = presets[i].second;
                    pushCtrl(nextId++, ControlKind::PillButton, D2D1::RectF(bx, by, bx + colW, by + 23.0f),
                        presets[i].first, L"", cfg.preset == pt, true, 0, 1, 0, {},
                        [this, pt]() {
                            RecordConfigMutation([pt](CrosshairConfig& c) { c.preset = pt; });
                        }, nullptr);
                }
                // Slot 8: Load PNG
                pushCtrl(nextId++, ControlKind::Button, D2D1::RectF(inLeft + 3 * (colW + 4.0f), y + 25.0f, inLeft + inW, y + 48.0f),
                    Tr(lang, StrKey::LoadPng), L"", false, true, 0, 1, 0, {},
                    [this]() { OpenPngFileDialog(); }, nullptr);
                y += 56.0f;

                if (cfg.preset == PresetType::CustomPng) {
                    addSlider(Tr(lang, StrKey::PngScale), FormatScale(cfg.customPngScale), 0.15f, 3.0f, cfg.customPngScale, [this](float v) {
                        settings_.ActiveEditConfig().customPngScale = v;
                        if (callbacks_.onConfigChanged) callbacks_.onConfigChanged();
                    });
                } else {
                    addSlider(Tr(lang, StrKey::LineLength), FormatInt(cfg.lineLength) + L" px", 2.0f, 60.0f, cfg.lineLength, [this](float v) {
                        settings_.ActiveEditConfig().lineLength = std::round(v);
                        if (callbacks_.onConfigChanged) callbacks_.onConfigChanged();
                    });
                    addSlider(Tr(lang, StrKey::Thickness), FormatInt(cfg.lineThickness) + L" px", 1.0f, 12.0f, cfg.lineThickness, [this](float v) {
                        settings_.ActiveEditConfig().lineThickness = std::round(v);
                        if (callbacks_.onConfigChanged) callbacks_.onConfigChanged();
                    });
                    addSlider(Tr(lang, StrKey::CenterGap), FormatInt(cfg.centerGap) + L" px", 0.0f, 32.0f, cfg.centerGap, [this](float v) {
                        settings_.ActiveEditConfig().centerGap = std::round(v);
                        if (callbacks_.onConfigChanged) callbacks_.onConfigChanged();
                    });
                    if (cfg.preset == PresetType::Circle || cfg.preset == PresetType::CircleDot) {
                        addSlider(Tr(lang, StrKey::CircleRadius), FormatInt(cfg.circleRadius) + L" px", 4.0f, 64.0f, cfg.circleRadius, [this](float v) {
                            settings_.ActiveEditConfig().circleRadius = std::round(v);
                            if (callbacks_.onConfigChanged) callbacks_.onConfigChanged();
                        });
                    }
                }
                addSlider(Tr(lang, StrKey::RotationAngle), FormatInt(cfg.rotationAngle) + L"°", 0.0f, 360.0f, cfg.rotationAngle, [this](float v) {
                    settings_.ActiveEditConfig().rotationAngle = std::round(v);
                    if (callbacks_.onConfigChanged) callbacks_.onConfigChanged();
                });
                addSlider(Tr(lang, StrKey::MainOpacity), FormatInt(cfg.opacity * 100.0f) + L"%", 10.0f, 100.0f, cfg.opacity * 100.0f, [this](float v) {
                    settings_.ActiveEditConfig().opacity = std::round(v) / 100.0f;
                    if (callbacks_.onConfigChanged) callbacks_.onConfigChanged();
                });
                y += 4.0f;
            }
            cards_.push_back({ D2D1::RectF(pad, cardTop, pad + w, y), true, false, false });
            y += 7.0f;
        }

        // --- Accordion 1: Color (Compact 9-dot row + '+' collapsible popover) ---
        {
            const float cardTop = y;
            const bool open = (crosshairAccordion_ == 1);
            ColorRGBA& targetCol = ActiveColorTarget();
            float& targetOp = ActiveOpacityTarget();

            pushCtrl(nextId++, ControlKind::AccordionHeader, D2D1::RectF(pad, y, pad + w, y + 32.0f),
                Tr(lang, StrKey::SecColor), ColorToHexW(targetCol), open, true, 0, 1, 0, targetCol,
                [this]() { crosshairAccordion_ = (crosshairAccordion_ == 1) ? -1 : 1; scrollY_ = 0.0f; }, nullptr, -1, true);
            y += 32.0f;

            if (open) {
                y += 6.0f;
                // 3-way Channel Pill (Main | Dot | Outline)
                const wchar_t* chLabels[3] = {
                    Tr(lang, StrKey::ChannelMain),
                    Tr(lang, StrKey::ChannelDot),
                    Tr(lang, StrKey::ChannelOutline)
                };
                const float chW = (inW - 8.0f) / 3.0f;
                for (int i = 0; i < 3; ++i) {
                    pushCtrl(nextId++, ControlKind::PillButton, D2D1::RectF(inLeft + i * (chW + 4.0f), y, inLeft + i * (chW + 4.0f) + chW, y + 21.0f),
                        chLabels[i], L"", colorTarget_ == i, true, 0, 1, 0, {},
                        [this, i]() { colorTarget_ = i; editingFieldId_ = -1; }, nullptr);
                }
                y += 28.0f;

                // Single tidy row: 9 circular swatches (20x20) + multicolor '+' button
                const float dotSize = 20.0f;
                const float dotGap  = (inW - 10.0f * dotSize) / 9.0f;
                for (int i = 0; i < 9; ++i) {
                    const float dx = inLeft + i * (dotSize + dotGap);
                    const ColorRGBA sw = kQuickColorDots[i];
                    const bool selected = (targetCol.r == sw.r && targetCol.g == sw.g && targetCol.b == sw.b);
                    pushCtrl(nextId++, ControlKind::ColorDot, D2D1::RectF(dx, y, dx + dotSize, y + dotSize),
                        L"", L"", selected, true, 0, 1, 0, sw,
                        [this, sw]() {
                            RecordConfigMutation([this, sw](CrosshairConfig& c) {
                                if (colorTarget_ == 1) { c.independentCenterDot = true; c.centerDotColor = sw; }
                                else if (colorTarget_ == 2) { c.enableOutline = true; c.outlineColor = sw; }
                                else { c.color = sw; }
                            });
                        }, nullptr);
                }
                const float moreX = inLeft + 9.0f * (dotSize + dotGap);
                pushCtrl(nextId++, ControlKind::ColorMoreBtn, D2D1::RectF(moreX, y, moreX + dotSize, y + dotSize),
                    colorPopoverOpen_ ? L"×" : L"+", L"", colorPopoverOpen_, true, 0, 1, 0, {},
                    [this]() { colorPopoverOpen_ = !colorPopoverOpen_; editingFieldId_ = -1; }, nullptr);
                y += 28.0f;

                // Collapsible Frosted-Glass Palette Popover (Collapsed by default)
                if (colorPopoverOpen_) {
                    const float popTop = y;
                    y += 8.0f;
                    const float pLeft = inLeft + 6.0f;
                    const float pW = inW - 12.0f;
                    const float swW = (pW - 7.0f * 4.0f) / 8.0f;
                    for (int i = 0; i < 24; ++i) {
                        const int row = i / 8;
                        const int col = i % 8;
                        const float sx = pLeft + col * (swW + 4.0f);
                        const float sy = y + row * 21.0f;
                        const ColorRGBA sw = kPaletteSwatches[i];
                        const bool selected = (targetCol.r == sw.r && targetCol.g == sw.g && targetCol.b == sw.b);
                        pushCtrl(nextId++, ControlKind::Swatch, D2D1::RectF(sx, sy, sx + swW, sy + 17.0f),
                            L"", L"", selected, true, 0, 1, 0, sw,
                            [this, sw]() {
                                RecordConfigMutation([this, sw](CrosshairConfig& c) {
                                    if (colorTarget_ == 1) { c.independentCenterDot = true; c.centerDotColor = sw; }
                                    else if (colorTarget_ == 2) { c.enableOutline = true; c.outlineColor = sw; }
                                    else { c.color = sw; }
                                });
                            }, nullptr);
                    }
                    y += 67.0f;

                    // HEX Input + RGB/HSV Segmented Toggle
                    const std::wstring hexText = (editingFieldId_ == kIdHexField) ? editBuffer_ : ColorToHexW(targetCol);
                    pushCtrl(kIdHexField, ControlKind::HexField, D2D1::RectF(pLeft, y, pLeft + 102.0f, y + 22.0f),
                        hexText, L"", editingFieldId_ == kIdHexField, true, 0, 1, 0, targetCol,
                        [this]() {
                            editingFieldId_ = kIdHexField;
                            editBuffer_ = ColorToHexW(ActiveColorTarget());
                        }, nullptr);

                    pushCtrl(nextId++, ControlKind::PillButton, D2D1::RectF(pLeft + pW - 96.0f, y, pLeft + pW - 50.0f, y + 22.0f),
                        Tr(lang, StrKey::ModeRgb), L"", !useHsvSliders_, true, 0, 1, 0, {},
                        [this]() { useHsvSliders_ = false; }, nullptr);
                    pushCtrl(nextId++, ControlKind::PillButton, D2D1::RectF(pLeft + pW - 46.0f, y, pLeft + pW, y + 22.0f),
                        Tr(lang, StrKey::ModeHsv), L"", useHsvSliders_, true, 0, 1, 0, {},
                        [this]() { useHsvSliders_ = true; }, nullptr);
                    y += 28.0f;

                    auto addPopSlider = [&](const std::wstring& label, const std::wstring& pill, float minV, float maxV, float val, std::function<void(float)> fn) {
                        pushCtrl(nextId++, ControlKind::Slider, D2D1::RectF(pLeft, y, pLeft + pW, y + 30.0f),
                            label, pill, false, true, minV, maxV, val, {}, nullptr, std::move(fn));
                        y += 32.0f;
                    };

                    if (!useHsvSliders_) {
                        addPopSlider(Tr(lang, StrKey::RedChannel), FormatInt(targetCol.r), 0.0f, 255.0f, static_cast<float>(targetCol.r), [this](float v) {
                            ActiveColorTarget().r = static_cast<uint8_t>(std::round(v));
                            if (callbacks_.onConfigChanged) callbacks_.onConfigChanged();
                        });
                        addPopSlider(Tr(lang, StrKey::GreenChannel), FormatInt(targetCol.g), 0.0f, 255.0f, static_cast<float>(targetCol.g), [this](float v) {
                            ActiveColorTarget().g = static_cast<uint8_t>(std::round(v));
                            if (callbacks_.onConfigChanged) callbacks_.onConfigChanged();
                        });
                        addPopSlider(Tr(lang, StrKey::BlueChannel), FormatInt(targetCol.b), 0.0f, 255.0f, static_cast<float>(targetCol.b), [this](float v) {
                            ActiveColorTarget().b = static_cast<uint8_t>(std::round(v));
                            if (callbacks_.onConfigChanged) callbacks_.onConfigChanged();
                        });
                    } else {
                        const ColorHSV hsv = targetCol.ToHSV();
                        addPopSlider(Tr(lang, StrKey::HueChannel), FormatInt(hsv.h) + L"°", 0.0f, 360.0f, hsv.h, [this](float v) {
                            const ColorHSV cur = ActiveColorTarget().ToHSV();
                            ActiveColorTarget() = ColorRGBA::FromHSV(std::round(v), cur.s, cur.v);
                            if (callbacks_.onConfigChanged) callbacks_.onConfigChanged();
                        });
                        addPopSlider(Tr(lang, StrKey::SatChannel), FormatInt(hsv.s * 100.0f) + L"%", 0.0f, 100.0f, hsv.s * 100.0f, [this](float v) {
                            const ColorHSV cur = ActiveColorTarget().ToHSV();
                            ActiveColorTarget() = ColorRGBA::FromHSV(cur.h, std::round(v) / 100.0f, cur.v);
                            if (callbacks_.onConfigChanged) callbacks_.onConfigChanged();
                        });
                        addPopSlider(Tr(lang, StrKey::ValChannel), FormatInt(hsv.v * 100.0f) + L"%", 0.0f, 100.0f, hsv.v * 100.0f, [this](float v) {
                            const ColorHSV cur = ActiveColorTarget().ToHSV();
                            ActiveColorTarget() = ColorRGBA::FromHSV(cur.h, cur.s, std::round(v) / 100.0f);
                            if (callbacks_.onConfigChanged) callbacks_.onConfigChanged();
                        });
                    }

                    cards_.push_back({ D2D1::RectF(inLeft, popTop, inLeft + inW, y + 4.0f), true, true, false });
                    y += 10.0f;
                }

                addSlider(Tr(lang, StrKey::ChannelOpacity), FormatInt(targetOp * 100.0f) + L"%", 10.0f, 100.0f, targetOp * 100.0f, [this](float v) {
                    if (colorTarget_ == 1) settings_.ActiveEditConfig().independentCenterDot = true;
                    if (colorTarget_ == 2) settings_.ActiveEditConfig().enableOutline = true;
                    ActiveOpacityTarget() = std::round(v) / 100.0f;
                    if (callbacks_.onConfigChanged) callbacks_.onConfigChanged();
                });
                y += 4.0f;
            }
            cards_.push_back({ D2D1::RectF(pad, cardTop, pad + w, y), true, false, false });
            y += 7.0f;
        }

        // --- Accordion 2: Dot & Outline ---
        {
            const float cardTop = y;
            const bool open = (crosshairAccordion_ == 2);
            std::wstring summary;
            if (cfg.independentCenterDot && cfg.enableOutline) summary = std::wstring(Tr(lang, StrKey::ChannelDot)) + L" · " + Tr(lang, StrKey::ChannelOutline);
            else if (cfg.independentCenterDot) summary = Tr(lang, StrKey::ChannelDot);
            else if (cfg.enableOutline) summary = Tr(lang, StrKey::ChannelOutline);
            else summary = L"Off";

            pushCtrl(nextId++, ControlKind::AccordionHeader, D2D1::RectF(pad, y, pad + w, y + 32.0f),
                Tr(lang, StrKey::SecDotOutline), summary, open, true, 0, 1, 0, {},
                [this]() { crosshairAccordion_ = (crosshairAccordion_ == 2) ? -1 : 2; scrollY_ = 0.0f; }, nullptr);
            y += 32.0f;

            if (open) {
                y += 6.0f;
                addSwitch(Tr(lang, StrKey::IndependentCenterDot), cfg.independentCenterDot, [this]() {
                    RecordConfigMutation([](CrosshairConfig& c) { c.independentCenterDot = !c.independentCenterDot; });
                });
                addSlider(Tr(lang, StrKey::CenterDotSize), FormatInt(cfg.dotSize) + L" px", 1.0f, 16.0f, cfg.dotSize, [this](float v) {
                    settings_.ActiveEditConfig().dotSize = std::round(v);
                    if (callbacks_.onConfigChanged) callbacks_.onConfigChanged();
                });

                addSwitch(Tr(lang, StrKey::ContrastOutline), cfg.enableOutline, [this]() {
                    RecordConfigMutation([](CrosshairConfig& c) { c.enableOutline = !c.enableOutline; });
                });
                if (cfg.enableOutline) {
                    addSlider(Tr(lang, StrKey::OutlineThickness), FormatInt(cfg.outlineThickness) + L" px", 1.0f, 4.0f, cfg.outlineThickness, [this](float v) {
                        settings_.ActiveEditConfig().outlineThickness = std::round(v);
                        if (callbacks_.onConfigChanged) callbacks_.onConfigChanged();
                    });
                }
                y += 4.0f;
            }
            cards_.push_back({ D2D1::RectF(pad, cardTop, pad + w, y), true, false, false });
            y += 7.0f;
        }

        // --- Accordion 3: Position ---
        {
            const float cardTop = y;
            const bool open = (crosshairAccordion_ == 3);
            const std::wstring summary = FormatInt(static_cast<float>(cfg.offsetX)) + L", " + FormatInt(static_cast<float>(cfg.offsetY)) + L" px";

            pushCtrl(nextId++, ControlKind::AccordionHeader, D2D1::RectF(pad, y, pad + w, y + 32.0f),
                Tr(lang, StrKey::SecPosition), summary, open, true, 0, 1, 0, {},
                [this]() { crosshairAccordion_ = (crosshairAccordion_ == 3) ? -1 : 3; scrollY_ = 0.0f; }, nullptr);
            y += 32.0f;

            if (open) {
                y += 6.0f;
                addSlider(Tr(lang, StrKey::OffsetX), FormatSignedPx(static_cast<float>(cfg.offsetX)), -200.0f, 200.0f, static_cast<float>(cfg.offsetX), [this](float v) {
                    settings_.ActiveEditConfig().offsetX = static_cast<int>(std::round(v));
                    if (callbacks_.onConfigChanged) callbacks_.onConfigChanged();
                });
                addSlider(Tr(lang, StrKey::OffsetY), FormatSignedPx(static_cast<float>(cfg.offsetY)), -200.0f, 200.0f, static_cast<float>(cfg.offsetY), [this](float v) {
                    settings_.ActiveEditConfig().offsetY = static_cast<int>(std::round(v));
                    if (callbacks_.onConfigChanged) callbacks_.onConfigChanged();
                });

                const float nudgeW = (inW - 16.0f) / 5.0f;
                pushCtrl(nextId++, ControlKind::Button, D2D1::RectF(inLeft, y, inLeft + nudgeW, y + 22.0f),
                    L"X-1", L"", false, true, 0, 1, 0, {}, [this]() {
                        RecordConfigMutation([](CrosshairConfig& c) { c.offsetX = std::max(-200, c.offsetX - 1); });
                    }, nullptr);
                pushCtrl(nextId++, ControlKind::Button, D2D1::RectF(inLeft + (nudgeW + 4.0f), y, inLeft + 2 * nudgeW + 4.0f, y + 22.0f),
                    L"X+1", L"", false, true, 0, 1, 0, {}, [this]() {
                        RecordConfigMutation([](CrosshairConfig& c) { c.offsetX = std::min(200, c.offsetX + 1); });
                    }, nullptr);
                pushCtrl(nextId++, ControlKind::Button, D2D1::RectF(inLeft + 2 * (nudgeW + 4.0f), y, inLeft + 3 * nudgeW + 8.0f, y + 22.0f),
                    L"Y-1", L"", false, true, 0, 1, 0, {}, [this]() {
                        RecordConfigMutation([](CrosshairConfig& c) { c.offsetY = std::max(-200, c.offsetY - 1); });
                    }, nullptr);
                pushCtrl(nextId++, ControlKind::Button, D2D1::RectF(inLeft + 3 * (nudgeW + 4.0f), y, inLeft + 4 * nudgeW + 12.0f, y + 22.0f),
                    L"Y+1", L"", false, true, 0, 1, 0, {}, [this]() {
                        RecordConfigMutation([](CrosshairConfig& c) { c.offsetY = std::min(200, c.offsetY + 1); });
                    }, nullptr);
                pushCtrl(nextId++, ControlKind::PillButton, D2D1::RectF(inLeft + 4 * (nudgeW + 4.0f), y, inLeft + inW, y + 22.0f),
                    Tr(lang, StrKey::ResetCenter), L"", false, true, 0, 1, 0, {}, [this]() {
                        RecordConfigMutation([](CrosshairConfig& c) { c.offsetX = 0; c.offsetY = 0; });
                    }, nullptr);
                y += 30.0f;
            }
            cards_.push_back({ D2D1::RectF(pad, cardTop, pad + w, y), true, false, false });
            y += 7.0f;
        }
    };

    if (activeTab_ == 0) {
        // =====================================================================
        // TAB 0: NORMAL MODE (Global Crosshair Only — Zero CS2 / Weapon UI)
        // =====================================================================
        buildCrosshairAccordions();
    } else if (activeTab_ == 1) {
        // =====================================================================
        // TAB 1: PRO MODE (CS2 Per-Weapon Only — GSI Status + Weapon Card + Accordions)
        // =====================================================================
        const float wpCardTop = y;
        y += 8.0f;

        // Live CS2 GSI Status row (strictly inside Pro Mode, spacious button width)
        const bool isGreen = cs2Live_.connected || (cs2Setup_.cfgInstalled && cs2Setup_.autoDetected);
        std::wstring statusText;
        if (cs2Live_.connected) {
            statusText = std::wstring(Tr(lang, StrKey::Cs2ConnectedActive)) +
                (cs2Live_.normalizedWeapon.empty() ? std::wstring(Tr(lang, StrKey::Cs2InMenu)) : GetCs2WeaponLabel(cs2Live_.normalizedWeapon));
        } else if (cs2Setup_.cfgInstalled) {
            statusText = cs2Setup_.autoDetected ? Tr(lang, StrKey::Cs2ReadyAuto) : Tr(lang, StrKey::Cs2Waiting);
        } else {
            statusText = Tr(lang, StrKey::Cs2NotDetected);
        }

        const float folderBtnW = 118.0f;
        const float statusRight = cs2Setup_.cfgInstalled ? (inLeft + inW) : (inLeft + inW - folderBtnW - 6.0f);
        pushLabel(D2D1::RectF(inLeft, y, statusRight, y + 22.0f), statusText, true, false, false, false, false, true, isGreen);
        if (!cs2Setup_.cfgInstalled) {
            pushCtrl(nextId++, ControlKind::Button, D2D1::RectF(inLeft + inW - folderBtnW, y, inLeft + inW, y + 22.0f),
                Tr(lang, StrKey::SelectCs2Folder), L"", false, true, 0, 1, 0, {},
                [this]() {
                    if (callbacks_.onManualCs2FolderRequested) callbacks_.onManualCs2FolderRequested();
                }, nullptr);
        }
        y += 26.0f;

        if (cs2Setup_.newlyInstalledOrUpdated && cs2Setup_.cs2RunningWhenInstalled) {
            pushLabel(D2D1::RectF(inLeft, y, inLeft + inW, y + 16.0f), Tr(lang, StrKey::Cs2RestartTip), true, false, false, false, true);
            y += 18.0f;
        }

        // < Weapon > Selector (AK-47, AWP, Deagle, etc.)
        pushCtrl(nextId++, ControlKind::Button, D2D1::RectF(inLeft, y, inLeft + 28.0f, y + 24.0f),
            L"<", L"", false, true, 0, 1, 0, {}, [this]() {
                const int idx = FindSelectedWeaponIndex();
                const int prev = (idx - 1 + static_cast<int>(kCs2WeaponCatalog.size())) % static_cast<int>(kCs2WeaponCatalog.size());
                settings_.selectedWeaponKey = kCs2WeaponCatalog[static_cast<size_t>(prev)].key;
                if (callbacks_.onConfigChanged) callbacks_.onConfigChanged();
            }, nullptr);

        pushCtrl(nextId++, ControlKind::PillButton, D2D1::RectF(inLeft + 32.0f, y, inLeft + inW - 32.0f, y + 24.0f),
            GetCs2WeaponLabel(settings_.selectedWeaponKey), L"", true, true, 0, 1, 0, {}, [this]() {
                const int idx = FindSelectedWeaponIndex();
                const int next = (idx + 1) % static_cast<int>(kCs2WeaponCatalog.size());
                settings_.selectedWeaponKey = kCs2WeaponCatalog[static_cast<size_t>(next)].key;
                if (callbacks_.onConfigChanged) callbacks_.onConfigChanged();
            }, nullptr);

        pushCtrl(nextId++, ControlKind::Button, D2D1::RectF(inLeft + inW - 28.0f, y, inLeft + inW, y + 24.0f),
            L">", L"", false, true, 0, 1, 0, {}, [this]() {
                const int idx = FindSelectedWeaponIndex();
                const int next = (idx + 1) % static_cast<int>(kCs2WeaponCatalog.size());
                settings_.selectedWeaponKey = kCs2WeaponCatalog[static_cast<size_t>(next)].key;
                if (callbacks_.onConfigChanged) callbacks_.onConfigChanged();
            }, nullptr);
        y += 30.0f;

        // Per-Weapon Action Row: Save | Copy Normal
        const float halfW = (inW - 6.0f) * 0.5f;
        const bool showSaved = (GetTickCount64() < savedToastUntilTick_);
        pushCtrl(nextId++, ControlKind::PillButton, D2D1::RectF(inLeft, y, inLeft + halfW, y + 23.0f),
            showSaved ? Tr(lang, StrKey::Saved) : Tr(lang, StrKey::SaveWeapon), L"", showSaved, true, 0, 1, 0, {},
            [this]() {
                savedToastUntilTick_ = GetTickCount64() + 1400ULL;
                if (callbacks_.onSaveExplicitRequested) callbacks_.onSaveExplicitRequested();
            }, nullptr);

        pushCtrl(nextId++, ControlKind::Button, D2D1::RectF(inLeft + halfW + 6.0f, y, inLeft + inW, y + 23.0f),
            Tr(lang, StrKey::CopyNormal), L"", false, true, 0, 1, 0, {},
            [this]() {
                RecordConfigMutation([this](CrosshairConfig& c) {
                    c = settings_.ActiveProfile().config;
                });
            }, nullptr);
        y += 29.0f;

        // Hide when Scoped Toggle Switch
        addSwitch(Tr(lang, StrKey::HideWhenScoped), settings_.cs2HideWhenScoped, [this]() {
            settings_.cs2HideWhenScoped = !settings_.cs2HideWhenScoped;
            if (callbacks_.onConfigChanged) callbacks_.onConfigChanged();
        });
        y += 2.0f;

        cards_.push_back({ D2D1::RectF(pad, wpCardTop, pad + w, y), true, false, true });
        y += 8.0f;

        // Live per-weapon crosshair customization accordions right inside Pro Mode
        buildCrosshairAccordions();
    } else if (activeTab_ == 2) {
        // =====================================================================
        // TAB 2: HUD (Single-Open Accordions: Performance HUD | Corner Gear)
        // =====================================================================
        {
            const float cardTop = y;
            const bool open = (hudAccordion_ == 0);
            const int activeMetrics = (settings_.hud.showFps ? 1 : 0) + (settings_.hud.showCpuTemp ? 1 : 0) + (settings_.hud.showGpuTemp ? 1 : 0);
            const std::wstring summary = (activeMetrics > 0) ? (FormatInt(static_cast<float>(activeMetrics)) + L"/3 ON") : L"Off";

            pushCtrl(nextId++, ControlKind::AccordionHeader, D2D1::RectF(pad, y, pad + w, y + 32.0f),
                Tr(lang, StrKey::SecPerfHud), summary, open, true, 0, 1, 0, {},
                [this]() { hudAccordion_ = (hudAccordion_ == 0) ? -1 : 0; scrollY_ = 0.0f; }, nullptr);
            y += 32.0f;

            if (open) {
                y += 6.0f;
                addSwitch(Tr(lang, StrKey::HudShowFps), settings_.hud.showFps, [this]() {
                    settings_.hud.showFps = !settings_.hud.showFps;
                    if (callbacks_.onHudSettingsChanged) callbacks_.onHudSettingsChanged();
                });
                addSwitch(Tr(lang, StrKey::HudShowCpu), settings_.hud.showCpuTemp, [this]() {
                    settings_.hud.showCpuTemp = !settings_.hud.showCpuTemp;
                    if (callbacks_.onHudSettingsChanged) callbacks_.onHudSettingsChanged();
                });
                addSwitch(Tr(lang, StrKey::HudShowGpu), settings_.hud.showGpuTemp, [this]() {
                    settings_.hud.showGpuTemp = !settings_.hud.showGpuTemp;
                    if (callbacks_.onHudSettingsChanged) callbacks_.onHudSettingsChanged();
                });
                y += 4.0f;

                addSlider(Tr(lang, StrKey::HudOpacity), FormatInt(settings_.hud.opacity * 100.0f) + L"%", 30.0f, 100.0f, settings_.hud.opacity * 100.0f, [this](float v) {
                    settings_.hud.opacity = std::round(v) / 100.0f;
                    if (callbacks_.onHudSettingsChanged) callbacks_.onHudSettingsChanged();
                });

                pushLabel(D2D1::RectF(inLeft, y + 2.0f, inLeft + 140.0f, y + 22.0f), Tr(lang, StrKey::RefreshRate), true, false, true);
                pushCtrl(nextId++, ControlKind::PillButton, D2D1::RectF(inLeft + inW - 118.0f, y, inLeft + inW - 62.0f, y + 22.0f),
                    L"500ms", L"", settings_.hud.refreshIntervalMs <= 500, true, 0, 1, 0, {},
                    [this]() {
                        settings_.hud.refreshIntervalMs = 500;
                        if (callbacks_.onHudSettingsChanged) callbacks_.onHudSettingsChanged();
                    }, nullptr);
                pushCtrl(nextId++, ControlKind::PillButton, D2D1::RectF(inLeft + inW - 58.0f, y, inLeft + inW, y + 22.0f),
                    L"1000ms", L"", settings_.hud.refreshIntervalMs > 500, true, 0, 1, 0, {},
                    [this]() {
                        settings_.hud.refreshIntervalMs = 1000;
                        if (callbacks_.onHudSettingsChanged) callbacks_.onHudSettingsChanged();
                    }, nullptr);
                y += 30.0f;
            }
            cards_.push_back({ D2D1::RectF(pad, cardTop, pad + w, y), true, false, false });
            y += 7.0f;
        }

        {
            const float cardTop = y;
            const bool open = (hudAccordion_ == 1);
            const std::wstring summary = settings_.gearVisible
                ? (settings_.gearCorner == GearCorner::TopRight ? Tr(lang, StrKey::CornerTopRight) : Tr(lang, StrKey::CornerTopLeft))
                : L"Hidden";

            pushCtrl(nextId++, ControlKind::AccordionHeader, D2D1::RectF(pad, y, pad + w, y + 32.0f),
                Tr(lang, StrKey::SecCornerGear), summary, open, true, 0, 1, 0, {},
                [this]() { hudAccordion_ = (hudAccordion_ == 1) ? -1 : 1; scrollY_ = 0.0f; }, nullptr);
            y += 32.0f;

            if (open) {
                y += 6.0f;
                addSwitch(Tr(lang, StrKey::ShowCornerGear), settings_.gearVisible, [this]() {
                    settings_.gearVisible = !settings_.gearVisible;
                    if (callbacks_.onGearSettingsChanged) callbacks_.onGearSettingsChanged();
                });

                pushLabel(D2D1::RectF(inLeft, y + 2.0f, inLeft + 130.0f, y + 22.0f), Tr(lang, StrKey::GearCornerLabel), true, false, true);
                pushCtrl(nextId++, ControlKind::PillButton, D2D1::RectF(inLeft + inW - 168.0f, y, inLeft + inW - 86.0f, y + 22.0f),
                    Tr(lang, StrKey::CornerTopRight), L"", settings_.gearCorner == GearCorner::TopRight, true, 0, 1, 0, {},
                    [this]() {
                        settings_.gearCorner = GearCorner::TopRight;
                        if (callbacks_.onGearSettingsChanged) callbacks_.onGearSettingsChanged();
                    }, nullptr);
                pushCtrl(nextId++, ControlKind::PillButton, D2D1::RectF(inLeft + inW - 82.0f, y, inLeft + inW, y + 22.0f),
                    Tr(lang, StrKey::CornerTopLeft), L"", settings_.gearCorner == GearCorner::TopLeft, true, 0, 1, 0, {},
                    [this]() {
                        settings_.gearCorner = GearCorner::TopLeft;
                        if (callbacks_.onGearSettingsChanged) callbacks_.onGearSettingsChanged();
                    }, nullptr);
                y += 28.0f;

                addSlider(Tr(lang, StrKey::GearIdleOpacity), FormatInt(settings_.gearIdleOpacity * 100.0f) + L"%", 5.0f, 100.0f, settings_.gearIdleOpacity * 100.0f, [this](float v) {
                    settings_.gearIdleOpacity = std::round(v) / 100.0f;
                    if (callbacks_.onGearSettingsChanged) callbacks_.onGearSettingsChanged();
                });
                y += 4.0f;
            }
            cards_.push_back({ D2D1::RectF(pad, cardTop, pad + w, y), true, false, false });
            y += 7.0f;
        }
    } else {
        // =====================================================================
        // TAB 3: APP (Profiles & Display | Global Hotkeys | Startup & Reset)
        // =====================================================================
        {
            const float cardTop = y;
            const bool open = (appAccordion_ == 0);
            pushCtrl(nextId++, ControlKind::AccordionHeader, D2D1::RectF(pad, y, pad + w, y + 32.0f),
                Tr(lang, StrKey::SecProfilesDisplay), profile.name, open, true, 0, 1, 0, {},
                [this]() { appAccordion_ = (appAccordion_ == 0) ? -1 : 0; scrollY_ = 0.0f; }, nullptr);
            y += 32.0f;

            if (open) {
                y += 6.0f;
                const std::wstring nameText = (editingFieldId_ == kIdProfileNameField) ? editBuffer_ : profile.name;
                pushCtrl(nextId++, ControlKind::Button, D2D1::RectF(inLeft, y, inLeft + 26.0f, y + 24.0f),
                    L"<", L"", false, true, 0, 1, 0, {}, [this]() {
                        const int n = static_cast<int>(settings_.profiles.size());
                        if (n > 1) {
                            settings_.activeProfileIndex = (settings_.activeProfileIndex - 1 + n) % n;
                            if (callbacks_.onConfigChanged) callbacks_.onConfigChanged();
                        }
                    }, nullptr);

                pushCtrl(kIdProfileNameField, ControlKind::ProfileNameField, D2D1::RectF(inLeft + 30.0f, y, inLeft + inW - 30.0f, y + 24.0f),
                    nameText, L"", editingFieldId_ == kIdProfileNameField, true, 0, 1, 0, {},
                    [this]() {
                        editingFieldId_ = kIdProfileNameField;
                        editBuffer_ = settings_.ActiveProfile().name;
                    }, nullptr);

                pushCtrl(nextId++, ControlKind::Button, D2D1::RectF(inLeft + inW - 26.0f, y, inLeft + inW, y + 24.0f),
                    L">", L"", false, true, 0, 1, 0, {}, [this]() {
                        const int n = static_cast<int>(settings_.profiles.size());
                        if (n > 1) {
                            settings_.activeProfileIndex = (settings_.activeProfileIndex + 1) % n;
                            if (callbacks_.onConfigChanged) callbacks_.onConfigChanged();
                        }
                    }, nullptr);
                y += 30.0f;

                const float halfW = (inW - 6.0f) * 0.5f;
                pushCtrl(nextId++, ControlKind::Button, D2D1::RectF(inLeft, y, inLeft + halfW, y + 22.0f),
                    Tr(lang, StrKey::NewProfile), L"", false, true, 0, 1, 0, {}, [this]() {
                        Profile np;
                        np.name = L"Profile " + std::to_wstring(settings_.profiles.size() + 1);
                        np.config = settings_.ActiveProfile().config;
                        settings_.profiles.push_back(np);
                        settings_.activeProfileIndex = static_cast<int>(settings_.profiles.size()) - 1;
                        if (callbacks_.onConfigChanged) callbacks_.onConfigChanged();
                    }, nullptr);
                pushCtrl(nextId++, ControlKind::DangerButton, D2D1::RectF(inLeft + halfW + 6.0f, y, inLeft + inW, y + 22.0f),
                    Tr(lang, StrKey::DeleteProfile), L"", false, true, 0, 1, 0, {}, [this]() {
                        if (settings_.profiles.size() > 1) {
                            settings_.profiles.erase(settings_.profiles.begin() + settings_.activeProfileIndex);
                            settings_.activeProfileIndex = std::clamp(settings_.activeProfileIndex, 0, static_cast<int>(settings_.profiles.size()) - 1);
                            if (callbacks_.onConfigChanged) callbacks_.onConfigChanged();
                        }
                    }, nullptr);
                y += 30.0f;

                const auto& mon = monitors_.ResolveTargetMonitor(settings_.targetMonitorDevice);
                pushLabel(D2D1::RectF(inLeft, y, inLeft + inW, y + 15.0f), Tr(lang, StrKey::TargetDisplay), true, false, true);
                y += 18.0f;
                pushCtrl(nextId++, ControlKind::Button, D2D1::RectF(inLeft, y, inLeft + inW, y + 24.0f),
                    mon.displayLabel, L"", false, true, 0, 1, 0, {}, [this]() {
                        const auto& list = monitors_.GetMonitors();
                        if (!list.empty()) {
                            const int cur = monitors_.FindIndexByDevice(settings_.targetMonitorDevice);
                            const int next = (cur + 1) % static_cast<int>(list.size());
                            settings_.targetMonitorDevice = list[static_cast<size_t>(next)].deviceName;
                            if (callbacks_.onMonitorChanged) callbacks_.onMonitorChanged();
                        }
                    }, nullptr);
                y += 30.0f;
            }
            cards_.push_back({ D2D1::RectF(pad, cardTop, pad + w, y), true, false, false });
            y += 7.0f;
        }

        {
            const float cardTop = y;
            const bool open = (appAccordion_ == 1);
            pushCtrl(nextId++, ControlKind::AccordionHeader, D2D1::RectF(pad, y, pad + w, y + 32.0f),
                Tr(lang, StrKey::SecGlobalHotkeys), settings_.hkToggleCrosshair.FormatLabel(), open, true, 0, 1, 0, {},
                [this]() { appAccordion_ = (appAccordion_ == 1) ? -1 : 1; scrollY_ = 0.0f; }, nullptr);
            y += 32.0f;

            if (open) {
                y += 6.0f;
                auto addHotkeyRow = [&](const wchar_t* title, int slot, const HotkeyBinding& hk) {
                    const std::wstring val = (capturingHotkeySlot_ == slot) ? Tr(lang, StrKey::PressKeyCombo) : hk.FormatLabel();
                    pushLabel(D2D1::RectF(inLeft, y, inLeft + inW - 108.0f, y + 24.0f), title, true, false, true);
                    pushCtrl(nextId++, ControlKind::HotkeyButton, D2D1::RectF(inLeft + inW - 104.0f, y, inLeft + inW, y + 24.0f),
                        val, L"", capturingHotkeySlot_ == slot, true, 0, 1, 0, {},
                        [this, slot]() { capturingHotkeySlot_ = (capturingHotkeySlot_ == slot) ? 0 : slot; editingFieldId_ = -1; }, nullptr);
                    y += 28.0f;
                };
                addHotkeyRow(Tr(lang, StrKey::HotkeyToggleCrosshair), 1, settings_.hkToggleCrosshair);
                addHotkeyRow(Tr(lang, StrKey::HotkeyToggleGear),      2, settings_.hkToggleGear);
                addHotkeyRow(Tr(lang, StrKey::HotkeyNextProfile),     3, settings_.hkCycleProfile);
                y += 4.0f;
            }
            cards_.push_back({ D2D1::RectF(pad, cardTop, pad + w, y), true, false, false });
            y += 7.0f;
        }

        {
            const float cardTop = y;
            const bool open = (appAccordion_ == 2);
            pushCtrl(nextId++, ControlKind::AccordionHeader, D2D1::RectF(pad, y, pad + w, y + 32.0f),
                Tr(lang, StrKey::SecStartupReset), settings_.launchAtStartup ? L"Auto" : L"Manual", open, true, 0, 1, 0, {},
                [this]() { appAccordion_ = (appAccordion_ == 2) ? -1 : 2; scrollY_ = 0.0f; }, nullptr);
            y += 32.0f;

            if (open) {
                y += 6.0f;
                addSwitch(Tr(lang, StrKey::LaunchStartup), settings_.launchAtStartup, [this]() {
                    settings_.launchAtStartup = !settings_.launchAtStartup;
                    if (callbacks_.onStartupChanged) callbacks_.onStartupChanged(settings_.launchAtStartup);
                });
                y += 4.0f;
                pushCtrl(nextId++, ControlKind::DangerButton, D2D1::RectF(inLeft, y, inLeft + inW, y + 25.0f),
                    Tr(lang, StrKey::ResetAllSettings), L"", false, true, 0, 1, 0, {}, [this]() {
                        if (callbacks_.onResetAllRequested) callbacks_.onResetAllRequested();
                    }, nullptr);
                y += 32.0f;
            }
            cards_.push_back({ D2D1::RectF(pad, cardTop, pad + w, y), true, false, false });
            y += 7.0f;
        }
    }

    const float contentH = y - kBodyTop + 8.0f;
    const float viewH = bodyBottom - kBodyTop;
    maxScrollY_ = std::max(0.0f, contentH - viewH);
    scrollY_ = std::clamp(scrollY_, 0.0f, maxScrollY_);

    // =========================================================================
    // 4. SPACIOUS FOOTER (Height: 40 DIP, fixed)
    // =========================================================================
    const float fTop = bodyBottom + 7.0f;
    const float fBot = panelHeightDip_ - 7.0f;
    pushLabel(D2D1::RectF(pad, fTop, rEdge - 146.0f, fBot), Tr(lang, StrKey::FooterAutoSaved), false, false, true);

    const bool footerSaved = (GetTickCount64() < savedToastUntilTick_);
    pushCtrl(nextId++, ControlKind::PillButton, D2D1::RectF(rEdge - 138.0f, fTop, rEdge - 70.0f, fBot),
        footerSaved ? Tr(lang, StrKey::Saved) : Tr(lang, StrKey::Save), L"", footerSaved, false, 0, 1, 0, {},
        [this]() {
            savedToastUntilTick_ = GetTickCount64() + 1400ULL;
            if (callbacks_.onSaveExplicitRequested) callbacks_.onSaveExplicitRequested();
        }, nullptr);

    pushCtrl(nextId++, ControlKind::Button, D2D1::RectF(rEdge - 64.0f, fTop, rEdge, fBot),
        Tr(lang, StrKey::Done), L"", false, false, 0, 1, 0, {},
        [this]() { Hide(); }, nullptr);
}

void SettingsPanel::DrawControl(const Control& ctrl, bool isHovered) const {
    const float bodyBottom = panelHeightDip_ - kFooterHeight;
    const D2D1_RECT_F r = OffsetScroll(ctrl.rect, ctrl.scrollable);
    if (ctrl.scrollable && (r.bottom < kBodyTop - 2.0f || r.top > bodyBottom + 2.0f)) {
        return;
    }

    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> textPrimary, textMuted, textDisabled, accentBrush, borderBrush, fillBrush, pillFill, thumbWhite, dangerFill, dangerText;
    rt_->CreateSolidColorBrush(D2D1::ColorF(0.95f, 0.97f, 1.0f, 0.96f), textPrimary.GetAddressOf());
    rt_->CreateSolidColorBrush(D2D1::ColorF(0.70f, 0.76f, 0.85f, 0.80f), textMuted.GetAddressOf());
    rt_->CreateSolidColorBrush(D2D1::ColorF(0.65f, 0.72f, 0.82f, 0.25f), textDisabled.GetAddressOf());
    rt_->CreateSolidColorBrush(D2D1::ColorF(0.063f, 0.725f, 0.506f, 1.0f), accentBrush.GetAddressOf()); // #10B981
    rt_->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, (isHovered && !ctrl.disabled) ? 0.22f : 0.10f), borderBrush.GetAddressOf());
    rt_->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, (isHovered && !ctrl.disabled) ? 0.13f : 0.06f), fillBrush.GetAddressOf());
    rt_->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.09f), pillFill.GetAddressOf());
    rt_->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 1.0f), thumbWhite.GetAddressOf());
    rt_->CreateSolidColorBrush(D2D1::ColorF(0.95f, 0.25f, 0.37f, isHovered ? 0.28f : 0.16f), dangerFill.GetAddressOf());
    rt_->CreateSolidColorBrush(D2D1::ColorF(0.99f, 0.65f, 0.70f, 0.96f), dangerText.GetAddressOf());

    switch (ctrl.kind) {
        case ControlKind::HeaderSwitch: {
            const float radius = (r.bottom - r.top) * 0.5f;
            Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> trackBrush;
            rt_->CreateSolidColorBrush(
                ctrl.active ? D2D1::ColorF(0.063f, 0.725f, 0.506f, 0.92f) : D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.18f),
                trackBrush.GetAddressOf()
            );
            rt_->FillRoundedRectangle(D2D1::RoundedRect(r, radius, radius), trackBrush.Get());
            const float thumbR = radius - 2.2f;
            const bool thumbRight = IsRtl() ? !ctrl.active : ctrl.active;
            const float cx = thumbRight ? (r.right - radius) : (r.left + radius);
            const float cy = (r.top + r.bottom) * 0.5f;
            rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), thumbR, thumbR), thumbWhite.Get());
            break;
        }
        case ControlKind::IconButton: {
            Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> iconBg;
            rt_->CreateSolidColorBrush(
                D2D1::ColorF(1.0f, 1.0f, 1.0f, ctrl.disabled ? 0.03f : (isHovered ? 0.15f : 0.07f)),
                iconBg.GetAddressOf()
            );
            rt_->FillRoundedRectangle(D2D1::RoundedRect(r, 6.0f, 6.0f), iconBg.Get());
            rt_->DrawRoundedRectangle(D2D1::RoundedRect(r, 6.0f, 6.0f), borderBrush.Get(), 0.8f);
            ID2D1Brush* fg = ctrl.disabled ? textDisabled.Get() : (isHovered ? textPrimary.Get() : textMuted.Get());
            DrawUndoRedoIcon(ctrl.iconIndex == 1, (r.left + r.right) * 0.5f, (r.top + r.bottom) * 0.5f, fg);
            break;
        }
        case ControlKind::PowerButton: {
            rt_->FillRoundedRectangle(D2D1::RoundedRect(r, 7.0f, 7.0f), isHovered ? dangerFill.Get() : fillBrush.Get());
            rt_->DrawRoundedRectangle(D2D1::RoundedRect(r, 7.0f, 7.0f), borderBrush.Get(), 0.9f);
            DrawPowerIcon((r.left + r.right) * 0.5f, (r.top + r.bottom) * 0.5f, isHovered ? dangerText.Get() : textMuted.Get());
            break;
        }
        case ControlKind::TabButton: {
            if (ctrl.active || isHovered) {
                Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> tabFill;
                rt_->CreateSolidColorBrush(
                    D2D1::ColorF(1.0f, 1.0f, 1.0f, ctrl.active ? 0.13f : 0.06f),
                    tabFill.GetAddressOf()
                );
                rt_->FillRoundedRectangle(D2D1::RoundedRect(r, 7.0f, 7.0f), tabFill.Get());
            }
            if (ctrl.active) {
                rt_->FillRoundedRectangle(
                    D2D1::RoundedRect(D2D1::RectF(r.left + 12.0f, r.bottom - 2.0f, r.right - 12.0f, r.bottom), 1.0f, 1.0f),
                    accentBrush.Get()
                );
            }
            ID2D1Brush* fg = ctrl.active ? textPrimary.Get() : textMuted.Get();
            const float iconX = IsRtl() ? (r.right - 12.0f) : (r.left + 12.0f);
            const float cy = (r.top + r.bottom) * 0.5f;
            DrawTabIcon(ctrl.iconIndex, iconX, cy, ctrl.active ? accentBrush.Get() : textMuted.Get());
            const D2D1_RECT_F txtRect = IsRtl()
                ? D2D1::RectF(r.left + 4.0f, r.top, r.right - 22.0f, r.bottom)
                : D2D1::RectF(r.left + 22.0f, r.top, r.right - 4.0f, r.bottom);
            DrawLocalizedText(ctrl.label, fontSmall_.Get(), txtRect, fg, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

            if (ctrl.hasSummaryDot) {
                const float dotX = IsRtl() ? (r.left + 6.0f) : (r.right - 6.0f);
                rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(dotX, r.top + 6.0f), 2.3f, 2.3f), accentBrush.Get());
            }
            break;
        }
        case ControlKind::AccordionHeader: {
            if (isHovered) {
                Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> hov;
                rt_->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.05f), hov.GetAddressOf());
                rt_->FillRoundedRectangle(D2D1::RoundedRect(r, 9.0f, 9.0f), hov.Get());
            }
            const float cy = (r.top + r.bottom) * 0.5f;
            const float chevX = IsRtl() ? (r.left + 13.0f) : (r.right - 13.0f);
            DrawChevron(chevX, cy, ctrl.active, ctrl.active ? accentBrush.Get() : textMuted.Get());

            float pillW = 0.0f;
            if (!ctrl.subLabel.empty()) {
                const float measured = MeasureTextWidth(ctrl.subLabel, fontMono_.Get());
                const float extra = ctrl.hasSummaryDot ? 24.0f : 14.0f;
                pillW = std::clamp(measured + extra, 52.0f, 176.0f);
            }

            const float reserveTrail = (pillW > 0.0f) ? (pillW + 30.0f) : 28.0f;
            const D2D1_RECT_F titleR = IsRtl()
                ? D2D1::RectF(r.left + reserveTrail, r.top, r.right - 12.0f, r.bottom)
                : D2D1::RectF(r.left + 12.0f, r.top, r.right - reserveTrail, r.bottom);
            DrawLocalizedText(ctrl.label, fontBody_.Get(), titleR, textPrimary.Get(), DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

            if (!ctrl.subLabel.empty()) {
                const D2D1_RECT_F pillR = IsRtl()
                    ? D2D1::RectF(r.left + 24.0f, r.top + 6.0f, r.left + 24.0f + pillW, r.bottom - 6.0f)
                    : D2D1::RectF(r.right - 24.0f - pillW, r.top + 6.0f, r.right - 24.0f, r.bottom - 6.0f);
                rt_->FillRoundedRectangle(D2D1::RoundedRect(pillR, 5.0f, 5.0f), pillFill.Get());
                if (ctrl.hasSummaryDot) {
                    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> dotBr;
                    rt_->CreateSolidColorBrush(ctrl.swatchColor.ToD2D(), dotBr.GetAddressOf());
                    const float dx = IsRtl() ? (pillR.right - 8.0f) : (pillR.left + 8.0f);
                    rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(dx, cy), 3.6f, 3.6f), dotBr.Get());
                }
                const D2D1_RECT_F subTxtR = ctrl.hasSummaryDot
                    ? (IsRtl() ? D2D1::RectF(pillR.left + 4.0f, pillR.top, pillR.right - 15.0f, pillR.bottom)
                               : D2D1::RectF(pillR.left + 15.0f, pillR.top, pillR.right - 4.0f, pillR.bottom))
                    : pillR;
                DrawLocalizedText(ctrl.subLabel, fontMono_.Get(), subTxtR, textMuted.Get(), DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            }
            break;
        }
        case ControlKind::Switch: {
            const float cy = (r.top + r.bottom) * 0.5f;
            const float swW = 30.0f;
            const float swH = 16.0f;
            const D2D1_RECT_F swR = IsRtl()
                ? D2D1::RectF(r.left, cy - swH * 0.5f, r.left + swW, cy + swH * 0.5f)
                : D2D1::RectF(r.right - swW, cy - swH * 0.5f, r.right, cy + swH * 0.5f);
            const D2D1_RECT_F lblR = IsRtl()
                ? D2D1::RectF(r.left + swW + 8.0f, r.top, r.right, r.bottom)
                : D2D1::RectF(r.left, r.top, r.right - swW - 8.0f, r.bottom);

            DrawLocalizedText(ctrl.label, fontBody_.Get(), lblR, textPrimary.Get(), DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

            Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> trackBr;
            rt_->CreateSolidColorBrush(
                ctrl.active ? D2D1::ColorF(0.063f, 0.725f, 0.506f, 0.90f) : D2D1::ColorF(1.0f, 1.0f, 1.0f, isHovered ? 0.22f : 0.15f),
                trackBr.GetAddressOf()
            );
            rt_->FillRoundedRectangle(D2D1::RoundedRect(swR, swH * 0.5f, swH * 0.5f), trackBr.Get());
            const bool thumbRight = IsRtl() ? !ctrl.active : ctrl.active;
            const float tx = thumbRight ? (swR.right - swH * 0.5f) : (swR.left + swH * 0.5f);
            rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(tx, cy), 5.6f, 5.6f), thumbWhite.Get());
            break;
        }
        case ControlKind::Slider: {
            // Top row: label on leading side, auto-sized rounded Value Pill on trailing side (never clips "+200 px")
            const float pillW = std::clamp(MeasureTextWidth(ctrl.subLabel, fontMono_.Get()) + 14.0f, 52.0f, 110.0f);
            const D2D1_RECT_F pillR = IsRtl()
                ? D2D1::RectF(r.left, r.top, r.left + pillW, r.top + 17.0f)
                : D2D1::RectF(r.right - pillW, r.top, r.right, r.top + 17.0f);
            const D2D1_RECT_F lblR = IsRtl()
                ? D2D1::RectF(r.left + pillW + 6.0f, r.top, r.right, r.top + 17.0f)
                : D2D1::RectF(r.left, r.top, r.right - pillW - 6.0f, r.top + 17.0f);

            DrawLocalizedText(ctrl.label, fontSmall_.Get(), lblR, textMuted.Get(), DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            rt_->FillRoundedRectangle(D2D1::RoundedRect(pillR, 5.0f, 5.0f), pillFill.Get());
            rt_->DrawRoundedRectangle(D2D1::RoundedRect(pillR, 5.0f, 5.0f), borderBrush.Get(), 0.75f);
            DrawLocalizedText(ctrl.subLabel, fontMono_.Get(), pillR, textPrimary.Get(), DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

            // Bottom row: ultra-slim 3px track + emerald active fill + 11px white thumb
            const float ty = r.top + 24.0f;
            const float t = (ctrl.maxVal > ctrl.minVal)
                ? std::clamp((ctrl.value - ctrl.minVal) / (ctrl.maxVal - ctrl.minVal), 0.0f, 1.0f)
                : 0.0f;
            const float knobX = r.left + t * (r.right - r.left);

            Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> trackBg;
            rt_->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.14f), trackBg.GetAddressOf());
            rt_->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(r.left, ty - 1.5f, r.right, ty + 1.5f), 1.5f, 1.5f), trackBg.Get());
            rt_->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(r.left, ty - 1.5f, knobX, ty + 1.5f), 1.5f, 1.5f), accentBrush.Get());

            rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(knobX, ty), 5.2f, 5.2f), thumbWhite.Get());
            rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(knobX, ty), 5.2f, 5.2f), accentBrush.Get(), 1.25f);
            break;
        }
        case ControlKind::ColorDot: {
            const float cx = (r.left + r.right) * 0.5f;
            const float cy = (r.top + r.bottom) * 0.5f;
            const float rad = (r.right - r.left) * 0.5f;
            Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> dotBr;
            rt_->CreateSolidColorBrush(ctrl.swatchColor.ToD2D(), dotBr.GetAddressOf());
            rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), rad - 1.2f, rad - 1.2f), dotBr.Get());
            if (ctrl.active) {
                rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), rad, rad), accentBrush.Get(), 1.8f);
            } else {
                rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), rad - 1.0f, rad - 1.0f), borderBrush.Get(), 0.9f);
            }
            break;
        }
        case ControlKind::ColorMoreBtn: {
            const float cx = (r.left + r.right) * 0.5f;
            const float cy = (r.top + r.bottom) * 0.5f;
            const float rad = (r.right - r.left) * 0.5f;
            Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> innerBg;
            rt_->CreateSolidColorBrush(D2D1::ColorF(0.05f, 0.08f, 0.13f, 0.95f), innerBg.GetAddressOf());
            rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), rad - 1.5f, rad - 1.5f), innerBg.Get());

            static const D2D1::ColorF ringColors[6] = {
                D2D1::ColorF(1.0f, 0.23f, 0.19f, 1.0f),
                D2D1::ColorF(1.0f, 0.70f, 0.0f, 1.0f),
                D2D1::ColorF(0.0f, 1.0f, 0.40f, 1.0f),
                D2D1::ColorF(0.0f, 0.90f, 1.0f, 1.0f),
                D2D1::ColorF(0.16f, 0.47f, 1.0f, 1.0f),
                D2D1::ColorF(1.0f, 0.0f, 1.0f, 1.0f)
            };
            for (int seg = 0; seg < 6; ++seg) {
                const float a0 = (static_cast<float>(seg) * 60.0f) * 3.14159265f / 180.0f;
                const float a1 = (static_cast<float>(seg + 1) * 60.0f) * 3.14159265f / 180.0f;
                Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> segBr;
                rt_->CreateSolidColorBrush(ringColors[seg], segBr.GetAddressOf());
                rt_->DrawLine(
                    D2D1::Point2F(cx + std::cos(a0) * (rad - 1.0f), cy + std::sin(a0) * (rad - 1.0f)),
                    D2D1::Point2F(cx + std::cos(a1) * (rad - 1.0f), cy + std::sin(a1) * (rad - 1.0f)),
                    segBr.Get(), 1.8f
                );
            }
            DrawLocalizedText(ctrl.label, fontBody_.Get(), r, textPrimary.Get(), DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            break;
        }
        case ControlKind::Swatch: {
            Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> swBr;
            rt_->CreateSolidColorBrush(ctrl.swatchColor.ToD2D(), swBr.GetAddressOf());
            rt_->FillRoundedRectangle(D2D1::RoundedRect(r, 4.0f, 4.0f), swBr.Get());
            rt_->DrawRoundedRectangle(D2D1::RoundedRect(r, 4.0f, 4.0f), ctrl.active ? accentBrush.Get() : borderBrush.Get(), ctrl.active ? 1.8f : 0.8f);
            break;
        }
        case ControlKind::HexField:
        case ControlKind::ProfileNameField: {
            Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> inputBg;
            rt_->CreateSolidColorBrush(D2D1::ColorF(0.02f, 0.03f, 0.06f, 0.55f), inputBg.GetAddressOf());
            rt_->FillRoundedRectangle(D2D1::RoundedRect(r, 6.0f, 6.0f), inputBg.Get());
            rt_->DrawRoundedRectangle(D2D1::RoundedRect(r, 6.0f, 6.0f), ctrl.active ? accentBrush.Get() : borderBrush.Get(), ctrl.active ? 1.3f : 0.9f);

            D2D1_RECT_F textR = r;
            if (ctrl.kind == ControlKind::HexField) {
                Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> previewBr;
                rt_->CreateSolidColorBrush(ctrl.swatchColor.ToD2D(), previewBr.GetAddressOf());
                rt_->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(r.left + 4.0f, r.top + 4.0f, r.left + 18.0f, r.bottom - 4.0f), 3.0f, 3.0f), previewBr.Get());
                textR.left += 22.0f;
            }
            const std::wstring shown = ctrl.active ? (ctrl.label + L"|") : ctrl.label;
            DrawLocalizedText(shown, ctrl.kind == ControlKind::HexField ? fontMono_.Get() : fontBody_.Get(), textR, textPrimary.Get(), DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            break;
        }
        case ControlKind::PillButton:
        case ControlKind::Button:
        case ControlKind::DangerButton:
        case ControlKind::HotkeyButton: {
            Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> bg, stroke, fg;
            if (ctrl.kind == ControlKind::DangerButton) {
                bg = dangerFill;
                rt_->CreateSolidColorBrush(D2D1::ColorF(0.95f, 0.25f, 0.37f, 0.42f), stroke.GetAddressOf());
                fg = dangerText;
            } else if (ctrl.active) {
                rt_->CreateSolidColorBrush(D2D1::ColorF(0.063f, 0.725f, 0.506f, 0.24f), bg.GetAddressOf());
                rt_->CreateSolidColorBrush(D2D1::ColorF(0.20f, 0.85f, 0.62f, 0.70f), stroke.GetAddressOf());
                fg = textPrimary;
            } else {
                bg = fillBrush;
                stroke = borderBrush;
                fg = isHovered ? textPrimary : textMuted;
            }
            rt_->FillRoundedRectangle(D2D1::RoundedRect(r, 7.0f, 7.0f), bg.Get());
            rt_->DrawRoundedRectangle(D2D1::RoundedRect(r, 7.0f, 7.0f), stroke.Get(), 0.9f);
            DrawLocalizedText(
                ctrl.label,
                ctrl.kind == ControlKind::HotkeyButton ? fontMono_.Get() : fontSmall_.Get(),
                r,
                fg.Get(),
                DWRITE_TEXT_ALIGNMENT_CENTER,
                DWRITE_PARAGRAPH_ALIGNMENT_CENTER
            );
            break;
        }
    }
}

void SettingsPanel::Render() {
    if (!EnsureRenderResources()) return;
    RebuildLayout();

    const float bodyBottom = panelHeightDip_ - kFooterHeight;

    rt_->BeginDraw();
    // Transparent clear lets Windows 10/11 Acrylic blur shine cleanly beneath our frosted tint
    rt_->Clear(D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.0f));

    const D2D1_RECT_F fullRect = D2D1::RectF(0.5f, 0.5f, panelWidthDip_ - 0.5f, panelHeightDip_ - 0.5f);
    const D2D1_ROUNDED_RECT panelRound = D2D1::RoundedRect(fullRect, kCornerRadiusDip, kCornerRadiusDip);

    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> panelTint, outerBorder, dividerBrush, cardBg, cardBorder, popBg, popBorder, highlightBg;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> textPrimary, textMuted, accentBrush, warnBrush, greenDot, amberDot;

    rt_->CreateSolidColorBrush(D2D1::ColorF(0.039f, 0.055f, 0.090f, 0.70f), panelTint.GetAddressOf());
    rt_->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.12f), outerBorder.GetAddressOf());
    rt_->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.08f), dividerBrush.GetAddressOf());
    rt_->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.05f), cardBg.GetAddressOf());
    rt_->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.09f), cardBorder.GetAddressOf());
    rt_->CreateSolidColorBrush(D2D1::ColorF(0.045f, 0.065f, 0.110f, 0.88f), popBg.GetAddressOf());
    rt_->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.14f), popBorder.GetAddressOf());
    rt_->CreateSolidColorBrush(D2D1::ColorF(0.063f, 0.725f, 0.506f, 0.12f), highlightBg.GetAddressOf());

    rt_->CreateSolidColorBrush(D2D1::ColorF(0.95f, 0.97f, 1.0f, 0.96f), textPrimary.GetAddressOf());
    rt_->CreateSolidColorBrush(D2D1::ColorF(0.70f, 0.76f, 0.85f, 0.78f), textMuted.GetAddressOf());
    rt_->CreateSolidColorBrush(D2D1::ColorF(0.20f, 0.86f, 0.62f, 0.96f), accentBrush.GetAddressOf());
    rt_->CreateSolidColorBrush(D2D1::ColorF(0.98f, 0.78f, 0.24f, 0.96f), warnBrush.GetAddressOf());
    rt_->CreateSolidColorBrush(D2D1::ColorF(0.20f, 0.88f, 0.58f, 1.0f), greenDot.GetAddressOf());
    rt_->CreateSolidColorBrush(D2D1::ColorF(0.98f, 0.75f, 0.18f, 1.0f), amberDot.GetAddressOf());

    rt_->FillRoundedRectangle(panelRound, panelTint.Get());

    // Subtle 1px translucent hairline dividers between Header, Tab Bar, Body, and Footer
    rt_->DrawLine(D2D1::Point2F(1.0f, kHeaderHeight), D2D1::Point2F(panelWidthDip_ - 1.0f, kHeaderHeight), dividerBrush.Get(), 1.0f);
    rt_->DrawLine(D2D1::Point2F(1.0f, kBodyTop),      D2D1::Point2F(panelWidthDip_ - 1.0f, kBodyTop),      dividerBrush.Get(), 1.0f);
    rt_->DrawLine(D2D1::Point2F(1.0f, bodyBottom),    D2D1::Point2F(panelWidthDip_ - 1.0f, bodyBottom),    dividerBrush.Get(), 1.0f);

    // Draw scrollable body clipped cleanly between kBodyTop and bodyBottom
    rt_->PushAxisAlignedClip(D2D1::RectF(1.0f, kBodyTop + 1.0f, panelWidthDip_ - 1.0f, bodyBottom - 1.0f), D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);

    for (const auto& card : cards_) {
        if (!card.scrollable) continue;
        const D2D1_RECT_F cr = OffsetScroll(card.rect, true);
        if (cr.bottom < kBodyTop || cr.top > bodyBottom) continue;
        ID2D1Brush* bg = card.elevatedPopover ? popBg.Get() : (card.highlighted ? highlightBg.Get() : cardBg.Get());
        ID2D1Brush* br = card.elevatedPopover ? popBorder.Get() : cardBorder.Get();
        rt_->FillRoundedRectangle(D2D1::RoundedRect(cr, 10.0f, 10.0f), bg);
        rt_->DrawRoundedRectangle(D2D1::RoundedRect(cr, 10.0f, 10.0f), br, 1.0f);
    }

    for (const auto& lbl : labels_) {
        if (!lbl.scrollable) continue;
        D2D1_RECT_F lr = OffsetScroll(lbl.rect, true);
        if (lr.bottom < kBodyTop || lr.top > bodyBottom) continue;
        if (lbl.hasStatusDot) {
            const float cy = (lr.top + lr.bottom) * 0.5f;
            const float dx = IsRtl() ? (lr.right - 4.0f) : (lr.left + 4.0f);
            rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(dx, cy), 3.2f, 3.2f), lbl.statusDotGreen ? greenDot.Get() : amberDot.Get());
            if (IsRtl()) lr.right -= 12.0f; else lr.left += 12.0f;
        }
        ID2D1Brush* fg = lbl.warning ? warnBrush.Get() : (lbl.accent ? accentBrush.Get() : (lbl.muted ? textMuted.Get() : textPrimary.Get()));
        DrawLocalizedText(lbl.text, lbl.mono ? fontMono_.Get() : fontSmall_.Get(), lr, fg, lbl.align, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    }

    for (const auto& ctrl : controls_) {
        if (!ctrl.scrollable) continue;
        DrawControl(ctrl, ctrl.id == hoveredControlId_);
    }

    // Minimalist 3px translucent scroll thumb when scrollable
    if (maxScrollY_ > 1.0f) {
        const float trackTop = kBodyTop + 6.0f;
        const float trackH = (bodyBottom - kBodyTop) - 12.0f;
        const float thumbH = std::max(24.0f, trackH * (trackH / (trackH + maxScrollY_)));
        const float thumbTop = trackTop + (scrollY_ / maxScrollY_) * (trackH - thumbH);
        const float sbX = IsRtl() ? 3.0f : (panelWidthDip_ - 6.0f);
        Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> sbBr;
        rt_->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.22f), sbBr.GetAddressOf());
        rt_->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(sbX, thumbTop, sbX + 3.0f, thumbTop + thumbH), 1.5f, 1.5f), sbBr.Get());
    }

    rt_->PopAxisAlignedClip();

    // Draw fixed header, tab bar, and footer labels & controls
    for (const auto& lbl : labels_) {
        if (lbl.scrollable) continue;
        ID2D1Brush* fg = lbl.muted ? textMuted.Get() : textPrimary.Get();
        IDWriteTextFormat* fmt = (lbl.rect.top < 20.0f) ? fontTitle_.Get() : (lbl.mono ? fontMono_.Get() : fontSmall_.Get());
        DrawLocalizedText(lbl.text, fmt, lbl.rect, fg, lbl.align, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    }
    for (const auto& ctrl : controls_) {
        if (ctrl.scrollable) continue;
        DrawControl(ctrl, ctrl.id == hoveredControlId_);
    }

    // Floating tooltip pill when hovering a control with a tooltip (e.g., Undo / Redo)
    for (const auto& ctrl : controls_) {
        if (ctrl.id == hoveredControlId_ && !ctrl.tooltip.empty()) {
            const float tw = std::clamp(MeasureTextWidth(ctrl.tooltip, fontSmall_.Get()) + 16.0f, 70.0f, 160.0f);
            const float cx = (ctrl.rect.left + ctrl.rect.right) * 0.5f;
            const float left = std::clamp(cx - tw * 0.5f, 8.0f, panelWidthDip_ - tw - 8.0f);
            const D2D1_RECT_F tipR = D2D1::RectF(left, ctrl.rect.bottom + 4.0f, left + tw, ctrl.rect.bottom + 24.0f);
            rt_->FillRoundedRectangle(D2D1::RoundedRect(tipR, 5.0f, 5.0f), popBg.Get());
            rt_->DrawRoundedRectangle(D2D1::RoundedRect(tipR, 5.0f, 5.0f), popBorder.Get(), 0.9f);
            DrawLocalizedText(ctrl.tooltip, fontSmall_.Get(), tipR, textPrimary.Get(), DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            break;
        }
    }

    // Crisp 1px frosted outer border
    rt_->DrawRoundedRectangle(panelRound, outerBorder.Get(), 1.0f);

    if (rt_->EndDraw() == D2DERR_RECREATE_TARGET) {
        DiscardRenderResources();
    }
}

void SettingsPanel::UpdateSliderFromMouse(const Control& ctrl, float mouseX) {
    if (!ctrl.onSlide) return;
    const float w = std::max(1.0f, ctrl.rect.right - ctrl.rect.left);
    const float t = std::clamp((mouseX - ctrl.rect.left) / w, 0.0f, 1.0f);
    const float val = ctrl.minVal + t * (ctrl.maxVal - ctrl.minVal);
    ctrl.onSlide(val);
}

void SettingsPanel::HandleTextChar(wchar_t ch) {
    if (editingFieldId_ < 0) return;
    if (ch == L'\r') {
        CommitTextEdit();
        return;
    }
    if (ch == 27) {
        editingFieldId_ = -1;
        InvalidateRect(hwnd_, nullptr, FALSE);
        return;
    }
    if (ch == L'\b') {
        if (!editBuffer_.empty()) editBuffer_.pop_back();
        InvalidateRect(hwnd_, nullptr, FALSE);
        return;
    }
    if (editingFieldId_ == kIdHexField) {
        if (editBuffer_.size() < 7 && (ch == L'#' || std::iswxdigit(ch))) {
            editBuffer_.push_back(static_cast<wchar_t>(std::towupper(ch)));
            ColorRGBA parsed{};
            if (TryParseHexW(editBuffer_, parsed)) {
                ActiveColorTarget() = parsed;
                if (callbacks_.onConfigChanged) callbacks_.onConfigChanged();
            }
            InvalidateRect(hwnd_, nullptr, FALSE);
        }
    } else if (editingFieldId_ == kIdProfileNameField) {
        if (editBuffer_.size() < 24 && ch >= 32) {
            editBuffer_.push_back(ch);
            InvalidateRect(hwnd_, nullptr, FALSE);
        }
    }
}

void SettingsPanel::CommitTextEdit() {
    if (editingFieldId_ == kIdHexField) {
        ColorRGBA parsed{};
        if (TryParseHexW(editBuffer_, parsed)) {
            RecordConfigMutation([this, parsed](CrosshairConfig& c) {
                if (colorTarget_ == 1) { c.independentCenterDot = true; c.centerDotColor = parsed; }
                else if (colorTarget_ == 2) { c.enableOutline = true; c.outlineColor = parsed; }
                else { c.color = parsed; }
            });
        }
    } else if (editingFieldId_ == kIdProfileNameField) {
        if (!editBuffer_.empty()) {
            settings_.ActiveProfile().name = editBuffer_;
            if (callbacks_.onConfigChanged) callbacks_.onConfigChanged();
        }
    }
    editingFieldId_ = -1;
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void SettingsPanel::HandleHotkeyCapture(WPARAM vk) {
    if (capturingHotkeySlot_ == 0) return;
    if (vk == VK_ESCAPE) {
        capturingHotkeySlot_ = 0;
        InvalidateRect(hwnd_, nullptr, FALSE);
        return;
    }
    if (vk == VK_CONTROL || vk == VK_SHIFT || vk == VK_MENU || vk == VK_LWIN || vk == VK_RWIN) {
        return;
    }

    UINT mods = 0;
    if (GetKeyState(VK_MENU) & 0x8000) mods |= MOD_ALT;
    if (GetKeyState(VK_CONTROL) & 0x8000) mods |= MOD_CONTROL;
    if (GetKeyState(VK_SHIFT) & 0x8000) mods |= MOD_SHIFT;
    if (mods == 0) mods = MOD_ALT;

    HotkeyBinding binding{ mods, static_cast<UINT>(vk) };
    if (capturingHotkeySlot_ == 1) settings_.hkToggleCrosshair = binding;
    else if (capturingHotkeySlot_ == 2) settings_.hkToggleGear = binding;
    else if (capturingHotkeySlot_ == 3) settings_.hkCycleProfile = binding;

    capturingHotkeySlot_ = 0;
    if (callbacks_.onHotkeysChanged) callbacks_.onHotkeysChanged();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

LRESULT CALLBACK SettingsPanel::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    SettingsPanel* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = reinterpret_cast<SettingsPanel*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        self->hwnd_ = hwnd;
    } else {
        self = reinterpret_cast<SettingsPanel*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }

    if (self) return self->HandleMessage(msg, wParam, lParam);
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT SettingsPanel::HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam) {
    const float bodyBottom = panelHeightDip_ - kFooterHeight;

    switch (msg) {
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            BeginPaint(hwnd_, &ps);
            Render();
            EndPaint(hwnd_, &ps);
            return 0;
        }
        case WM_SETCURSOR: {
            POINT pt{};
            if (GetCursorPos(&pt) && ScreenToClient(hwnd_, &pt)) {
                const float y = static_cast<float>(pt.y) / dpiScale_;
                if (y < kHeaderHeight && hoveredControlId_ < 0) {
                    SetCursor(LoadCursorW(nullptr, IDC_SIZEALL));
                    return TRUE;
                }
            }
            return DefWindowProcW(hwnd_, msg, wParam, lParam);
        }
        case WM_MOUSEWHEEL: {
            const int delta = GET_WHEEL_DELTA_WPARAM(wParam);
            if (maxScrollY_ > 0.0f) {
                scrollY_ = std::clamp(scrollY_ - (static_cast<float>(delta) / 120.0f) * 28.0f, 0.0f, maxScrollY_);
                InvalidateRect(hwnd_, nullptr, FALSE);
            }
            return 0;
        }
        case WM_MOUSEMOVE: {
            if (draggingWindow_) {
                POINT cur{};
                if (GetCursorPos(&cur)) {
                    RECT wr{};
                    GetWindowRect(hwnd_, &wr);
                    const int winW = wr.right - wr.left;
                    const int winH = wr.bottom - wr.top;
                    const RECT& mr = lastTargetMonitor_.bounds;
                    const int padPx = static_cast<int>(std::round(8.0f * dpiScale_));
                    const int nx = std::clamp(
                        static_cast<int>(windowDragStartRect_.left + (cur.x - windowDragStartCursor_.x)),
                        static_cast<int>(mr.left + padPx),
                        std::max(static_cast<int>(mr.left + padPx), static_cast<int>(mr.right - winW - padPx))
                    );
                    const int ny = std::clamp(
                        static_cast<int>(windowDragStartRect_.top + (cur.y - windowDragStartCursor_.y)),
                        static_cast<int>(mr.top + padPx),
                        std::max(static_cast<int>(mr.top + padPx), static_cast<int>(mr.bottom - winH - padPx))
                    );
                    hasUserDraggedPos_ = true;
                    userDraggedPosPx_ = POINT{ nx, ny };
                    SetWindowPos(hwnd_, HWND_TOPMOST, nx, ny, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
                }
                return 0;
            }

            const float x = static_cast<float>(GET_X_LPARAM(lParam)) / dpiScale_;
            const float y = static_cast<float>(GET_Y_LPARAM(lParam)) / dpiScale_;

            if (draggingControlId_ >= 0) {
                for (const auto& c : controls_) {
                    if (c.id == draggingControlId_) {
                        UpdateSliderFromMouse(c, x);
                        InvalidateRect(hwnd_, nullptr, FALSE);
                        break;
                    }
                }
                return 0;
            }

            int found = -1;
            for (auto it = controls_.rbegin(); it != controls_.rend(); ++it) {
                if (it->scrollable && (y < kBodyTop || y > bodyBottom)) continue;
                const D2D1_RECT_F r = OffsetScroll(it->rect, it->scrollable);
                if (PointInRect(r, x, y)) {
                    found = it->id;
                    break;
                }
            }
            if (found != hoveredControlId_) {
                hoveredControlId_ = found;
                InvalidateRect(hwnd_, nullptr, FALSE);
            }
            return 0;
        }
        case WM_LBUTTONDBLCLK: {
            const float y = static_cast<float>(GET_Y_LPARAM(lParam)) / dpiScale_;
            if (y < kHeaderHeight && hoveredControlId_ < 0) {
                ReanchorToCorner(lastGearRect_, lastTargetMonitor_);
                return 0;
            }
            break;
        }
        case WM_LBUTTONDOWN: {
            const float x = static_cast<float>(GET_X_LPARAM(lParam)) / dpiScale_;
            const float y = static_cast<float>(GET_Y_LPARAM(lParam)) / dpiScale_;

            if (editingFieldId_ >= 0) CommitTextEdit();

            for (auto it = controls_.rbegin(); it != controls_.rend(); ++it) {
                if (it->scrollable && (y < kBodyTop || y > bodyBottom)) continue;
                const D2D1_RECT_F r = OffsetScroll(it->rect, it->scrollable);
                if (PointInRect(r, x, y)) {
                    if (it->disabled) {
                        return 0;
                    }
                    if (it->kind == ControlKind::Slider) {
                        hasSliderDragSnapshot_ = true;
                        sliderDragBeforeSnapshot_ = settings_.ActiveEditConfig();
                        draggingControlId_ = it->id;
                        SetCapture(hwnd_);
                        UpdateSliderFromMouse(*it, x);
                    } else if (it->onClick) {
                        it->onClick();
                    }
                    InvalidateRect(hwnd_, nullptr, FALSE);
                    return 0;
                }
            }

            // Clicking empty space in the top header initiates dragging the Settings Panel
            if (y < kHeaderHeight) {
                draggingWindow_ = true;
                GetCursorPos(&windowDragStartCursor_);
                GetWindowRect(hwnd_, &windowDragStartRect_);
                SetCapture(hwnd_);
                return 0;
            }
            return 0;
        }
        case WM_LBUTTONUP:
            if (draggingWindow_) {
                draggingWindow_ = false;
                ReleaseCapture();
                return 0;
            }
            if (draggingControlId_ >= 0) {
                draggingControlId_ = -1;
                CommitActiveSliderDrag();
                ReleaseCapture();
                InvalidateRect(hwnd_, nullptr, FALSE);
            }
            return 0;
        case WM_KEYDOWN: {
            if (capturingHotkeySlot_ > 0) {
                HandleHotkeyCapture(wParam);
                return 0;
            }
            const bool ctrlDown = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
            const bool shiftDown = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
            if (ctrlDown && editingFieldId_ < 0) {
                if (wParam == 'Z') {
                    if (shiftDown) Redo();
                    else Undo();
                    return 0;
                }
                if (wParam == 'Y') {
                    Redo();
                    return 0;
                }
            }
            if (wParam == VK_ESCAPE) {
                if (editingFieldId_ >= 0) {
                    editingFieldId_ = -1;
                    InvalidateRect(hwnd_, nullptr, FALSE);
                } else {
                    Hide();
                }
                return 0;
            }
            return 0;
        }
        case WM_CHAR:
            if (editingFieldId_ >= 0) {
                HandleTextChar(static_cast<wchar_t>(wParam));
                return 0;
            }
            return 0;
        case WM_ACTIVATE:
            if (LOWORD(wParam) == WA_INACTIVE && visible_ && !modalDialogOpen_) {
                if (editingFieldId_ >= 0) CommitTextEdit();
                CommitActiveSliderDrag();
                Hide();
            }
            return 0;
        default:
            return DefWindowProcW(hwnd_, msg, wParam, lParam);
    }
}

} // namespace rz
