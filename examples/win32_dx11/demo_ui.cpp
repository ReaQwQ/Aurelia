#include "demo_ui.hpp"
#include <algorithm>
#include <utility>
#include <cmath>
#include <cstdio>
#include <span>

namespace {
constexpr std::array<const char*,13> galleryPages{
    "Overview", "Components", "Layout", "Animation", "Themes", "Typography",
    "Icons", "Effects", "Notifications", "Complex UI Examples", "Large Data", "Docking Workspace", "Productivity"
};
constexpr std::array<const char*,4> themeNames{"Modern Dark","Modern Light","Minimal","Glass"};

struct GalleryColors {
    explicit GalleryColors(const Aurelia::Palette& c, float scale, bool studio = false) : studio_(studio) {
        ImGui::PushStyleColor(ImGuiCol_Text,c.text);
        ImGui::PushStyleColor(ImGuiCol_WindowBg,c.panel);
        ImGui::PushStyleColor(ImGuiCol_PopupBg,c.overlay);
        ImGui::PushStyleColor(ImGuiCol_Border,c.border);
        ImGui::PushStyleColor(ImGuiCol_FrameBg,c.button);
        ImGui::PushStyleColor(ImGuiCol_Button,c.button);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered,c.buttonHovered);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive,c.buttonHeld);
        ImGui::PushStyleColor(ImGuiCol_Header,c.button);
        ImGui::PushStyleColor(ImGuiCol_HeaderHovered,c.buttonHovered);
        ImGui::PushStyleColor(ImGuiCol_HeaderActive,c.buttonHeld);
        ImGui::PushStyleColor(ImGuiCol_TitleBg,c.button);
        ImGui::PushStyleColor(ImGuiCol_TitleBgActive,c.selected);
        ImGui::PushStyleColor(ImGuiCol_ModalWindowDimBg,IM_COL32(9,15,28,155));
        ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding,(studio ? 16.0f : 8.0f)*scale);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding,(studio ? 12.0f : 8.0f)*scale);
        if (studio_) {
            ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding,20.0f*scale);
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,{10.0f*scale,5.0f*scale});
        }
    }
    ~GalleryColors() { ImGui::PopStyleVar(studio_ ? 4 : 2); ImGui::PopStyleColor(14); }
private:
    bool studio_;
};
using namespace Aurelia;
constexpr std::array<ImU32,4> accentColors{
    IM_COL32(61,125,243,255), IM_COL32(94,177,231,255),
    IM_COL32(168,113,226,255), IM_COL32(73,184,149,255)
};
constexpr std::array<const char*,4> accentNames{
    "Blue", "Ice", "Violet", "Emerald"
};
constexpr std::array<const char*,5> controlAccentNames{
    "Use theme", "Blue", "Ice", "Violet", "Emerald"
};
constexpr std::array<const char*,3> studioSections{"Appearance","Interaction","Display"};

Theme studioTheme() {
    auto theme = makeTheme(ThemePreset::ModernLight);
    auto& c = theme.colors;
    c.background = IM_COL32(244,246,241,255);
    c.panel = IM_COL32(255,255,252,255);
    c.overlay = IM_COL32(255,255,252,255);
    c.text = IM_COL32(27,47,44,255);
    c.mutedText = IM_COL32(79,101,95,255);
    c.accent = IM_COL32(31,106,91,255);
    c.focus = IM_COL32(39,124,107,255);
    c.border = IM_COL32(164,186,178,255);
    c.rowLine = IM_COL32(220,231,224,255);
    c.button = IM_COL32(232,240,234,255);
    c.buttonHovered = IM_COL32(217,233,224,255);
    c.buttonHeld = IM_COL32(195,220,207,255);
    c.selected = IM_COL32(210,232,221,255);
    c.toggleOff = IM_COL32(108,133,124,255);
    c.info = c.accent;
    theme.metrics.paddingY = 14.0f;
    theme.metrics.itemSpacing = 7.0f;
    theme.metrics.selectionHeight = 34.0f;
    theme.typography.body = 15.0f;
    theme.typography.heading = 20.0f;
    theme.typography.display = 31.0f;
    theme.typography.title = 22.0f;
    theme.typography.label = 14.5f;
    return theme;
}

ImU32 controlAccent(int index) {
    return index == 0 ? 0u : accentColors[static_cast<std::size_t>(index-1)];
}
void colorOption(ControlAppearance& appearance, int index) {
    appearance.accent = controlAccent(index);
}
}

bool DemoUI::matches(std::string_view text) const noexcept {
    return !searchOpen_ || Aurelia::Search::matches(text,searchText_.data());
}

void DemoUI::configureTheme(Aurelia::AureliaContext& ui) {
    const bool studio = !gallery_ && mode_ == UIMode::Modern;
    const int currentPreset = gallery_ ? themePreset_ : -2-static_cast<int>(mode_);
    const double now = ImGui::GetTime();
    const bool presetChanged = previousPreset_ != currentPreset;
    if (presetChanged) {
        if (previousPreset_ != -1) themeFrom_ = ui.theme();
        previousPreset_ = currentPreset;
        themeChange_ = now;
    }

    const auto& current = ui.theme();
    const bool accentChanged = std::exchange(previousAccent_,accentPreset_) != accentPreset_;
    const bool edited = accentChanged || (((!gallery_ && !studio) || accentPreset_ != 0) &&
        current.colors.accent != accentColors[static_cast<std::size_t>(accentPreset_)]) ||
        current.motion.enabled != motionEnabled_ || current.motion.speed != motionSpeed_ ||
        current.scrollbar.thumbWidth != scrollbarThickness_ ||
        current.scrollbar.fadeSeconds != scrollbarFade_ ||
        current.scrollbar.wheelStep != scrollbarWheelStep_ ||
        current.scrollbar.idleOpacity != scrollbarIdleOpacity_ ||
        (!gallery_ && (current.metrics.rounding != rounding_ || current.metrics.paddingX != padding_));
    if (presetChanged || edited || themeFrom_) {
        auto theme=gallery_ ? Aurelia::makeTheme(static_cast<Aurelia::ThemePreset>(themePreset_)) :
                             studio ? studioTheme() : Aurelia::makeModeTheme(mode_);
        if ((!gallery_ && !studio) || accentPreset_ != 0) {
            theme.colors.accent=accentColors[static_cast<std::size_t>(accentPreset_)];
            theme.colors.accentForeground=studio ? IM_COL32_WHITE : IM_COL32(11,17,29,255);
        }
        if (!gallery_) {
            theme.metrics.rounding=rounding_;
            theme.metrics.paddingX=padding_;
        }
        theme.motion.enabled=motionEnabled_;
        theme.motion.speed=motionSpeed_;
        theme.scrollbar.thumbWidth=scrollbarThickness_;
        theme.scrollbar.hoverThumbWidth=scrollbarThickness_+3.0f;
        theme.scrollbar.fadeSeconds=scrollbarFade_;
        theme.scrollbar.wheelStep=scrollbarWheelStep_;
        theme.scrollbar.idleOpacity=scrollbarIdleOpacity_;
        if (studio) {
            theme.scrollbar.thumbColor=IM_COL32(101,141,128,255);
            theme.scrollbar.trackColor=0;
        }
        else if (!gallery_) theme.scrollbar.thumbColor=IM_COL32(147,174,209,255);
        if (themeFrom_) {
            const auto progress = static_cast<float>((now-themeChange_)/0.25);
            theme = Aurelia::transitionTheme(*themeFrom_,theme,progress);
            if (progress >= 1) themeFrom_.reset();
        }
        ui.setTheme(theme);
    }
    if (ui.scale() != uiScale_) ui.setScale(uiScale_);
    ImGui::GetStyle().FontScaleDpi=uiScale_;
    // Reducing capacity must keep an existing or restored name editable.
    textOptions_.maxBytes=(std::max)(static_cast<std::size_t>(maxInputBytes_),presetName_.size());
    sliderOptions_.decimals=sliderDecimals_;
    rangeOptions_.decimals=rangeDecimals_;
    colorOption(textOptions_.appearance,textAccent_);
    colorOption(sliderOptions_.appearance,sliderAccent_);
    colorOption(rangeOptions_.appearance,rangeAccent_);
    colorOption(enumOptions_.appearance,enumAccent_);
    colorOption(keybindOptions_.appearance,keybindAccent_);
    textOptions_.appearance.rounding=textRounding_;
    sliderOptions_.appearance.rounding=sliderRounding_;
    rangeOptions_.appearance.rounding=rangeRounding_;
    enumOptions_.appearance.rounding=enumRounding_;
    keybindOptions_.appearance.rounding=keybindRounding_;
}

