#include <aurelia.hpp>
#include <cassert>
#include <limits>
#include <stdexcept>
#include <string>

using namespace Aurelia;

namespace {
ImVec2 center() {
    const auto a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
    return {(a.x+b.x)*0.5f,(a.y+b.y)*0.5f};
}
}

int main() {
    AureliaContext ui;
    ui.initialize();
    ImGui::SetCurrentContext(ui.imguiContext());
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = {800,600};
    io.DeltaTime = 1.0f/60;
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;

    for (int i=0; i<4096; ++i)
        ui.notify("Notification " + std::to_string(i),2,ToastTone::Warning);
    assert(ui.notifications().entries().size() == 3);
    assert(ui.notifications().entries().back().tone == ToastTone::Warning);

    auto invalid = makeTheme();
    invalid.motion.speed = (std::numeric_limits<float>::infinity)();
    try { ui.setTheme(invalid); assert(false); } catch (const std::invalid_argument&) {}
    assert(ui.theme().motion.speed == 1);

    ImVec2 checkboxPosition{}, disabledPosition{}, busyPosition{};
    bool checked = false;
    const WindowOptions windowOptions{.bounds={{30,30},{540,480}},.draggable=false};
    for (int i=0; i<380; ++i) {
        if (i == 2 || i == 5 || i == 8) {
            const auto p = i == 2 ? checkboxPosition : i == 5 ? disabledPosition : busyPosition;
            io.AddMousePosEvent(p.x,p.y);
            io.AddMouseButtonEvent(0,true);
        }
        if (i == 3 || i == 6 || i == 9) io.AddMouseButtonEvent(0,false);
        ui.setTheme(makeTheme(static_cast<ThemePreset>(i%4)));
        ImGui::NewFrame();
        {
            auto frame = ui.frame();
            if (auto window = ui.window("Workspace",windowOptions); window) {
                if (auto panel = ui.panel("Preferences"); panel) {
                    ui.sectionHeader("Preferences","Set the default behavior.");
                    const bool changed = ui.checkbox("Autosave",checked).changed;
                    checkboxPosition = center();
                    assert(changed == (i==3));
                    assert(checked == (i>=3));
                    assert(!ui.button("Export",{.disabled=true}));
                    disabledPosition = center();
                    const auto* drawList = ImGui::GetWindowDrawList();
                    const int beforeBusy = drawList->VtxBuffer.Size;
                    assert(!ui.button("Synchronizing",{.loading=true}));
                    busyPosition = center();
                    if (i == 0) {
                        const int beforeSpinnerOnly = drawList->VtxBuffer.Size;
                        assert(!ui.button("##spinner-only",{.loading=true}));
                        assert(beforeSpinnerOnly-beforeBusy > drawList->VtxBuffer.Size-beforeSpinnerOnly);
                    }
                    ui.separator();
                    ui.spacer(4);
                    ui.progressBar(0.75f,"Storage");
                }
            }
            ui.drawNotifications({{0,0},{32,40}});
        }
        ImGui::Render();
        assert(ImGui::GetDrawData()->Valid);
    }
    assert(ui.notifications().entries().empty());

    ImGui::NewFrame();
    {
        auto frame = ui.frame();
        {
            auto stale = ui.window("Stale",windowOptions);
            ui.endWindow();
            assert(ui.beginWindow("Replacement",windowOptions));
        }
        {
            auto stale = ui.panel("Original",{37,160});
            ui.endPanel();
            assert(ui.beginPanel("Narrow",{37,160}));
        }
        float slider = 0.5f, low = 0.2f, high = 0.85f;
        (void)ui.slider("Precision",&slider,0,1,SliderOptions{.editable=true});
        (void)ui.rangeSlider("Range",&low,&high,0,1,RangeSliderOptions{.editable=true});
        ui.endPanel();
        ui.endWindow();
    }
    ImGui::Render();

    ImGui::NewFrame();
    {
        auto frame = ui.frame();
        auto window = ui.window("Workspace",windowOptions);
        auto panel = ui.panel("Popup regression");
        ImGui::PushID(&ui);
        ImGui::PushID("Quality");
        ImGui::OpenPopup("##choices");
        ImGui::PopID();
        ImGui::PopID();
        int quality = 0;
        assert(!ui.enumSelect("Quality",&quality,{"Balanced","High"},EnumSelectOptions{.disabled=true}));
        assert(!ImGui::IsPopupOpen("",ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel));
        ui.textWrapped("Text should wrap inside the allotted panel width without changing the next item's ID.");
    }
    ImGui::Render();

    // Clipping the built-in painter must leave custom callbacks and IDs intact.
    int callbacks = 0;
    bool clippedWithoutVertices = false;
    const auto originalButton = ui.renderers().button;
    RendererRegistry custom;
    custom.button = [&](PaintContext& painter, const ButtonPaintData& data) {
        ++callbacks;
        const auto before = painter.drawList.VtxBuffer.Size;
        originalButton(painter,data);
        if (data.label == "Button 99") clippedWithoutVertices = before == painter.drawList.VtxBuffer.Size;
    };
    ui.setRenderers(custom);
    ImGui::NewFrame();
    {
        auto frame = ui.frame();
        auto window = ui.window("Workspace",windowOptions);
        auto panel = ui.panel("Clipping",{240,190});
        for (int i=0; i<100; ++i)
            (void)ui.button(("Button " + std::to_string(i)).c_str());
    }
    ImGui::Render();
    assert(callbacks == 100 && clippedWithoutVertices);

    RendererRegistry overrides{};
    overrides.panel = [&](PaintContext&, const PanelPaintData&) {
        ui.shutdown();    // Explicitly rejected while this renderer is on the stack.
        ui.cancelFrame();
        assert(ui.imguiContext() && GetContext() == &ui);
    };
    ui.setRenderers(overrides);
    ImGui::NewFrame();
    {
        auto frame = ui.frame();
        if (auto window=ui.window("Workspace",windowOptions); window)
            if (auto panel=ui.panel("Test callback"); panel) ui.text("Active");
    }
    ImGui::Render();
    ui.shutdown();
    assert(!ui.imguiContext());
}
