#pragma once

#include "../core/CrosshairConfig.h"
#include "../core/Localization.h"
#include "../core/Cs2GsiConfig.h"
#include "../core/Cs2GsiServer.h"
#include "../core/MonitorManager.h"
#include "../render/D2DContext.h"
#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wrl/client.h>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace rz {

struct SettingsCallbacks {
    std::function<void()> onConfigChanged;
    std::function<void()> onSaveExplicitRequested;
    std::function<void()> onModeChanged;
    std::function<void()> onLanguageChanged;
    std::function<void()> onManualCs2FolderRequested;
    std::function<void()> onMonitorChanged;
    std::function<void()> onHotkeysChanged;
    std::function<void()> onGearSettingsChanged;
    std::function<void()> onHudSettingsChanged;
    std::function<void(bool)> onStartupChanged;
    std::function<void()> onResetAllRequested;
    std::function<void()> onPanelClosed;
    std::function<void()> onExitRequested;
};

// Spacious, modern Dark Frosted Glass (Windows 10/11 Acrylic) floating Settings Panel.
// Built for strict 1:1 visual and functional parity with the React preview:
// - Spacious 400x640 DIP shell (never restricts size to clip text, strictly corner-anchored)
// - Top header draggable + double-click snap-back to corner
// - 30-step per-scope Undo/Redo history with smart slider drag grouping & Ctrl+Z / Ctrl+Y
// - 4 icon+text tabs (Normal | Pro (CS2) | HUD | App)
// - Single-open collapsible accordion sections with auto-sized summary pills & smooth wheel scrolling
// - Native DirectWrite Persian (FA) RTL & English (EN) LTR layout mirroring
class SettingsPanel {
public:
    SettingsPanel(D2DContext& ctx, AppSettings& settings, MonitorManager& monitors, SettingsCallbacks callbacks);
    ~SettingsPanel();

    SettingsPanel(const SettingsPanel&) = delete;
    SettingsPanel& operator=(const SettingsPanel&) = delete;

    bool Create(HINSTANCE hInstance);
    void Destroy() noexcept;

    void ShowAnchoredTo(const RECT& gearRect, const MonitorInfo& monitor);
    void ReanchorToCorner(const RECT& gearRect, const MonitorInfo& monitor);
    void Hide();
    bool IsVisible() const noexcept { return visible_; }
    void Refresh() const;

    void Undo();
    void Redo();
    void ClearHistory() noexcept;

    void UpdateCs2Status(const Cs2AutoSetupStatus& setupStatus, const Cs2LiveState& liveState);
    void SetModalDialogActive(bool active) noexcept { modalDialogOpen_ = active; }

    HWND Handle() const noexcept { return hwnd_; }

private:
    enum class ControlKind {
        TabButton,
        HeaderSwitch,
        PowerButton,
        IconButton,
        AccordionHeader,
        Button,
        PillButton,
        DangerButton,
        Switch,
        Slider,
        ColorDot,
        ColorMoreBtn,
        Swatch,
        HexField,
        ProfileNameField,
        HotkeyButton
    };

    struct Control {
        int id = 0;
        ControlKind kind = ControlKind::Button;
        D2D1_RECT_F rect{};
        std::wstring label;
        std::wstring subLabel;
        std::wstring tooltip;
        bool active = false;
        bool disabled = false;
        bool scrollable = false;
        bool hasSummaryDot = false;
        int iconIndex = -1;
        float minVal = 0.0f;
        float maxVal = 1.0f;
        float value = 0.0f;
        ColorRGBA swatchColor{};
        std::function<void()> onClick;
        std::function<void(float)> onSlide;
    };

    struct GlassCard {
        D2D1_RECT_F rect{};
        bool scrollable = true;
        bool elevatedPopover = false;
        bool highlighted = false;
    };

    struct StaticLabel {
        D2D1_RECT_F rect{};
        std::wstring text;
        bool scrollable = true;
        bool mono = false;
        bool muted = false;
        bool accent = false;
        bool warning = false;
        bool hasStatusDot = false;
        bool statusDotGreen = false;
        DWRITE_TEXT_ALIGNMENT align = DWRITE_TEXT_ALIGNMENT_LEADING;
    };

