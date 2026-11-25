#include <aurelia.hpp>
#include <iostream>
#include <stdexcept>
#include <string>

using namespace aurelia;
namespace {
void check(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}
template<class Fn> void duplicateMustFail(Fn&& fn) {
    try { fn(); } catch (const std::logic_error&) { return; }
    throw std::runtime_error("Duplicate widget ID was accepted");
}
}
int main() {
    IMGUI_CHECKVERSION();
    auto* imgui = ImGui::CreateContext();
    {
        auto& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.DisplaySize = {800, 600};
        io.DeltaTime = 1.0f / 60.0f;
        io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
        AureliaContext ui(imgui);
        const Rect a{{120.0f, 130.0f}, {180.0f, 170.0f}};
        for (int frame = 0; frame < 3; ++frame) {
            ImGui::NewFrame();
            ui.beginFrame();
            ImGui::SetNextWindowPos({40,40}, ImGuiCond_Always);
            ImGui::SetNextWindowSize({500,400}, ImGuiCond_Always);
            ImGui::Begin("Interaction integration", nullptr, ImGuiWindowFlags_NoSavedSettings);
            check(ui.beginPanel("Host", {400,250}), "host panel missing");
            bool enabled = false;
            if (frame == 0) {
                (void)ui.button("Shared");
                duplicateMustFail([&] { (void)Draw<Shape::FilledRect>("Shared", a, Fill{IM_COL32_WHITE}); });
                // Failed duplicate lookup must not poison an unrelated widget.
                auto other = Draw<Shape::FilledRect>("Unique", a, Fill{IM_COL32_WHITE});
                check(bool(other.id), "unrelated ID poisoned after duplicate");
            } else if (frame == 1) {
                (void)Draw<Shape::FilledRect>("Shared", a, Fill{IM_COL32_WHITE});
                duplicateMustFail([&] { (void)ui.toggle("Shared", &enabled); });
                check(!enabled, "duplicate operation unexpectedly mutated toggle");
                // A new ID scope is a separate item even with the same textual key.
                ImGui::PushID("nested");
                auto scoped = Draw<Shape::FilledRect>("Shared", a, Fill{IM_COL32_WHITE});
                check(bool(scoped.id), "scoped ID was rejected");
                ImGui::PopID();
            } else {
                (void)ui.selectionRow("Shared", false);
                duplicateMustFail([&] { (void)Draw<Shape::FilledRect>("Shared", a, Fill{IM_COL32_WHITE}, Interactive{false}); });
                // Bad arguments should fail before registering an ID, allowing retry.
                bool rejected = false;
                try { (void)Draw<Shape::FilledRect>("Retry", a, Fill{IM_COL32_WHITE}, HitArea{Rect{a.max,a.min}}); }
                catch (const std::invalid_argument&) { rejected = true; }
                check(rejected, "invalid HitArea accepted");
                auto retry = Draw<Shape::FilledRect>("Retry", a, Fill{IM_COL32_WHITE});
                check(bool(retry.id), "validation poisoned the ID registry");
            }
            ui.endPanel();
            ImGui::End();
            ui.endFrame();
            ImGui::Render();
            check(ImGui::GetDrawData()->Valid, "invalid ImGui draw data");
        }
    }
    ImGui::DestroyContext(imgui);
    std::cout << "Interaction shared-path regression QA passed (3 frames)\n";
}
