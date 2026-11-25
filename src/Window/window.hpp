#pragma once
#include <Utils/geometry.hpp>
#include <cstdint>
#include <string_view>
#include <optional>

namespace aurelia {

struct Size {
    enum class Mode { Fixed, Content, Fill };
    Mode mode = Mode::Content;
    float value = 0;
    static constexpr Size fixed(float pixels) noexcept { return {Mode::Fixed,pixels}; }
    static constexpr Size content() noexcept { return {}; }
    static constexpr Size fill(float weight = 1) noexcept { return {Mode::Fill,weight}; }
};
// Backend-neutral presentation: caller owns the texture for the entire frame.
// Screen-space coordinates in physical pixels. A zero texture disables blur.
struct WindowAppearance {
    ImTextureID backdropTexture = 0;
    Rect textureViewport{}; // Full scene extent, not the window extent.
    ImU32 tint = IM_COL32(19, 23, 37, 212);
    ImU32 border = IM_COL32(78, 92, 119, 155);
    float rounding = 14.0f;
    bool showDragGrip = false; // optional three-dot handle; the header is draggable regardless
};

struct WindowOptions {
    // Size is applied every frame; min is the initial position when draggable.
    Rect bounds{};
    WindowAppearance appearance{};
    bool draggable = true;
    bool resizable = false; // native ImGui resize grip, preserves user size
    ImVec2 minimumSize{320.0f, 240.0f}; // logical pixels
    bool* open = nullptr; // non-owning optional close button state; caller skips next frame if false
    float dragHandleHeight = 38.0f; // logical pixels; only the header captures drag input
    std::string_view title{}; // optional header caption; borrowed only during beginWindow()
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                             ImGuiWindowFlags_NoSavedSettings;
    ImVec2 size{};
    std::optional<Size> width, height;
    ImVec2 minSize{}, maxSize{};

};

// Normalized UVs align a window's sub-rectangle to the FULL scene texture.
// Shared CPU helper, independent of any graphics backend.
struct WindowUV { ImVec2 min{}, max{}; };
[[nodiscard]] WindowUV windowUV(Rect window, Rect textureViewport);

// Constrain the entire window to the supplied viewport (unless its size exceeds
// the viewport, in which case align it to the viewport's origin). Pure CPU helper.
[[nodiscard]] ImVec2 clampWindowPosition(ImVec2 desired, ImVec2 size, Rect viewport);

} // namespace aurelia