void DemoUI::drawToolbar(Aurelia::AureliaContext& ui) {
    const float s=ui.scale();
    const ImVec2 rowStart=ImGui::GetCursorScreenPos();
    // Native ImGui buttons keep keyboard focus and tab-navigation intact.
    if (ImGui::Button(mode_==Aurelia::UIMode::Modern ? "Classic layout" : "Modern layout")) {
        mode_=mode_==Aurelia::UIMode::Modern ? Aurelia::UIMode::Classic : Aurelia::UIMode::Modern;
    }
    ImGui::SameLine(0,6.0f*s);
    if (ImGui::Button(showCustomization_ ? "Back to controls" : "UI settings")) {
        showCustomization_=!showCustomization_;
    }
    ImGui::SameLine(0,6.0f*s);
    if (ImGui::Button(searchOpen_ ? "Close search" : "Search")) {
        searchOpen_=!searchOpen_;
        focusSearch_=searchOpen_;
        if (!searchOpen_) searchText_.fill(0);
    }
    ImGui::SameLine(0,6.0f*s);
    const ImVec2 cursor=ImGui::GetCursorScreenPos();
    const float space=(std::max)(0.0f,ImGui::GetContentRegionAvail().x-6*s);
    searchProgress_=Aurelia::Search::advance(searchProgress_,searchOpen_,
        (std::clamp)(ImGui::GetIO().DeltaTime,0.0f,0.10f),0.24f);
    const float progress=Aurelia::ease(Aurelia::Easing::OutCubic,searchProgress_);
    const auto span=Aurelia::Search::centered(cursor.x+space*0.5f,
        (std::min)(space,300.0f*s),progress);
    if (span.width()>0.25f) {
        const Aurelia::Rect background{{span.left,cursor.y},{span.right,cursor.y+25*s}};
        ImGui::GetWindowDrawList()->AddRectFilled(background.min,background.max,
            ui.theme().colors.button,6.0f*s);
        ImGui::SetCursorScreenPos({span.left,cursor.y});
        if (searchOpen_ && span.width() >= 65.0f*s) {
            ImGui::SetNextItemWidth(span.width());
            if (focusSearch_) { ImGui::SetKeyboardFocusHere(); focusSearch_=false; }
            ImGui::InputText("##search",searchText_.data(),searchText_.size());
        } else {
            ImGui::Dummy({span.width(),25*s});
        }
    }
    // After the centered absolute-position input, begin subsequent content on a
    // new line regardless of open/closed search state.
    ImGui::SetCursorScreenPos({rowStart.x,rowStart.y+30*s});
    ImGui::Dummy({1.0f,1.0f});
}

void DemoUI::drawDetails(Aurelia::AureliaContext& ui, bool compact) {
    using namespace Aurelia;
    if (showCustomization_) { drawCustomization(ui); return; }
    const auto pages=model_.pages();
    if (!compact) {
        ui.text(pages[static_cast<std::size_t>(model_.page())],FontRole::Heading);
        ui.text("INTERACTIVE CONTROLS",FontRole::Small);
    }
    const auto brightness = [&] {
        if (matches("Brightness")) ui.slider("Brightness",&brightness_,0.0f,1.0f,sliderOptions_);
    };
    if (compact) brightness();
    if (matches("Preset name")) ui.textInput("Preset name",&presetName_,textOptions_);
    if (matches("Color picker")) ui.colorPicker("Color picker",previewColor_);
    if (!compact) brightness();
    if (matches("Depth range")) ui.rangeSlider("Depth range",&depthNear_,&depthFar_,0.0f,100.0f,rangeOptions_);
    static constexpr std::array<const char*,4> qualityOptions{"Low","Medium","High","Ultra"};
    if (matches("Quality")) ui.enumSelect("Quality",&quality_,qualityOptions,enumOptions_);
    if (matches("Hotkey")) ui.keybind("Hotkey",&shortcut_,keybindOptions_);
    ui.text("OPTIONS",FontRole::Small);
    const auto labels=model_.settings();
    int shown=0;
    for (int i=0;i<DemoModel::settingsCount;++i)
        if (matches(labels[static_cast<std::size_t>(i)])) {
            ui.toggle(labels[static_cast<std::size_t>(i)],model_.value(i));
            ++shown;
        }
    if (shown==0 && searchOpen_ && searchText_[0]) ui.text("No matching settings",FontRole::Small);
    if (matches("Apply changes") && ui.button("Apply changes")) ui.notify("Settings applied",2.0f);
    if (matches("Toggle demo VSync") && ui.button("Toggle demo VSync")) vsync_=!vsync_;
}

