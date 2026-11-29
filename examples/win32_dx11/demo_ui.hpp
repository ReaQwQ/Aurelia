#pragma once
#include <aurelia.hpp>
#include "demo_model.hpp"
#include <array>
#include <string>
#include <string_view>

class DemoUI {
public:
    void draw(Aurelia::AureliaContext& ui, ImTextureID blurredBackdrop = 0);
    void updateWorkspace(Aurelia::AureliaContext& ui);
    void setScale(float scale) noexcept {
        if (scale != platformScale_) { platformScale_ = uiScale_ = scale; }
    }
    [[nodiscard]] bool wantsSvg() const noexcept { return openSvg_; }
    void requestSvg(bool open = true) noexcept { openSvg_ = open; }
    void requestInspector(bool enabled = true) noexcept { showInspector_ = enabled; }
    void configureShowcase(int page, Aurelia::ThemePreset theme, float scale, bool workbench, bool blur);
    void openCaptureOverlay(bool modal) noexcept { captureOverlay_ = modal ? 2 : 1; }
    void requestAutoFit() noexcept { showAutoFit_ = true; }
    void requestActionFocus() noexcept { focusAction_ = true; }
    void captureControls(int target) noexcept { captureControls_ = target; }
    void setAnimationTarget() noexcept { expanded_ = true; }
    [[nodiscard]] ImVec2 pageCenter() const noexcept { return pageCenter_; }
    [[nodiscard]] ImVec2 actionCenter() const noexcept { return actionCenter_; }
    [[nodiscard]] ImVec2 controlCenter() const noexcept { return controlCenter_; }
    [[nodiscard]] bool blurEnabled() const noexcept { return blurEnabled_; }
    [[nodiscard]] bool vsyncEnabled() const noexcept { return vsync_; }
    [[nodiscard]] float previewExposure() const noexcept { return brightness_; }
    [[nodiscard]] Aurelia::Rect exposureTrack() const noexcept { return exposureTrack_; }
private:
    void configureTheme(Aurelia::AureliaContext& ui);
    void drawGallery(Aurelia::AureliaContext& ui);
    void drawGalleryPage(Aurelia::AureliaContext& ui);
    void drawToolbar(Aurelia::AureliaContext& ui);
    void drawModern(Aurelia::AureliaContext& ui);
    void drawClassic(Aurelia::AureliaContext& ui);
    void drawDetails(Aurelia::AureliaContext& ui, bool compact = false);
    void drawCustomization(Aurelia::AureliaContext& ui);
    void drawWorkspace(Aurelia::AureliaContext& ui);
    void drawProductivity(Aurelia::AureliaContext& ui);
    void drawData(Aurelia::AureliaContext& ui);
    void drawInspector();
    [[nodiscard]] bool commandBar();
    [[nodiscard]] bool matches(std::string_view text) const noexcept;

    DemoModel model_{};
    bool gallery_ = true, blurEnabled_ = true;
    int studioSection_ = 0;
    int page_ = 0, themePreset_ = 0, captureOverlay_ = 0;
    int captureControls_ = 0;
    bool checkbox_ = true, galleryToggle_ = false, expanded_ = false;
    bool showCode_ = false, focusAction_ = false, showAutoFit_ = false;
    bool saveWorkspace_ = false, restoreWorkspace_ = false, resetWorkspace_ = false;
    std::optional<Aurelia::WorkspaceLayout> savedWorkspace_;
    int previewMode_ = 0;
    float motionSpeed_ = 1.0f, previewLevel_ = 0.62f;
    enum class Quality { Balanced, High, Low };
    Quality select_ = Quality::Balanced;
    ImVec2 actionCenter_{}, pageCenter_{};
    ImVec2 controlCenter_{};
    std::string projectName_ = "Workspace";
    Aurelia::UIMode mode_ = Aurelia::UIMode::Modern;
    bool vsync_ = true;
    bool shellOpen_ = true;
    bool showCustomization_ = false;
    bool searchOpen_ = false;
    bool focusSearch_ = false;
    float searchProgress_ = 0.0f;
    std::array<char,128> searchText_{};
    struct StudioPreset { std::string name; ImVec4 color; float exposure; };
    std::optional<StudioPreset> savedPreset_;
    std::string presetName_ = "Soft daylight";
    ImVec4 previewColor_{0.28f,0.52f,0.44f,1.0f};
    float brightness_ = 0.65f;
    Aurelia::Rect exposureTrack_{};
    float depthNear_ = 15.0f;
    float depthFar_ = 75.0f;
    int quality_ = 1;
    ImGuiKey shortcut_ = ImGuiKey_None;
    std::optional<Aurelia::Theme> themeFrom_;
    int previousPreset_ = -1, previousAccent_ = -1;
    double themeChange_ = 0;
    bool openSvg_ = false, showInspector_ = false, capturingInspector_ = false;
    Aurelia::Extensions::Inspector::Capture inspector_;
    Aurelia::Extensions::Inspector::Frame previousStats_{};
    Aurelia::CommandPalette palette_;
    Aurelia::Utils::EditHistory history_;
    std::optional<Aurelia::Extensions::Markdown::Document> document_;
    std::optional<Aurelia::Layout::VirtualRows> variableRows_;
    int dataMode_ = 0;
    int dataJump_ = -1;
    float exposure_ = .45f, exposureStart_ = .45f;
    int inbox_ = 0;

    float uiScale_ = 1.0f, platformScale_ = 0.0f;
    float rounding_ = 18.0f;
    float padding_ = 16.0f;
    bool motionEnabled_ = true;
    int accentPreset_ = 0;
    int textAccent_ = 0, sliderAccent_ = 0, rangeAccent_ = 0;
    int enumAccent_ = 0, keybindAccent_ = 0;
    int sliderDecimals_ = 2, rangeDecimals_ = 1;
    float textRounding_=12.0f, sliderRounding_=12.0f, rangeRounding_=12.0f;
    float enumRounding_=12.0f, keybindRounding_=12.0f;
    float maxInputBytes_ = 64.0f;
    bool customScrollbar_ = true;
    bool smoothScroll_ = true;
    bool alwaysShowScrollbar_ = false;
    bool showDragGrip_ = false;
    float scrollbarThickness_ = 4.0f;
    float scrollbarFade_ = 0.16f;
    float scrollbarWheelStep_ = 42.0f;
    float scrollbarIdleOpacity_ = 0.34f;
    [[nodiscard]] Aurelia::ScrollbarOptions scrollbarOptions() const noexcept {
        return {customScrollbar_,smoothScroll_,alwaysShowScrollbar_};
    }
    Aurelia::TextInputOptions textOptions_{.maxBytes=64,.labelRatio=0.42f};
    Aurelia::SliderOptions sliderOptions_{};
    Aurelia::RangeSliderOptions rangeOptions_{};
    Aurelia::EnumSelectOptions enumOptions_{.labelRatio=0.42f};
    Aurelia::KeybindOptions keybindOptions_{.labelRatio=0.42f};
};
