#include <Aurelia/Layout/virtual.hpp>
#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace Aurelia::Layout {

VirtualRows::VirtualRows(int count, float estimatedExtent) : count_(count), estimate_(estimatedExtent) {
    if (count < 0 || !std::isfinite(estimate_) || estimate_ <= 0 ||
        double(count)*estimate_ > (std::numeric_limits<float>::max)())
        throw std::invalid_argument("Aurelia: invalid virtual row dimensions");
}

double VirtualRows::offset(int end) const {
    if (end < 0 || end > count_) throw std::out_of_range("Aurelia: virtual row index");
    double sum = double(end) * estimate_;
    if (!fixed())
        for (unsigned i = end; i != 0; i -= i & -i) sum += tree_[i];
    return sum;
}

int VirtualRows::lower(double pixel) const noexcept {
    if (pixel <= 0 || !count_) return 0;
    if (fixed()) return static_cast<int>((std::min)(double(count_),std::floor(pixel / estimate_)));
    unsigned last = 0;
    double delta = 0;
    for (auto step = std::bit_floor(static_cast<unsigned>(count_)); step != 0; step >>= 1) {
        const auto next = last + step;
        if (next <= static_cast<unsigned>(count_) && double(next)*estimate_ + delta + tree_[next] <= pixel) {
            delta += tree_[next];
            last = next;
        }
    }
    return static_cast<int>(last);
}

VisibleRange VirtualRows::visible(double top, double bottom, int overscan) const {
    if (!std::isfinite(top) || !std::isfinite(bottom) || overscan < 0)
        throw std::invalid_argument("Aurelia: invalid virtual viewport");
    const int first = lower(top);
    if (bottom <= top || bottom <= 0 || first == count_) return {first,first};
    const int last = lower(bottom);
    const int exclusive = last < count_ && offset(last) < bottom ? last + 1 : last;
    return {first - (std::min)(first,overscan),exclusive + (std::min)(count_-exclusive,overscan)};
}

double VirtualRows::setExtent(int index, float extent, int anchor) {
    if (index < 0 || index >= count_) throw std::out_of_range("Aurelia: virtual row index");
    if (!std::isfinite(extent) || extent <= 0)
        throw std::invalid_argument("Aurelia: virtual row extent must be positive");
    const float previous = fixed() ? estimate_ : extents_[index];
    if (previous == extent) return 0;
    const double delta = double(extent) - previous;
    if (offset(count_) + delta > (std::numeric_limits<float>::max)())
        throw std::invalid_argument("Aurelia: virtual content exceeds the coordinate range");
    if (fixed()) {
        std::vector<float> extents(count_,estimate_);
        std::vector<double> tree(std::size_t(count_)+1,0);
        extents_.swap(extents);
        tree_.swap(tree);
    }
    extents_[index] = extent;
    for (unsigned i = index + 1; i <= static_cast<unsigned>(count_); i += i & -i)
        tree_[i] += delta;
    return index < anchor ? delta : 0;
}

VisibleRange detail::submitRows(const VirtualRows& model, VirtualOptions options, bool table,
                               void* user, RowCallback body) {
    const double origin = ImGui::GetCursorScreenPos().y;
    const auto* list = ImGui::GetWindowDrawList();
    const auto span = model.visible(list->GetClipRectMin().y-origin,
                                    list->GetClipRectMax().y-origin,options.overscan);
    if (options.scrollToItem)
        ImGui::SetScrollY(ImGui::GetCursorPosY()+static_cast<float>(model.offset(*options.scrollToItem)));
    else if (options.anchorCorrection != 0) {
        if (!std::isfinite(options.anchorCorrection))
            throw std::invalid_argument("Aurelia: invalid virtual anchor correction");
        const double scroll = ImGui::GetScrollY()+options.anchorCorrection;
        ImGui::SetScrollY(static_cast<float>((std::clamp)(scroll,0.0,model.offset(model.size()))));
    }
    const auto row = [&](int index, float stride) {
        if (table) ImGui::TableNextRow(0,stride);
        body(user,index);
    };
    const int keep = options.keepAlive.value_or(-1);
    const bool keepValid = keep >= 0 && keep < model.size();
    if (model.fixed()) {
        ImGuiListClipper clipper;
        clipper.Begin(model.size(),model.estimate());
        if (span.first < span.last) clipper.IncludeItemsByIndex(span.first,span.last);
        if (keepValid) clipper.IncludeItemByIndex(keep);
        while (clipper.Step())
            for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) row(i,model.estimate());
        return span;
    }

    if (table) {
        int next = 0;
        const auto submit = [&](int i) {
            if (i > next) ImGui::TableNextRow(0,static_cast<float>(model.offset(i)-model.offset(next)));
            row(i,static_cast<float>(model.offset(i+1)-model.offset(i)));
            next = i+1;
        };
        if (keepValid && keep < span.first) submit(keep);
        for (int i = span.first; i < span.last; ++i) submit(i);
        if (keepValid && keep >= span.last) submit(keep);
        if (next < model.size()) ImGui::TableNextRow(0,static_cast<float>(model.offset(model.size())-model.offset(next)));
    } else {
        const float start = ImGui::GetCursorPosY();
        const auto submit = [&](int i) {
            ImGui::SetCursorPosY(start+static_cast<float>(model.offset(i)));
            row(i,0);
        };
        if (keepValid && keep < span.first) submit(keep);
        for (int i = span.first; i < span.last; ++i) submit(i);
        if (keepValid && keep >= span.last) submit(keep);
        ImGui::SetCursorPosY(start+static_cast<float>(model.offset(model.size())));
        ImGui::Dummy({0,0});
    }
    return span;
}
}