void DemoUI::drawCustomization(Aurelia::AureliaContext& ui) {
    using namespace Aurelia;
    ui.text("Interface preferences",FontRole::Heading);
    ui.text("GLOBAL THEME",FontRole::Small);
    ui.toggle("Enable motion",motionEnabled_);
    ui.enumSelect("Accent palette",&accentPreset_,accentNames);
    ui.slider("UI scale",&uiScale_,0.8f,1.3f);
    ui.slider("Corner radius",&rounding_,0.0f,20.0f);
    ui.slider("Panel padding",&padding_,6.0f,24.0f);
    ui.text("SCROLLBAR & WINDOW",FontRole::Small);
    ui.toggle("Custom scrollbar",customScrollbar_);
    ui.toggle("Smooth wheel",smoothScroll_);
    ui.toggle("Always show scroll thumb",alwaysShowScrollbar_);
    ui.toggle("Show drag dots",showDragGrip_);
    ui.slider("Scrollbar thickness",&scrollbarThickness_,2.0f,8.0f);
    ui.slider("Scrollbar fade (seconds)",&scrollbarFade_,0.0f,0.4f);
    ui.slider("Scroll wheel step",&scrollbarWheelStep_,16.0f,100.0f);
    ui.slider("Idle scrollbar opacity",&scrollbarIdleOpacity_,0.1f,0.8f);
    ui.text("INDIVIDUAL WIDGET OPTIONS",FontRole::Small);
    ui.text("TEXT INPUT",FontRole::Small);
    ui.toggle("Disable text input",textOptions_.disabled);
    ui.slider("Text focus time",&textOptions_.motionSeconds,0.0f,1.0f);
    ui.slider("Text label ratio",&textOptions_.labelRatio,0.2f,0.8f);
    ui.slider("Text capacity (bytes)",&maxInputBytes_,16.0f,256.0f);
    ui.enumSelect("Text accent",&textAccent_,controlAccentNames);
    ui.slider("Text rounding",&textRounding_,0.0f,20.0f);
    ui.text("SLIDER",FontRole::Small);
    ui.toggle("Disable slider",sliderOptions_.disabled);
    ui.toggle("Edit slider as text",sliderOptions_.editable);
    ui.slider("Slider motion",&sliderOptions_.motionSeconds,0.0f,1.0f);
    ui.slider("Slider editor width",&sliderOptions_.editorWidth,40.0f,160.0f);
    ui.enumSelect("Slider decimals",&sliderDecimals_,
        std::array<const char*,5>{"0","1","2","3","4"});
    ui.enumSelect("Slider accent",&sliderAccent_,controlAccentNames);
    ui.slider("Slider field rounding",&sliderRounding_,0.0f,20.0f);
    ui.text("RANGE SLIDER",FontRole::Small);
    ui.toggle("Disable range",rangeOptions_.disabled);
    ui.toggle("Edit range as text",rangeOptions_.editable);
    ui.slider("Range motion",&rangeOptions_.motionSeconds,0.0f,1.0f);
    ui.slider("Range editor width",&rangeOptions_.editorWidth,40.0f,140.0f);
    ui.enumSelect("Range decimals",&rangeDecimals_,
        std::array<const char*,4>{"0","1","2","3"});
    ui.enumSelect("Range accent",&rangeAccent_,controlAccentNames);
    ui.slider("Range field rounding",&rangeRounding_,0.0f,20.0f);
    ui.text("ENUM SELECT",FontRole::Small);
    ui.toggle("Disable enum",enumOptions_.disabled);
    ui.slider("Enum motion",&enumOptions_.motionSeconds,0.0f,1.0f);
    ui.slider("Enum label ratio",&enumOptions_.labelRatio,0.2f,0.8f);
    ui.slider("Enum popup height",&enumOptions_.maxPopupHeight,80.0f,450.0f);
    ui.enumSelect("Enum accent",&enumAccent_,controlAccentNames);
    ui.slider("Enum rounding",&enumRounding_,0.0f,20.0f);
    ui.text("KEYBIND",FontRole::Small);
    ui.toggle("Disable keybind",keybindOptions_.disabled);
    ui.slider("Keybind motion",&keybindOptions_.motionSeconds,0.0f,1.0f);
    ui.slider("Keybind label ratio",&keybindOptions_.labelRatio,0.2f,0.8f);
    ui.enumSelect("Keybind accent",&keybindAccent_,controlAccentNames);
    ui.slider("Keybind rounding",&keybindRounding_,0.0f,20.0f);
    if (ui.button("Reset UI settings")) {
        uiScale_=platformScale_ > 0 ? platformScale_ : 1; rounding_=18; padding_=16; motionEnabled_=true; accentPreset_=0;
        textAccent_=sliderAccent_=rangeAccent_=enumAccent_=keybindAccent_=0;
        sliderDecimals_=2; rangeDecimals_=1; maxInputBytes_=64;
        textRounding_=sliderRounding_=rangeRounding_=enumRounding_=keybindRounding_=12;
        textOptions_=TextInputOptions{.maxBytes=64,.labelRatio=0.42f};
        sliderOptions_={}; rangeOptions_={};
        enumOptions_=EnumSelectOptions{.labelRatio=0.42f};
        keybindOptions_=KeybindOptions{.labelRatio=0.42f};
        customScrollbar_=true; smoothScroll_=true; alwaysShowScrollbar_=false;
        showDragGrip_=false; scrollbarThickness_=4.0f; scrollbarFade_=0.16f;
        scrollbarWheelStep_=42.0f; scrollbarIdleOpacity_=0.34f;
    }
}

void DemoUI::drawModern(Aurelia::AureliaContext& ui) {
    const float scale = ui.scale();
    const float gap = 14.0f*scale;
    const bool compact = ImGui::GetContentRegionAvail().x < 650.0f*scale;
    if (ImGui::Button("Components")) gallery_ = true;
    ImGui::SameLine();
    if (ImGui::Button(searchOpen_ ? "Close search" : "Search")) {
        searchOpen_ = !searchOpen_;
        focusSearch_ = searchOpen_;
        if (!searchOpen_) searchText_.fill(0);
    }
    if (searchOpen_) {
        ImGui::SetNextItemWidth(-1);
        if (std::exchange(focusSearch_,false)) ImGui::SetKeyboardFocusHere();
        ImGui::InputTextWithHint("##studio-search","Filter this section",searchText_.data(),searchText_.size());
    }
    const auto nav = [&](bool horizontal) {
        const auto& style = ImGui::GetStyle();
        const float width = ImGui::GetContentRegionAvail().x;
        float used = 0;
        for (int i=0; i<static_cast<int>(studioSections.size()); ++i) {
            const float item = ImGui::CalcTextSize(studioSections[i]).x+2*style.FramePadding.x;
            if (horizontal && used > 0 && used+style.ItemSpacing.x+item <= width) {
                ImGui::SameLine();
                used += style.ItemSpacing.x+item;
            } else {
                used = item;
            }
            const bool active = studioSection_ == i;
            ImGui::PushStyleColor(ImGuiCol_Button,active ? ui.theme().colors.selected : ui.theme().colors.panel);
            if (ImGui::Button(studioSections[i],{horizontal ? 0.0f : -1.0f,30.0f*scale}))
                studioSection_ = i;
            ImGui::PopStyleColor();
        }
    };
    if (compact) {
        nav(true);
    } else {
        if (auto sidebar = ui.scrollArea("Studio navigation",
                {.size={172,0},.smooth=smoothScroll_,.padding=ImVec2{13,14}}); sidebar) {
            ui.text("Preferences",FontRole::Title);
            ui.textWrapped("Make Studio feel right for you.");
            ImGui::Spacing();
            nav(false);
        }
        ImGui::SameLine(0,gap);
    }
    ImGui::PushID(studioSection_);
    {
        if (auto detail = ui.scrollArea("Studio preferences",
                {.smooth=smoothScroll_,.scrollbarWidth=7.0f,.padding=ImVec2{16,12}}); detail) {
            const auto area = ui.layoutArea();
            pageCenter_ = {(area.min.x+area.max.x)*.5f,(area.min.y+area.max.y)*.5f};
            ui.text(studioSections[studioSection_],compact ? FontRole::Title : FontRole::Display);
            if (!compact) {
                constexpr std::array descriptions{
                    "Adjust the live preview and save a reusable look.",
                    "Choose how Studio responds to your input.",
                    "Tune the preview and presentation settings.",
                };
                ui.textWrapped(descriptions[studioSection_]);
                ImGui::Spacing();
            }
            switch (studioSection_) {
            case 0: {
                const auto preview = [&] {
                    if (searchOpen_) return;
                    ui.spacer(compact ? 54.0f : 113.0f);
                    const Rect card{ImGui::GetItemRectMin(),ImGui::GetItemRectMax()};
                    const float exposure = .45f + brightness_*.55f;
                    const ImVec4 color{previewColor_.x*exposure,previewColor_.y*exposure,previewColor_.z*exposure,1};
                    const auto surface = ImGui::ColorConvertFloat4ToU32(color);
                    const bool light = color.x*.2126f+color.y*.7152f+color.z*.0722f > .54f;
                    auto draw = ui.draw();
                    draw.filledRect(card,surface,16.0f*scale);
                    draw.text({card.min.x+16*scale,card.min.y+16*scale},
                              "Live preview",light ? IM_COL32(20,33,30,255) : IM_COL32_WHITE);
                };
                if (!compact) preview();
                if (matches("Exposure")) {
                    if (captureControls_ == 6) {
                        auto row = ui.layoutArea();
                        row.max.y = row.min.y+ui.theme().metrics.sliderHeight*scale;
                        exposureTrack_ = Aurelia::detail::sliderTrack(row,scale);
                    }
                    ui.slider("Exposure",&brightness_,0.0f,1.0f,sliderOptions_);
                }
                if (matches("Preview color")) ui.colorPicker("Preview color",previewColor_);
                if (matches("Preset name")) ui.textInput("Preset name",&presetName_,textOptions_);
                if (matches("Save preset") && ui.button("Save preset",{.style=ButtonStyle::Primary})) {
                    savedPreset_ = StudioPreset{presetName_,previewColor_,brightness_};
                    ui.notify("Preset saved for this session",2.0f);
                }
                if (savedPreset_ && matches("Restore saved preset") && ui.button("Restore saved preset")) {
                    presetName_ = savedPreset_->name;
                    previewColor_ = savedPreset_->color;
                    brightness_ = savedPreset_->exposure;
                }
                if (compact) preview();
                break;
            }
            case 1:
                if (matches("Interface motion")) ui.toggle("Interface motion",motionEnabled_);
                if (matches("Smooth scrolling")) ui.toggle("Smooth scrolling",smoothScroll_);
                if (matches("Preview shortcut")) ui.keybind("Preview shortcut",&shortcut_,keybindOptions_);
                if (matches("Advanced preferences") && ui.button(showCustomization_ ? "Hide advanced preferences" : "Advanced preferences"))
                    showCustomization_ = !showCustomization_;
                if (showCustomization_) drawCustomization(ui);
                if (ui.button("Open classic layout")) mode_ = UIMode::Classic;
                break;
            case 2:
                if (matches("Preview range")) ui.rangeSlider("Preview range",&depthNear_,&depthFar_,0.0f,100.0f,rangeOptions_);
                if (matches("Preview quality")) ui.enumSelect("Preview quality",&quality_,
                    std::array<const char*,4>{"Draft","Balanced","High","Full"},enumOptions_);
                if (matches("Vertical sync")) ui.toggle("Vertical sync",vsync_);
                break;
            }
        }
    }
    ImGui::PopID();
}