    struct HistoryStack {
        std::vector<CrosshairConfig> undo;
        std::vector<CrosshairConfig> redo;
    };

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam);

    std::string ActiveHistoryScopeKey() const;
    bool CanUndo() const noexcept;
    bool CanRedo() const noexcept;
    void PushHistorySnapshot(const CrosshairConfig& before, const CrosshairConfig& after);
    void RecordConfigMutation(const std::function<void(CrosshairConfig&)>& mutator);
    void CommitActiveSliderDrag();

    ColorRGBA& ActiveColorTarget();
    float& ActiveOpacityTarget();
    int FindSelectedWeaponIndex() const noexcept;
    bool IsRtl() const noexcept { return IsRtlLanguage(settings_.language); }
    D2D1_RECT_F PlaceRect(D2D1_RECT_F ltrRect) const noexcept;
    D2D1_RECT_F OffsetScroll(const D2D1_RECT_F& r, bool scrollable) const noexcept;

    float MeasureTextWidth(const std::wstring& text, IDWriteTextFormat* format) const noexcept;

    void DrawLocalizedText(
        const std::wstring& text,
        IDWriteTextFormat* format,
        const D2D1_RECT_F& rect,
        ID2D1Brush* brush,
        DWRITE_TEXT_ALIGNMENT align = DWRITE_TEXT_ALIGNMENT_LEADING,
        DWRITE_PARAGRAPH_ALIGNMENT valign = DWRITE_PARAGRAPH_ALIGNMENT_CENTER
    ) const;

    void DrawTabIcon(int iconIndex, float cx, float cy, ID2D1Brush* brush) const;
    void DrawChevron(float cx, float cy, bool expanded, ID2D1Brush* brush) const;
    void DrawPowerIcon(float cx, float cy, ID2D1Brush* brush) const;
    void DrawUndoRedoIcon(bool isRedo, float cx, float cy, ID2D1Brush* brush) const;
    void DrawControl(const Control& ctrl, bool isHovered) const;

    void ApplyFrostedGlassBackdrop();
    bool EnsureRenderResources();
    void DiscardRenderResources() noexcept;
    void RebuildLayout();
    void Render();
    void UpdateSliderFromMouse(const Control& ctrl, float mouseX);
    void OpenPngFileDialog();
    void HandleTextChar(wchar_t ch);
    void CommitTextEdit();
    void HandleHotkeyCapture(WPARAM vk);

    D2DContext& ctx_;
    AppSettings& settings_;
    MonitorManager& monitors_;
    SettingsCallbacks callbacks_;

    HWND hwnd_ = nullptr;
    bool visible_ = false;
    bool modalDialogOpen_ = false;
    bool nativeRoundedCorners_ = false;
    float dpiScale_ = 1.0f;
    float panelWidthDip_ = 400.0f;
    float panelHeightDip_ = 640.0f;

    MonitorInfo activeMonitor_{};
    MonitorInfo lastTargetMonitor_{};
    RECT lastGearRect_{};
    bool hasUserDraggedPos_ = false;
    POINT userDraggedPosPx_{};
    bool draggingWindow_ = false;
    RECT windowDragStartRect_{};
    POINT windowDragStartCursor_{};

    std::map<std::string, HistoryStack> historyByScope_;
    bool hasSliderDragSnapshot_ = false;
    CrosshairConfig sliderDragBeforeSnapshot_{};

    Cs2AutoSetupStatus cs2Setup_{};
    Cs2LiveState cs2Live_{};
    uint64_t savedToastUntilTick_ = 0;

    // Navigation & single-open accordion state (matches React preview 1:1)
    int activeTab_ = 0;              // 0 = Normal, 1 = Pro (CS2), 2 = HUD, 3 = App
    int crosshairAccordion_ = 0;     // 0 = Shape & Size, 1 = Color, 2 = Dot & Outline, 3 = Position
    int hudAccordion_ = 0;           // 0 = Performance HUD, 1 = Corner Gear
    int appAccordion_ = 0;           // 0 = Profiles & Display, 1 = Global Hotkeys, 2 = Startup & Reset

    int colorTarget_ = 0;            // 0 = Main, 1 = Dot, 2 = Outline
    bool colorPopoverOpen_ = false;  // Collapsed by default!
    bool useHsvSliders_ = false;

    float scrollY_ = 0.0f;
    float maxScrollY_ = 0.0f;

    AppLanguage fontLanguage_ = AppLanguage::En;
    int hoveredControlId_ = -1;
    int draggingControlId_ = -1;

    int editingFieldId_ = -1;
    std::wstring editBuffer_;
    int capturingHotkeySlot_ = 0;

    std::vector<GlassCard> cards_;
    std::vector<StaticLabel> labels_;
    std::vector<Control> controls_;

    Microsoft::WRL::ComPtr<ID2D1HwndRenderTarget> rt_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat> fontTitle_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat> fontBody_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat> fontMono_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat> fontSmall_;
};

} // namespace rz
