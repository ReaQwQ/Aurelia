#include "svg_gallery.hpp"
#include <aurelia.hpp>
#include <cstdio>
#include <string>

namespace {
struct GalleryIcon { const char* name; const char* shape; };
constexpr GalleryIcon icons[] = {
    {"Home", R"(<path d="M3 11 12 3l9 8v9h-6v-6H9v6H3z"/>)"},
    {"Settings", R"(<circle cx="12" cy="12" r="3.5"/><path d="M9 4.8 10 2.4h4l1 2.4 2.3-1 2.9 2.9-1 2.3 2.4 1v4l-2.4 1 1 2.3-2.9 2.9-2.3-1-1 2.4h-4l-1-2.4-2.3 1-2.9-2.9 1-2.3-2.4-1v-4l2.4-1-1-2.3 2.9-2.9z"/>)"},
    {"Search", R"(<circle cx="10" cy="10" r="6"/><path d="m15 15 6 6"/>)"},
    {"Terminal", R"(<rect x="2.5" y="4" width="19" height="16" rx="2"/><path d="m6 8 4 4-4 4m7 0h5"/>)"},
    {"Folder", R"(<path d="M3 7a2 2 0 0 1 2-2h4l3 3h7a2 2 0 0 1 2 2v8a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2z"/>)"},
    {"Download", R"(<path d="M12 3v12m-4-4 4 4 4-4M4 16v4h16v-4"/>)"},
    {"Refresh", R"(<path d="M20 8a9 9 0 0 0-15-2L3 9m0-5v5h5m-4 7a9 9 0 0 0 15 2l2-3m0 5v-5h-5"/>)"},
    {"Check", R"(<path d="m4 12 5 5L20 6"/>)"},
    {"Close", R"(<path d="m5 5 14 14M19 5 5 19"/>)"},
    {"Warning", R"(<path d="M12 3 2.5 20h19L12 3zm0 6v4m0 3.5v.25"/>)"},
};

constexpr GalleryIcon artwork[] = {
    {"Brand mark", R"(<svg viewBox="0 0 64 64"><path fill="#028aa1" d="m32 4 28 28-28 28L4 32z"/><path fill="#ffe7a0" d="m32 12 20 20-20 20-20-20z"/><path fill="#b9445a" d="M32 17 45 42h-7l-2-5h-8l-2 5h-7zm-2 15h4l-2-6z" fill-rule="evenodd"/></svg>)"},
    {"Gradient", R"svg(<svg viewBox="0 0 64 64"><defs><linearGradient id="ink" x2="1" y2="1"><stop stop-color="#ff785d"/><stop offset="1" stop-color="#7554e5"/></linearGradient><clipPath id="clip"><circle cx="32" cy="32" r="28"/></clipPath></defs><g clip-path="url(#clip)"><rect width="64" height="64" fill="url(#ink)"/><path fill="white" opacity=".55" d="M0 44Q16 20 33 35T64 26V64H0z"/></g></svg>)svg"},
    {"Wide viewBox", R"(<svg viewBox="0 0 96 40"><rect x="2" y="2" width="92" height="36" rx="18" fill="#1966d2"/><path d="M14 22h14l5-10 7 17 6-10h11" fill="none" stroke="white" stroke-width="3"/><circle cx="72" cy="20" r="6" fill="#85f0ba"/></svg>)"},
    {"Complex path", R"(<svg viewBox="0 0 64 64"><path fill="#f58b46" fill-rule="evenodd" d="M32 3c5 0 6 14 10 16s15-6 19-1-7 13-7 18 10 13 6 18-15-3-20-1-4 9-8 9-4-7-8-9-16 6-20 1 6-13 6-18S-1 23 3 18s15 3 19 1S27 3 32 3zm0 16a13 13 0 1 0 0 26 13 13 0 0 0 0-26z"/><circle fill="#eb536b" cx="32" cy="32" r="7"/></svg>)"},
};
} // namespace

SvgGallery::SvgGallery(Aurelia::AureliaContext& ui) {
    auto theme = ui.theme();
    theme.typography.heading *= ui.scale();
    theme.typography.label *= ui.scale();
    theme.typography.smallText *= ui.scale();
    ui.setTheme(theme);
    for (std::size_t i = 0; i < icons_.size(); ++i) {
        std::string source = R"(<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round">)";
        source += icons[i].shape;
        source += "</svg>";
        icons_[i] = ui.svg().load(source, {.mode = Aurelia::SvgMode::Monochrome});
    }
    for (std::size_t i = 0; i < artwork_.size(); ++i)
        artwork_[i] = ui.svg().load(artwork[i].shape);
}

bool SvgGallery::draw(Aurelia::AureliaContext& ui) {
    using namespace Aurelia;
    const auto display = ui.frameInfo().displaySize;
    const float s = ui.scale();
    bool back = false;
    ui.window("SVG quality gallery", WindowOptions{
        .bounds = {{12, 12}, {(std::max)(33.0f,display.x-12), (std::max)(33.0f,display.y-12)}},
        .draggable = false}, [&] {
        ui.heading("SVG quality gallery");
        back = ImGui::IsKeyPressed(ImGuiKey_Escape) || ui.button("Back to gallery").clicked;
        char subtitle[80];
        std::snprintf(subtitle, sizeof subtitle, "%.0f%% UI scale  |  %.0f px viewport", s * 100, display.x);
        ui.caption(subtitle);
        const auto canvas = ui.layoutArea();
        const auto view = ui.draw();
        const float gap = 10 * s;
        const float cardWidth = (std::max)(0.0f, (canvas.width() - gap) * .5f);
        const int columns = cardWidth >= 360*s ? 5 : cardWidth >= 235*s ? 3 : 2;
        const int ladderColumns = (std::clamp)(static_cast<int>((cardWidth - 20*s) / (70*s)), 1, 7);
        const float ladderStride = (std::max)(1.0f, (cardWidth - 20*s) / ladderColumns);
        constexpr int sizes[] = {12,16,20,24,32,48,64};
        const float iconHeight = 56 * s * ((10 + columns - 1) / columns);
        const float ladderHeight = 86 * s * ((7 + ladderColumns - 1) / ladderColumns);
        const float cardHeight = 36*s + iconHeight + ladderHeight + 93*s;
        ImGui::PushFont(ui.fonts().get(FontRole::Small), 13.0f);
        const auto tile = [&](const SvgHandle& icon, std::string_view label, ImVec2 center,
                              float side, float labelOffset, ImU32 tint, ImU32 text) {
            const float half = side * .5f;
            view.svg(icon, {{center.x-half,center.y-half},{center.x+half,center.y+half}},tint);
            const auto type = ImGui::CalcTextSize(label.data(),label.data()+label.size());
            view.text({center.x - type.x*.5f, center.y + labelOffset}, label, text);
        };
        for (int light = 0; light < 2; ++light) {
            const float x = canvas.min.x + light * (cardWidth + gap);
            const float y = canvas.min.y;
            const auto text = light ? IM_COL32(31,43,62,255) : IM_COL32(224,234,249,255);
            const auto tint = alternateTint_ ? IM_COL32(205,70,102,255) :
                light ? IM_COL32(25,78,145,255) : IM_COL32(124,205,250,255);
            view.native().PushClipRect({x,y},{x+cardWidth,y+cardHeight},true);
            view.filledRect({{x,y},{x+cardWidth,y+cardHeight}},
                light ? IM_COL32(246,248,251,255) : IM_COL32(15,24,40,255), 9*s);
            view.text({x+12*s,y+9*s},light ? "Light background" : "Dark background",text);
            const float cell = cardWidth / columns;
            for (int i = 0; i < 10; ++i)
                tile(icons_[i],icons[i].name,{x+(i%columns+.5f)*cell,y+(51+(i/columns)*56)*s},24*s,15*s,tint,text);
            const float stepY = y+36*s+iconHeight;
            for (int i = 0; i < 7; ++i) {
                char size[16];
                std::snprintf(size,sizeof size,i == 3 ? "%d px / 44%%" : "%d px",sizes[i]);
                const auto ink = i == 3 ? (tint & ~IM_COL32_A_MASK) | IM_COL32(0,0,0,112) : tint;
                tile(icons_[1],size,{x+10*s+(i%ladderColumns+.5f)*ladderStride,
                    stepY+(33+(i/ladderColumns)*86)*s},sizes[i]*s,34*s,ink,text);
            }
            for (int i = 0; i < 4; ++i) {
                const float side = i == 2 ? (std::min)(cardWidth/4, 114*s) : 64*s;
                tile(artwork_[i],artwork[i].name,{x+(i+.5f)*(cardWidth/4),stepY+ladderHeight+34*s},
                    side,34*s,IM_COL32_WHITE,text);
            }
            view.native().PopClipRect();
        }
        ImGui::PopFont();
        ui.spacer(cardHeight/s);
        ui.row({.gap = 12}, [&] {
            const auto row = ui.layoutArea();
            actionCenter_ = {row.min.x + 30*s,row.min.y + ui.theme().metrics.buttonHeight*s*.5f};
            if (ui.iconButton("Change tint", icons_[1])) alternateTint_ = !alternateTint_;
            (void)ui.iconButton("##Download", icons_[5], {.button = {.style = ButtonStyle::Primary, .tooltip = "Download"}});
            (void)ui.iconButton("Disabled", icons_[2], {.button = {.disabled = true}});
            ui.icon(icons_[7], {.size = {17,ui.theme().metrics.buttonHeight}, .tint = ui.theme().colors.accent});
            const auto label = ui.layoutArea().min;
            ImGui::PushFont(ui.fonts().get(FontRole::Label), ui.theme().typography.label);
            view.text({label.x,actionCenter_.y-ImGui::GetFontSize()*.5f}, "Icon and label", ui.theme().colors.text);
            ImGui::PopFont();
        });
    });
    return back;
}
