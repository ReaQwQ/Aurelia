#include <Aurelia/Renderer/effect_plan.hpp>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace aurelia::effects;
namespace {
void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
template<class Fn> void mustReject(Fn&& fn) {
    try { fn(); } catch (const std::invalid_argument&) { return; }
    throw std::runtime_error("Expected invalid_argument");
}
}
int main() {
    // Pass order is declarative: the GPU backend must not composite before capture/blur.
    auto backdrop = makeBlurPlan({801, 601}, {BlurSource::Backdrop, {20, 30, 120, 90}, 3.0f, 2});
    require(backdrop.sourceSize.width == 801 && backdrop.scratchSize.width == 401 &&
            backdrop.scratchSize.height == 301, "ceil downsample dimensions");
    require(backdrop.passes == std::vector<Pass>{Pass::Capture, Pass::Downsample,
             Pass::HorizontalBlur, Pass::VerticalBlur, Pass::Composite}, "backdrop order");
    auto texture = makeBlurPlan({64, 64}, {BlurSource::Texture, {-5, -10, 20, 30}, 1.0f, 1});
    require(texture.compositeArea.x == 0 && texture.compositeArea.y == 0 &&
            texture.compositeArea.width == 15 && texture.compositeArea.height == 20,
            "region clipping");
    require(texture.passes == std::vector<Pass>{Pass::HorizontalBlur,
             Pass::VerticalBlur, Pass::Composite}, "texture order");
    require(makeBlurPlan({32,32}, {BlurSource::Backdrop, {40,0,5,5}}).passes.empty(),
            "fully clipped region needs no passes");
    require(makeBlurPlan({1,1}, {BlurSource::Backdrop, {0,0,1,1}, 2.0f,4}).scratchSize.width == 1,
            "small targets never allocate zero pixels");
    const float nan = std::numeric_limits<float>::quiet_NaN();
    mustReject([&] { (void)makeBlurPlan({0,1}, {}); });
    mustReject([&] { (void)makeBlurPlan({1,0}, {}); });
    mustReject([&] { (void)makeBlurPlan({1,1}, {BlurSource::Backdrop, {0,0,-1,1}}); });
    mustReject([&] { (void)makeBlurPlan({1,1}, {BlurSource::Backdrop, {0,0,1,1},nan}); });
    mustReject([&] { (void)makeBlurPlan({1,1}, {BlurSource::Backdrop, {0,0,1,1},2.0f,3}); });
    mustReject([&] { (void)makeBlurPlan({0xffffffffu,1}, {}); });
    mustReject([&] { (void)makeBlurPlan({1,1}, {static_cast<BlurSource>(99),{0,0,1,1}}); });
    mustReject([&] { (void)gaussianWeights(0); });
    mustReject([&] { (void)gaussianWeights(nan); });
    mustReject([&] { (void)gaussianWeights(64.0f); });
    mustReject([&] { (void)makeBlurPlan({64,64}, {BlurSource::Backdrop,{0,0,64,64},64.0f}); });
    for (float sigma : {0.01f, 0.25f, 1.0f, 3.0f, 4.0f}) {
        const auto w = gaussianWeights(sigma);
        double sum = w[0];
        for (unsigned i=1;i<5;++i) {
            require(w[i] >= 0 && w[i] <= w[i-1], "Gaussian monotonic weights");
            sum += 2.0 * w[i];
        }
        require(std::abs(sum-1.0) < 0.00001, "Gaussian normalized weights");
    }
    std::cout << "Effect plan and Gaussian QA passed\n";
}
