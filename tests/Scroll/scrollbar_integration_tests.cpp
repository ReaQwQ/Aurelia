#include <aurelia.hpp>
#include <iostream>
#include <stdexcept>

namespace {
void check(bool condition,const char* message) {
    if (!condition) throw std::runtime_error(message);
}
}
int main() {
    IMGUI_CHECKVERSION();
    ImGuiContext* imgui=ImGui::CreateContext();
    {
        auto& io=ImGui::GetIO();
        io.DisplaySize={800,600};
        io.DeltaTime=1.0f/60.0f;
        io.IniFilename=nullptr;
        io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
        aurelia::AureliaContext ui(imgui);
        aurelia::Theme theme{};
        theme.scrollbar.thumbWidth=4.0f;
        theme.scrollbar.hoverThumbWidth=7.0f;
        ui.setTheme(theme);
        for (int frame=0;frame<4;++frame) {
            ImGui::NewFrame();
            ui.beginFrame();
            ImGui::SetNextWindowPos({10,10});
            ImGui::SetNextWindowSize({500,450});
            ImGui::Begin("Scroll host",nullptr,ImGuiWindowFlags_NoScrollWithMouse);
            const bool visible=ui.beginPanel("Settings",{260,230},
                {.custom=true,.smoothWheel=true,.alwaysVisible=false});
            if (visible) {
                for (int i=0;i<30;++i) {
                    ImGui::PushID(i);
                    ui.text("A row that extends the panel");
                    ImGui::PopID();
                }
            }
            ui.endPanel();
            const bool normal=ui.beginPanel("Native scrollbar",{160,230},
                {.custom=false,.smoothWheel=false});
            if (normal) ui.text("Still usable without a custom painter");
            ui.endPanel();
            ImGui::End();
            ui.endFrame();
            ImGui::Render();
            check(ImGui::GetDrawData() && ImGui::GetDrawData()->Valid &&
                  ImGui::GetDrawData()->TotalVtxCount>0,"Invalid scroll panel draw data");
        }
    }
    ImGui::DestroyContext(imgui);
    std::cout << "Scrollbar styles, panel lifecycle and draw-data smoke passed\n";
}
