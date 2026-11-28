#include <aurelia.hpp>
#ifdef NDEBUG
#undef NDEBUG // Keep test assertions enabled in Release configurations.
#endif
#include <cassert>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {
bool near(float a, float b) { return std::abs(a - b) < 0.0001f; }

template<typename Func>
bool throws(Func f) {
    try { f(); } catch (const std::exception&) { return true; }
    return false;
}

void layoutTests() {
    Aurelia::LayoutSystem layout;
    assert(throws([&] { (void)layout.allocate(10); }));
    layout.push({{10, 20}, {210, 220}}, {10, 12}, 7);
    assert(near(layout.availableWidth(), 180));
    assert(near(layout.remainingHeight(), 176));
    const auto a = layout.allocate(30);
    assert(near(a.min.x, 20) && near(a.min.y, 32));
    assert(near(a.max.x, 200) && near(a.max.y, 62));
    assert(near(layout.remainingHeight(), 139));
    const auto b = layout.allocate(40);
    assert(near(b.min.y, 69) && near(b.max.y, 109));
    assert(near(layout.remainingHeight(), 92));
    layout.push({{30, 80}, {100, 130}}, {5, 5}, 4);
    const auto nested = layout.allocate(10);
    assert(near(nested.min.x, 35) && near(nested.min.y, 85));
    layout.pop();
    const auto c = layout.allocate(10);
    assert(near(c.min.y, 116));
    layout.pop();
    assert(throws([&] { layout.pop(); }));
    assert(throws([&] { layout.push({{20, 20}, {10, 30}}, {0, 0}, 0); }));
}

void registryAndContextTests() {
    ImGuiContext* imgui = ImGui::CreateContext();
    {
        Aurelia::AureliaContext ui(imgui);
        assert(static_cast<bool>(ui.renderers().button));
        assert(static_cast<bool>(ui.renderers().toggle));
        assert(static_cast<bool>(ui.renderers().panel));
        assert(static_cast<bool>(ui.renderers().text));
        assert(static_cast<bool>(ui.renderers().selection));
        assert(static_cast<bool>(ui.renderers().window));
        assert(throws([&] { ui.endFrame(); }));
        assert(throws([&] { ui.setScale(0.0f); }));
        ui.setScale(1.5f);
        assert(near(ui.scale(), 1.5f));
        bool buttonUsed = false;
        Aurelia::RendererRegistry custom;
        custom.button = [&](Aurelia::PaintContext&, const Aurelia::ButtonPaintData&) {
            buttonUsed = true;
        };
        ui.overrideRenderers(custom);
        assert(static_cast<bool>(ui.renderers().toggle)); // untouched slot kept
        assert(static_cast<bool>(ui.renderers().button));
        ui.setRenderers({}); // reset to defaults, all slots remain valid
        assert(static_cast<bool>(ui.renderers().toggle));
        assert(static_cast<bool>(ui.renderers().button));
        ui.beginFrame();
        assert(throws([&] { ui.beginFrame(); }));
        assert(throws([&] { (void)ui.button("Outside Panel"); }));
        ui.endFrame();
        (void)buttonUsed;
    }
    ImGui::DestroyContext(imgui);
}
} // namespace

int main() {
    layoutTests();
    registryAndContextTests();
    std::cout << "Aurelia tests passed\n";
}
