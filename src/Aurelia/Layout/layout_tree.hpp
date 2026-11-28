#pragma once
#include <Aurelia/Layout/flex_grid.hpp>
#include <cstdint>
#include <limits>
#include <memory>
#include <vector>

namespace aurelia::layout {
// Opt-in, CPU-only two-pass geometry. IDs must be unique/nonzero within the
// tree. It does NOT submit ImGui items, move cursors or capture input.
enum class NodeKind { Leaf, Row, Column, Grid };
enum class SizeMode { Auto, Fixed, Fill };
struct Dimension {
    SizeMode mode = SizeMode::Auto;
    float value = 0.0f; // Fixed only; ignored for Auto/Fill
    float minimum = 0.0f;
    float maximum = (std::numeric_limits<float>::infinity)();
};
struct LayoutNode {
    std::uint64_t id = 0;
    NodeKind kind = NodeKind::Leaf;
    Dimension width{}, height{};
    ImVec2 intrinsic{}; // Leaf-only intrinsic pixels, before dimension constraints
    float grow = 0.0f, shrink = 1.0f;
    float gap = 0.0f;
    ImVec2 padding{};
    Align align = Align::Stretch;
    std::size_t gridColumns = 0; // Grid: 0 = responsive
    float minimumColumnWidth = 160.0f;
    std::size_t columnSpan = 1; // Placement of this node inside its Grid parent
    std::vector<LayoutNode> children;
};
struct NodeGeometry {
    std::uint64_t id = 0;
    ImVec2 measured{}; // intrinsic size from measurement pass (constrained)
    Rect rect{};       // final assigned rect; may overflow parent when min > available
    bool leaf = true;
};
struct TreeResult {
    std::vector<NodeGeometry> nodes; // deterministic pre-order, root first
    ImVec2 contentSize{};            // extent including overflowing descendants
    [[nodiscard]] const NodeGeometry* find(std::uint64_t id) const noexcept;
};

// Reuse with the same output across calls. Each call recalculates geometry.
// Use separate workspaces for concurrent calls.
class LayoutWorkspace {
public:
    LayoutWorkspace();
    ~LayoutWorkspace();
    LayoutWorkspace(const LayoutWorkspace&) = delete;
    LayoutWorkspace& operator=(const LayoutWorkspace&) = delete;
private:
    struct Storage;
    std::unique_ptr<Storage> storage_;
    friend void layoutTree(const LayoutNode&, Rect, LayoutWorkspace&, TreeResult&);
};
// Measure bottom-up under available size, then arrange top-down. Bounds must
// be finite and nonnegative. Rejects invalid constraints, duplicate IDs and
// excessively deep/large trees. Callers use returned Rects to register their
// own widgets, preserving the existing ImGui ID/input path.
[[nodiscard]] TreeResult layoutTree(const LayoutNode& root, Rect bounds);
// Clears the output on error while retaining its capacity.
void layoutTree(const LayoutNode& root, Rect bounds, LayoutWorkspace& workspace, TreeResult& result);
} // namespace aurelia::layout
