#include <aurelia.hpp>

int main() {
    aurelia::AureliaContext ui;
    ui.initialize();
    ui.notify("Ready");
#ifdef AURELIA_TEST_SVG
    if (!ui.svg().load(R"(<svg viewBox="0 0 8 8"><circle cx="4" cy="4" r="3"/></svg>)")) return 1;
#endif
    return ui.ownsImGuiContext() && ui.notifications().entries().size() == 1 ? 0 : 1;
}
