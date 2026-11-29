#pragma once
#include <Aurelia/Renderer/ImGui/renderer.hpp>

namespace Aurelia::detail {

void colorSwatch(ImDrawList&, Rect, ImVec4 color, float scale, float rounding);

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
