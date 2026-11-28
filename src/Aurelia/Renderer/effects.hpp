#pragma once
#include <array>
#include <cstdint>
#include <vector>
#include <optional>
#include <span>

namespace Aurelia::Renderer {

// Use render-target pixels. Capture uses the full viewport; area limits compositing.
struct Extent { std::uint32_t width = 0, height = 0; };
struct Area { std::int32_t x = 0, y = 0, width = 0, height = 0; };
enum class BlurSource { Backdrop, Texture };
enum class Pass { Capture, Downsample, HorizontalBlur, VerticalBlur, Composite };

struct BlurRequest {
    BlurSource source = BlurSource::Backdrop;
    Area area{};
    float sigma = 3.0f;
    std::uint32_t downsample = 2; // 1, 2, or 4. The output is clipped to viewport.
};
struct BlurPlan {
    Extent sourceSize{};
    Extent scratchSize{};
    Area compositeArea{};
    std::vector<Pass> passes{};
};

// Pure, backend-independent execution plan. Throws invalid_argument for a
// malformed request; a fully off-screen region yields an empty pass list.
[[nodiscard]] BlurPlan makeBlurPlan(Extent viewport, const BlurRequest& request);

// Fixed 9-tap approximation: practical sigma range (0,4], use 2x/4x
// downsample for visually wider blur, not sigma=64 with four neighbors.
// Five unique weights for center and symmetric +/-1..4 samples, normalized so
// w[0] + 2 * sum(w[1..4]) == 1.0. Values are provided to the HLSL constant buffer.
[[nodiscard]] std::array<float, 5> gaussianWeights(float sigma);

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
} // namespace Aurelia::Renderer
