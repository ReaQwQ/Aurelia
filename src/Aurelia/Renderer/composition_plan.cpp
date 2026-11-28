#include <Aurelia/Renderer/composition_plan.hpp>
#include <algorithm>
#include <limits>
#include <numeric>
#include <stdexcept>
#include <unordered_set>

namespace aurelia::effects {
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
}
CompositionPlan makeCompositionPlan(Extent viewport, std::span<const LayerRequest> layers) {
    if (!viewport.width || !viewport.height ||
        viewport.width > std::uint32_t((std::numeric_limits<std::int32_t>::max)()) ||
        viewport.height > std::uint32_t((std::numeric_limits<std::int32_t>::max)()))
        throw std::invalid_argument("Aurelia composition: invalid viewport");
    std::unordered_set<std::uint32_t> ids;
    for (const auto& layer: layers) {
        if (!layer.id || !ids.insert(layer.id).second)
            throw std::invalid_argument("Aurelia composition: duplicate or zero layer ID");
        (void)clip(viewport,layer.bounds);
        if (layer.backdrop) {
            if (layer.backdrop->source != BlurSource::Backdrop)
                throw std::invalid_argument("Aurelia composition: backdrop requires backdrop source");
            // Bounds are authoritative: no FX outside a layer's drawing bounds.
            if (layer.backdrop->area.width < 0 || layer.backdrop->area.height < 0)
                throw std::invalid_argument("Aurelia composition: negative FX region");
            (void)makeBlurPlan(viewport,*layer.backdrop);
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
                request.area={x0,y0,std::int32_t(x1-x0),std::int32_t(y1-y0)};
                const auto blur=makeBlurPlan(viewport,request);
                for (auto pass: blur.passes) {
                    CompositionAction action=CompositionAction::Capture;
                    switch(pass) {
                    case Pass::Capture: action=CompositionAction::Capture; break;
                    case Pass::Downsample: action=CompositionAction::Downsample; break;
                    case Pass::HorizontalBlur: action=CompositionAction::HorizontalBlur; break;
                    case Pass::VerticalBlur: action=CompositionAction::VerticalBlur; break;
                    case Pass::Composite: action=CompositionAction::Composite; break;
                    }
                    plan.steps.push_back({action,layer.id,blur.compositeArea,
                                          blur.sourceSize,blur.scratchSize,
                                          request.sigma,request.downsample});
                }
            }
        }
        plan.steps.push_back({CompositionAction::DrawLayer,layer.id,visible});
    }
    return plan;
}
} // namespace aurelia::effects
