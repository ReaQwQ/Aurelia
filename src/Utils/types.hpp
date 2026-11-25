#pragma once
#include <imgui.h>

namespace aurelia {

using WidgetId = ImGuiID;

struct Rect {
    ImVec2 min{};
    ImVec2 max{};

    [[nodiscard]] float width() const noexcept { return max.x - min.x; }
    [[nodiscard]] float height() const noexcept { return max.y - min.y; }
    [[nodiscard]] ImVec2 size() const noexcept { return {width(), height()}; }
};

struct InteractionState {
    bool hovered = false;
    bool held = false;
    bool focused = false;
};

} // namespace aurelia
