#pragma once
#include <cstdint>
#include <type_traits>

namespace aurelia {
enum class Shape : std::uint32_t {
    None, Rect, FilledRect, Circle, FilledCircle, Triangle, FilledTriangle, Text
};
enum class ShapeModifier : std::uint32_t { Round = 1u << 0 };
// Reserved for the GPU-effects milestone. Requesting an effect now fails at compile time.
enum class FX : std::uint32_t { Blur = 1u << 0, Glow = 1u << 1, Shadow = 1u << 2 };

struct DrawSpec {
    Shape shape = Shape::None;
    std::uint32_t modifiers = 0;
    std::uint32_t effects = 0;
    constexpr bool operator==(const DrawSpec&) const = default;
};
constexpr DrawSpec operator|(Shape s, ShapeModifier m) noexcept {
    return {s, static_cast<std::uint32_t>(m), 0};
}
constexpr DrawSpec operator|(DrawSpec s, ShapeModifier m) noexcept {
    s.modifiers |= static_cast<std::uint32_t>(m); return s;
}
constexpr DrawSpec operator|(Shape s, FX effect) noexcept {
    return {s, 0, static_cast<std::uint32_t>(effect)};
}
constexpr DrawSpec operator|(DrawSpec s, FX effect) noexcept {
    s.effects |= static_cast<std::uint32_t>(effect); return s;
}
constexpr DrawSpec operator|(FX a, FX b) noexcept {
    return {Shape::None, 0, static_cast<std::uint32_t>(a)|static_cast<std::uint32_t>(b)};
}


namespace detail {
template<class T> inline constexpr bool alwaysFalse = false;
template<auto Spec> consteval DrawSpec normalize() {
    if constexpr (std::is_same_v<decltype(Spec), const Shape> ||
                  std::is_same_v<decltype(Spec), Shape>) return {Spec,0,0};
    else if constexpr (std::is_same_v<decltype(Spec), const DrawSpec> ||
                       std::is_same_v<decltype(Spec), DrawSpec>) return Spec;
    else if constexpr (std::is_same_v<decltype(Spec), const FX> ||
                       std::is_same_v<decltype(Spec), FX>) return {Shape::None,0,static_cast<std::uint32_t>(Spec)};
    else { static_assert(alwaysFalse<decltype(Spec)>, "Unsupported Aurelia Draw template specification"); return {}; }
}
} // namespace detail
} // namespace aurelia
