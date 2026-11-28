#pragma once
#include <cstdint>

namespace Aurelia {

// ImGui still owns scrollbar hit testing, pointer dragging, and clipping.
// Aurelia owns only visual presentation and optional wheel easing.
struct ScrollbarOptions {
    bool custom = true;          // false: use stock Dear ImGui scrollbar colors
    bool smoothWheel = false;     // opt-in: host/parent must not consume forwarded wheel
    bool alwaysVisible = false;  // when false, fade thumb out after leaving the panel
};

struct ScrollbarTheme {
    float hitWidth = 12.0f;         // native ImGui interactive gutter
    float thumbWidth = 4.0f;       // visual only, <= hitWidth
    float hoverThumbWidth = 7.0f;  // visual only, <= hitWidth
    float minThumbLength = 28.0f;
    float endInset = 4.0f;
    float fadeSeconds = 0.16f;
    float smoothSeconds = 0.14f;
    float wheelStep = 42.0f;
    float idleOpacity = 0.34f;
    float hoverOpacity = 0.95f;
    std::uint32_t thumbColor = 0xFFD9B49Au; // IM_COL32(154,180,217,255), ABGR packing
    std::uint32_t trackColor = 0x44151811u;
};

namespace Scroll {
struct Thumb {
    float start = 0.0f;
    float length = 0.0f;
    float trackLength = 0.0f;
};
// Track-relative coordinates. Clamp content/position/extent; no scrollbar if no overflow.
[[nodiscard]] Thumb thumb(float viewportHeight, float maxScroll, float scrollY,
                          float trackLength, float minimumLength);
// Frame-rate-independent exponential approach; elapsed seconds, not frame counts.
[[nodiscard]] float approach(float current, float target, float dt, float seconds);
void validate(const ScrollbarTheme& theme, float scale);
} // namespace Scroll
} // namespace Aurelia
