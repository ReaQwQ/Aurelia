#pragma once
#include <Aurelia/widget.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>

namespace Aurelia {
namespace Extensions::Inspector { class Capture; }

enum class Easing { Linear, InCubic, OutCubic, InOutCubic };
[[nodiscard]] float ease(Easing easing, float t) noexcept;

struct SpringConfig { float stiffness = 260.0f; float damping = 24.0f; };
struct TweenConfig { float duration = 0.18f; Easing easing = Easing::OutCubic; };
struct Spring { using Config = SpringConfig; };
struct Tween { using Config = TweenConfig; };

namespace detail {
template<class T> inline constexpr bool animatable = std::is_same_v<T,float> ||
    std::is_same_v<T,ImVec2> || std::is_same_v<T,ImVec4>;
inline float getComponent(float v, int) noexcept { return v; }
inline float getComponent(ImVec2 v, int i) noexcept { return i == 0 ? v.x : v.y; }
inline float getComponent(ImVec4 v, int i) noexcept { return i == 0 ? v.x : i == 1 ? v.y : i == 2 ? v.z : v.w; }
inline void setComponent(float& v, int, float x) noexcept { v = x; }
inline void setComponent(ImVec2& v, int i, float x) noexcept { if (i == 0) v.x = x; else v.y = x; }
inline void setComponent(ImVec4& v, int i, float x) noexcept {
    if (i == 0) v.x = x; else if (i == 1) v.y = x; else if (i == 2) v.z = x; else v.w = x;
}
template<class T> constexpr int components = std::is_same_v<T,float> ? 1 : std::is_same_v<T,ImVec2> ? 2 : 4;
template<class T> bool finite(T v) noexcept {
    for (int i=0;i<components<T>;++i) if (!std::isfinite(getComponent(v,i))) return false;
    return true;
}
void springStep(float& value, float& velocity, float target, float stiffness, float damping, float dt) noexcept;
} // namespace detail

// Per-context, per-(ID, property) state. Four float lanes cover float/ImVec2/ImVec4;
// the value's lane count and animation method are checked and reset on changes.
class AnimationStore {
public:
    void beginFrame(float deltaSeconds);
    template<class Method, class T>
    [[nodiscard]] T animate(WidgetID id, std::string_view property, T target,
                            const typename Method::Config& config = {});
    void snapTween(WidgetID id, std::string_view property, float value) noexcept;
    [[nodiscard]] std::size_t size() const noexcept { return states_.size(); }
    [[nodiscard]] std::uint64_t frame() const noexcept { return frame_; }
    void clear() noexcept { states_.clear(); frame_=0; active_=false; }
private:
    friend class Extensions::Inspector::Capture;
    struct Key {
        ImGuiID id{};
        std::string property;
        bool operator==(const Key&) const = default;
    };
    struct KeyView {
        ImGuiID id{};
        std::string_view property;
    };
    struct KeyHash {
        using is_transparent = void;
        std::size_t operator()(KeyView key) const noexcept {
            return std::hash<ImGuiID>{}(key.id) ^ (std::hash<std::string_view>{}(key.property)<<1);
        }
        std::size_t operator()(const Key& key) const noexcept {
            return (*this)(KeyView{key.id,key.property});
        }
    };
    struct KeyEqual {
        using is_transparent = void;
        bool operator()(const Key& a, const Key& b) const noexcept { return a == b; }
        bool operator()(KeyView a, const Key& b) const noexcept {
            return a.id == b.id && a.property == b.property;
        }
        bool operator()(const Key& a, KeyView b) const noexcept { return (*this)(b, a); }
    };
    struct State {
        std::array<float,4> value{}, velocity{}, start{}, target{};
        unsigned lanes = 0;
        bool isSpring = false;
        float elapsed = 0;
        std::uint64_t updated = 0, seen = 0;
    };
    std::unordered_map<Key,State,KeyHash,KeyEqual> states_;
    std::uint64_t frame_ = 0;
    float dt_ = 0;
    bool active_ = false;
};

template<class Method, class T>
T AnimationStore::animate(WidgetID id, std::string_view property, T target,
                          const typename Method::Config& config) {
    static_assert(detail::animatable<T>, "Animation supports float, ImVec2 and ImVec4");
    static_assert(std::is_same_v<Method,Spring> || std::is_same_v<Method,Tween>,
                  "Unsupported Aurelia animation method");
    if (!active_ || frame_ == 0) throw std::logic_error("Aurelia: beginFrame before animation");
    if (!id || property.empty()) throw std::invalid_argument("Aurelia: animation needs an ID and property");
    if (!detail::finite(target)) throw std::invalid_argument("Aurelia: animation target must be finite");
    constexpr bool spring = std::is_same_v<Method,Spring>;
    constexpr unsigned lanes = static_cast<unsigned>(detail::components<T>);
    if constexpr (spring) {
        if (!std::isfinite(config.stiffness) || config.stiffness <= 0 ||
            !std::isfinite(config.damping) || config.damping < 0)
            throw std::invalid_argument("Aurelia: invalid spring configuration");
    } else {
        if (!std::isfinite(config.duration) || config.duration <= 0)
            throw std::invalid_argument("Aurelia: tween duration must be positive");
    }
    auto it = states_.find(KeyView{id.value, property});
    if (it == states_.end())
        it = states_.try_emplace(Key{id.value,std::string(property)}).first;
    State& state = it->second;
    if (state.lanes != lanes || state.isSpring != spring) {
        state = {};
        state.lanes = lanes;
        state.isSpring = spring;
        for (unsigned i=0;i<lanes;++i) {
            state.value[i]=state.target[i]=state.start[i]=detail::getComponent(target,static_cast<int>(i));
        }
        state.updated = frame_;
    }
    state.seen = frame_;
    if constexpr (spring) {
        if (state.updated != frame_) {
            for (unsigned i=0;i<lanes;++i) {
                const float goal = detail::getComponent(target,static_cast<int>(i));
                if (state.value[i] != goal || state.velocity[i] != 0.0f)
                    detail::springStep(state.value[i],state.velocity[i],goal,
                                       config.stiffness,config.damping,dt_);
            }
            state.updated = frame_;
        }
    } else {
        bool targetChanged = false;
        for (unsigned i=0;i<lanes;++i)
            targetChanged |= state.target[i] != detail::getComponent(target,static_cast<int>(i));
        if (targetChanged) {
            state.start = state.value;
            state.elapsed = 0;
            for (unsigned i=0;i<lanes;++i)
                state.target[i] = detail::getComponent(target,static_cast<int>(i));
        }
        if (state.updated != frame_) {
            state.elapsed = (std::min)(config.duration,state.elapsed+dt_);
            const float weight = ease(config.easing,state.elapsed/config.duration);
            for (unsigned i=0;i<lanes;++i)
                state.value[i] = std::lerp(state.start[i],state.target[i],weight);
            state.updated = frame_;
        }
    }
    T result{};
    for (unsigned i=0;i<lanes;++i)
        detail::setComponent(result,static_cast<int>(i),state.value[i]);
    return result;
}
} // namespace Aurelia