void DemoUI::drawClassic(Aurelia::AureliaContext& ui) {
    using namespace Aurelia;
    ImGui::TextUnformatted("Preferences by category");
    const float available=ImGui::GetContentRegionAvail().x;
    const float gap=5.0f*ui.scale();
    const float cardHeight=184.0f*ui.scale();
    std::array<Layout::GridItem,DemoModel::categoryCount> cardItems{};
    for (auto& item:cardItems) item.height=cardHeight;
    const auto cardGrid=Layout::grid({{0,0},{(std::max)(0.0f,available),cardHeight}},cardItems,
                                      {0,165.0f*ui.scale(),gap,gap});
    int nextCategory=model_.category(), nextPage=model_.page();
    for (int category=0;category<DemoModel::categoryCount;++category) {
        // Each category card scrolls independently.
        ImGui::PushID(category);
        const auto title=model_.categories()[static_cast<std::size_t>(category)];
        const float cardWidth=(std::max)(1.0f,cardGrid.items[static_cast<std::size_t>(category)].width());
        if (ui.beginPanel("classic-card",{cardWidth,cardHeight},scrollbarOptions())) {
            if (ui.button(title)) { nextCategory=category; nextPage=model_.pageOf(category); }
            const auto pages=model_.pagesForCategory(category);
            for (int i=0;i<static_cast<int>(pages.size());++i) {
                const auto page=pages[static_cast<std::size_t>(i)];
                if (matches(page) && ui.selectionRow(page,
                        model_.category()==category && model_.pageOf(category)==i)) {
                    nextCategory=category; nextPage=i;
                }
            }
        }
        ui.endPanel(); ImGui::PopID();
        if (category+1<DemoModel::categoryCount &&
            cardGrid.items[static_cast<std::size_t>(category)].min.y ==
            cardGrid.items[static_cast<std::size_t>(category+1)].min.y)
            ImGui::SameLine(0,gap);
    }
    model_.selectCategory(nextCategory);
    model_.selectPage(nextPage);
    ImGui::Dummy({1.0f,6.0f*ui.scale()});
    const float detailHeight=ImGui::GetContentRegionAvail().y;
    if (ui.beginPanel("classic-details",{available,(std::max)(20.0f,detailHeight)},scrollbarOptions())) drawDetails(ui);
    ui.endPanel();
}

void DemoUI::configureShowcase(int page, Aurelia::ThemePreset theme, float scale, bool workbench, bool blur) {
    page_ = (std::clamp)(page,0,static_cast<int>(galleryPages.size())-1);
    themePreset_ = static_cast<int>(theme);
    uiScale_ = scale;
    gallery_ = !workbench;
    blurEnabled_ = blur;
}

void DemoUI::drawGallery(Aurelia::AureliaContext& ui) {
    const float scale = ui.scale();
    const float width = ImGui::GetContentRegionAvail().x;
    const bool sidebar = width >= 560*scale;
    if (ImGui::Button("Open Studio")) gallery_ = false;
    ImGui::SameLine();
    if (ImGui::Button(themePreset_ == 1 ? "Dark theme" : "Light theme"))
        themePreset_ = themePreset_ == 1 ? 0 : 1;
    if (!sidebar) {
        ImGui::SetNextItemWidth(-1.0f);
        ImGui::Combo("##Gallery page",&page_,galleryPages.data(),static_cast<int>(galleryPages.size()));
    }

    const float height = (std::max)(1.0f,ImGui::GetContentRegionAvail().y);
    const auto origin = ImGui::GetCursorScreenPos();
    const float navWidth = sidebar ? 188*scale : 0.0f;
    const float gap = sidebar ? 12*scale : 0.0f;
    if (sidebar) {
        if (auto nav = ui.panel("gallery navigation",{navWidth,height},{true,false,false}); nav) {
            ui.text("Component gallery",FontRole::Label);
            ui.separator();
            for (int i=0; i<static_cast<int>(galleryPages.size()); ++i)
                if (ui.selectionRow(galleryPages[i],page_ == i)) page_ = i;
        }
        ImGui::SetCursorScreenPos({origin.x+navWidth+gap,origin.y});
    }
    if (auto body = ui.panel(galleryPages[page_],{(std::max)(1.0f,width-navWidth-gap),height},
                             {true,false,false}); body)
        drawGalleryPage(ui);
}

