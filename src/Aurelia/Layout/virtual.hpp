#pragma once
#include <imgui.h>
#include <memory>
#include <optional>
#include <type_traits>
#include <vector>

namespace Aurelia::Layout {

struct VisibleRange { int first = 0, last = 0; }; // Half-open.
struct VirtualOptions {
    int overscan = 2;
    // Supply the current editing or navigation row if it must survive clipping.
    std::optional<int> keepAlive;
    std::optional<int> scrollToItem;
    double anchorCorrection = 0;
};

// Extents are complete row strides in ImGui coordinates. The fixed form allocates
// nothing. The first variable extent builds a Fenwick tree, and later edits are O(log n).
class VirtualRows {
public:
    VirtualRows(int count, float estimatedExtent);
    [[nodiscard]] int size() const noexcept { return count_; }
    [[nodiscard]] bool fixed() const noexcept { return tree_.empty(); }
    [[nodiscard]] float estimate() const noexcept { return estimate_; }
    [[nodiscard]] double offset(int end) const;
    [[nodiscard]] VisibleRange visible(double top, double bottom, int overscan = 0) const;
    // Returns the scroll adjustment when a preceding row changes.
    double setExtent(int index, float extent, int anchor = 0);
private:
    [[nodiscard]] int lower(double offset) const noexcept;
    int count_;
    float estimate_;
    std::vector<float> extents_;
    std::vector<double> tree_;
};

namespace detail {
using RowCallback = void(*)(void*, int);
VisibleRange submitRows(const VirtualRows&, VirtualOptions, bool table, void*, RowCallback);
template<class Body>
VisibleRange rows(const VirtualRows& model, VirtualOptions options, bool table, Body&& body) {
    auto invoke = [&](int index) { body(index); };
    return submitRows(model,options,table,std::addressof(invoke),[](void* data,int index){
        (*static_cast<decltype(invoke)*>(data))(index);
    });
}
}

// Hosts provide stable ImGui IDs for the items they draw. Preserve the mapping
// from editing item ID to row when data is reordered.
template<class Body>
VisibleRange VirtualList(const VirtualRows& model, VirtualOptions options, Body&& body) {
    return detail::rows(model,options,false,static_cast<Body&&>(body));
}

// Call inside an open ImGui table, after submitting any header.
template<class Body>
VisibleRange VirtualTable(const VirtualRows& model, VirtualOptions options, Body&& body) {
    return detail::rows(model,options,true,static_cast<Body&&>(body));
}

// Grid virtualization operates on rows. The body receives row and column.
template<class Body>
VisibleRange VirtualGrid(const char* id, const VirtualRows& model, int columns,
                         VirtualOptions options, Body&& body) {
    if (columns <= 0 || !ImGui::BeginTable(id,columns,ImGuiTableFlags_SizingStretchSame)) return {};
    struct End { ~End() { ImGui::EndTable(); } } end;
    return VirtualTable(model,options,[&](int row) {
        for (int column = 0; column < columns; ++column)
            if (ImGui::TableSetColumnIndex(column)) body(row,column);
    });
}
}
