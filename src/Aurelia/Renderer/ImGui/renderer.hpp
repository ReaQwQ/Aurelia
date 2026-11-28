#pragma once
#include <Aurelia/Renderer/draw.hpp>
#include <Aurelia/Style/font.hpp>
#include <Aurelia/Style/theme.hpp>
#include <Aurelia/control_options.hpp>
#include <Aurelia/window.hpp>
#include <functional>
#include <string_view>

namespace Aurelia {

struct PaintContext {
    ImDrawList& drawList;
    const Theme& theme;
    const FontManager& fonts;
    float scale;

    template<auto Spec, typename Geometry, typename Paint, typename... Extras>
    void Draw(const Geometry& geometry, Paint paint, Extras... extras) {
        DrawTo<Spec>(drawList, geometry, paint, extras...);
    }
};

namespace detail {
[[nodiscard]] inline Rect sliderTrack(Rect row, float scale) noexcept {
    const float inset = (std::min)(8.0f * scale, row.width() * 0.25f);
    return {{row.min.x+inset,row.max.y-13*scale},{row.max.x-inset,row.max.y-7*scale}};
}
}

struct ButtonPaintData {
    WidgetId id;
    Rect bounds;
    std::string_view label;
    InteractionState interaction;
    float hoverProgress = 0.0f;
    ButtonOptions options{};
    float leadingWidth = 0.0f;
};

struct TogglePaintData {
    WidgetId id;
    Rect bounds;
    Rect controlBounds;
    std::string_view label;
    bool value;
    InteractionState interaction;
    float hoverProgress = 0.0f;
    float toggleProgress = 0.0f;
    bool checkbox = false;
    bool disabled = false;
};

struct SelectionPaintData {
    WidgetId id;
    Rect bounds;
    std::string_view label;
    InteractionState interaction;
    float hoverProgress = 0.0f;
    float selectedProgress = 0.0f;
    bool disabled = false;
};

// Controls use a common panel allocation and typed data. Painters draw appearance
// only; text editing and combo focus remain native public Dear ImGui behavior.
struct ControlLabelPaintData {
    Rect bounds;
    std::string_view label;
    bool disabled = false;
    float labelRatio = -1.0f;
    ControlAppearance appearance{};
};
struct SliderPaintData {
    Rect bounds;
    std::string_view label;
    std::string_view valueText;
    float progress = 0.0f;
    InteractionState interaction{};
    bool disabled = false;
    bool editable = false;
    Rect editorBounds{};
    float hoverProgress = 0.0f;
    ControlAppearance appearance{};
};
struct RangePaintData {
    Rect bounds;
    std::string_view label;
    std::string_view valueText;
    float lowProgress = 0.0f;
    float highProgress = 1.0f;
    InteractionState interaction{};
    bool disabled = false;
    bool editable = false;
    Rect lowEditorBounds{}, highEditorBounds{};
    float hoverProgress = 0.0f;
    ControlAppearance appearance{};
};
struct EnumPaintData {
    Rect bounds;
    Rect field;
    std::string_view label;
    std::string_view selected;
    bool open = false;
    bool disabled = false;
    float hoverProgress = 0.0f;
    float openProgress = 0.0f;
    ControlAppearance appearance{};
    bool focused = false;
};
struct ColorPickerPaintData {
    Rect bounds;
    Rect field;
    std::string_view label;
    ImVec4 color;
    InteractionState interaction{};
    bool open = false;
    bool disabled = false;
    ControlAppearance appearance{};
};

struct KeybindPaintData {
    Rect bounds;
    std::string_view label;
    std::string_view keyName;
    bool capturing = false;
    InteractionState interaction{};
    bool disabled = false;
    float captureProgress = 0.0f;
    ControlAppearance appearance{};
    Rect field{};
};

struct PanelPaintData {
    WidgetId id;
    Rect bounds;
};

struct WindowPaintData {
    Rect bounds;
    WindowAppearance appearance;
    WindowUV backdropUV;
    Rect dragHandle{};
    std::string_view title{};
    bool draggable = false;
    bool dragHovered = false;
    bool dragging = false;
    Rect closeBounds{};
    bool closable = false;
    bool closeHovered = false;
    bool resizable = false;
};

struct TextPaintData {
    Rect bounds;
    std::string_view value;
    FontRole role;
    float fontSize; // Logical (unscaled) font size; ImGui applies FontScaleDpi.
    bool wrap = false;
};

using ButtonRenderer = std::function<void(PaintContext&, const ButtonPaintData&)>;
using ToggleRenderer = std::function<void(PaintContext&, const TogglePaintData&)>;
using PanelRenderer = std::function<void(PaintContext&, const PanelPaintData&)>;
using SelectionRenderer = std::function<void(PaintContext&, const SelectionPaintData&)>;
using TextRenderer = std::function<void(PaintContext&, const TextPaintData&)>;
using ControlLabelRenderer = std::function<void(PaintContext&, const ControlLabelPaintData&)>;
using SliderRenderer = std::function<void(PaintContext&, const SliderPaintData&)>;
using RangeRenderer = std::function<void(PaintContext&, const RangePaintData&)>;
using EnumRenderer = std::function<void(PaintContext&, const EnumPaintData&)>;
using KeybindRenderer = std::function<void(PaintContext&, const KeybindPaintData&)>;
using WindowRenderer = std::function<void(PaintContext&, const WindowPaintData&)>;

struct RendererRegistry {
    ButtonRenderer button;
    ToggleRenderer toggle;
    PanelRenderer panel;
    TextRenderer text;
    SelectionRenderer selection;
    WindowRenderer window;
    ControlLabelRenderer controlLabel;
    SliderRenderer slider;
    RangeRenderer range;
    KeybindRenderer keybind;
    EnumRenderer enumSelect;
    std::function<void(PaintContext&, const ColorPickerPaintData&)> colorPicker;
};

[[nodiscard]] RendererRegistry makeDefaultRenderers();

} // namespace Aurelia

namespace Aurelia::Renderer::ImGui {
using ::Aurelia::PaintContext;
using ::Aurelia::RendererRegistry;
using ::Aurelia::makeDefaultRenderers;
}