void DemoUI::drawGalleryPage(Aurelia::AureliaContext& ui) {
    using namespace Aurelia;
    const auto pos = ImGui::GetWindowPos(), size = ImGui::GetWindowSize();
    pageCenter_ = {pos.x+size.x*0.5f,pos.y+size.y*0.5f};
    ui.text(galleryPages[page_],FontRole::Display);
    ui.separator();
    switch (page_) {
    case 0:
        ui.sectionHeader("Build with Aurelia","Controls, layouts and theming for native tools.");
        if (ui.button("Explore components",{.style=ButtonStyle::Primary})) page_ = 1;
        if (ui.button("Open settings example",{.style=ButtonStyle::Quiet})) page_ = 9;
        ui.spacer(12);
        ui.sectionHeader("Getting started","Create a frame scope, open a panel, then compose widgets.");
        ui.text("if (auto card = ui.panel(\"preferences\"); card) {",FontRole::Mono);
        ui.text("    ui.checkbox(\"Autosave\", autosave);",FontRole::Mono);
        ui.text("}",FontRole::Mono);
        break;
    case 1: {
        if (captureControls_ == 5) {
            ui.colorPicker("Color picker",previewColor_);
            const auto min=ImGui::GetItemRectMin(), max=ImGui::GetItemRectMax();
            controlCenter_={(min.x+max.x)*0.5f,(min.y+max.y)*0.5f};
            break;
        }
        if (captureControls_) {
            const auto target = [&](int control) {
                if (focusAction_ && captureControls_ == control) {
                    ImGui::SetKeyboardFocusHere();
                    ImGui::SetNavCursorVisible(true);
                    focusAction_ = false;
                }
            };
            target(1);
            ui.select("Timing mode",select_,{
                {Quality::Balanced,"Normalized"},{Quality::High,"Fixed seconds"},
                {Quality::Low,"Match notification lifetime and animation settings"}});
            if (captureControls_ == 1) {
                const auto a=ImGui::GetItemRectMin(), b=ImGui::GetItemRectMax();
                controlCenter_={(a.x+b.x)*0.5f,(a.y+b.y)*0.5f};
            }
            target(2);
            ui.checkbox("Loop",checkbox_);
            target(3);
            ui.toggle("Material effect",galleryToggle_);
            ui.select("Disabled",select_,{{Quality::Balanced,"Normalized"}},{.disabled=true});
            ui.textInput("Message",projectName_);
            ui.slider("Progress",previewLevel_);
            return;
        }
        ui.sectionHeader("Actions","Hover, click or use Tab to inspect the interaction states.");
        if (focusAction_) { ImGui::SetKeyboardFocusHere(); focusAction_ = false; }
        const auto action = ui.button("Apply changes",{.style=ButtonStyle::Primary,.tooltip="Save the current preferences."});
        if (action)
            ui.notify("Preferences saved",2,ToastTone::Success);
        const auto a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
        actionCenter_ = {(a.x+b.x)*0.5f,(a.y+b.y)*0.5f};
        ui.button("Unavailable",{.disabled=true,.tooltip="Available after connecting a workspace."});
        ui.button("Syncing workspace",{.loading=true});
        ui.checkbox("Enable notifications",checkbox_);
        ui.toggle("Show activity",galleryToggle_);
        ui.select("Quality",select_,{{Quality::Balanced,"Balanced"},{Quality::High,"High"},{Quality::Low,"Low"}});
        ui.checkbox("Show code",showCode_);
        if (showCode_) {
            ui.text("ui.button(\"Apply\", {.style=ButtonStyle::Primary});",FontRole::Mono);
            ui.text(action.hovered ? "Hovered" : action.focused ? "Focused" :
                    action.active ? "Active" : "Idle",FontRole::Small);
        }
        if (ui.button("Open confirmation") || captureOverlay_ == 2)
            ImGui::OpenPopup("Confirm changes");
        ui.colorPicker("Color picker",previewColor_);
        const bool popupRequested = ui.button("Open popup") || captureOverlay_ == 1;
        if (popupRequested) ImGui::OpenPopup("Available actions");
        if (ImGui::IsPopupOpen("Available actions")) {
            const auto min = ImGui::GetItemRectMin(), max = ImGui::GetItemRectMax();
            ImGui::SetNextWindowPos({min.x,max.y+3*ui.scale()},ImGuiCond_Appearing);
        }
        captureOverlay_ = 0;
        if (!ImGui::IsPopupOpen("Available actions") && !ImGui::IsPopupOpen("Confirm changes")) break;
        const auto& theme = ui.theme();
        const float s = ui.scale();
        const float radius = theme.metrics.rounding*0.8f*s;
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{12*s,10*s});
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding,radius);
        ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding,radius);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize,theme.metrics.borderWidth*s);
        ImGui::PushStyleVar(ImGuiStyleVar_PopupBorderSize,theme.metrics.borderWidth*s);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding,theme.metrics.rounding*0.6f*s);
        ImGui::PushStyleColor(ImGuiCol_WindowBg,theme.colors.overlay);
        ImGui::PushStyleColor(ImGuiCol_PopupBg,theme.colors.overlay);
        ImGui::PushStyleColor(ImGuiCol_Border,theme.colors.border);
        ImGui::PushStyleColor(ImGuiCol_Text,theme.colors.text);
        ImGui::PushStyleColor(ImGuiCol_TitleBgActive,theme.colors.selected);
        ImGui::PushStyleColor(ImGuiCol_Button,theme.colors.button);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered,theme.colors.buttonHovered);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive,theme.colors.buttonHeld);
        ImGui::PushStyleColor(ImGuiCol_HeaderHovered,theme.colors.buttonHovered);
        ImGui::PushStyleColor(ImGuiCol_HeaderActive,theme.colors.buttonHeld);
        if (ImGui::BeginPopup("Available actions")) {
            if (ImGui::MenuItem("Send notification")) ui.notify("Popup action complete");
            ImGui::EndPopup();
        }
        if (ImGui::BeginPopupModal("Confirm changes",nullptr,
                                   ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::TextUnformatted("Apply these preferences to the current workspace?");
            if (ImGui::Button("Apply")) {
                ui.notify("Preferences saved",2,ToastTone::Success);
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape))
                ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
        ImGui::PopStyleColor(10);
        ImGui::PopStyleVar(6);
        break;
    }
    case 2: {
        ui.sectionHeader("Responsive cards","Flow and slots reuse the same widget and renderer pipeline.");
        ui.row({.gap=8},[&] {
            ui.id(std::uint64_t{191},[&] { ui.button("First"); });
            ui.id(std::uint64_t{192},[&] { ui.button("Second"); });
        });
        ui.spacer(6);
        ui.row({.gap=8,.height=92},{Size::fill(),Size::fixed(156)},[&] {
            ui.cell(1,[&] {
                ui.disabled(true,[&] { ui.button("Disabled"); });
            });
            ui.cell(0,[&] {
                ui.style({.accent=ui.theme().colors.info,.rounding=4.f},[&] {
                    ui.button("Scoped style",{.style=ButtonStyle::Primary});
                });
                ui.font(FontRole::Small,[&] { ui.textWrapped("This slot fills the space left by the fixed column."); });
            });
        });
        ui.separator();
        auto area = ui.layoutArea();
        Layout::LayoutNode root{.id=1,.kind=Layout::NodeKind::Column};
        root.children={{.id=2,.intrinsic=ui.measureText("Measured text")},
                       {.id=3,.intrinsic=ui.measureButton("Measured action")}};
        area.max.y = area.min.y+root.children[0].intrinsic.y+root.children[1].intrinsic.y;
        ui.measured(Layout::layoutTree(root,area),[&] {
            ui.cell(0,[&] { ui.text("Measured text"); });
            ui.cell(1,[&] { ui.button("Measured action"); });
        });
        if (ui.button("Open auto-fit example")) showAutoFit_ = true;
        break;
    }
    case 3: {
        ui.sectionHeader("Transitions","Toggle the target and compare animated and reduced-motion states.");
        if (ui.button(expanded_ ? "Reset progress" : "Complete progress",{.style=ButtonStyle::Primary}))
            expanded_ = !expanded_;
        const auto id = WidgetID{ImGui::GetID("progress transition")};
        const float target = expanded_ ? 1.0f : 0.18f;
        const float amount = motionEnabled_ ? ui.animate<Tween>(id,"progress",target,{0.45f}) : target;
        ui.progressBar(amount,"Completion");
        ui.toggle("Enable motion",motionEnabled_);
        ui.slider("Motion speed",&motionSpeed_,0.25f,3.0f);
        const auto numberId = WidgetID{ImGui::GetID("##animation number")};
        animatedNumber(ui,numberId,expanded_ ? 100.0f : 12.0f);
        const auto pos = ImGui::GetCursorScreenPos();
        const float width = (std::min)(ImGui::GetContentRegionAvail().x,220*ui.scale());
        if (width > 0) {
            skeleton(ui,{pos,{pos.x+width,pos.y+16*ui.scale()}});
            ui.spacer(18);
        }
        break;
    }
    case 4:
        ui.sectionHeader("Appearance","Theme changes apply to the gallery and its overlays.");
        ui.enumSelect("Theme",&themePreset_,themeNames);
        ui.enumSelect("Accent",&accentPreset_,accentNames);
        ui.slider("UI scale",&uiScale_,0.8f,2.0f);
        ui.button("Primary action",{.style=ButtonStyle::Primary});
        ui.button("Secondary action");
        break;
    case 5:
        ui.text("Workspace overview",FontRole::Display);
        ui.text("Typography and hierarchy",FontRole::Heading);
        ui.text("Project settings",FontRole::Title);
        ui.text("Body text uses the workspace font atlas.");
        ui.text("Autosave interval",FontRole::Label);
        ui.text("Caption / secondary information",FontRole::Small);
        ui.text("UTF-8 / 0123456789",FontRole::Mono);
        ui.textWrapped("Long labels and descriptions wrap inside the panel, including when the window is narrow or the UI is enlarged.");
        ui.textWrapped(reinterpret_cast<const char*>(u8"\u65e5\u672c\u8a9e\u306e\u8868\u793a\u30b5\u30f3\u30d7\u30eb"));
        break;
    case 6: {
        if (ui.button("Open SVG gallery")) requestSvg();
        ui.sectionHeader("Vector marks","Draw simple icons using the current theme and draw list.");
        ui.spacer(44);
        const float s=ui.scale();
        const auto p=ImGui::GetItemRectMin();
        const auto accent=ui.theme().colors.accent;
        ui.Draw<Shape::FilledCircle>(Circle{{p.x+18*s,p.y+20*s},11*s},Fill{accent});
        ui.Draw<Shape::FilledTriangle>(Triangle{{p.x+51*s,p.y+31*s},{p.x+63*s,p.y+9*s},
                                               {p.x+75*s,p.y+31*s}},Fill{accent});
        ui.Draw<Shape::FilledRect | ShapeModifier::Round>(
            Rect{{p.x+97*s,p.y+9*s},{p.x+121*s,p.y+31*s}},Fill{accent},Rounded{4*s});
        break;
    }
    case 7:
        ui.sectionHeader("Backdrop blur","The same layout works with an opaque surface when Blur is off.");
        ui.toggle("Enable Blur",blurEnabled_);
        ui.text("Win32 / D3D11");
        break;
    case 8:
        ui.sectionHeader("Toasts","Notifications use the theme's semantic colors.");
        if (ui.button("Success",{.style=ButtonStyle::Primary})) ui.notify("Project saved",3,ToastTone::Success);
        if (captureControls_ == 4) {
            const auto a=ImGui::GetItemRectMin(), b=ImGui::GetItemRectMax();
            controlCenter_={(a.x+b.x)*0.5f,(a.y+b.y)*0.5f};
        }
        if (ui.button("Warning")) ui.notify("Network connection is slow",3,ToastTone::Warning);
        if (ui.button("Error")) ui.notify("Export failed",3,ToastTone::Error);
        if (ui.button("Information")) ui.notify("Sync will restart shortly",3,ToastTone::Info);
        break;
    case 9: {
        ui.sectionHeader("Workspace settings","A form composed from basic widgets and a themed panel.");
        ui.textInput("Project name",projectName_);
        ui.checkbox("Enable notifications",checkbox_);
        const auto response = ui.slider("Sync limit",previewLevel_);
        if (response.committed) ui.notify("Sync limit committed",2,ToastTone::Info);
        ui.progressBar(previewLevel_,"Storage quota");
        if (ui.button("Save workspace",{.style=ButtonStyle::Primary}))
            ui.notify("Workspace preferences saved",3,ToastTone::Success);
        break;
    }
    case 10:
        drawData(ui);
        break;
    case 12:
        drawProductivity(ui);
        break;
    }
}

