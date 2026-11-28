#pragma once
#include <Utils/types.hpp>
#include <cstddef>
#include <vector>

namespace Aurelia {

// A vertical stack: bounds and padding are physical pixels, in screen coordinates.
// Items have spacing BETWEEN them; trailing spacing is never emitted.
class LayoutSystem {
public:
    void push(Rect bounds, ImVec2 padding, float spacing, bool horizontal = false,
              float preferredWidth = 128.0f);
    void pushIntrinsic(Rect bounds, float spacing, float preferredWidth);
    void pop();
    void clear() noexcept;

    [[nodiscard]] Rect allocate(float height, float preferredWidth = 0);
    [[nodiscard]] Rect area() const;
    void extendLast(float height);
    [[nodiscard]] ImVec2 usedSize() const;
    [[nodiscard]] bool horizontal() const noexcept { return !stack_.empty() && stack_.back().horizontal; }
    [[nodiscard]] bool intrinsicWidth() const noexcept { return !stack_.empty() && stack_.back().intrinsicWidth; }
    [[nodiscard]] float availableWidth() const;
    [[nodiscard]] float remainingHeight() const;
    [[nodiscard]] std::size_t depth() const noexcept { return stack_.size(); }

private:
    struct Frame {
        Rect bounds;
        ImVec2 padding;
        ImVec2 cursor;
        float spacing;
        std::size_t items = 0;
        bool horizontal = false;
        float preferredWidth = 128.0f, usedHeight = 0.0f;
        float usedWidth = 0.0f;
        bool intrinsicWidth = false;
    };
    std::vector<Frame> stack_;
};

} // namespace Aurelia
