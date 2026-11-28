#include <aurelia.hpp>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
void require(bool cond, const char* message) {
    if (!cond) throw std::runtime_error(message);
}
template<class F> void rejects(F f) {
    try { f(); }
    catch (const std::exception&) { return; }
    throw std::runtime_error("Window validation should reject request");
}
void checkUV() {
    using namespace aurelia;
    const auto uv = windowUV({{25,30},{125,100}},{{5,10},{205,150}});
    require(std::abs(uv.min.x-0.1f)<0.00001f &&
            std::abs(uv.min.y-(20.0f/140.0f))<0.00001f &&
            std::abs(uv.max.x-0.6f)<0.00001f &&
            std::abs(uv.max.y-(90.0f/140.0f))<0.00001f,
            "Window scene UVs must align with full viewport");
    rejects([]{ (void)windowUV({{0,0},{10,10}},{{1,0},{10,10}}); });
    rejects([]{ (void)windowUV({{0,0},{10,10}},{{0,0},{0,10}}); });
    rejects([]{ (void)windowUV({{0,0},{10,10}},
        {{0,0},{std::numeric_limits<float>::infinity(),10}}); });
}
void checkDragBounds() {
    using aurelia::clampWindowPosition;
    using aurelia::Rect;
    const Rect viewport{{10,20},{410,320}};
    const auto middle = clampWindowPosition({35,45},{100,80},viewport);
    require(middle.x == 35 && middle.y == 45,"Dragging inside viewport must preserve position");
    const auto lower = clampWindowPosition({-20,-10},{100,80},viewport);
    require(lower.x == 10 && lower.y == 20,"Dragging must clamp to top/left");
    const auto upper = clampWindowPosition({900,900},{100,80},viewport);
    require(upper.x == 310 && upper.y == 240,"Dragging must clamp to bottom/right");
    const auto oversized = clampWindowPosition({900,900},{800,600},viewport);
    require(oversized.x == 10 && oversized.y == 20,"Oversized window aligns to viewport origin");
    rejects([&]{ (void)clampWindowPosition({0,0},{0,80},viewport); });
    rejects([&]{ (void)clampWindowPosition({0,0},{100,80},{{0,0},{0,10}}); });
    rejects([&]{ (void)clampWindowPosition({std::numeric_limits<float>::infinity(),0},
                                           {100,80},viewport); });
}
void checkWindowLifecycle() {
    ImGuiContext* imgui = ImGui::CreateContext();
    {
        ImGuiIO& io = ImGui::GetIO();
        io.DisplaySize = {800,600};
        io.DeltaTime = 1.0f/60.0f;
        io.IniFilename = nullptr;
        io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
        aurelia::AureliaContext ui(imgui);
        const auto defaultWindow = ui.renderers().window;
        const auto defaultPanel = ui.renderers().panel;
        int windowPaints = 0;
        int panelPaints = 0;
        aurelia::WindowPaintData capturedWindow{};
        aurelia::Rect capturedPanel{};
        aurelia::RendererRegistry customized{};
        customized.window = [&](aurelia::PaintContext& paint,
                                const aurelia::WindowPaintData& data) {
            ++windowPaints;
            capturedWindow = data;
            require(data.bounds.width() > 500.0f, "Window bounds not passed to painter");
            defaultWindow(paint,data);
        };
        customized.panel = [&](aurelia::PaintContext& paint,
                               const aurelia::PanelPaintData& data) {
            ++panelPaints;
            capturedPanel = data.bounds;
            defaultPanel(paint,data);
        };
        ui.overrideRenderers(customized);
        ImGui::NewFrame();
        ui.beginFrame();
        aurelia::WindowOptions options{};
        options.bounds = {{15,20},{785,580}};
        rejects([&]{ (void)ui.beginWindow("bad", {}); });
        const bool visible = ui.beginWindow("Aurelia window test", options);
        require(visible, "Window should be visible");
        require(windowPaints == 1, "Window Renderer Registry callback missing");
        rejects([&]{ (void)ui.beginWindow("nested", options); });
        const bool panelVisible = ui.beginPanel("Settings",{300,200});
        require(panelVisible, "Expected a visible panel");
        require(panelPaints == 1 &&
                std::abs(capturedPanel.min.x - (capturedWindow.bounds.min.x + 14.0f)) < 0.01f &&
                std::abs(capturedPanel.min.y - (capturedWindow.bounds.min.y +
                                                options.dragHandleHeight + 14.0f)) < 0.01f,
                "First panel must start at the header content origin, without Dummy spacing");
        (void)ui.button("Apply");
        rejects([&]{ ui.endWindow(); });
        ui.endPanel();
        rejects([&]{ ui.endFrame(); });
        ui.endWindow();
        ui.endFrame();
        ImGui::Render();
        require(ImGui::GetDrawData() && ImGui::GetDrawData()->TotalVtxCount > 0,
                "Window + panel must yield draw vertices");
    }
    ImGui::DestroyContext(imgui);
}
void checkDraggableWindow() {
    ImGuiContext* imgui = ImGui::CreateContext();
    {
        ImGuiIO& io = ImGui::GetIO();
        io.DisplaySize = {800,600};
        io.DeltaTime = 1.0f/60.0f;
        io.IniFilename = nullptr;
        io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
        aurelia::AureliaContext ui(imgui);
        const auto originalPainter = ui.renderers().window;
        aurelia::WindowPaintData painted{};
        int paints = 0;
        aurelia::RendererRegistry registry{};
        registry.window = [&](aurelia::PaintContext& context,
                              const aurelia::WindowPaintData& data) {
            painted = data;
            ++paints;
            originalPainter(context,data);
        };
        ui.overrideRenderers(registry);
        aurelia::WindowOptions options{};
        options.bounds = {{50,60},{350,280}};
        options.title = "Grab this header";
        options.appearance.backdropTexture = static_cast<ImTextureID>(1);
        options.appearance.textureViewport = {{0,0},{800,600}};
        for (int frame=0;frame<13;++frame) {
            if (frame==1) io.AddMousePosEvent(84,78); // Inside the header, not the content.
            if (frame==2) io.AddMouseButtonEvent(0,true);
            if (frame==3) io.AddMousePosEvent(114,98);
            if (frame==4) io.AddMousePosEvent(2000,2000);
            if (frame==5) io.AddMousePosEvent(1800,1800);
            if (frame==6) io.AddMouseButtonEvent(0,false);
            if (frame==9) io.AddMousePosEvent(200,180); // Content must not initiate drag.
            if (frame==10) io.AddMouseButtonEvent(0,true);
            if (frame==11) io.AddMousePosEvent(250,210);
            if (frame==12) io.AddMouseButtonEvent(0,false);
            options.draggable = frame != 7;
            paints=0;
            ImGui::NewFrame();
            ui.beginFrame();
            require(ui.beginWindow("Aurelia draggable test",options),"Window should remain visible");
            require(paints==1,"Draggable window must paint once");
            require(painted.draggable==options.draggable,"Painter drag flag incorrect");
            if (options.draggable) {
                require(painted.dragHandle.width()>0 && painted.dragHandle.height()>0,
                        "Missing dedicated drag handle");
                require(painted.title=="Grab this header","Window header title missing");
                // A zero-size ImGui item must validate the header's layout anchor
                // without changing where a real child panel would begin.
                const ImVec2 contentStart = ImGui::GetCursorScreenPos();
                require(std::abs(contentStart.x-(painted.bounds.min.x+14.0f))<0.01f &&
                        std::abs(contentStart.y-(painted.bounds.min.y+options.dragHandleHeight+14.0f))<0.01f,
                        "Window layout anchor shifted after drag handle");
            }
            const float expectedX = frame>=4 && frame<=6 ? 500.0f :
                                    frame==3 ? 80.0f : 50.0f;
            const float expectedY = frame>=4 && frame<=6 ? 380.0f :
                                    frame==3 ? 80.0f : 60.0f;
            // Frame 7 disables dragging and drops its saved position; frame 8
            // re-enables dragging from the initial options.bounds.min.
            require(std::abs(painted.bounds.min.x-expectedX)<0.01f &&
                    std::abs(painted.bounds.min.y-expectedY)<0.01f,
                    "Drag position, clamping or reset did not work");
            require(std::abs(painted.backdropUV.min.x-painted.bounds.min.x/800.0f)<0.0001f &&
                    std::abs(painted.backdropUV.min.y-painted.bounds.min.y/600.0f)<0.0001f,
                    "Blur UV must track the actual draggable window");
            // Intentionally submit no child widgets or panels. This used to
            // assert on ImGui::End(): SetCursorScreenPos() extended the window
            // boundaries without submitting an ImGui item at the new cursor.
            ui.endWindow();
            ui.endFrame();
            ImGui::Render();
        }
    }
    ImGui::DestroyContext(imgui);
}
}
int main() {
    checkUV();
    checkDragBounds();
    checkWindowLifecycle();
    checkDraggableWindow();
    std::cout << "Window UV, lifecycle and draggable-header QA passed\n";
}
