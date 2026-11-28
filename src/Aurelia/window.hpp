#pragma once
#include <Utils/geometry.hpp>
#include <Aurelia/scroll_area.hpp>
#include <cstdint>
#include <string_view>
#include <optional>
#include <span>
#include <string>
#include <vector>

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

enum class WindowAnchor {
    TopLeft, Top, TopRight, Left, Center, Right, BottomLeft, Bottom, BottomRight
};

// Dimensions are in Aurelia logical units. Position is relative to the main work area.
struct AppWindowOptions {
    std::string_view id{};       // Stable across title changes; defaults to the title's ImGui ID.
    std::optional<ImVec2> position;
    ImVec2 size{480,320};
    ImVec2 minSize{0,0}, maxSize{0,0}; // 0 leaves that limit to ImGui.
    std::optional<ImVec2> fixedSize;
    bool autoSize = false;
    ImVec2 contentSize{}; // Zero on an axis measures submitted content.
    bool movable = true;
    bool resizable = true;
    bool dockable = true;
    bool closable = false;
    bool collapsible = true;
    bool titleBar = true;
    std::optional<ImVec2> padding;
    std::optional<ImU32> background, border;
    std::optional<float> cornerRadius;
    bool focus = false; // One-shot request, e.g. the result of a button.
    std::optional<bool> visible;
    bool scroll = true;
    bool horizontalScroll = false;
    ScrollbarVisibility scrollbar = ScrollbarVisibility::Automatic;
    bool mainViewportOnly = false;
    std::string_view dockRegion{}; // ID of a restricted DockSpace.
    std::optional<WindowAnchor> anchor; // Fixed pivot. Position becomes an offset from this anchor.
    bool applyGeometry = false; // Reapply position and size this frame.
    bool keepInWorkArea = false;
    bool backgroundVisible = true;
    bool borderVisible = true;
    bool inputs = true;
    bool persistPosition = true;
    bool persistSize = true;
    bool smoothScroll = false;
    std::optional<float> wheelStep;
    ImTextureID backdropTexture = 0;
    Rect backdropViewport{};
};

enum class DockDirection { Left, Right, Up, Down };

// Node 0 is the root. Split i creates nodes 2*i+1 (direction) and 2*i+2 (remainder).
struct DockSplit {
    std::size_t node = 0;
    DockDirection direction = DockDirection::Left;
    float ratio = 0.25f;
};
struct DockPlacement {
    std::string_view windowId; // AppWindowOptions::id, or the title when no ID was supplied.
    std::size_t node = 0;
};
struct DockSpaceOptions {
    std::optional<Rect> bounds; // Main work-area-relative logical bounds. Default fills the work area.
    std::span<const DockSplit> splits;
    std::span<const DockPlacement> windows;
    bool restrictWindows = false;
    bool allowSplit = true;
    bool allowCentralDocking = true;
    bool allowUndock = true;
    bool resizeSplitters = true;
    bool reset = false; // One-shot request to rebuild this DockSpace from the supplied layout.
};

struct WorkspaceFeatures {
    bool docking = false;
    bool multiViewport = false;
};
struct WindowVisibility {
    ImGuiID id;
    bool visible;
};
struct WorkspaceLayout {
    std::string imguiIni;
    std::vector<WindowVisibility> visibility;
};

// Normalized UVs align a window's sub-rectangle to the FULL scene texture.
struct WindowUV { ImVec2 min{}, max{}; };
[[nodiscard]] WindowUV windowUV(Rect window, Rect textureViewport);

// Constrain the entire window to the supplied viewport (unless its size exceeds
// the viewport, in which case align it to the viewport's origin). Pure CPU helper.
[[nodiscard]] ImVec2 clampWindowPosition(ImVec2 desired, ImVec2 size, Rect viewport);

} // namespace aurelia
