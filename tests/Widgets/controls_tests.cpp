#include <aurelia.hpp>
#include <array>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>
using namespace Aurelia;
namespace {
void require(bool condition,const char* message) { if (!condition) throw std::runtime_error(message); }
template<class F> void rejects(F&& run) {
    try { run(); } catch(const std::invalid_argument&) { return; }
    throw std::runtime_error("Expected validation error");
}
template<class F> void duplicates(F&& run) {
    try { run(); } catch(const std::logic_error&) { return; }
    throw std::runtime_error("Duplicate control ID not rejected");
}
}
int main() try {
    IMGUI_CHECKVERSION();
    auto* imgui=ImGui::CreateContext();
    {
        ImGuiIO& io=ImGui::GetIO();
        io.DisplaySize={1000,800};
        io.DeltaTime=1.0f/60.0f;
        io.IniFilename=nullptr;
        io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
        AureliaContext ui(imgui);
        std::string profile="Preset";
        float value=0.2f,low=20,high=80;
        int selected=1;
        ImGuiKey key=ImGuiKey_None;
        const std::array<const char*,3> options{"Low","Medium","High"};
        Rect sliderBounds{},rangeBounds{},keyBounds{};
        float sliderPaint = 0, rangeLowPaint = 0;
        const auto defaultSlider=ui.renderers().slider;
        const auto defaultRange=ui.renderers().range;
        const auto defaultKey=ui.renderers().keybind;
        RendererRegistry registry;
        registry.slider=[&](PaintContext& paint,const SliderPaintData& data) {
            sliderBounds=data.bounds;
            sliderPaint=data.progress;
            require(data.progress>=0 && data.progress<=1,"slider painter data invalid");
            defaultSlider(paint,data);
        };
        registry.range=[&](PaintContext& paint,const RangePaintData& data) {
            rangeBounds=data.bounds;
            rangeLowPaint=data.lowProgress;
            require(data.lowProgress<=data.highProgress,"range painter inverted");
            defaultRange(paint,data);
        };
        registry.keybind=[&](PaintContext& paint,const KeybindPaintData& data) {
            keyBounds=data.bounds;
            defaultKey(paint,data);
        };
        ui.overrideRenderers(registry);
        for (int frame=0;frame<14;++frame) {
            if (frame==1) io.AddMousePosEvent(sliderBounds.min.x+9,sliderBounds.max.y-10);
            if (frame==2) io.AddMouseButtonEvent(0,true);
            if (frame==3) io.AddMousePosEvent(sliderBounds.max.x-8,sliderBounds.max.y+15);
            if (frame==4) io.AddMouseButtonEvent(0,false);
            if (frame==5) io.AddMousePosEvent(keyBounds.min.x+20,keyBounds.min.y+16);
            if (frame==6) io.AddMouseButtonEvent(0,true);
            if (frame==7) io.AddMouseButtonEvent(0,false);
            if (frame==8) io.AddKeyEvent(ImGuiKey_K,true);
            if (frame==9) io.AddKeyEvent(ImGuiKey_K,false);
            if (frame==10) io.AddMousePosEvent(rangeBounds.min.x+8,rangeBounds.max.y-10);
            if (frame==11) io.AddMouseButtonEvent(0,true);
            if (frame==12) io.AddMousePosEvent(rangeBounds.max.x-8,rangeBounds.max.y+15);
            if (frame==13) io.AddMouseButtonEvent(0,false);
            ImGui::NewFrame(); ui.beginFrame();
            ImGui::SetNextWindowPos({30,30},ImGuiCond_Always);
            ImGui::SetNextWindowSize({650,680},ImGuiCond_Always);
            require(ImGui::Begin("Controls integration",nullptr,ImGuiWindowFlags_NoSavedSettings),"Host hidden");
            require(ui.beginPanel("Controls",{570,540}),"Controls hidden");
            if (frame==0) {
                rejects([&] { (void)ui.slider("Bad",&value,1,1); });
                rejects([&] { (void)ui.rangeSlider("Bad range",&high,&low,0,100); });
                rejects([&] { (void)ui.textInput("Bad text",&profile,0); });
                int invalid=7;
                rejects([&] { (void)ui.enumSelect("Bad enum",&invalid,options); });
                rejects([&] { (void)ui.keybind("Bad key",static_cast<ImGuiKey*>(nullptr)); });
            }
            (void)ui.textInput("Profile",&profile);
            (void)ui.slider("Brightness",&value,0.0f,1.0f);
            (void)ui.rangeSlider("Depth",&low,&high,0.0f,100.0f);
            (void)ui.enumSelect("Quality",&selected,options);
            (void)ui.keybind("Shortcut",&key);
            if (frame==0) {
                duplicates([&] { (void)ui.button("Profile"); });
                bool flag=false;
                duplicates([&] { (void)ui.toggle("Brightness",&flag); });
            }
            ui.endPanel(); ImGui::End(); ui.endFrame(); ImGui::Render();
            require(ImGui::GetDrawData() && ImGui::GetDrawData()->Valid &&
                    ImGui::GetDrawData()->TotalVtxCount>0,"Control painters produced no vertices");
            require(low<=high,"Range crossed handles");
            if (frame == 3)
                require(value > 0.9f && std::abs(sliderPaint-value) < 0.001f,
                        "Captured slider outside its row must update and paint in the same frame");
            if (frame == 12)
                require(low > 70.0f && std::abs(rangeLowPaint-low/100) < 0.001f,
                        "Captured range must paint the current value in the same frame");
        }
        // GUI activation is platform/frame dependent: a stable keyboard binding
        // and complete frame/draw lifecycle are checked without asserting exact input latency.
        require(value>0.90f && value<=1.0f,"Mouse slider drag did not update the value");
        require(low>70.0f && low<=high,"Range handle drag did not update the lower value");
        require(key==ImGuiKey_K,"Keybind did not capture keyboard input");
        require(selected==1 && profile=="Preset","Unedited values mutated unexpectedly");
        require(bool(sliderBounds.width()>0 && keyBounds.width()>0),"Renderer callbacks missing");

        Rect swatch{},alpha{};
        ImVec4 color{0.25f,0.5f,0.75f,0.8f};
        bool opened = false, changedColor = false;
        const auto defaultPicker = ui.renderers().colorPicker;
        RendererRegistry picker;
        picker.colorPicker = [&](PaintContext& paint,const ColorPickerPaintData& data) {
            swatch = data.field;
            defaultPicker(paint,data);
        };
        picker.slider = [&](PaintContext& paint,const SliderPaintData& data) {
            if (data.label == "Alpha") alpha = data.bounds;
            defaultSlider(paint,data);
        };
        ui.overrideRenderers(picker);
        for (int frame=0;frame<12;++frame) {
            if (frame==1) io.AddMousePosEvent((swatch.min.x+swatch.max.x)/2,(swatch.min.y+swatch.max.y)/2);
            if (frame==2) io.AddMouseButtonEvent(0,true);
            if (frame==3) io.AddMouseButtonEvent(0,false);
            if (frame==5) io.AddMousePosEvent(alpha.min.x+12,alpha.max.y-9);
            if (frame==6) io.AddMouseButtonEvent(0,true);
            if (frame==7) io.AddMouseButtonEvent(0,false);
            if (frame==9) io.AddKeyEvent(ImGuiKey_Escape,true);
            if (frame==10) io.AddKeyEvent(ImGuiKey_Escape,false);
            ImGui::NewFrame();
            ui.beginFrame();
            Response response;
            ui.window("Color controls",{.draggable=false,.size={540,620}},[&] {
                response = ui.colorPicker("RGBA",color);
            });
            opened |= response.active;
            changedColor |= response.changed;
            if (frame == 11) require(!response.active,"Escape did not close the color picker");
            ui.endFrame();
            ImGui::Render();
        }
        require(opened && alpha.width()>0,"Color popup did not render its alpha control");
        require(changedColor && color.w!=0.8f && color.x==0.25f,"Alpha changed RGB or was not editable");
    }
    ImGui::DestroyContext(imgui);
    std::cout << "Text, slider, range, enum, keybind integration passed\n";
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
