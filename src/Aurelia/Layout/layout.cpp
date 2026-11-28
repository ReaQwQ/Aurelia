#include <Aurelia/Layout/layout.hpp>
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace aurelia {

void LayoutSystem::pushIntrinsic(Rect bounds, float spacing, float preferredWidth) {
    push(bounds,{},spacing,false,preferredWidth);
    stack_.back().intrinsicWidth = true;
}

void LayoutSystem::push(Rect bounds, ImVec2 padding, float spacing, bool horizontal, float preferredWidth) {
    if (bounds.width() < 0.0f || bounds.height() < 0.0f ||
        !std::isfinite(bounds.width()) || !std::isfinite(bounds.height()) ||
        padding.x < 0.0f || padding.y < 0.0f || spacing < 0.0f ||
        !std::isfinite(padding.x) || !std::isfinite(padding.y) || !std::isfinite(spacing)) {
        throw std::invalid_argument("Aurelia: invalid layout bounds, padding or spacing");
    }
    const ImVec2 cursor{bounds.min.x + padding.x, bounds.min.y + padding.y};
    if (!std::isfinite(cursor.x) || !std::isfinite(cursor.y))
        throw std::invalid_argument("Aurelia: layout origin overflow");
    stack_.push_back(Frame{bounds,padding,cursor,spacing,0,horizontal,preferredWidth});
}

void LayoutSystem::pop() {
    if (stack_.empty()) throw std::logic_error("Aurelia: layout stack underflow");
    stack_.pop_back();
}

void LayoutSystem::clear() noexcept { stack_.clear(); }

float LayoutSystem::availableWidth() const {
    if (stack_.empty()) throw std::logic_error("Aurelia: no active layout");
    const auto& f = stack_.back();
    if (f.horizontal)
        return (std::max)(0.0f,f.bounds.max.x-f.padding.x-f.cursor.x-(f.items ? f.spacing : 0));
    return (std::max)(0.0f, f.bounds.width() - f.padding.x * 2.0f);
}

float LayoutSystem::remainingHeight() const {
    if (stack_.empty()) throw std::logic_error("Aurelia: no active layout");
    const auto& f = stack_.back();
    float remaining = f.bounds.max.y - f.padding.y - f.cursor.y;
    if (!f.horizontal && f.items != 0) remaining -= f.spacing;
    return (std::max)(0.0f, remaining);
}

Rect LayoutSystem::allocate(float height, float preferredWidth) {
    if (stack_.empty()) throw std::logic_error("Aurelia: no active layout");
    if (height < 0.0f || !std::isfinite(height))
        throw std::invalid_argument("Aurelia: item height must be finite and non-negative");
    auto& f = stack_.back();
    const float gap = f.items != 0 ? f.spacing : 0.0f;
    const float top = f.cursor.y + (f.horizontal ? 0.0f : gap);
    const float left = f.cursor.x + (f.horizontal ? gap : 0.0f);
    const float available = availableWidth();
    const float width = f.horizontal || f.intrinsicWidth
        ? (std::min)(available,preferredWidth > 0 ? preferredWidth : f.preferredWidth) : available;
    const Rect rect{{left,top},{left+width,top+height}};
    if (!std::isfinite(rect.max.x) || !std::isfinite(rect.max.y))
        throw std::invalid_argument("Aurelia: layout item overflow");
    if (f.horizontal) {
        f.cursor.x = rect.max.x;
        f.usedHeight = (std::max)(f.usedHeight,rect.max.y-f.bounds.min.y-f.padding.y);
    } else {
        f.cursor.y = rect.max.y;
        if (f.intrinsicWidth) f.usedWidth = (std::max)(f.usedWidth,width);
    }
    ++f.items;
    return rect;
}

Rect LayoutSystem::area() const {
    const auto& f = stack_.back();
    const float gap = f.items ? f.spacing : 0;
    const ImVec2 pos{f.cursor.x+(f.horizontal ? gap : 0),f.cursor.y+(f.horizontal ? 0 : gap)};
    return {pos,{pos.x+availableWidth(),pos.y+remainingHeight()}};
}

void LayoutSystem::extendLast(float height) {
    auto& f = stack_.back();
    if (f.horizontal) f.usedHeight = (std::max)(f.usedHeight,height);
    else f.cursor.y += height;
}

ImVec2 LayoutSystem::usedSize() const {
    const auto& f = stack_.back();
    return {f.horizontal ? f.cursor.x-f.bounds.min.x+f.padding.x :
                f.intrinsicWidth ? f.usedWidth+2*f.padding.x : f.bounds.width(),
            f.horizontal ? f.usedHeight+2*f.padding.y : f.cursor.y-f.bounds.min.y+f.padding.y};
}

} // namespace aurelia