void DemoUI::updateWorkspace(Aurelia::AureliaContext& ui) {
    configureTheme(ui);
    if (capturingInspector_ != showInspector_) {
        ui.setInspector(showInspector_ ? &inspector_ : nullptr);
        capturingInspector_ = showInspector_;
    }
    if (capturingInspector_) previousStats_ = inspector_.frame();
    if (std::exchange(saveWorkspace_,false)) savedWorkspace_ = ui.saveWorkspaceLayout();
    if (std::exchange(restoreWorkspace_,false) && savedWorkspace_)
        ui.restoreWorkspaceLayout(*savedWorkspace_);
}

void DemoUI::drawData(Aurelia::AureliaContext& ui) {
    using namespace Aurelia;
    constexpr int count = 1'000'000;
    ui.sectionHeader("One million records","Jump to a record and compare list, grid, and table submission.");
    constexpr const char* views[]{"List","Grid","Table","Variable-height list"};
    if (auto tools = ui.scrollArea("Record controls",{.size={0,30},.vertical=false,
            .padding=ImVec2{},.backgroundVisible=false}); tools) {
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x*.46f);
        ImGui::Combo("##view",&dataMode_,views,4);
        ImGui::SameLine();
        if (ImGui::Button("Jump to last record")) dataJump_ = count-1;
    }
    const float rowHeight = ImGui::GetTextLineHeightWithSpacing()+2*ImGui::GetStyle().CellPadding.y;
    const int columns = dataMode_ == 1 ? 3 : 1;
    const int rows = (count+columns-1)/columns;
    const Layout::VirtualRows fixed(rows,rowHeight);
    if (dataMode_ == 3 && (!variableRows_ || variableRows_->estimate() != rowHeight)) {
        variableRows_.emplace(count,rowHeight);
        for (int i=0; i<count; i+=100)
            variableRows_->setExtent(i,rowHeight*1.5f);
    }
    const auto& model = dataMode_ == 3 ? *variableRows_ : fixed;
    Layout::VirtualOptions options{.overscan=3};
    if (dataJump_ >= 0) options.scrollToItem = dataJump_ / columns;
    int submitted = 0;
    if (auto content = ui.scrollArea("records",{.size={0,220}}); content) {
        const auto label = [&](int i) {
            ++submitted;
            ImGui::Text("Record %07d",i+1);
        };
        if (dataMode_ == 1) {
            Layout::VirtualGrid("Cards",model,columns,options,[&](int row,int column) {
                const int i = row*columns+column;
                if (i < count) label(i);
            });
        } else if (dataMode_ == 2) {
            if (ImGui::BeginTable("Records",2,ImGuiTableFlags_RowBg|ImGuiTableFlags_BordersInnerV)) {
                ImGui::TableSetupColumn("Record");
                ImGui::TableSetupColumn("Status");
                ImGui::TableHeadersRow();
                Layout::VirtualTable(model,options,[&](int row) {
                    ImGui::TableSetColumnIndex(0);
                    label(row);
                    ImGui::TableSetColumnIndex(1);
                    ImGui::TextUnformatted(row % 11 == 0 ? "Queued" : "Ready");
                });
                ImGui::EndTable();
            }
        } else {
            Layout::VirtualList(model,options,[&](int i) {
                char identity[32];
                std::snprintf(identity,sizeof(identity),"Record %07d",i+1);
                const float stride = model.fixed() ? rowHeight : static_cast<float>(model.offset(i+1)-model.offset(i));
                ImGui::Selectable(identity,false,0,{0,stride-ImGui::GetStyle().ItemSpacing.y});
                ++submitted;
            });
        }
    }
    dataJump_ = -1;
    char details[80];
    std::snprintf(details,sizeof(details),"Submitted %d of 1,000,000 records",submitted);
    ui.caption(details);
}

