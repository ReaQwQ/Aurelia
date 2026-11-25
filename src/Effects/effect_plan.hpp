#pragma once
#include <array>
#include <cstdint>
#include <vector>

namespace aurelia::effects {

// Pixels in a render target, not logical UI/DPI units. The viewport is captured
// as a whole in the first implementation; area only limits final compositing.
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

} // namespace aurelia::effects
