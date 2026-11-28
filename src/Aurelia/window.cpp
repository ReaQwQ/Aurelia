#include <Aurelia/window.hpp>
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace Aurelia {
WindowUV windowUV(Rect window, Rect viewport) {
    const auto valid = [](Rect rect) {
        return std::isfinite(rect.min.x) && std::isfinite(rect.min.y) &&
               std::isfinite(rect.max.x) && std::isfinite(rect.max.y) &&
               std::isfinite(rect.width()) && std::isfinite(rect.height()) &&
               rect.width() > 0.0f && rect.height() > 0.0f;
    };
    if (!valid(window) || !valid(viewport))
        throw std::invalid_argument("Aurelia Window: invalid window or scene viewport");
    if (window.min.x < viewport.min.x || window.min.y < viewport.min.y ||
        window.max.x > viewport.max.x || window.max.y > viewport.max.y)
        throw std::invalid_argument("Aurelia Window: window is outside the backdrop viewport");
    return {{(window.min.x-viewport.min.x)/viewport.width(),
             (window.min.y-viewport.min.y)/viewport.height()},
            {(window.max.x-viewport.min.x)/viewport.width(),
             (window.max.y-viewport.min.y)/viewport.height()}};
}

ImVec2 clampWindowPosition(ImVec2 desired, ImVec2 size, Rect viewport) {
    const auto finite = [](float f) { return std::isfinite(f); };
    if (!finite(desired.x) || !finite(desired.y) || !finite(size.x) ||
        !finite(size.y) || size.x <= 0.0f || size.y <= 0.0f ||
        !finite(viewport.min.x) || !finite(viewport.min.y) ||
        !finite(viewport.max.x) || !finite(viewport.max.y) ||
        viewport.width() <= 0.0f || viewport.height() <= 0.0f)
        throw std::invalid_argument("Aurelia Window: invalid drag viewport or position");

    return {
        (std::clamp)(desired.x, viewport.min.x,
                     (std::max)(viewport.min.x, viewport.max.x - size.x)),
        (std::clamp)(desired.y, viewport.min.y,
                     (std::max)(viewport.min.y, viewport.max.y - size.y))
    };
}
} // namespace Aurelia
