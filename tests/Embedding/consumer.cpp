#include <aurelia.hpp>

int main() {
    aurelia::AureliaContext ui;
    ui.initialize();
    ui.notify("Ready");
    return ui.ownsImGuiContext() && ui.notifications().entries().size() == 1 ? 0 : 1;
}
