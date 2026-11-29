#pragma once
#include <Aurelia/widget.hpp>
#include <algorithm>
#include <array>
#include <chrono>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Aurelia {
class AureliaContext;
class AnimationStore;
namespace Extensions::Inspector {

struct Item {
    ImGuiID window = 0;
    ImGuiID idScope = 0;
    std::size_t layoutDepth = 0;
    Rect bounds{};
    Response response{};
    std::string label;
};
struct Window {
    ImGuiID id = 0, parent = 0;
    Rect bounds{}, content{};
    std::string title;
};
struct Animation {
    WidgetID id{};
    bool spring = false;
    unsigned components = 0;
    std::array<float,4> value{}, target{};
    std::string property;
};
struct Frame {
    int index = 0;
    double uiMilliseconds = 0;
    int drawLists = 0, vertices = 0, indices = 0, drawCommands = 0;
    std::size_t animationStates = 0, omittedItems = 0, omittedWindows = 0;
    bool rendered = false;
};

// Owned by the host. Attach only to an idle context. Keep it alive until detached;
// the views are valid until the next captured frame and only on the UI thread.
// Keep the capture at the same address and do not move from it while attached.
class Capture {
public:
    explicit Capture(std::size_t itemLimit = 4096, std::size_t windowLimit = 256) noexcept
        : itemLimit_(itemLimit), windowLimit_(windowLimit) {}
    [[nodiscard]] std::span<const Animation> animations() const noexcept { return std::span{animations_}.first((std::min)(usedAnimations_,animations_.size())); }
    [[nodiscard]] const Frame& frame() const noexcept { return frame_; }
    [[nodiscard]] std::span<const Item> items() const noexcept { return std::span{items_}.first((std::min)(usedItems_,items_.size())); }
    [[nodiscard]] std::span<const Window> windows() const noexcept { return std::span{windows_}.first((std::min)(usedWindows_,windows_.size())); }
    // Call after ImGui::Render() when the host owns the frame loop.
    void finish(const ImDrawData&) noexcept;
private:
    friend class ::Aurelia::AureliaContext;
    void begin(int frame) noexcept;
    void end(const AnimationStore&) noexcept;
    void addItem(ImGuiID window, ImGuiID scope, std::size_t depth, Rect bounds,
                 const Response&, std::string_view label) noexcept;
    void addWindow(ImGuiID, ImGuiID parent, Rect bounds, Rect content, std::string_view title) noexcept;
    std::size_t itemLimit_, windowLimit_;
    std::size_t usedItems_ = 0, usedWindows_ = 0, usedAnimations_ = 0;
    Frame frame_{};
    std::vector<Item> items_;
    std::vector<Window> windows_;
    std::vector<Animation> animations_;
    std::chrono::steady_clock::time_point start_;
};
}
}