bool DemoUI::commandBar() {
    using namespace Aurelia;
    const std::array commands{
        Command{"undo","Undo exposure",ImGuiMod_Ctrl|ImGuiKey_Z,
            [](void* data) { static_cast<DemoUI*>(data)->history_.undo(); },this,history_.canUndo()},
        Command{"redo","Redo exposure",ImGuiMod_Ctrl|ImGuiMod_Shift|ImGuiKey_Z,
            [](void* data) { static_cast<DemoUI*>(data)->history_.redo(); },this,history_.canRedo()},
        Command{"inspector","Toggle inspector",0,
            [](void* data) { auto& demo=*static_cast<DemoUI*>(data); demo.showInspector_=!demo.showInspector_; },this},
        Command{"data","Open large data",0,[](void* data) { static_cast<DemoUI*>(data)->page_=10; },this}
    };
    const bool open = ImGui::Button("Commands") || ImGui::Shortcut(ImGuiMod_Ctrl|ImGuiKey_K);
    if (open || ImGui::IsPopupOpen("Commands")) return palette_.draw("Commands",open,commands);
    return routeShortcuts(commands);
}

void DemoUI::drawProductivity(Aurelia::AureliaContext& ui) {
    using namespace Aurelia;
    ui.textWrapped("Edit an exposure, undo it, or move a record. Ctrl+K opens commands.");
    if (auto tools = ui.scrollArea("Productivity controls",{.size={0,30},.vertical=false,
            .padding=ImVec2{},.backgroundVisible=false}); tools) {
        (void)commandBar();
        ImGui::SameLine();
        if (ImGui::Button("Undo")) history_.undo();
        ImGui::SameLine();
        if (ImGui::Button("Redo")) history_.redo();
        ImGui::SameLine();
        if (ImGui::Button(showInspector_ ? "Hide inspector" : "Show inspector")) showInspector_=!showInspector_;
    }
    const float before = exposure_;
    const auto response = ui.slider("Exposure",exposure_);
    if (response.activated) exposureStart_ = before;
    if (response.committed) {
        const float from = response.active || response.deactivated ? exposureStart_ : before;
        const float after = exposure_;
        if (from != after)
            history_.record([this,from]{exposure_=from;},[this,after]{exposure_=after;});
    }
    if (auto board = ui.scrollArea("Inbox",{.size={0,58}}); board) {
        ImGui::Button("Record 42");
        dragSource("AURELIA_RECORD",42,"Record 42");
        ImGui::SameLine();
        ImGui::Button(inbox_ ? "Inbox: record 42" : "Drop into inbox");
        if (const auto value = dropTarget<int>("AURELIA_RECORD")) inbox_=*value;
    }
    ui.separator();
    if (!document_) {
        document_.emplace();
        document_->setSource("## Workspace notes\n\nUse the palette to find commands and Ctrl+Z to undo an edit.\n\n"
                             "- Drag a record into the inbox.\n- Check the Inspector for IDs and draw counts.\n\n"
                             "[Show a link callback](workspace-notes)\n\n"
                             "~~~cpp\nui.slider(\"Exposure\", exposure);\n~~~\n");
    }
    if (auto notes = ui.scrollArea("Notes",{.size={0,210}}); notes)
        document_->draw(ui,[](void* context,std::string_view) {
            static_cast<AureliaContext*>(context)->notify("Link received by the host");
        },&ui);
}

void DemoUI::drawInspector() {
    if (!showInspector_) return;
    ImGui::SetNextWindowSize({440,410},ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Aurelia Inspector",&showInspector_)) {
        ImGui::Text("Frame %d | %.3f ms UI",previousStats_.index,previousStats_.uiMilliseconds);
        ImGui::Text("%d vertices | %d indices | %zu animation states",
            previousStats_.vertices,previousStats_.indices,previousStats_.animationStates);
        if (ImGui::TreeNode("Animation")) {
            for (const auto& animation : inspector_.animations())
                ImGui::Text("%08X  %s | %s | %.3f",animation.id.value,animation.property.c_str(),
                            animation.spring ? "Spring" : "Tween",animation.value[0]);
            ImGui::TreePop();
        }
        for (const auto& window : inspector_.windows()) {
            ImGui::PushID(static_cast<int>(window.id));
            if (ImGui::TreeNode("window","%s",window.title.c_str())) {
                ImGui::Text("Window %.0f x %.0f | Parent %08X",
                            window.bounds.width(),window.bounds.height(),window.parent);
                for (const auto& item : inspector_.items()) if (item.window == window.id) {
                    ImGui::Text("%08X  %s",item.response.id.value,item.label.c_str());
                    ImGui::TextDisabled("Scope %08X | Depth %zu | %.0f x %.0f%s",
                        item.idScope,item.layoutDepth,item.bounds.width(),item.bounds.height(),
                        item.response.active ? " | Active" : "");
                }
                ImGui::TreePop();
            }
            ImGui::PopID();
        }
    }
    ImGui::End();
}

