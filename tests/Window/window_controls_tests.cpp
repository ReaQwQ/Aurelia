#include <aurelia.hpp>
#include <cmath>
#include <iostream>
#include <stdexcept>
using namespace Aurelia;
namespace {
void require(bool value,const char* message) { if(!value) throw std::runtime_error(message); }
}
int main() {
    IMGUI_CHECKVERSION();
    ImGuiContext* imgui=ImGui::CreateContext();
    {
        ImGuiIO& io=ImGui::GetIO();
        io.DisplaySize={1000,800};
        io.DeltaTime=1.0f/60.0f;
        io.IniFilename=nullptr;
        io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
        AureliaContext ui(imgui);
        bool open=true;
        WindowPaintData last{};
        int calls=0;
        const auto painter=ui.renderers().window;
        RendererRegistry hooks;
        hooks.window=[&](PaintContext& ctx,const WindowPaintData& data) {
            last=data; ++calls; painter(ctx,data);
        };
        ui.overrideRenderers(hooks);
        WindowOptions options{};
        options.bounds={{60,70},{560,470}};
        options.resizable=true;
        options.minimumSize={320,240};
        options.open=&open;
        options.title="Closable and resizable";
        for (int frame=0;frame<5;++frame) {
            if (frame==2) {
                io.AddMousePosEvent((last.closeBounds.min.x+last.closeBounds.max.x)*0.5f,
                                    (last.closeBounds.min.y+last.closeBounds.max.y)*0.5f);
            }
            if (frame==3) io.AddMouseButtonEvent(0,true);
            if (frame==4) io.AddMouseButtonEvent(0,false);
            ImGui::NewFrame(); ui.beginFrame();
            require(ui.beginWindow("Window controls",options),"Window must remain visible");
            require(last.closable && last.draggable && last.closeBounds.width()>0,
                    "Close button missing from header");
            if (frame==0) {
                require(std::abs(last.bounds.width()-500)<0.1f,"Wrong initial window width");
                // Native resize result must persist instead of being overwritten
                // by SetNextWindowSize(..., Always) on the following frame.
                ImGui::SetWindowSize({540,440});
            }
            if (frame==1)
                require(std::abs(last.bounds.width()-540)<0.1f &&
                        std::abs(last.bounds.height()-440)<0.1f,"Native resizing did not persist");
            ui.endWindow(); ui.endFrame(); ImGui::Render();
            require(ImGui::GetDrawData() && ImGui::GetDrawData()->Valid,"Bad draw data");
        }
        require(calls==5,"Window painter did not run for every frame");
        require(!open,"Close button did not update application-owned open state");
    }
    ImGui::DestroyContext(imgui);
    std::cout << "Window close, resize persistence and painter QA passed\n";
}
