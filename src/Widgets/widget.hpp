#pragma once
#include <Utils/geometry.hpp>

namespace aurelia {

// Wraps ImGui's deterministic per-scope ID.
struct WidgetID {
    ImGuiID value = 0;
    [[nodiscard]] explicit constexpr operator bool() const noexcept { return value != 0; }
    constexpr bool operator==(const WidgetID&) const noexcept = default;
};

// Value snapshot taken after input and before custom painting.
struct Response {
    WidgetID id{};
    bool visible = false;
    bool changed = false;
    bool clicked = false;
    bool hovered = false;
    bool active = false;
    bool focused = false;
    bool activated = false;
    bool deactivated = false;
    bool committed = false;

    constexpr explicit operator bool() const noexcept { return changed || clicked; }
};

// A snapshot of the current frame, returned by value; it is not a retained node.
struct Widget {
    WidgetID id{};
    Rect bounds{};
    Rect hitBounds{};
    bool isHovered = false;
    bool isPressed = false;
    bool isHeld = false;
    bool isFocused = false;
    bool isVisible = false;
    bool isInteractive = true;
    bool isDisabled = false;
    Response response{};

    // Pure geometry query; unlike isHovered it ignores clipping and occlusion.
    [[nodiscard]] bool contains(ImVec2 point) const noexcept {
        return aurelia::contains(hitBounds, point);
    }
};

// Options are resolved before ImGui item registration.
struct Interactive { bool enabled = true; };
struct Disabled { bool enabled = true; };
struct HitArea { Rect bounds; };

} // namespace aurelia
