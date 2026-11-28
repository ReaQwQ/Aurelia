#pragma once
#include <optional>
#include <imgui.h>

namespace aurelia {

enum class ScrollbarVisibility { Automatic, Always, Hidden };

struct ScrollAreaOptions {
    ImVec2 size{};        // Logical units; 0 fills the available area on that axis.
    ImVec2 contentSize{}; // Logical units; 0 measures submitted content on that axis.
    bool vertical = true;
    bool horizontal = false;
    bool smooth = true;
    std::optional<float> wheelStep;
    ScrollbarVisibility scrollbar = ScrollbarVisibility::Automatic;
    std::optional<float> scrollbarWidth;
    std::optional<ImVec2> padding;
    bool keyboard = true;
    bool inputs = true;
    bool backgroundVisible = true;
};

struct ScrollState {
    // Content coordinates in ImGui units (Aurelia scale already applied).
    ImVec2 current{}, target{}, maximum{};
};

} // namespace aurelia
