#pragma once
#include <imgui.h>

namespace aurelia {
struct Fill { ImU32 color; float opacity = 1.0f; };
struct Stroke { float thickness = 1.0f; ImU32 color = 0; float opacity = 1.0f; };
struct Rounded { float radius = 0.0f; };

} // namespace aurelia
