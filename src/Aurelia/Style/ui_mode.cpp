#include <Aurelia/Style/ui_mode.hpp>
namespace Aurelia {
Theme makeModeTheme(UIMode mode) {
    Theme theme{};
    if (mode == UIMode::Classic) {
        theme.colors.panel = IM_COL32(19, 24, 32, 246);
        theme.colors.button = IM_COL32(27, 34, 43, 248);
        theme.colors.buttonHovered = IM_COL32(35, 47, 60, 250);
        theme.colors.selected = IM_COL32(36, 58, 76, 245);
        theme.colors.border = IM_COL32(86, 106, 120, 130);
        theme.metrics.rounding = 5.0f;
        theme.metrics.paddingX = 9.0f;
        theme.metrics.itemSpacing = 3.0f;
    }
    return theme;
}

ImU32 Palette::color(ColorRole role) const noexcept {
    switch (role) {
    case ColorRole::Background: return background;
    case ColorRole::Surface: return panel;
    case ColorRole::SurfaceRaised: return button;
    case ColorRole::SurfaceOverlay: return overlay;
    case ColorRole::Foreground: return text;
    case ColorRole::MutedForeground: return mutedText;
    case ColorRole::Accent: return accent;
    case ColorRole::AccentForeground: return accentForeground;
    case ColorRole::Border: return border;
    case ColorRole::Focus: return focus;
    case ColorRole::Hover: return buttonHovered;
    case ColorRole::Pressed: return buttonHeld;
    case ColorRole::Selected: return selected;
    case ColorRole::Disabled: return disabled;
    case ColorRole::Success: return success;
    case ColorRole::Warning: return warning;
    case ColorRole::Error: return error;
    case ColorRole::Info: return info;
    }
    return text;
}

float Typography::size(FontRole role) const noexcept {
    switch (role) {
    case FontRole::Display: return display;
    case FontRole::Heading: return heading;
    case FontRole::Title: return title;
    case FontRole::Label: return label;
    case FontRole::Mono: return mono;
    case FontRole::Small: return smallText;
    default: return body;
    }
}

Theme makeTheme(ThemePreset preset) {
    Theme theme{};
    auto& c = theme.colors;
    if (preset == ThemePreset::ModernLight) {
        c.background = IM_COL32(225,231,243,255);
        c.panel = IM_COL32(251,252,255,255);
        c.overlay = IM_COL32(255,255,255,255);
        c.text = IM_COL32(24,36,55,255);
        c.mutedText = IM_COL32(67,84,109,255);
        c.disabled = IM_COL32(100,109,123,255);
        c.accent = IM_COL32(28,80,179,255);
        c.accentForeground = IM_COL32_WHITE;
        c.focus = IM_COL32(25,74,166,255);
        c.border = IM_COL32(163,178,202,255);
        c.rowLine = IM_COL32(212,221,235,255);
        c.button = IM_COL32(238,243,252,255);
        c.buttonHovered = IM_COL32(223,233,250,255);
        c.buttonHeld = IM_COL32(193,211,241,255);
        c.selected = IM_COL32(208,224,250,255);
        c.toggleOff = IM_COL32(108,124,150,255);
        c.info = IM_COL32(31,83,180,255);
        c.success = IM_COL32(17,112,72,255);
        c.warning = IM_COL32(137,82,13,255);
        c.error = IM_COL32(162,42,64,255);
        theme.scrollbar.thumbColor = IM_COL32(61,83,123,255);
    } else if (preset == ThemePreset::Minimal) {
        c.background = IM_COL32(22,23,26,255);
        c.panel = IM_COL32(30,31,34,255);
        c.button = IM_COL32(42,43,47,255);
        c.overlay = IM_COL32(37,38,43,255);
        c.buttonHovered = IM_COL32(52,53,57,255);
        c.buttonHeld = IM_COL32(65,66,70,255);
        theme.metrics.rounding = 5;
        theme.metrics.itemSpacing = 6;
    } else if (preset == ThemePreset::Glass) {
        c.panel = IM_COL32(25,32,49,221);
        c.overlay = IM_COL32(32,39,59,250);
        theme.metrics.rounding = 12;
    }
    return theme;
}
} // namespace Aurelia
