#include <aurelia.hpp>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {

void check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

struct Capture {
    int panels = 0;
    int headings = 0;
    int toggles = 0;
    int buttons = 0;
    int selections = 0;
    float toggleProgress = 0;
    float selectedProgress = 0;
    aurelia::Rect panel{};
    aurelia::Rect toggle{};
    aurelia::Rect control{};
    aurelia::WidgetId toggleId = 0;
    aurelia::WidgetId buttonId = 0;
    aurelia::WidgetId panelId = 0;
    bool drawnToggleValue = false;
};

void checkRect(const aurelia::Rect& rect, const char* message) {
    check(std::isfinite(rect.min.x) && std::isfinite(rect.max.x) &&
          std::isfinite(rect.min.y) && std::isfinite(rect.max.y) &&
          rect.width() > 0.0f && rect.height() > 0.0f, message);
}

void runSmoke() {
    IMGUI_CHECKVERSION();
    ImGuiContext* context = ImGui::CreateContext();
    check(context != nullptr, "Could not create ImGui context");

    {
        ImGuiIO& io = ImGui::GetIO();
        io.DisplaySize = {800, 600};
        io.DeltaTime = 1.0f / 60.0f;
        io.IniFilename = nullptr;
        // Simulate a current renderer backend for the dynamic font atlas. This
        // test checks draw-data generation only; no GPU textures are uploaded.
        io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;

        aurelia::AureliaContext ui(context);
        const aurelia::RendererRegistry defaults = ui.renderers();
        Capture captured{};
        bool vsync = false;
        bool lastPressed = false;

        aurelia::RendererRegistry intercept{};
        intercept.panel = [&](aurelia::PaintContext& paint, const aurelia::PanelPaintData& data) {
            ++captured.panels;
            captured.panel = data.bounds;
            captured.panelId = data.id;
            defaults.panel(paint, data);
        };
        intercept.text = [&](aurelia::PaintContext& paint, const aurelia::TextPaintData& data) {
            ++captured.headings;
            defaults.text(paint, data);
        };
        intercept.toggle = [&](aurelia::PaintContext& paint, const aurelia::TogglePaintData& data) {
            ++captured.toggles;
            captured.toggle = data.bounds;
            captured.control = data.controlBounds;
            captured.toggleId = data.id;
            captured.drawnToggleValue = data.value;
            captured.toggleProgress = data.toggleProgress;
            defaults.toggle(paint, data);
        };
        intercept.button = [&](aurelia::PaintContext& paint, const aurelia::ButtonPaintData& data) {
            ++captured.buttons;
            captured.buttonId = data.id;
            defaults.button(paint, data);
        };
        intercept.selection = [&](aurelia::PaintContext& paint, const aurelia::SelectionPaintData& data) {
            ++captured.selections;
            captured.selectedProgress = data.selectedProgress;
            defaults.selection(paint, data);
        };
        ui.overrideRenderers(intercept);

        // Baseline frame produces real ImDrawList output; subsequent frames
        // drive a complete mouse move -> down -> up -> steady sequence.
        aurelia::Rect firstToggle{};
        aurelia::WidgetId firstId = 0;
        for (int frame = 0; frame != 5; ++frame) {
            if (frame == 1) {
                io.AddMousePosEvent((firstToggle.min.x + firstToggle.max.x) * 0.5f,
                                    (firstToggle.min.y + firstToggle.max.y) * 0.5f);
            } else if (frame == 2) {
                io.AddMouseButtonEvent(0, true);
            } else if (frame == 3) {
                io.AddMouseButtonEvent(0, false);
            }

            captured = {};
            ImGui::NewFrame();
            ui.beginFrame();
            ImGui::SetNextWindowPos({40.0f, 40.0f}, ImGuiCond_Always);
            ImGui::SetNextWindowSize({500.0f, 400.0f}, ImGuiCond_Always);
            check(ImGui::Begin("Aurelia smoke", nullptr,
                               ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove),
                  "Host window is unexpectedly clipped");
            const bool panelVisible = ui.beginPanel("Settings", {400.0f, 260.0f});
            check(panelVisible, "Smoke panel should be visible");
            ui.text("Settings", aurelia::FontRole::Heading);
            lastPressed = ui.toggle("VSync", vsync).changed;
            (void)ui.button("Apply");
            (void)ui.selectionRow("General", true);
            const float publicAnimation = aurelia::Animate<aurelia::Spring>(
                aurelia::Widget{.id = aurelia::WidgetID{captured.toggleId}},
                "smoke_external", vsync ? 1.0f : 0.0f);
            check(std::isfinite(publicAnimation), "Public Animate API returned non-finite state");
            ui.endPanel();
            ImGui::End();
            if (frame == 0) ui.notify("Smoke notification", 0.045f);
            ui.drawNotifications({{0.0f,0.0f},io.DisplaySize});
            check(ui.notifications().entries().size() == (frame < 3 ? 1u : 0u),
                  "Toast did not expire on schedule");
            ui.endFrame();
            ImGui::Render();

            check(captured.panels == 1 && captured.headings == 1 &&
                  captured.toggles == 1 && captured.buttons == 1 && captured.selections == 1,
                  "Unexpected renderer callback counts");
            checkRect(captured.panel, "Invalid panel rect");
            check(captured.panelId != captured.toggleId &&
                  captured.panelId != captured.buttonId &&
                  captured.toggleId != captured.buttonId,
                  "Separate widgets must not share an ID");
            checkRect(captured.toggle, "Invalid toggle rect");
            checkRect(captured.control, "Invalid toggle control rect");
            check(captured.control.min.x >= captured.toggle.min.x &&
                  captured.control.max.x <= captured.toggle.max.x &&
                  captured.control.min.y >= captured.toggle.min.y &&
                  captured.control.max.y <= captured.toggle.max.y,
                  "Toggle control escaped widget bounds");
            check(captured.selectedProgress >= 0.99f, "Selected row lost its active animation");
            if (frame >= 3) check(captured.toggleProgress > 0.0f,
                                  "Toggle animation did not advance after click");
            check(captured.drawnToggleValue == vsync,
                  "Painter must observe the updated toggle value");
            const ImDrawData* drawData = ImGui::GetDrawData();
            check(drawData && drawData->Valid && drawData->TotalVtxCount > 0,
                  "No valid geometry generated by painter callbacks");
            if (frame == 0) {
                firstId = captured.toggleId;
                firstToggle = captured.toggle;
                check(!vsync, "Toggle changed without input");
            } else {
                check(captured.toggleId == firstId, "Widget ID changed between frames");
                check(std::abs(captured.toggle.min.x - firstToggle.min.x) < 0.1f &&
                      std::abs(captured.toggle.min.y - firstToggle.min.y) < 0.1f,
                      "Layout changed between identical frames");
            }
            if (frame == 3) check(lastPressed && vsync, "Mouse release did not activate toggle");
            if (frame == 4) check(!lastPressed && vsync, "Toggle did not persist or double-activated");
        }
    }
    ImGui::DestroyContext(context);
}

} // namespace

int main() {
    try {
        runSmoke();
        std::cout << "Aurelia headless smoke passed (5 frames, input, layout, painters, animation, geometry)\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Aurelia headless smoke failed: " << error.what() << '\n';
        return 1;
    }
}
