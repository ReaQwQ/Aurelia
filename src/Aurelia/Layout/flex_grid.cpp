#include <Aurelia/Layout/flex_grid.hpp>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <limits>

namespace Aurelia::Layout {
namespace {
void nonnegative(float x) {
    if (!std::isfinite(x) || x < 0.0f)
        throw std::invalid_argument("Aurelia layout: expected finite nonnegative dimension");
}
void validate(Rect bounds, ImVec2 padding) {
    for (float v : {bounds.min.x, bounds.min.y, bounds.max.x, bounds.max.y})
        if (!std::isfinite(v)) throw std::invalid_argument("Aurelia layout: nonfinite bounds");
    nonnegative(bounds.width()); nonnegative(bounds.height());
    nonnegative(padding.x); nonnegative(padding.y);
}
float coordinate(double value) {
    constexpr double limit = (std::numeric_limits<float>::max)();
    if (!std::isfinite(value) || value < -limit || value > limit)
        throw std::invalid_argument("Aurelia layout: geometry overflow");
    return static_cast<float>(value);
}
float content(float extent, float padding) {
    return (std::max)(0.0f, extent - 2.0f * padding);
}
}
void detail::flexInto(Rect bounds,std::span<const FlexItem> items,FlexOptions o,
                      std::vector<float>& sizes,std::vector<Rect>& result) {
    validate(bounds, o.padding); nonnegative(o.gap);
    if (o.axis != Axis::Row && o.axis != Axis::Column)
        throw std::invalid_argument("Aurelia layout: invalid flex axis");
    if (o.align != Align::Start && o.align != Align::Center &&
        o.align != Align::End && o.align != Align::Stretch)
        throw std::invalid_argument("Aurelia layout: invalid alignment");
    const bool row = o.axis == Axis::Row;
    const float available = content(row ? bounds.width() : bounds.height(), row ? o.padding.x : o.padding.y);
    const float cross = content(row ? bounds.height() : bounds.width(), row ? o.padding.y : o.padding.x);
    sizes.clear();
    sizes.reserve(items.size());
    double total = 0.0;
    for (const auto& i : items) {
        nonnegative(i.basis); nonnegative(i.grow); nonnegative(i.shrink);
        nonnegative(i.minimum); nonnegative(i.crossSize);
        if ((std::isnan)(i.maximum) || i.maximum < i.minimum || i.maximum < 0)
            throw std::invalid_argument("Aurelia layout: invalid flex maximum");
        const float s = (std::clamp)(i.basis, i.minimum, i.maximum);
        sizes.push_back(s); total += s;
    }
    const double gaps = items.empty() ? 0.0 : double(items.size()-1) * o.gap;
    double remaining = double(available) - gaps - total;
    // Redistribute when items reach a min/max clamp. An exhausted item cannot
    // consume free space in a second iteration. Caps guarantee termination.
    for (std::size_t pass=0; pass<items.size() && std::abs(remaining)>1e-5; ++pass) {
        const bool expanding = remaining > 0;
        double weight = 0.0;
        for (std::size_t j=0; j<items.size(); ++j) {
            const auto& i = items[j];
            if ((expanding && sizes[j] < i.maximum && i.grow > 0) ||
                (!expanding && sizes[j] > i.minimum && i.shrink > 0))
                weight += expanding ? i.grow : double(i.shrink) * (std::max)(i.basis, 1e-6f);
        }
        if (weight <= 0) break;
        double used = 0.0;
        for (std::size_t j=0; j<items.size(); ++j) {
            const auto& i = items[j];
            const double w = expanding ? i.grow : double(i.shrink) * (std::max)(i.basis, 1e-6f);
            if (w <= 0 || (expanding ? sizes[j] >= i.maximum : sizes[j] <= i.minimum)) continue;
            const double delta = remaining * w / weight;
            const float next = coordinate((std::clamp)(double(sizes[j]) + delta,
                                                          double(i.minimum), double(i.maximum)));
            used += double(next) - sizes[j]; sizes[j] = next;
        }
        if (std::abs(used) < 1e-6) break;
        remaining -= used;
    }
    result.clear();
    result.reserve(items.size());
    double pos = row ? double(bounds.min.x) + o.padding.x : double(bounds.min.y) + o.padding.y;
    const double crossStart = row ? double(bounds.min.y) + o.padding.y : double(bounds.min.x) + o.padding.x;
    for (std::size_t j=0; j<items.size(); ++j) {
        const float side = o.align == Align::Stretch ? cross : (std::min)(cross, items[j].crossSize);
        const float offset = o.align == Align::End ? cross-side :
                             o.align == Align::Center ? (cross-side)*0.5f : 0.0f;
        const double secondary = crossStart + offset;
        const float start = coordinate(pos), end = coordinate(pos+sizes[j]);
        const float crossMin = coordinate(secondary), crossMax = coordinate(secondary+side);
        result.push_back(row ? Rect{{start,crossMin},{end,crossMax}} :
                               Rect{{crossMin,start},{crossMax,end}});
        pos += double(sizes[j]) + (j+1<items.size()?o.gap:0.0f);
    }

}

std::vector<Rect> flex(Rect bounds, std::span<const FlexItem> items, FlexOptions o) {
    std::vector<float> sizes;
    std::vector<Rect> result;
    detail::flexInto(bounds,items,o,sizes,result);
    return result;
}

std::size_t detail::gridColumns(Rect bounds, std::size_t itemCount, GridOptions o) {
    validate(bounds,o.padding); nonnegative(o.columnGap); nonnegative(o.rowGap);
    if (!std::isfinite(o.minimumColumnWidth) || o.minimumColumnWidth <= 0.0f)
        throw std::invalid_argument("Aurelia layout: invalid minimum column width");
    const float width = content(bounds.width(),o.padding.x);
    std::size_t columns = o.columns;
    if (columns == 0) {
        const double ratio = (double(width) + o.columnGap) / (double(o.minimumColumnWidth) + o.columnGap);
        // Do not reserve invisible columns for an undersubscribed grid.
        // Bound the float->size_t conversion before it can overflow.
        if (ratio >= 4097.0) throw std::invalid_argument("Aurelia layout: too many columns");
        columns = (std::min)((std::max)(std::size_t(1), static_cast<std::size_t>(ratio)),
                             (std::max)(std::size_t(1), itemCount));
    }
    // A million explicit columns would overflow memory in a tiny grid.
    if (columns > 4096) throw std::invalid_argument("Aurelia layout: too many columns");
    return columns;
}

GridResult grid(Rect bounds, std::span<const GridItem> items, GridOptions o) {
    const auto columns = detail::gridColumns(bounds,items.size(),o);
    const float width = content(bounds.width(),o.padding.x);
    const double track = (std::max)(0.0, (double(width) - double(columns-1)*o.columnGap)/columns);
    GridResult result;
    result.columns = columns;
    result.items.reserve(items.size());
    if (items.empty()) { result.contentHeight = coordinate(double(o.padding.y)*2); return result; }
    struct Placement { std::size_t row, col, span; };
    std::vector<Placement> placement;
    placement.reserve(items.size());
    std::vector<float> heights{0.0f};
    std::size_t row=0, col=0;
    for (const auto& item : items) {
        nonnegative(item.height);
        if (!item.columnSpan || item.columnSpan > columns)
            throw std::invalid_argument("Aurelia layout: column span out of range");
        if (col + item.columnSpan > columns) { ++row; col=0; heights.push_back(0.0f); }
        placement.push_back({row,col,item.columnSpan});
        heights[row] = (std::max)(heights[row],item.height);
        col += item.columnSpan;
    }
    std::vector<double> rowY;
    rowY.reserve(heights.size());
    double y = o.padding.y;
    for (std::size_t i=0; i<heights.size(); ++i) {
        if (i != 0) y += o.rowGap;
        rowY.push_back(y);
        y += heights[i];
    }
    for (std::size_t j=0; j<items.size(); ++j) {
        const auto& p = placement[j];
        const double x = double(bounds.min.x) + o.padding.x + p.col*(track+o.columnGap);
        const double w = p.span*track+(p.span-1)*o.columnGap;
        const double top = double(bounds.min.y) + rowY[p.row];
        result.items.push_back({{coordinate(x),coordinate(top)},
                                {coordinate(x+w),coordinate(top+items[j].height)}});
    }
    result.contentHeight = coordinate(y + o.padding.y);
    return result;
}
} // namespace Aurelia::Layout
