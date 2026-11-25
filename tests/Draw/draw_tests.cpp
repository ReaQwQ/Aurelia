#include <aurelia.hpp>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace aurelia;
static bool near(float a, float b) { return std::abs(a-b) < 1e-5f; }
template<class F> bool throws(F&& f) { try { f(); } catch (const std::exception&) { return true; } return false; }

int main() {
    assert(!aurelia::contains(aurelia::Circle{{0,0},1e30f},{2e30f,0}));
    const aurelia::Triangle triangle{{0,0},{1e30f,0},{0,1e30f}};
    assert(!aurelia::contains(triangle,{9e29f,9e29f}));
    assert(aurelia::contains(triangle,{1e29f,1e29f}));

    constexpr auto rounded = Shape::FilledRect | ShapeModifier::Round;
    constexpr auto effects = Shape::FilledRect | FX::Blur | FX::Glow;
    static_assert(rounded.shape == Shape::FilledRect);
    static_assert(rounded.modifiers == static_cast<std::uint32_t>(ShapeModifier::Round));
    static_assert(effects.effects == (static_cast<std::uint32_t>(FX::Blur) | static_cast<std::uint32_t>(FX::Glow)));
    Rect rect{{10,20},{110,60}};
    assert(contains(rect,{10,20}));
    assert(!contains(rect,{110,60}));
    assert(!contains(rect,{9,30}));
    assert(contains(Circle{{10,10},5},{13,14}));
    assert(!contains(Circle{{10,10},5},{16,10}));
    assert(contains(Triangle{{0,0},{10,0},{0,10}},{2,2}));
    assert(!contains(Triangle{{0,0},{10,0},{0,10}},{8,8}));
    assert(!contains(Triangle{{0,0},{0,0},{0,0}},{0,0}));
    const Rect clipped = intersect(rect,{{100,0},{200,50}});
    assert(near(clipped.min.x,100) && near(clipped.max.x,110));
    assert(near(clipped.min.y,20) && near(clipped.max.y,50));
    assert(near(rightPx(rect,30).min.x,80));
    assert(near(inset(rect,5).min.y,25));
    assert(near(expanded(rect,5).min.x,5));

    IMGUI_CHECKVERSION();
    ImGuiContext* imgui = ImGui::CreateContext();
    {
        auto& io = ImGui::GetIO();
        io.DisplaySize = {800,600}; io.DeltaTime = 1.0f/60.0f;
        io.IniFilename = nullptr;
        io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
        AureliaContext ui(imgui);
        assert(throws([&] { Draw<Shape::FilledRect>(rect,Fill{IM_COL32_WHITE}); }));
        ImGui::NewFrame(); ui.beginFrame();
        // Draw in screen coordinates inside the window clip.
        ImGui::SetNextWindowPos({40.0f, 40.0f}, ImGuiCond_Always);
        ImGui::SetNextWindowSize({400.0f, 300.0f}, ImGuiCond_Always);
        const bool visible = ImGui::Begin("Draw QA", nullptr,
            ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove);
        assert(visible);
        const ImVec2 origin = ImGui::GetCursorScreenPos();
        const auto at = [&](float x, float y) {
            return ImVec2{origin.x + x, origin.y + y};
        };
        const Rect drawRect{at(10,10), at(110,50)};
        ImDrawList* list = ImGui::GetWindowDrawList();
        const int verticesBefore = list->VtxBuffer.Size;
        Draw<Shape::Rect>(drawRect,Stroke{1.0f,IM_COL32_WHITE});
        Draw<Shape::FilledRect | ShapeModifier::Round>(drawRect,Fill{IM_COL32_WHITE,0.75f},Rounded{7.0f});
        Draw<Shape::Circle>(Circle{at(140,30),10},Stroke{2.0f,IM_COL32_WHITE});
        Draw<Shape::FilledCircle>(Circle{at(160,30),8},Fill{IM_COL32_WHITE});
        Draw<Shape::Triangle>(Triangle{at(10,80),at(50,80),at(30,110)},Stroke{1.0f,IM_COL32_WHITE});
        Draw<Shape::FilledTriangle>(Triangle{at(60,80),at(100,80),at(80,110)},Fill{IM_COL32_WHITE});
        Draw<Shape::Text>(TextGeometry{at(10,130),"hello"},Fill{IM_COL32_WHITE});
        assert(list->VtxBuffer.Size > verticesBefore && "Draw produced no vertices inside the window");
        // Decorative Draw does not tell ImGui about the item's layout extent.
        ImGui::Dummy({260.0f, 170.0f});
        assert(throws([&] { Draw<Shape::Rect>(rect,Stroke{0.0f,IM_COL32_WHITE}); }));
        assert(throws([&] { Draw<Shape::FilledRect>(rect,Fill{IM_COL32_WHITE,2.0f}); }));
        assert(throws([&] { Draw<Shape::FilledRect | ShapeModifier::Round>(rect,Fill{IM_COL32_WHITE},Rounded{-1.0f}); }));
        ImGui::End(); ui.endFrame(); ImGui::Render();
        assert(ImGui::GetDrawData() != nullptr && ImGui::GetDrawData()->Valid);
        assert(ImGui::GetDrawData()->TotalVtxCount > 0);
    }
    ImGui::DestroyContext(imgui);
    std::cout << "Aurelia geometry/draw tests passed\n";
}
