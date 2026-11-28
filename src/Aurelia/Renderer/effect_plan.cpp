#include <Aurelia/Renderer/effect_plan.hpp>
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace aurelia::effects {
BlurPlan makeBlurPlan(Extent viewport, const BlurRequest& request) {
    if (!viewport.width || !viewport.height ||
        viewport.width > static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max()) ||
        viewport.height > static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max()))
        throw std::invalid_argument("Aurelia FX: invalid viewport size");
    if (!std::isfinite(request.sigma) || request.sigma <= 0.0f || request.sigma > 4.0f)
        throw std::invalid_argument("Aurelia FX: fixed 9-tap sigma must be in (0,4]");
    if (request.downsample != 1 && request.downsample != 2 && request.downsample != 4)
        throw std::invalid_argument("Aurelia FX: downsample must be 1, 2, or 4");
    if (request.area.width < 0 || request.area.height < 0)
        throw std::invalid_argument("Aurelia FX: negative effect region");
    if (request.source != BlurSource::Backdrop && request.source != BlurSource::Texture)
        throw std::invalid_argument("Aurelia FX: invalid source");

    // Widen before addition to avoid signed overflow at the viewport boundary.
    const std::int64_t x0 = (std::clamp)(std::int64_t(request.area.x), std::int64_t(0), std::int64_t(viewport.width));
    const std::int64_t y0 = (std::clamp)(std::int64_t(request.area.y), std::int64_t(0), std::int64_t(viewport.height));
    const std::int64_t x1 = (std::clamp)(std::int64_t(request.area.x) + request.area.width,
                                          std::int64_t(0), std::int64_t(viewport.width));
    const std::int64_t y1 = (std::clamp)(std::int64_t(request.area.y) + request.area.height,
                                          std::int64_t(0), std::int64_t(viewport.height));
    BlurPlan plan{};
    plan.sourceSize = viewport;
    plan.scratchSize = {(viewport.width + request.downsample - 1) / request.downsample,
                        (viewport.height + request.downsample - 1) / request.downsample};
    if (x1 <= x0 || y1 <= y0) return plan;
    plan.compositeArea = {static_cast<std::int32_t>(x0), static_cast<std::int32_t>(y0),
                          static_cast<std::int32_t>(x1-x0), static_cast<std::int32_t>(y1-y0)};
    plan.passes.reserve(5);
    if (request.source == BlurSource::Backdrop) plan.passes.push_back(Pass::Capture);
    if (request.downsample > 1) plan.passes.push_back(Pass::Downsample);
    plan.passes.push_back(Pass::HorizontalBlur);
    plan.passes.push_back(Pass::VerticalBlur);
    plan.passes.push_back(Pass::Composite);
    return plan;
}

std::array<float, 5> gaussianWeights(float sigma) {
    if (!std::isfinite(sigma) || sigma <= 0.0f || sigma > 4.0f)
        throw std::invalid_argument("Aurelia FX: invalid Gaussian sigma");
    std::array<double, 5> weights{};
    double sum = 0.0;
    for (unsigned i = 0; i < weights.size(); ++i) {
        weights[i] = std::exp(-double(i*i) / (2.0 * double(sigma) * double(sigma)));
        sum += weights[i] * (i == 0 ? 1.0 : 2.0);
    }
    std::array<float, 5> result{};
    for (unsigned i = 0; i < result.size(); ++i) result[i] = static_cast<float>(weights[i] / sum);
    return result;
}
} // namespace aurelia::effects