void DemoUI::drawWorkspace(Aurelia::AureliaContext& ui) {
    constexpr const char* explorer = "demo-explorer";
    constexpr const char* preview = "demo-preview";
    constexpr const char* properties = "demo-properties";
    constexpr const char* console = "demo-console";
    constexpr std::array splits{
        DockSplit{0,DockDirection::Left,0.23f},
        DockSplit{2,DockDirection::Down,0.32f}
    };
    const std::array placements{
        DockPlacement{explorer,1},DockPlacement{preview,6},
        DockPlacement{properties,6},DockPlacement{console,5}
    };

    const auto work = ImGui::GetMainViewport()->WorkSize;
    const float width = work.x/ui.scale(), height = work.y/ui.scale();
    const bool mainViewportOnly = !ui.workspaceFeatures().multiViewport;
    if (width < 10 || height < 74) return;
    GalleryColors colors(ui.theme().colors,ui.scale());
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->WorkPos);
    ui.appWindow("Workspace controls",{.id="demo-workspace-controls",
        .fixedSize=ImVec2{width,56},.movable=false,.dockable=false,.collapsible=false,
        .titleBar=false,.scroll=false,.mainViewportOnly=true},[&] {
        if (ImGui::Button("Gallery")) page_ = 0;
        ImGui::SameLine();
        if (ImGui::Button("Save layout")) saveWorkspace_ = true;
        ImGui::SameLine();
        ImGui::BeginDisabled(!savedWorkspace_);
        if (ImGui::Button("Restore layout")) restoreWorkspace_ = true;
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(!ui.workspaceFeatures().docking);
        if (ImGui::Button("Reset docking")) {
            resetWorkspace_ = true;
            for (const auto& panel : placements) ui.setWindowVisible(panel.windowId,true);
        }
        ImGui::EndDisabled();
        for (const auto& panel : placements) {
            if (ui.windowVisible(panel.windowId)) continue;
            ImGui::SameLine();
            ImGui::PushID(panel.windowId.data());
            if (ImGui::Button(panel.windowId.data()+5)) ui.setWindowVisible(panel.windowId,true);
            ImGui::PopID();
        }
    });

    ui.dockSpace("demo-workspace",{
        .bounds=Rect{{0,56},{width,height}},.splits=splits,.windows=placements,
        .restrictWindows=true,.reset=std::exchange(resetWorkspace_,false)
    },[&] {
        ui.appWindow("Explorer",{.id=explorer,.position=ImVec2{12,68},
            .size={width*.22f,height*.85f},.minSize={145,150},.closable=true,
            .mainViewportOnly=mainViewportOnly},[&] {
            ui.heading("Project files");
            ui.scrollArea("Files",[&] {
                for (const auto* file : {"Scenes","Materials","Textures","Scripts","Shaders","Build settings"})
                    ui.selectionRow(file,std::string_view(file) == "Scenes");
            });
        });
        ui.appWindow("Preview",{.id=preview,.position=ImVec2{width*.24f,68},
            .size={width*.48f,height*.49f},.minSize={230,170},.closable=true,
            .mainViewportOnly=mainViewportOnly},[&] {
            constexpr const char* modes[] = {"Scene", "Wireframe", "Lighting"};
            ImGui::Combo("Display mode",&previewMode_,modes,3);
            ui.scrollArea("Preview document",[&] {
                ui.heading("Scene preview");
                ui.caption("Scroll over the asset list to continue into this panel.");
                ui.scrollArea("Assets",{.size={0,128},.contentSize={540,0},
                    .horizontal=true},[&] {
                    for (int i = 0; i < 28; ++i) {
                        char label[64];
                        std::snprintf(label,sizeof(label),"Asset %02d  /  environment mesh",i+1);
                        ui.text(label);
                    }
                });
                for (const auto* label : {"Lighting","Camera","Environment","Render targets",
                                          "Material overrides","Post-processing","Output settings"}) {
                    ui.sectionHeader(label);
                    ui.spacer(32);
                }
            });
        });
        ui.appWindow("Properties",{.id=properties,.position=ImVec2{width*.73f,68},
            .size={width*.26f,height*.55f},.minSize={170,160},.closable=true,
            .mainViewportOnly=mainViewportOnly},[&] {
            ui.heading("Scene settings");
            ui.row({}, {Size::fill(),Size::fill()},[&] {
                ui.cell(0,[&] { ui.button("Apply"); });
                ui.cell(1,[&] { ui.button("Reset"); });
            });
            ui.slider("Exposure",&previewLevel_,0,1);
            ui.checkbox("Show grid",checkbox_);
        });
        ui.appWindow("Console",{.id=console,.position=ImVec2{width*.24f,height*.61f},
            .size={width*.74f,height*.36f},.minSize={250,145},.closable=true,
            .mainViewportOnly=mainViewportOnly},[&] {
            const bool top = ImGui::Button("Top");
            ImGui::SameLine();
            const bool bottom = ImGui::Button("Bottom");
            ui.scrollArea("Log",[&] {
                if (top) ui.scrollToTop();
                if (bottom) ui.scrollToBottom();
                ImGuiListClipper clipper;
                clipper.Begin(10000);
                while (clipper.Step())
                    for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row)
                        ImGui::Text("%05d  [info]  Scene asset %d loaded",row+1,row%28+1);
            });
        });
    });
}

void DemoUI::draw(Aurelia::AureliaContext& ui, ImTextureID blurredBackdrop) {
    using namespace Aurelia;
    if (gallery_ && page_ == 11) {
        drawWorkspace(ui);
        drawInspector();
        return;
    }
    const ImVec2 screen=ImGui::GetIO().DisplaySize;
    const Rect viewport{{0,0},screen};
    const bool studio = !gallery_ && mode_ == UIMode::Modern;
    const float width=(std::min)(studio ? 1040.0f : 1150.0f,screen.x*(studio ? 0.92f : gallery_ ? 0.94f : 0.84f));
    const float height=(std::min)(studio ? 690.0f : 710.0f,screen.y*(studio ? 0.93f : gallery_ ? 0.92f : 0.85f));
    const ImVec2 origin{(screen.x-width)*0.5f,(screen.y-height)*0.5f};
    WindowOptions options{};
    options.bounds={origin,{origin.x+width,origin.y+height}};
    options.draggable=true;
    options.resizable=true;
    const auto fitMinimum = [scale=ui.scale()](float desired, float available) {
        const float logical = (std::min)(desired,available)/scale;
        return logical*scale > available ? std::nextafter(logical,0.0f) : logical;
    };
    options.minimumSize={fitMinimum(520.0f,options.bounds.width()),
                         fitMinimum(430.0f,options.bounds.height())};
    options.open=&shellOpen_;
    options.dragHandleHeight=studio ? 34.0f : 38.0f;
    options.appearance.showDragGrip=showDragGrip_;
    options.title=gallery_ ? "Aurelia" : studio ? "Aurelia Studio" : "Aurelia Classic";
    options.appearance.backdropTexture=blurredBackdrop;
    options.appearance.textureViewport=viewport;
    options.appearance.tint=mode_==UIMode::Modern ? IM_COL32(17,22,36,183) : IM_COL32(16,23,30,215);
    if (gallery_) {
        const auto bg = ui.theme().colors.background;
        options.appearance.tint = blurredBackdrop ? ((bg & ~IM_COL32_A_MASK) | (218u<<IM_COL32_A_SHIFT)) : bg;
        options.appearance.border = ui.theme().colors.border;
    }
    if (studio) {
        options.appearance.tint = ui.theme().colors.background;
        options.appearance.border = ui.theme().colors.border;
    }
    options.appearance.rounding=(studio ? 26.0f : gallery_ ? 16.0f : 12.0f)*ui.scale();
    options.flags|=ImGuiWindowFlags_NoBringToFrontOnFocus;
    // Child panels handle the wheel themselves when smooth mode is enabled.
    // Prevent Dear ImGui forwarding their wheel to the parent Window as well.
    if (smoothScroll_) options.flags|=ImGuiWindowFlags_NoScrollWithMouse;
    if (!shellOpen_) {
        ImGui::SetNextWindowPos({20,20},ImGuiCond_Always);
        ImGui::Begin("Aurelia demo controls",nullptr,
                    ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoSavedSettings);
        if (ImGui::Button("Reopen Aurelia")) shellOpen_=true;
        ImGui::End();
        ui.drawNotifications(viewport); return;
    }
    {
        GalleryColors colors(ui.theme().colors,ui.scale(),studio);
        if (auto shell=ui.window("##AureliaShell",options); shell) {
            if (gallery_) drawGallery(ui);
            else if (studio) drawModern(ui);
            else {
                if (ImGui::Button("Component gallery")) gallery_ = true;
                ImGui::SameLine();
                drawToolbar(ui);
                drawClassic(ui);
            }
        }
    }
    if (showAutoFit_) {
        WindowOptions fit{.bounds={{screen.x*0.20f,screen.y*0.24f},{screen.x*0.80f,screen.y*0.75f}},
            .open=&showAutoFit_,.width=Size::fixed((std::min)(450.0f,screen.x*0.60f)),
            .height=Size::content(),.minSize={0,110}};
        fit.appearance.tint = ui.theme().colors.overlay;
        fit.appearance.border = ui.theme().colors.border;
        ui.window("Auto-fit",fit,[&] {
            ui.heading("Native auto-fit");
            ui.textWrapped("The width is fixed. Native ImGui sizes the height from content.");
            if (ui.button("Close")) showAutoFit_ = false;
        });
    }
    drawInspector();
    ui.drawNotifications(viewport);
}
