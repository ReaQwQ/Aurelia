#include <aurelia.hpp>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <iostream>
#include <stdexcept>
#include <type_traits>

using namespace aurelia;

namespace {
template<class F> bool throws(F&& f) {
    try { f(); } catch (const std::exception&) { return true; }
    return false;
}
Rect translated(ImVec2 origin, float l, float t, float r, float b) {
    return {{origin.x+l,origin.y+t},{origin.x+r,origin.y+b}};
}
} // namespace

int main() {
    static_assert(!std::is_convertible_v<WidgetID, ImGuiID>, "WidgetID must be strongly typed");
    static_assert(std::is_same_v<decltype(Draw<Shape::FilledRect>(
        "key", Rect{}, Fill{IM_COL32_WHITE})), Widget>);

    IMGUI_CHECKVERSION();
    ImGuiContext* imgui = ImGui::CreateContext();
    {
        auto& io = ImGui::GetIO();
        io.DisplaySize = {800,600};
        io.DeltaTime = 1.0f/60.0f;
        io.IniFilename = nullptr;
        io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
        AureliaContext ui(imgui);
        assert(GetContext() == nullptr);
        assert(throws([&] { (void)Draw<Shape::FilledRect>("early", Rect{{0,0},{20,20}}, Fill{IM_COL32_WHITE}); }));

        WidgetID firstId{};
        Rect row{};
        Rect disabledRect{};
        Rect underlyingRect{};
        for (int frame = 0; frame < 10; ++frame) {
            if (frame == 1) {
                io.AddMousePosEvent(row.min.x + 15.0f, row.min.y + 15.0f);
            } else if (frame == 2 || frame == 5 || frame == 8) {
                io.AddMouseButtonEvent(0, true);
            } else if (frame == 3 || frame == 6 || frame == 9) {
                io.AddMouseButtonEvent(0, false);
            } else if (frame == 4) {
                io.AddMousePosEvent(disabledRect.min.x+10.0f,disabledRect.min.y+10.0f);
            } else if (frame == 7) {
                io.AddMousePosEvent(underlyingRect.min.x+10.0f,underlyingRect.min.y+10.0f);
            }

            ImGui::NewFrame();
            ui.beginFrame();
            assert(GetContext() == &ui);
            ImGui::SetNextWindowPos({40,40}, ImGuiCond_Always);
            ImGui::SetNextWindowSize({500,400}, ImGuiCond_Always);
            const bool visible = ImGui::Begin("Interactive Draw QA", nullptr,
                ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove);
            assert(visible);
            const ImVec2 origin = ImGui::GetCursorScreenPos();
            row = translated(origin,30,30,230,70);
            const Rect control = translated(origin,195,40,225,60);
            disabledRect = translated(origin,30,90,180,120);
            underlyingRect = translated(origin,30,140,180,170);

            // Explicit HitArea is much larger than the visible switch.
            Widget hit = Draw<Shape::FilledRect | ShapeModifier::Round>(
                "Apply", control, Fill{IM_COL32_WHITE}, HitArea{row}, Rounded{6});
            assert(hit.isInteractive && !hit.isDisabled && hit.isVisible);
            assert(hit.hitBounds.width() == row.width() && hit.bounds.width() == control.width());
            assert(hit.contains({row.min.x+15,row.min.y+15}));
            assert(!contains(control,{row.min.x+15,row.min.y+15}));
            if (frame == 0) { firstId = hit.id; assert(firstId); }
            else assert(hit.id == firstId);
            if (frame == 1 || frame == 2) assert(hit.isHovered && !hit.isPressed);
            if (frame == 3) assert(hit.isPressed && "click should activate on release");
            if (frame == 4) assert(!hit.isHovered && !hit.isPressed);

            // Disabled items are registered, but cannot fire input events.
            Widget disabled = ui.Draw<Shape::FilledRect>(
                "Disabled", disabledRect, Fill{IM_COL32_WHITE}, Disabled{true});
            assert(disabled.id != hit.id && disabled.isDisabled && disabled.isInteractive);
            assert(!disabled.isPressed && !disabled.isHovered && !disabled.isHeld);

            // A visually overlaid noninteractive Draw does not steal clicks.
            Widget behind = Draw<Shape::FilledRect>(
                "Behind", underlyingRect, Fill{IM_COL32_WHITE});
            Widget overlay = Draw<Shape::FilledRect>(
                "Overlay", underlyingRect, Fill{IM_COL32_WHITE,0.25f}, Interactive{false});
            assert(overlay.id != behind.id && !overlay.isInteractive);
            assert(!overlay.isPressed && !overlay.isHovered && !overlay.isHeld && !overlay.isFocused);
            if (frame == 9) assert(behind.isPressed && "non-interactive overlay stole input");

            // Duplicate keys are rejected, but nesting an ImGui ID scope is legal.
            if (frame == 0) {
                assert(throws([&] { (void)Draw<Shape::FilledRect>(
                    "Apply", control, Fill{IM_COL32_WHITE}); }));
                ImGui::PushID("scope");
                Widget scoped = Draw<Shape::FilledRect>(
                    "Apply", translated(origin,250,20,285,50), Fill{IM_COL32_WHITE});
                assert(scoped.id != hit.id);
                ImGui::PopID();
                assert(throws([&] { (void)Draw<Shape::FilledRect>(
                    "", control, Fill{IM_COL32_WHITE}); }));
            }

            // Clipped geometry is not visible. ImGui controls item hover as well.
            ImGui::PushClipRect({origin.x+320,origin.y+200},
                                {origin.x+390,origin.y+240},true);
            Widget clipped = Draw<Shape::FilledRect>(
                "Clipped", translated(origin,335,260,365,280), Fill{IM_COL32_WHITE});
            assert(!clipped.isVisible && !clipped.isHovered && !clipped.isPressed);
            ImGui::PopClipRect();
            ImGui::End();
            ui.endFrame();
            assert(GetContext() == nullptr);
            ImGui::Render();
            const ImDrawData* data = ImGui::GetDrawData();
            assert(data && data->Valid && data->TotalVtxCount > 0);
        }
    }
    ImGui::DestroyContext(imgui);
    std::cout << "Aurelia keyed Draw / Widget smoke passed (10 frames)\n";
}
