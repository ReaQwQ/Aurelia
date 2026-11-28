#pragma once
#include <Utils/types.hpp>
#include <algorithm>
#include <cmath>
#include <string_view>

namespace Aurelia {

// All geometry uses screen-space pixels, matching ImDrawList and ImGui cursor positions.
struct Circle { ImVec2 center{}; float radius = 0.0f; };
struct Triangle { ImVec2 a{}, b{}, c{}; };
struct TextGeometry { ImVec2 position{}; std::string_view value{}; };

[[nodiscard]] inline bool contains(Rect r, ImVec2 p) noexcept {
    return p.x >= r.min.x && p.y >= r.min.y && p.x < r.max.x && p.y < r.max.y;
}
[[nodiscard]] inline bool contains(Circle c, ImVec2 p) noexcept {
    const double x = double(p.x) - c.center.x, y = double(p.y) - c.center.y;
    return std::isfinite(c.radius) && c.radius >= 0.0f && x*x + y*y <= double(c.radius)*c.radius;
}
[[nodiscard]] inline bool contains(Triangle t, ImVec2 p) noexcept {
    const auto cross = [](ImVec2 a, ImVec2 b, ImVec2 v) {
        return (double(b.x)-a.x)*(double(v.y)-a.y) - (double(b.y)-a.y)*(double(v.x)-a.x);
    };
    const double a = cross(t.a,t.b,p), b = cross(t.b,t.c,p), c = cross(t.c,t.a,p);
    const double area = cross(t.a,t.b,t.c);
    if (!std::isfinite(a) || !std::isfinite(b) || !std::isfinite(c) ||
        !std::isfinite(area) || std::abs(area) <= 1e-6) return false;
    return !(a < 0 || b < 0 || c < 0) || !(a > 0 || b > 0 || c > 0);
}
[[nodiscard]] inline Rect intersect(Rect a, Rect b) noexcept {
    const ImVec2 min{(std::max)(a.min.x,b.min.x), (std::max)(a.min.y,b.min.y)};
    return {min, {(std::max)(min.x,(std::min)(a.max.x,b.max.x)),
                  (std::max)(min.y,(std::min)(a.max.y,b.max.y))}};
}
[[nodiscard]] inline Rect inset(Rect r, float amount) noexcept {
    const float x = (std::min)((std::max)(0.0f,amount),(std::max)(0.0f,r.width())*0.5f);
    const float y = (std::min)((std::max)(0.0f,amount),(std::max)(0.0f,r.height())*0.5f);
    return {{r.min.x+x,r.min.y+y},{r.max.x-x,r.max.y-y}};
}
[[nodiscard]] inline Rect expanded(Rect r, float amount) noexcept {
    return {{r.min.x-amount,r.min.y-amount},{r.max.x+amount,r.max.y+amount}};
}
[[nodiscard]] inline Rect rightPx(Rect r, float width) noexcept {
    r.min.x = (std::max)(r.min.x,r.max.x-(std::max)(0.0f,width)); return r;
}
} // namespace Aurelia

namespace Aurelia::Utils {
using ::Aurelia::Rect;
using ::Aurelia::contains;
using ::Aurelia::Circle;
using ::Aurelia::Triangle;
using ::Aurelia::TextGeometry;
using ::Aurelia::intersect;
using ::Aurelia::inset;
using ::Aurelia::expanded;
using ::Aurelia::rightPx;
}
