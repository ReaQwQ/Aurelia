#include <Aurelia/context.hpp>

namespace aurelia {

Widget RegisterDrawWidget(const char* key, Rect bounds, Rect hitBounds,
                          bool interactive, bool disabled) {
    auto* context = GetContext();
    if (!context)
        throw std::logic_error("Aurelia: interactive Draw requires an active frame");
    return context->registerDrawWidget(key, bounds, hitBounds, interactive, disabled);
}

ImDrawList& GetCurrentDrawList() {
    auto* context = GetContext();
    if (!context)
        throw std::logic_error("Aurelia: Draw requires an active frame");
    return context->drawList();
}

} // namespace aurelia
