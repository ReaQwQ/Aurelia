// Regression: drawing Geometry must survive Win32-style min/max macros.
// Preload standard library dependencies to isolate Aurelia's own API tokens.
#include <Aurelia/widget.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <type_traits>
#include <string_view>
#ifdef min
#undef min
#endif
#ifdef max
#undef max
#endif
#define min(a,b) AURELIA_ERROR_UNEXPECTED_MIN_MACRO_EXPANSION
#define max(a,b) AURELIA_ERROR_UNEXPECTED_MAX_MACRO_EXPANSION
#include <Aurelia/Renderer/draw.hpp>
#undef min
#undef max

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
int main() {
    using namespace aurelia;
    const Rect bounds = detail::boundingRect(
        Triangle{{5.0f, 4.0f}, {20.0f, 6.0f}, {9.0f, 30.0f}});
    assert(bounds.min.x == 5.0f && bounds.min.y == 4.0f);
    assert(bounds.max.x == 20.0f && bounds.max.y == 30.0f);
}
