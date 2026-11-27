#pragma once
#include <aurelia.hpp>
#include "demo_model.hpp"
#include <array>
#include <string>
#include <string_view>

class DemoUI {
public:
    void draw(aurelia::AureliaContext& ui, ImTextureID blurredBackdrop = 0);
    void updateWorkspace(aurelia::AureliaContext& ui);
    void configureShowcase(int page, aurelia::ThemePreset theme, float scale, bool workbench, bool blur);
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
private:
    void configureTheme(aurelia::AureliaContext& ui);
    void drawGallery(aurelia::AureliaContext& ui);
    void drawGalleryPage(aurelia::AureliaContext& ui);
    void drawToolbar(aurelia::AureliaContext& ui);
    void drawModern(aurelia::AureliaContext& ui);
    void drawClassic(aurelia::AureliaContext& ui);
    void drawDetails(aurelia::AureliaContext& ui);
    void drawCustomization(aurelia::AureliaContext& ui);
    void drawWorkspace(aurelia::AureliaContext& ui);
    [[nodiscard]] bool matches(std::string_view text) const noexcept;

    DemoModel model_{};
    bool gallery_ = true, blurEnabled_ = true;
    int page_ = 0, themePreset_ = 0, captureOverlay_ = 0;
    int captureControls_ = 0;
    bool checkbox_ = true, galleryToggle_ = false, expanded_ = false;
    bool showCode_ = false, focusAction_ = false, showAutoFit_ = false;
    bool saveWorkspace_ = false, restoreWorkspace_ = false, resetWorkspace_ = false;
    std::optional<aurelia::WorkspaceLayout> savedWorkspace_;
    int previewMode_ = 0;
    float motionSpeed_ = 1.0f, previewLevel_ = 0.62f;
    enum class Quality { Balanced, High, Low };
    Quality select_ = Quality::Balanced;
    ImVec2 actionCenter_{}, pageCenter_{};
    ImVec2 controlCenter_{};
    std::string projectName_ = "Workspace";
    aurelia::UIMode mode_ = aurelia::UIMode::Modern;
    bool vsync_ = true;
    bool shellOpen_ = true;
    bool showCustomization_ = false;
    bool searchOpen_ = false;
    bool focusSearch_ = false;
    float searchProgress_ = 0.0f;
    std::array<char,128> searchText_{};
    std::string presetName_ = "Default";
    ImVec4 previewColor_{0.21f,0.55f,0.91f,0.65f};
    float brightness_ = 0.65f;
    float depthNear_ = 15.0f;
    float depthFar_ = 75.0f;
    int quality_ = 1;
    ImGuiKey shortcut_ = ImGuiKey_None;
    float transitionAge_ = 1.0f;

    float uiScale_ = 1.0f;
    float rounding_ = 10.0f;
    float padding_ = 13.0f;
    bool motionEnabled_ = true;
    int accentPreset_ = 0;
    int textAccent_ = 0, sliderAccent_ = 0, rangeAccent_ = 0;
    int enumAccent_ = 0, keybindAccent_ = 0;
    int sliderDecimals_ = 2, rangeDecimals_ = 1;
    float textRounding_=6.0f, sliderRounding_=6.0f, rangeRounding_=6.0f;
    float enumRounding_=6.0f, keybindRounding_=6.0f;
    float maxInputBytes_ = 64.0f;
    bool customScrollbar_ = true;
    bool smoothScroll_ = true;
    bool alwaysShowScrollbar_ = false;
    bool showDragGrip_ = false;
    float scrollbarThickness_ = 4.0f;
    float scrollbarFade_ = 0.16f;
    float scrollbarWheelStep_ = 42.0f;
    float scrollbarIdleOpacity_ = 0.34f;
    [[nodiscard]] aurelia::ScrollbarOptions scrollbarOptions() const noexcept {
        return {customScrollbar_,smoothScroll_,alwaysShowScrollbar_};
    }
    aurelia::TextInputOptions textOptions_{.maxBytes=64,.labelRatio=0.42f};
    aurelia::SliderOptions sliderOptions_{};
    aurelia::RangeSliderOptions rangeOptions_{};
    aurelia::EnumSelectOptions enumOptions_{.labelRatio=0.42f};
    aurelia::KeybindOptions keybindOptions_{.labelRatio=0.42f};
};
