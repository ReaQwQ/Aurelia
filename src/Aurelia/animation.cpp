#include <Aurelia/animation.hpp>
#include <limits>

namespace Aurelia {
float ease(Easing e, float t) noexcept {
    t = (std::clamp)(t,0.0f,1.0f);
    switch(e) {
    case Easing::InCubic: return t*t*t;
    case Easing::OutCubic: { const float a = 1-t; return 1-a*a*a; }
    case Easing::InOutCubic: { const float u = 1-t; return t < 0.5f ? 4*t*t*t : 1-4*u*u*u; }
    default: return t;
    }
}
void AnimationStore::beginFrame(float deltaSeconds) {
    if (!std::isfinite(deltaSeconds) || deltaSeconds < 0)
        throw std::invalid_argument("Aurelia: invalid animation delta time");
    dt_ = (std::min)(deltaSeconds, 0.1f); // bound visual catch-up after a suspended window
    ++frame_;
    active_ = true;
    if (frame_ % 120 == 0) {
        for (auto it = states_.begin(); it != states_.end(); )
            if (frame_ - it->second.seen > 240) it = states_.erase(it);
            else ++it;
    }
}
void AnimationStore::snapTween(WidgetID id, std::string_view property, float value) noexcept {
    if (!std::isfinite(value)) return;
    const auto it = states_.find(KeyView{id.value, property});
    if (it == states_.end() || it->second.isSpring || it->second.lanes != 1) return;
    auto& state = it->second;
    state.start[0] = state.target[0] = state.value[0] = value;
    state.elapsed = 0;
    state.seen = state.updated = frame_;
}

namespace detail {
void springStep(float& value, float& velocity, float target, float k, float c, float dt) noexcept {
    if (dt <= 0) return;
    const double y = static_cast<double>(value) - target;
    const double v = velocity;
    const double lambda = static_cast<double>(c) * 0.5;
    const double discriminant = lambda*lambda - k;
    double displacement, nextVelocity;
    if (std::abs(discriminant) <= 1e-5 * k) {
        const double e = std::exp(-lambda*dt);
        const double b = v + lambda*y;
        displacement = e*(y + b*dt);
        nextVelocity = e*(v - lambda*b*dt);
    } else if (discriminant < 0) {
        const double w = std::sqrt(-discriminant);
        const double e = std::exp(-lambda*dt);
        const double cs = std::cos(w*dt);
        const double sn = std::sin(w*dt)/w;
        displacement = e*(y*cs + (v + lambda*y)*sn);
        nextVelocity = e*(v*cs - (lambda*v + k*y)*sn);
    } else {
        const double root = std::sqrt(discriminant);
        const double r2 = -lambda-root;
        const double r1 = k/r2; // Avoid cancellation for heavily overdamped springs.
        const double a = (v-r2*y)/(r1-r2), b = y-a;
        const double p = a*std::exp(r1*dt), q = b*std::exp(r2*dt);
        displacement = p+q;
        nextVelocity = r1*p+r2*q;
    }
    constexpr double limit = (std::numeric_limits<float>::max)();
    value = static_cast<float>((std::clamp)(target + displacement,-limit,limit));
    velocity = static_cast<float>((std::clamp)(nextVelocity,-limit,limit));
}
} // namespace detail
} // namespace Aurelia
