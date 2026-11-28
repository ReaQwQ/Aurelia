#pragma once
#include <Aurelia/Style/theme.hpp>
#include <Utils/geometry.hpp>

namespace Aurelia {
class AureliaContext;

// Lightweight draw helpers use an existing frame and create no interactive items.
void skeleton(AureliaContext&, Rect, bool shimmer = true);
float animatedNumber(AureliaContext&, WidgetID, float value, int decimals = 0,
                     TweenConfig = {0.24f,Easing::OutCubic}, FontRole = FontRole::Title);

// Geometry and typography follow the target theme's values throughout.
[[nodiscard]] Theme transitionTheme(const Theme& from, const Theme& to, float progress);
}


namespace Aurelia::Style {
using ::Aurelia::skeleton;
using ::Aurelia::animatedNumber;
using ::Aurelia::transitionTheme;
}
