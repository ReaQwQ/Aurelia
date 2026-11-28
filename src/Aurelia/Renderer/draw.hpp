#pragma once
#include <Aurelia/widget.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <type_traits>

namespace aurelia {
struct Fill { ImU32 color; float opacity = 1.0f; };
struct Stroke { float thickness = 1.0f; ImU32 color = 0; float opacity = 1.0f; };
struct Rounded { float radius = 0.0f; };

} // namespace aurelia

namespace aurelia {
enum class Shape : std::uint32_t {
    None, Rect, FilledRect, Circle, FilledCircle, Triangle, FilledTriangle, Text
};
enum class ShapeModifier : std::uint32_t { Round = 1u << 0 };
// Draw rejects effect modifiers at compile time.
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

namespace aurelia {

namespace detail {
[[nodiscard]] inline ImU32 opacity(ImU32 color, float alpha) {
    if (!std::isfinite(alpha) || alpha < 0.0f || alpha > 1.0f)
        throw std::invalid_argument("Aurelia: opacity must be in [0,1]");
    const unsigned a = (color >> IM_COL32_A_SHIFT) & 0xffu;
    return (color & ~(0xffu << IM_COL32_A_SHIFT)) |
           (static_cast<ImU32>(a * alpha + 0.5f) << IM_COL32_A_SHIFT);
}
inline void validate(float amount, const char* label, bool allowZero = true) {
    if (!std::isfinite(amount) || amount < 0.0f || (!allowZero && amount == 0.0f))
        throw std::invalid_argument(label);
}
inline void validateRect(Rect r) {
    if (!std::isfinite(r.min.x) || !std::isfinite(r.min.y) ||
        !std::isfinite(r.max.x) || !std::isfinite(r.max.y) ||
        !std::isfinite(r.width()) || !std::isfinite(r.height()) || r.width() < 0 || r.height() < 0)
        throw std::invalid_argument("Aurelia: invalid rectangle");
}
} // namespace detail

// Unkeyed drawing skips ImGui item registration.
template<auto Spec, typename Geometry, typename Paint, typename... Extras>
void DrawTo(ImDrawList& list, const Geometry& geometry, Paint paint, Extras... extras) {
    constexpr DrawSpec spec = detail::normalize<Spec>();
    constexpr bool rounded = (spec.modifiers & static_cast<std::uint32_t>(ShapeModifier::Round)) != 0;
    static_assert((spec.modifiers & ~static_cast<std::uint32_t>(ShapeModifier::Round)) == 0,
                  "Unknown Aurelia ShapeModifier");
    static_assert(spec.effects == 0, "Aurelia FX requires an effect backend (not implemented yet)");
    static_assert(spec.shape != Shape::None, "Draw needs a Shape; FX-only Draw is not implemented yet");
    static_assert(!rounded || spec.shape == Shape::Rect || spec.shape == Shape::FilledRect,
                  "Round is supported only for rectangular shapes");
    static_assert((rounded && sizeof...(Extras)==1 && (std::is_same_v<Extras,Rounded> && ...)) ||
                  (!rounded && sizeof...(Extras)==0),
                  "Round requires exactly one Rounded{radius}; other shapes take no Rounded option");
    static_assert(std::is_same_v<Paint, Fill> || std::is_same_v<Paint, Stroke>,
                  "Draw requires Fill or Stroke");
    constexpr bool filled = spec.shape == Shape::FilledRect || spec.shape == Shape::FilledCircle ||
                            spec.shape == Shape::FilledTriangle || spec.shape == Shape::Text;
    static_assert(filled ? std::is_same_v<Paint,Fill> : std::is_same_v<Paint,Stroke>,
                  "Filled shapes/Text require Fill; outlines require Stroke");
    constexpr bool rect = spec.shape == Shape::Rect || spec.shape == Shape::FilledRect;
    constexpr bool circle = spec.shape == Shape::Circle || spec.shape == Shape::FilledCircle;
    constexpr bool triangle = spec.shape == Shape::Triangle || spec.shape == Shape::FilledTriangle;
    static_assert((rect && std::is_same_v<Geometry,Rect>) ||
                  (circle && std::is_same_v<Geometry,Circle>) ||
                  (triangle && std::is_same_v<Geometry,Triangle>) ||
                  (spec.shape == Shape::Text && std::is_same_v<Geometry,TextGeometry>),
                  "Geometry does not match the requested Shape");
    float radius = 0.0f;
    if constexpr (rounded) { ((radius = extras.radius), ...); detail::validate(radius,"Aurelia: invalid corner radius"); }
    const ImU32 color = detail::opacity(paint.color,paint.opacity);
    if constexpr (std::is_same_v<Paint,Stroke>) detail::validate(paint.thickness,"Aurelia: invalid stroke thickness",false);
    if constexpr (rect) {
        detail::validateRect(geometry);
        if constexpr (filled) list.AddRectFilled(geometry.min,geometry.max,color,radius);
        else list.AddRect(geometry.min,geometry.max,color,radius,paint.thickness,ImDrawFlags_None);
    } else if constexpr (circle) {
        if (!std::isfinite(geometry.center.x) || !std::isfinite(geometry.center.y))
            throw std::invalid_argument("Aurelia: invalid circle center");
        detail::validate(geometry.radius,"Aurelia: invalid circle radius");
        if constexpr (filled) list.AddCircleFilled(geometry.center,geometry.radius,color);
        else list.AddCircle(geometry.center,geometry.radius,color,0,paint.thickness);
    } else if constexpr (triangle) {
        if (!std::isfinite(geometry.a.x) || !std::isfinite(geometry.a.y) ||
            !std::isfinite(geometry.b.x) || !std::isfinite(geometry.b.y) ||
            !std::isfinite(geometry.c.x) || !std::isfinite(geometry.c.y))
            throw std::invalid_argument("Aurelia: invalid triangle");
        if constexpr (filled) list.AddTriangleFilled(geometry.a,geometry.b,geometry.c,color);
        else list.AddTriangle(geometry.a,geometry.b,geometry.c,color,paint.thickness);
    } else if constexpr (spec.shape == Shape::Text) {
        if (!std::isfinite(geometry.position.x) || !std::isfinite(geometry.position.y))
            throw std::invalid_argument("Aurelia: invalid text position");
        if (!geometry.value.empty()) {
            const char* begin = geometry.value.data();
            list.AddText(geometry.position,color,begin,begin + geometry.value.size());
        }
    }
}

// Uses the AureliaContext active between beginFrame/endFrame. Calls without one throw.
ImDrawList& GetCurrentDrawList();
template<auto Spec, typename Geometry, typename Paint, typename... Extras>
    requires (std::is_same_v<Geometry,Rect> || std::is_same_v<Geometry,Circle> ||
              std::is_same_v<Geometry,Triangle> || std::is_same_v<Geometry,TextGeometry>)
void Draw(const Geometry& geometry, Paint paint, Extras... extras) {
    DrawTo<Spec>(GetCurrentDrawList(),geometry,paint,extras...);
}

// Interaction is implemented by the currently active AureliaContext. Kept out of
// Painter and DrawTo so replacing painters cannot change input behavior.
Widget RegisterDrawWidget(const char* key, Rect bounds, Rect hitBounds,
                          bool interactive, bool disabled);

namespace detail {
template<class T> inline constexpr bool interactiveOption =
    std::is_same_v<T, Rounded> || std::is_same_v<T, Interactive> ||
    std::is_same_v<T, Disabled> || std::is_same_v<T, HitArea>;
template<class T, class... Options>
inline constexpr unsigned optionCount = (0u + ... + static_cast<unsigned>(std::is_same_v<T, Options>));

[[nodiscard]] inline Rect boundingRect(Rect r) { return r; }
[[nodiscard]] inline Rect boundingRect(Circle c) {
    return {{c.center.x - c.radius, c.center.y - c.radius},
            {c.center.x + c.radius, c.center.y + c.radius}};
}
[[nodiscard]] inline Rect boundingRect(Triangle t) {
    return {{(std::min)({t.a.x,t.b.x,t.c.x}), (std::min)({t.a.y,t.b.y,t.c.y})},
            {(std::max)({t.a.x,t.b.x,t.c.x}), (std::max)({t.a.y,t.b.y,t.c.y})}};
}
} // namespace detail

// Keyed Draw: registers one ImGui interaction item and returns its per-frame
// state. Hit testing uses the AABB by default, not a pixel-perfect circle/path.
// Text is decorative-only until text measurement/hit geometry is specified.
template<auto Spec, typename Geometry, typename Paint, typename... Options>
[[nodiscard]] Widget Draw(const char* key, const Geometry& geometry, Paint paint, Options... options) {
    constexpr DrawSpec spec = detail::normalize<Spec>();
    constexpr bool rounded = (spec.modifiers & static_cast<std::uint32_t>(ShapeModifier::Round)) != 0;
    static_assert(std::is_same_v<Geometry,Rect> || std::is_same_v<Geometry,Circle> ||
                  std::is_same_v<Geometry,Triangle>,
                  "Interactive Draw supports Rect, Circle and Triangle (not Text)");
    static_assert((detail::interactiveOption<Options> && ...), "Unknown interactive Draw option");
    static_assert(detail::optionCount<Rounded, Options...> == (rounded ? 1u : 0u),
                  "Round requires exactly one Rounded option");
    static_assert(detail::optionCount<Interactive, Options...> <= 1 &&
                  detail::optionCount<Disabled, Options...> <= 1 &&
                  detail::optionCount<HitArea, Options...> <= 1,
                  "Interactive, Disabled and HitArea may each appear only once");
    static_assert(spec.effects == 0, "Aurelia FX backend is not implemented yet");
    constexpr bool filled = spec.shape == Shape::FilledRect || spec.shape == Shape::FilledCircle ||
                            spec.shape == Shape::FilledTriangle;
    static_assert(spec.shape != Shape::None && spec.shape != Shape::Text,
                  "An interactive Draw requires a supported geometric Shape");
    static_assert(filled ? std::is_same_v<Paint,Fill> : std::is_same_v<Paint,Stroke>,
                  "Paint must match filled/outline shape");
    static_assert(((spec.shape == Shape::Rect || spec.shape == Shape::FilledRect) &&
                    std::is_same_v<Geometry,Rect>) ||
                  ((spec.shape == Shape::Circle || spec.shape == Shape::FilledCircle) &&
                    std::is_same_v<Geometry,Circle>) ||
                  ((spec.shape == Shape::Triangle || spec.shape == Shape::FilledTriangle) &&
                    std::is_same_v<Geometry,Triangle>), "Shape and Geometry mismatch");

    bool interactive = true;
    bool disabled = false;
    Rect bounds = detail::boundingRect(geometry);
    Rect hit = bounds;
    float radius = 0.0f;
    [[maybe_unused]] auto readOption = [&](auto option) {
        using O = decltype(option);
        if constexpr (std::is_same_v<O, Interactive>) interactive = option.enabled;
        else if constexpr (std::is_same_v<O, Disabled>) disabled = option.enabled;
        else if constexpr (std::is_same_v<O, HitArea>) hit = option.bounds;
        else if constexpr (std::is_same_v<O, Rounded>) radius = option.radius;
    };
    (readOption(options), ...);
    // Reject invalid geometry before registering a clickable item.
    if constexpr (std::is_same_v<Geometry,Circle>) {
        if (!std::isfinite(geometry.center.x) || !std::isfinite(geometry.center.y))
            throw std::invalid_argument("Aurelia: invalid circle center");
        detail::validate(geometry.radius, "Aurelia: invalid circle radius");
    } else if constexpr (std::is_same_v<Geometry,Triangle>) {
        if (!std::isfinite(geometry.a.x) || !std::isfinite(geometry.a.y) ||
            !std::isfinite(geometry.b.x) || !std::isfinite(geometry.b.y) ||
            !std::isfinite(geometry.c.x) || !std::isfinite(geometry.c.y))
            throw std::invalid_argument("Aurelia: invalid triangle");
    }
    detail::validateRect(bounds);
    detail::validateRect(hit);
    if (hit.width() <= 0.0f || hit.height() <= 0.0f)
        throw std::invalid_argument("Aurelia: interactive Draw needs a nonempty HitArea");
    if constexpr (rounded) detail::validate(radius, "Aurelia: invalid corner radius");
    (void)detail::opacity(paint.color, paint.opacity);
    if constexpr (std::is_same_v<Paint, Stroke>)
        detail::validate(paint.thickness, "Aurelia: invalid stroke thickness", false);

    Widget widget = RegisterDrawWidget(key, bounds, hit, interactive, disabled);
    // Preserve a single registration even when multiple shapes form a widget:
    // this draw call is the sole interactive item; decorators use unkeyed Draw.
    if constexpr (rounded) DrawTo<Spec>(GetCurrentDrawList(), geometry, paint, Rounded{radius});
    else DrawTo<Spec>(GetCurrentDrawList(), geometry, paint);
    return widget;
}
} // namespace aurelia

namespace Aurelia = aurelia;
