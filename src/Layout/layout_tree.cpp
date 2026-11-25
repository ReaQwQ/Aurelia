#include <Layout/layout_tree.hpp>
#include <algorithm>
#include <cmath>
#include <memory_resource>
#include <stdexcept>
#include <unordered_set>

namespace aurelia::layout {
namespace {
void nonnegative(float v) {
    if (!std::isfinite(v) || v < 0.0f)
        throw std::invalid_argument("Aurelia layout tree: invalid nonnegative value");
}
void dimension(Dimension d) {
    if (d.mode != SizeMode::Auto && d.mode != SizeMode::Fixed && d.mode != SizeMode::Fill)
        throw std::invalid_argument("Aurelia layout tree: invalid dimension mode");
    nonnegative(d.minimum);
    if (std::isnan(d.maximum) || d.maximum < d.minimum || d.maximum < 0.0f)
        throw std::invalid_argument("Aurelia layout tree: invalid dimension maximum");
    if (d.mode == SizeMode::Fixed) nonnegative(d.value);
}
float resolved(float intrinsic, Dimension d) {
    const float value = d.mode == SizeMode::Fixed ? d.value : intrinsic;
    return (std::clamp)(value, d.minimum, d.maximum);
}
void validate(const LayoutNode& node, std::pmr::unordered_set<std::uint64_t>& seen, unsigned depth) {
    if (depth > 64 || seen.size() >= 4096 || !node.id || !seen.insert(node.id).second)
        throw std::invalid_argument("Aurelia layout tree: duplicate/zero ID or excessive tree size");
    if (node.kind != NodeKind::Leaf && node.kind != NodeKind::Row &&
        node.kind != NodeKind::Column && node.kind != NodeKind::Grid)
        throw std::invalid_argument("Aurelia layout tree: invalid kind");
    dimension(node.width); dimension(node.height);
    nonnegative(node.intrinsic.x); nonnegative(node.intrinsic.y);
    nonnegative(node.grow); nonnegative(node.shrink);
    nonnegative(node.gap); nonnegative(node.padding.x); nonnegative(node.padding.y);
    if (node.align != Align::Start && node.align != Align::Center &&
        node.align != Align::End && node.align != Align::Stretch)
        throw std::invalid_argument("Aurelia layout tree: invalid alignment");
    if (!node.columnSpan || node.columnSpan > 4096 || node.gridColumns > 4096 ||
        !std::isfinite(node.minimumColumnWidth) || node.minimumColumnWidth <= 0.0f)
        throw std::invalid_argument("Aurelia layout tree: invalid grid parameters");
    if (node.kind == NodeKind::Leaf && !node.children.empty())
        throw std::invalid_argument("Aurelia layout tree: leaf cannot have children");
    for (const auto& child : node.children) validate(child, seen, depth+1);
}
float inner(float available, float padding) {
    return (std::max)(0.0f, available - 2.0f * padding);
}
struct Measured {
    explicit Measured(std::pmr::memory_resource* storage) : children(storage) {}
    const LayoutNode* source = nullptr;
    ImVec2 size{};
    std::pmr::vector<Measured> children;
    bool widthSensitive = false;
};
Measured measure(const LayoutNode& node, ImVec2 available, std::pmr::memory_resource* storage) {
    Measured m(storage);
    m.source = &node;
    // A fixed parent supplies its actual content width to responsive children.
    const float w = node.width.mode == SizeMode::Fixed ? resolved(0,node.width) : available.x;
    const float h = node.height.mode == SizeMode::Fixed ? resolved(0,node.height) : available.y;
    const ImVec2 inside{inner(w,node.padding.x),inner(h,node.padding.y)};
    m.children.reserve(node.children.size());
    for (const auto& child : node.children) {
        m.children.push_back(measure(child,inside,storage));
        m.widthSensitive |= m.children.back().widthSensitive;
    }
    // Only a responsive grid derives intrinsic size from its offered width.
    // A fixed-width ancestor shields its subtree from a new width offer.
    m.widthSensitive = node.width.mode != SizeMode::Fixed &&
        (m.widthSensitive || (node.kind == NodeKind::Grid && node.gridColumns == 0));
    ImVec2 natural = node.intrinsic;
    if (node.kind == NodeKind::Row || node.kind == NodeKind::Column) {
        const bool row = node.kind == NodeKind::Row;
        float main = 0.0f, cross = 0.0f;
        for (const auto& child : m.children) {
            main += row ? child.size.x : child.size.y;
            cross = (std::max)(cross,row ? child.size.y : child.size.x);
        }
        if (!m.children.empty()) main += (m.children.size()-1)*node.gap;
        natural = row ? ImVec2{main + 2*node.padding.x,cross + 2*node.padding.y} :
                        ImVec2{cross + 2*node.padding.x,main + 2*node.padding.y};
    } else if (node.kind == NodeKind::Grid) {
        // Resolve responsive columns using the offered width. The height is
        // intrinsic, derived from rows; actual placements are recalculated
        // with the final width during arrange().
        std::vector<GridItem> cells;
        cells.reserve(m.children.size());
        float widest = 0.0f;
        for (const auto& child : m.children) {
            cells.push_back({child.size.y,1});
            widest = (std::max)(widest,child.size.x);
        }
        const GridOptions options{node.gridColumns,node.minimumColumnWidth,node.gap,node.gap,node.padding};
        // Determine responsive column count before spans are applied. A span
        // in an automatic grid gracefully contracts to one column on mobile.
        const Rect sizeBounds{{0,0},{w,(std::max)(h,0.0f)}};
        const auto columnCount = grid(sizeBounds,cells,options).columns;
        for (std::size_t i=0;i<cells.size();++i)
            cells[i].columnSpan = node.gridColumns == 0 ?
                (std::min)(m.children[i].source->columnSpan,columnCount) :
                m.children[i].source->columnSpan;
        const auto g = grid(sizeBounds,cells,options);
        natural = {g.columns*widest + (g.columns-1)*node.gap + 2*node.padding.x,g.contentHeight};
    }
    m.size = {resolved(natural.x,node.width),resolved(natural.y,node.height)};
    if (!std::isfinite(m.size.x) || !std::isfinite(m.size.y))
        throw std::invalid_argument("Aurelia layout tree: size overflow");
    return m;
}
struct FlexScratch {
    std::vector<FlexItem> items;
    std::vector<float> sizes;
    std::vector<Rect> singlePlacement;
};

void arrange(const Measured& m, Rect bounds, TreeResult& out, FlexScratch& scratch);

void arrangeResponsive(const LayoutNode& node, Rect bounds, TreeResult& out, FlexScratch& scratch) {
    alignas(std::max_align_t) std::byte buffer[1024];
    std::pmr::monotonic_buffer_resource arena(buffer,sizeof(buffer));
    arrange(measure(node,bounds.size(),&arena),bounds,out,scratch);
}

float responsiveHeight(const LayoutNode& node, ImVec2 available) {
    alignas(std::max_align_t) std::byte buffer[1024];
    std::pmr::monotonic_buffer_resource arena(buffer,sizeof(buffer));
    return measure(node,available,&arena).size.y;
}

void arrangeChild(const Measured& child, Rect bounds, TreeResult& out, FlexScratch& scratch) {
    if (child.widthSensitive)
        arrangeResponsive(*child.source,bounds,out,scratch);
    else
        arrange(child,bounds,out,scratch);
}

void arrange(const Measured& m, Rect bounds, TreeResult& out, FlexScratch& scratch) {
    const auto& n = *m.source;
    out.nodes.push_back({n.id,m.size,bounds,m.children.empty()});
    if (m.children.empty()) return;
    if (n.kind == NodeKind::Row || n.kind == NodeKind::Column) {
        const bool row=n.kind==NodeKind::Row;
        scratch.items.clear();
        scratch.items.reserve(m.children.size());
        for (const auto& c : m.children) {
            const Dimension d=row?c.source->width:c.source->height;
            scratch.items.push_back({row?c.size.x:c.size.y,
                d.mode==SizeMode::Fill ? (std::max)(1.0f,c.source->grow) : c.source->grow,
                c.source->shrink,d.minimum,d.maximum,row?c.size.y:c.size.x});
        }
        // Branches retain sibling placements during recursion. A single
        // child's bounds are passed by value, so its storage can be reused.
        std::vector<Rect> siblingPlacements;
        auto& rects = m.children.size() == 1 ? scratch.singlePlacement : siblingPlacements;
        detail::flexInto(bounds,scratch.items,{row?Axis::Row:Axis::Column,n.gap,n.padding,n.align},
                         scratch.sizes,rects);
        for (std::size_t i=0;i<m.children.size();++i)
            arrangeChild(m.children[i],rects[i],out,scratch);
    } else if (n.kind == NodeKind::Grid) {
        std::vector<GridItem> placeholders(m.children.size(),GridItem{0.0f,1});
        const GridOptions o{n.gridColumns,n.minimumColumnWidth,n.gap,n.gap,n.padding};
        const auto columnCount=grid(bounds,placeholders,o).columns;
        for (std::size_t i=0;i<m.children.size();++i)
            placeholders[i].columnSpan = n.gridColumns == 0 ?
                (std::min)(m.children[i].source->columnSpan,columnCount) :
                m.children[i].source->columnSpan;
        const auto tracks=grid(bounds,placeholders,o);
        std::vector<GridItem> cells;
        cells.reserve(m.children.size());
        for (std::size_t i=0;i<m.children.size();++i) {
            // Re-measure at allocated width, including nested responsive grids.
            const auto& child=m.children[i];
            const float height=child.widthSensitive ?
                responsiveHeight(*child.source,{tracks.items[i].width(),bounds.height()}) : child.size.y;
            cells.push_back({height,placeholders[i].columnSpan});
        }
        const auto placed=grid(bounds,cells,o);
        for (std::size_t i=0;i<m.children.size();++i)
            arrangeChild(m.children[i],placed.items[i],out,scratch);
    }
}
struct Scratch {
    alignas(std::max_align_t) std::byte buffer[8192];
    FlexScratch flex;
};

void calculate(const LayoutNode& root, Rect bounds, Scratch& scratch, TreeResult& result) {
    for (float v : {bounds.min.x,bounds.min.y,bounds.max.x,bounds.max.y})
        if (!std::isfinite(v)) throw std::invalid_argument("Aurelia layout tree: nonfinite bounds");
    nonnegative(bounds.width()); nonnegative(bounds.height());
    std::pmr::monotonic_buffer_resource arena(scratch.buffer,sizeof(scratch.buffer));
    std::pmr::unordered_set<std::uint64_t> ids(&arena);
    validate(root,ids,0);
    const auto measured=measure(root,bounds.size(),&arena);
    result.nodes.reserve(ids.size());
    arrange(measured,bounds,result,scratch.flex);
    float right=bounds.min.x, bottom=bounds.min.y;
    for (const auto& n:result.nodes) {
        for (float v : {n.rect.min.x,n.rect.min.y,n.rect.max.x,n.rect.max.y,
                        n.measured.x,n.measured.y})
            if (!std::isfinite(v)) throw std::invalid_argument("Aurelia layout tree: geometry overflow");
        right=(std::max)(right,n.rect.max.x);
        bottom=(std::max)(bottom,n.rect.max.y);
    }
    result.contentSize={right-bounds.min.x,bottom-bounds.min.y};
    if (!std::isfinite(result.contentSize.x) || !std::isfinite(result.contentSize.y))
        throw std::invalid_argument("Aurelia layout tree: extent overflow");
}
}

const NodeGeometry* TreeResult::find(std::uint64_t id) const noexcept {
    for (const auto& n:nodes) if (n.id==id) return &n;
    return nullptr;
}

struct LayoutWorkspace::Storage : Scratch {};
LayoutWorkspace::LayoutWorkspace() : storage_(new Storage) {}
LayoutWorkspace::~LayoutWorkspace() = default;

TreeResult layoutTree(const LayoutNode& root, Rect bounds) {
    Scratch scratch;
    TreeResult result;
    calculate(root,bounds,scratch,result);
    return result;
}

void layoutTree(const LayoutNode& root, Rect bounds, LayoutWorkspace& workspace, TreeResult& result) {
    result.nodes.clear();
    result.contentSize = {};
    try {
        calculate(root,bounds,*workspace.storage_,result);
    } catch (...) {
        result.nodes.clear();
        result.contentSize = {};
        throw;
    }
}
} // namespace aurelia::layout
