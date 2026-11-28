#include <Aurelia/Renderer/effects.hpp>
#include <numeric>
#include <unordered_set>
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace Aurelia::Renderer {
namespace {
Area clip(Extent vp, Area a) {
    if (a.width < 0 || a.height < 0)
        throw std::invalid_argument("Aurelia composition: negative region");
    const auto x0 = (std::clamp)(std::int64_t(a.x),std::int64_t(0),std::int64_t(vp.width));
    const auto y0 = (std::clamp)(std::int64_t(a.y),std::int64_t(0),std::int64_t(vp.height));
    const auto x1 = (std::clamp)(std::int64_t(a.x)+a.width,std::int64_t(0),std::int64_t(vp.width));
    const auto y1 = (std::clamp)(std::int64_t(a.y)+a.height,std::int64_t(0),std::int64_t(vp.height));
    if (x1<=x0 || y1<=y0) return {};
    return {std::int32_t(x0),std::int32_t(y0),std::int32_t(x1-x0),std::int32_t(y1-y0)};
}
void validateExtent(Extent viewport) {
    if (!viewport.width || !viewport.height ||
        viewport.width > static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max()) ||
        viewport.height > static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max()))
        throw std::invalid_argument("Aurelia FX: invalid viewport size");
}
void validateRequest(const BlurRequest& request) {
    if (!std::isfinite(request.sigma) || request.sigma <= 0.0f || request.sigma > 4.0f)
        throw std::invalid_argument("Aurelia FX: fixed 9-tap sigma must be in (0,4]");
    if (request.downsample != 1 && request.downsample != 2 && request.downsample != 4)
        throw std::invalid_argument("Aurelia FX: downsample must be 1, 2, or 4");
    if (request.area.width < 0 || request.area.height < 0)
        throw std::invalid_argument("Aurelia FX: negative effect region");
    if (request.source != BlurSource::Backdrop && request.source != BlurSource::Texture)
        throw std::invalid_argument("Aurelia FX: invalid source");

}
Extent scratchExtent(Extent extent, unsigned downsample) {
    return {(extent.width+downsample-1)/downsample,(extent.height+downsample-1)/downsample};
}
constexpr std::array passes{Pass::Capture,Pass::Downsample,Pass::HorizontalBlur,Pass::VerticalBlur,Pass::Composite};
}

BlurPlan makeBlurPlan(Extent viewport, const BlurRequest& request) {
    validateExtent(viewport);
    validateRequest(request);
    BlurPlan plan{viewport,scratchExtent(viewport,request.downsample),clip(viewport,request.area),{}};
    if (!plan.compositeArea.width || !plan.compositeArea.height) return plan;
    plan.passes.reserve(passes.size());
    for (const auto pass : passes) {
        if (pass == Pass::Capture && request.source != BlurSource::Backdrop) continue;
        if (pass == Pass::Downsample && request.downsample == 1) continue;
        plan.passes.push_back(pass);
    }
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
CompositionPlan makeCompositionPlan(Extent viewport, std::span<const LayerRequest> layers) {
    validateExtent(viewport);
    std::unordered_set<std::uint32_t> ids;
    for (const auto& layer: layers) {
        if (!layer.id || !ids.insert(layer.id).second)
            throw std::invalid_argument("Aurelia composition: duplicate or zero layer ID");
        (void)clip(viewport,layer.bounds);
        if (layer.backdrop) {
            if (layer.backdrop->source != BlurSource::Backdrop)
                throw std::invalid_argument("Aurelia composition: backdrop requires backdrop source");
            validateRequest(*layer.backdrop);
        }
    }
    std::vector<std::size_t> order(layers.size());
    std::iota(order.begin(),order.end(),std::size_t(0));
    std::stable_sort(order.begin(),order.end(),[&](auto a, auto b){return layers[a].order<layers[b].order;});
    CompositionPlan plan;
    for (auto i: order) {
        const auto& layer=layers[i];
        const Area visible=clip(viewport,layer.bounds);
        if (!visible.width || !visible.height) continue;
        if (layer.backdrop) {
            auto request=*layer.backdrop;
            // Restrict final composite to both the requested effect and layer.
            const Area fx=clip(viewport,request.area);
            const auto x0=(std::max)(fx.x,visible.x), y0=(std::max)(fx.y,visible.y);
            const auto x1=(std::min)(std::int64_t(fx.x)+fx.width,std::int64_t(visible.x)+visible.width);
            const auto y1=(std::min)(std::int64_t(fx.y)+fx.height,std::int64_t(visible.y)+visible.height);
            if (x1>x0 && y1>y0) {
                const Area area{x0,y0,std::int32_t(x1-x0),std::int32_t(y1-y0)};
                const auto scratch = scratchExtent(viewport,request.downsample);
                const auto add = [&](CompositionAction action) {
                    plan.steps.push_back({action,layer.id,area,viewport,scratch,request.sigma,request.downsample});
                };
                add(CompositionAction::Capture);
                if (request.downsample > 1) add(CompositionAction::Downsample);
                add(CompositionAction::HorizontalBlur);
                add(CompositionAction::VerticalBlur);
                add(CompositionAction::Composite);
            }
        }
        plan.steps.push_back({CompositionAction::DrawLayer,layer.id,visible});
    }
    return plan;
}
} // namespace Aurelia::Renderer
