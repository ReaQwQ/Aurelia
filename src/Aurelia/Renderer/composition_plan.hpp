#pragma once
#include <Aurelia/Renderer/effect_plan.hpp>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace aurelia::effects {
// CPU-only ordered layer planner. The requested backdrop for a layer is taken
// AFTER preceding layers have been composited but BEFORE its own DrawLayer.
// A backend must preserve this order and use distinct read/write textures.
struct LayerRequest {
    std::uint32_t id = 0;
    std::int32_t order = 0;
    Area bounds{};
    std::optional<BlurRequest> backdrop{};
};
enum class CompositionAction {
    Capture, Downsample, HorizontalBlur, VerticalBlur, Composite, DrawLayer
};
struct CompositionStep {
    CompositionAction action{};
    std::uint32_t layerId = 0;
    Area area{}; // final clip or DrawLayer clip
    Extent sourceSize{}; // capture/full-scene dimensions for FX steps
    Extent scratchSize{}; // ping-pong target size for FX steps
    float sigma = 0.0f;
    std::uint32_t downsample = 1;
};
struct CompositionPlan { std::vector<CompositionStep> steps; };
// Duplicated/zero IDs and invalid geometry are rejected. Partially clipped
// layers are allowed, wholly clipped layers emit no commands. Texture-source
// requests are rejected here: external textures have no composited backdrop.
[[nodiscard]] CompositionPlan makeCompositionPlan(Extent viewport,
                                                    std::span<const LayerRequest> layers);
} // namespace aurelia::effects
