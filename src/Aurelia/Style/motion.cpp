#include <Aurelia/Style/motion.hpp>
#include <Aurelia/context.hpp>
#include <cmath>
#include <stdexcept>

namespace Aurelia {

void skeleton(AureliaContext& ui, Rect bounds, bool shimmer) {
    const auto& theme = ui.theme();
    auto view = ui.draw();
    view.filledRect(bounds,theme.colors.button,theme.metrics.rounding*ui.scale());
    if (!shimmer || !theme.motion.enabled || bounds.width() <= 0 || bounds.height() <= 0) return;
    const double phase = std::fmod(ui.frameInfo().time*theme.motion.speed,1.4) / 1.4;
    const float width = bounds.width() * .23f;
    const float middle = bounds.min.x - width + (bounds.width()+2*width)*static_cast<float>(phase);
    auto& list = view.native();
    list.PushClipRect(bounds.min,bounds.max,true);
    const ImU32 shade = (theme.colors.text & ~IM_COL32_A_MASK) | (32u<<IM_COL32_A_SHIFT);
    const ImU32 clear = shade & ~IM_COL32_A_MASK;
    list.AddRectFilledMultiColor({middle-width,bounds.min.y},{middle,bounds.max.y},clear,shade,shade,clear);
    list.AddRectFilledMultiColor({middle,bounds.min.y},{middle+width,bounds.max.y},shade,clear,clear,shade);
    list.PopClipRect();
}

float animatedNumber(AureliaContext& ui, WidgetID id, float value, int decimals,
                     TweenConfig config, FontRole role) {
    const float displayed = ui.theme().motion.enabled ? ui.animate<Tween>(id,"animated-number",value,config) : value;
    ui.text(Controls::formatNumber(displayed,decimals),role);
    return displayed;
}

Theme transitionTheme(const Theme& from, const Theme& to, float progress) {
    if (!std::isfinite(progress)) throw std::invalid_argument("Aurelia: invalid theme transition progress");
    if (!to.motion.enabled || progress >= 1) return to;
    Theme theme = to;
    const float t = ease(Easing::InOutCubic,progress);
    constexpr ImU32 Palette::* colors[] = {&Palette::panel,&Palette::border,&Palette::text,&Palette::mutedText,
        &Palette::accent,&Palette::button,&Palette::buttonHovered,&Palette::buttonHeld,&Palette::toggleOff,
        &Palette::selected,&Palette::rowLine,&Palette::toggleKnob,&Palette::background,&Palette::overlay,
        &Palette::accentForeground,&Palette::focus,&Palette::disabled,&Palette::success,&Palette::warning,
        &Palette::error,&Palette::info};
    for (auto member : colors) {
        const auto a = ImGui::ColorConvertU32ToFloat4(from.colors.*member);
        const auto b = ImGui::ColorConvertU32ToFloat4(to.colors.*member);
        theme.colors.*member = ImGui::ColorConvertFloat4ToU32({
            std::lerp(a.x,b.x,t),std::lerp(a.y,b.y,t),std::lerp(a.z,b.z,t),std::lerp(a.w,b.w,t)});
    }
    return theme;
}
}
