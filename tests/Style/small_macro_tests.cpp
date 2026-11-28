// Regression: some Windows SDK/RPC headers define `small` as `char`.
// The public Theme header must compile without asking clients to #undef it.
#include <Utils/types.hpp>
#ifdef small
#undef small
#endif
#define small char
#include <Aurelia/Style/theme.hpp>
#undef small

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>

int main() {
    Aurelia::Theme theme{};
    assert(theme.typography.smallText == 11.5f);
    assert(theme.typography.heading > theme.typography.smallText);
}
