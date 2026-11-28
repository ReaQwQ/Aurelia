#pragma once
#include <Utils/types.hpp>
#include <Aurelia/Style/font.hpp>
#include <Aurelia/animation.hpp>
#include <Aurelia/scrollbar.hpp>

namespace Aurelia {

// Colors are packed ImU32, independent from widget logic / painter selection.
enum class ColorRole {
    Background, Surface, SurfaceRaised, SurfaceOverlay, Foreground, MutedForeground,
    Accent, AccentForeground, Border, Focus, Hover, Pressed, Selected, Disabled,
    Success, Warning, Error, Info
};
enum class ThemePreset { ModernDark, ModernLight, Minimal, Glass };

struct Palette {
    ImU32 panel = IM_COL32(21, 23, 34, 244);
    ImU32 border = IM_COL32(57, 61, 81, 166);
    ImU32 text = IM_COL32(233, 237, 247, 255);
    ImU32 mutedText = IM_COL32(145, 151, 171, 255);
    ImU32 accent = IM_COL32(61, 125, 243, 255);
    ImU32 button = IM_COL32(35, 40, 57, 246);
    ImU32 buttonHovered = IM_COL32(46, 54, 76, 250);
    ImU32 buttonHeld = IM_COL32(52, 71, 105, 255);
    ImU32 toggleOff = IM_COL32(34, 40, 54, 255);
    ImU32 selected = IM_COL32(42, 52, 75, 228);
    ImU32 rowLine = IM_COL32(65, 68, 84, 48);
    ImU32 toggleKnob = IM_COL32(246, 248, 252, 255);
    ImU32 background = IM_COL32(17, 21, 32, 255);
    ImU32 overlay = IM_COL32(30, 36, 52, 255);
    ImU32 accentForeground = IM_COL32(11,17,29,255);
    ImU32 focus = IM_COL32(115, 173, 255, 255);
    ImU32 disabled = IM_COL32(136, 146, 168, 255);
    ImU32 success = IM_COL32(84, 210, 160, 255);
    ImU32 warning = IM_COL32(242, 186, 87, 255);
    ImU32 error = IM_COL32(253, 122, 137, 255);
    ImU32 info = IM_COL32(113, 184, 255, 255);

    [[nodiscard]] ImU32 color(ColorRole role) const noexcept;
};

struct Metrics {
    float paddingX = 13.0f;
    float paddingY = 12.0f;
    float itemSpacing = 4.0f;
    float buttonHeight = 32.0f;
    float toggleHeight = 33.0f;
    float textHeight = 27.0f;
    float toggleWidth = 34.0f;
    float toggleTrackHeight = 18.0f;
    float rounding = 10.0f;
    float selectionHeight = 34.0f;
    float controlHeight = 38.0f;
    float sliderHeight = 52.0f;
    float rangeHeight = 58.0f;
    float controlLabelRatio = 0.42f;
    float borderWidth = 1.0f;
    float splitterThickness = 3.0f;
    float titleBarPadding = 4.0f;
};

struct Typography {
    float body = 13.5f;
    float heading = 17.0f;
    float mono = 13.0f;
    // Avoid `small`: Windows RPC headers may define `small` as a macro.
    float smallText = 11.5f;
    float display = 28.0f;
    float title = 20.0f;
    float label = 13.5f;

    [[nodiscard]] float size(FontRole role) const noexcept;
};

struct MotionTheme {
    bool enabled = true;
    SpringConfig hover{260.0f,24.0f};
    SpringConfig toggle{320.0f,30.0f};
    SpringConfig selection{280.0f,29.0f};
    float speed = 1.0f;
};

struct Theme {
    Palette colors{};
    Metrics metrics{};
    Typography typography{};
    MotionTheme motion{};
    ScrollbarTheme scrollbar{};
};

[[nodiscard]] Theme makeTheme(ThemePreset preset = ThemePreset::ModernDark);

} // namespace Aurelia

namespace Aurelia::Style {
using ::Aurelia::ColorRole;
using ::Aurelia::ThemePreset;
using ::Aurelia::Palette;
using ::Aurelia::Metrics;
using ::Aurelia::Typography;
using ::Aurelia::Theme;
using ::Aurelia::makeTheme;
}
