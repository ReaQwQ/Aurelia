#pragma once
#include <Aurelia/Renderer/ImGui/renderer.hpp>

namespace aurelia::detail {

inline void colorSwatch(ImDrawList& draw, Rect field, ImVec4 color, const Theme& theme, float scale) {
    if (field.width() <= 0 || field.height() <= 0) return;
    const float tile = 6 * scale;
    for (float y = field.min.y; y < field.max.y; y += tile) {
        for (float x = field.min.x; x < field.max.x; x += tile) {
            const auto column = static_cast<int>((x - field.min.x) / tile + 0.5f);
            const auto row = static_cast<int>((y - field.min.y) / tile + 0.5f);
            draw.AddRectFilled({x,y},{(std::min)(field.max.x,x+tile),(std::min)(field.max.y,y+tile)},
                               ImGui::GetColorU32((column+row)%2 ? theme.colors.border : theme.colors.text));
        }
    }
    draw.AddRectFilled(field.min,field.max,ImGui::GetColorU32(color));
}


inline constexpr float selectTextInset = 10.0f;

[[nodiscard]] inline float controlRounding(const Theme& theme, const ControlAppearance& style) {
    return style.rounding < 0 ? theme.metrics.rounding * 0.6f : style.rounding;
}

[[nodiscard]] inline float centeredTextTop(float top, float height, float textHeight) {
    return top + (std::max)(0.0f, (height - textHeight) * 0.5f);
}

[[nodiscard]] bool stockButtonFocus(const RendererRegistry& renderers);
[[nodiscard]] bool stockToggleFocus(const RendererRegistry& renderers);
[[nodiscard]] bool stockSelectFocus(const RendererRegistry& renderers);
[[nodiscard]] bool stockSliderFocus(const RendererRegistry& renderers);
[[nodiscard]] bool stockRangeFocus(const RendererRegistry& renderers);
[[nodiscard]] bool stockKeybindFocus(const RendererRegistry& renderers);
[[nodiscard]] bool stockSelectionFocus(const RendererRegistry& renderers);

}
