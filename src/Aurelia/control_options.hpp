#pragma once
#include <string_view>
#include <Aurelia/Style/theme.hpp>
#include <cstddef>

namespace Aurelia {

enum class ButtonStyle { Standard, Primary, Quiet };
struct ButtonOptions {
    ButtonStyle style = ButtonStyle::Standard;
    bool disabled = false;
    bool loading = false;
    std::string_view tooltip{};
};

// Each call can override a widget without mutating the shared Theme or Renderer Registry.
// Zero colors mean 'inherit from Theme'; rounding < 0 means use theme metric.
struct ControlAppearance {
    ImU32 accent = 0;
    ImU32 surface = 0;
    ImU32 foreground = 0;
    ImU32 border = 0;
    float rounding = -1.0f;
};
struct TextInputOptions {
    std::size_t maxBytes = 256;
    bool disabled = false;
    float labelRatio = -1.0f;
    float motionSeconds = 0.16f;
    ControlAppearance appearance{};
};
struct SliderOptions {
    float min = 0.0f, max = 1.0f, step = 0.0f;
    bool disabled = false;
    bool editable = true; // type a number: Enter/focus loss commits, invalid input is rejected
    int decimals = 2;
    float editorWidth = 82.0f; // logical pixels
    float motionSeconds = 0.16f;
    ControlAppearance appearance{};
};
struct RangeSliderOptions {
    float min = 0.0f, max = 1.0f, step = 0.0f;
    bool disabled = false;
    bool editable = true;
    int decimals = 1;
    float editorWidth = 66.0f; // per endpoint
    float motionSeconds = 0.16f;
    ControlAppearance appearance{};
};
struct EnumSelectOptions {
    bool disabled = false;
    float labelRatio = -1.0f;
    float maxPopupHeight = 240.0f;
    float motionSeconds = 0.16f;
    ControlAppearance appearance{};
};
struct ColorPickerOptions {
    bool disabled = false;
    float labelRatio = -1.0f;
    float motionSeconds = 0.16f;
    ControlAppearance appearance{};
};
struct KeybindOptions {
    bool disabled = false;
    float labelRatio = -1.0f;
    float motionSeconds = 0.16f;
    ControlAppearance appearance{};
    std::string_view displayName{};
    bool (*acceptKey)(ImGuiKey) = nullptr;
};
} // namespace Aurelia
