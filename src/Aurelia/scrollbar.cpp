#include <Aurelia/scrollbar.hpp>
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace Aurelia::Scroll {
namespace {
[[nodiscard]] bool finiteNonnegative(float value) noexcept {
    return std::isfinite(value) && value >= 0.0f;
}
}
Thumb thumb(float viewportHeight, float maxScroll, float scrollY,
            float trackLength, float minimumLength) {
    if (!finiteNonnegative(viewportHeight) || !finiteNonnegative(maxScroll) ||
        !std::isfinite(scrollY) || !finiteNonnegative(trackLength) ||
        !finiteNonnegative(minimumLength))
        throw std::invalid_argument("Aurelia Scroll: non-finite or negative thumb geometry");
    if (viewportHeight <= 0.0f || trackLength <= 0.0f || maxScroll <= 0.0f)
        return {};
    // Use doubles so even huge finite scroll extents don't overflow the sum.
    const double fraction = double(viewportHeight)/(double(viewportHeight)+double(maxScroll));
    const float length = (std::clamp)(float(double(trackLength)*fraction),
        (std::min)(trackLength,minimumLength),trackLength);
    const float free = (std::max)(0.0f,trackLength-length);
    const float progress = (std::clamp)(scrollY/maxScroll,0.0f,1.0f);
    return {free*progress,length,trackLength};
}
float approach(float current,float target,float dt,float seconds) {
    if (!std::isfinite(current) || !std::isfinite(target) ||
        !finiteNonnegative(dt) || !finiteNonnegative(seconds))
        throw std::invalid_argument("Aurelia Scroll: invalid easing argument");
    if (seconds == 0.0f || dt == 0.0f) return seconds == 0.0f ? target : current;
    const float alpha = -std::expm1(-dt/seconds);
    return std::lerp(current,target,alpha);
}
void validate(const ScrollbarTheme& theme,float scale) {
    if (!std::isfinite(scale) || scale <= 0 ||
        !std::isfinite(theme.hitWidth) || theme.hitWidth <= 0 ||
        !std::isfinite(theme.thumbWidth) || theme.thumbWidth <= 0 ||
        !std::isfinite(theme.hoverThumbWidth) || theme.hoverThumbWidth < theme.thumbWidth ||
        theme.hoverThumbWidth > theme.hitWidth ||
        !finiteNonnegative(theme.minThumbLength) || !finiteNonnegative(theme.endInset) ||
        !finiteNonnegative(theme.fadeSeconds) || !finiteNonnegative(theme.smoothSeconds) ||
        !finiteNonnegative(theme.wheelStep) || theme.wheelStep <= 0 ||
        !std::isfinite(theme.idleOpacity) || theme.idleOpacity < 0 || theme.idleOpacity > 1 ||
        !std::isfinite(theme.hoverOpacity) || theme.hoverOpacity < theme.idleOpacity ||
        theme.hoverOpacity > 1 || !std::isfinite(theme.hitWidth*scale) || theme.hitWidth*scale <= 0 ||
        !std::isfinite(theme.minThumbLength*scale) || !std::isfinite(theme.endInset*scale) ||
        !std::isfinite(theme.wheelStep*scale))
        throw std::invalid_argument("Aurelia Scroll: invalid scrollbar theme");
}
} // namespace Aurelia::Scroll
