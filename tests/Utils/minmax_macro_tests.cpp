// Regression: Win32 windows.h may define min/max function-like macros.
// Preload standard dependencies so this test isolates Aurelia's public geometry header.
#include <Utils/types.hpp>
#include <algorithm>
#include <cmath>
#include <string_view>

#ifdef min
#undef min
#endif
#ifdef max
#undef max
#endif
#define min(a, b) AURELIA_ERROR_UNEXPECTED_MIN_MACRO_EXPANSION
#define max(a, b) AURELIA_ERROR_UNEXPECTED_MAX_MACRO_EXPANSION

#include <Utils/geometry.hpp>

#undef min
#undef max

#include <cassert>

int main() {
    using namespace aurelia;
    const Rect first{{10.0f, 20.0f}, {100.0f, 90.0f}};
    const Rect second{{50.0f, 0.0f}, {120.0f, 60.0f}};
    const Rect overlap = intersect(first, second);
    assert(overlap.min.x == 50.0f && overlap.min.y == 20.0f);
    assert(overlap.max.x == 100.0f && overlap.max.y == 60.0f);
    assert(inset(first, 5.0f).min.x == 15.0f);
    assert(rightPx(first, 25.0f).min.x == 75.0f);
}
