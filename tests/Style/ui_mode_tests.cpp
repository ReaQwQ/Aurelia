#include <Aurelia/Style/ui_mode.hpp>
#include <stdexcept>
#include <iostream>
int main() {
    using namespace aurelia;
    const auto modern=makeModeTheme(UIMode::Modern), classic=makeModeTheme(UIMode::Classic);
    if (modern.metrics.rounding <= classic.metrics.rounding ||
        modern.colors.panel==classic.colors.panel || modern.motion.enabled!=classic.motion.enabled)
        throw std::runtime_error("UI mode theme contract broken");
    std::cout << "Modern and Classic theme presets differ without changing motion policy\n";
}
