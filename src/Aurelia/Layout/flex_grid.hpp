#pragma once
#include <Utils/types.hpp>
#include <cstddef>
#include <limits>
#include <span>
#include <vector>

namespace Aurelia::Layout {
// Pure geometry. All dimensions are physical screen pixels. Call from an
// ImGui frame, then use the returned Rects with existing Draw/Window APIs.
// This does NOT alter ImGui's cursor or the legacy LayoutSystem stack.
enum class Axis { Row, Column };
enum class Align { Start, Center, End, Stretch };
struct FlexItem {
    float basis = 0.0f;       // requested size on the main axis
    float grow = 0.0f;        // share of positive free space
    float shrink = 1.0f;      // weighted by basis on negative free space
    float minimum = 0.0f;
    float maximum = (std::numeric_limits<float>::infinity)();
    float crossSize = 0.0f;   // used unless align == Stretch
};
struct FlexOptions {
    Axis axis = Axis::Row;
    float gap = 0.0f;
    ImVec2 padding{};
    Align align = Align::Stretch;
};
// Finite/nonnegative arguments required (maximum may be +infinity).
// If the sum of item minimums exceeds available space, results may overflow
// the container; intrinsic sizes are never made negative or overlapped.
[[nodiscard]] std::vector<Rect> flex(Rect bounds, std::span<const FlexItem> items,
                                     FlexOptions options = {});

namespace detail {
// Reusable storage for on-frame constraint layout.
void flexInto(Rect bounds,std::span<const FlexItem> items,FlexOptions options,
              std::vector<float>& sizes,std::vector<Rect>& result);
}

struct GridItem {
    float height = 0.0f; // intrinsic fixed row height, cannot be negative
    std::size_t columnSpan = 1;
};
struct GridOptions {
    std::size_t columns = 0; // 0 = responsive, based on minimumColumnWidth
    float minimumColumnWidth = 160.0f;
    float columnGap = 0.0f;
    float rowGap = 0.0f;
    ImVec2 padding{};
};
namespace detail {
std::size_t gridColumns(Rect bounds, std::size_t itemCount, GridOptions);
}
struct GridResult {
    std::vector<Rect> items;
    std::size_t columns = 0;
    float contentHeight = 0.0f; // includes vertical padding; for scroll range
};
// Column spans wrap to the next row. Rows use their tallest item's height.
// If the area is too narrow, track width is clamped to zero and the content
// can overflow; never divide by zero or produce negative rectangles.
[[nodiscard]] GridResult grid(Rect bounds, std::span<const GridItem> items,
                              GridOptions options = {});
} // namespace Aurelia::Layout
