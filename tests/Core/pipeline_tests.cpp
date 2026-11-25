#include <aurelia.hpp>
#include <cassert>
#include <optional>
#include <stdexcept>

namespace {
template<class Error, class F>
bool rejects(F&& fn) {
    try { fn(); } catch (const Error&) { return true; }
    return false;
}
}

int main() {
    using namespace aurelia;
    auto* host = ImGui::CreateContext();
    auto* borrowed = ImGui::CreateContext();
    ImGui::SetCurrentContext(host);
    AureliaContext ui(borrowed);
    int prepared = 0, drawn = 0, submitted = 0;
    const auto prepare = [&] {
        assert(ImGui::GetCurrentContext()==borrowed);
        auto& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.DisplaySize = {640,480};
        io.DisplayFramebufferScale = {2,2};
        io.DeltaTime = 0.02f;
        io.ConfigInputTrickleEventQueue = false;
        io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
        io.AddMousePosEvent(150,100);
        io.AddMouseButtonEvent(ImGuiMouseButton_Left,true);
        io.AddKeyEvent(ImGuiKey_Space,true);
        ++prepared;
    };
    const auto submit = [&](const ImDrawData& data) {
        assert(!GetContext() && ImGui::GetCurrentContext()==borrowed && data.Valid);
        assert(data.TotalVtxCount > 0 && data.TotalIdxCount > 0);
        ++submitted;
    };
    std::optional<DrawView> foreground, local;
    FrameInfo saved{};
    ui.renderFrame(prepare,[&](AureliaContext& frame) {
        ++drawn;
        assert(&frame==&ui && GetContext()==&ui);
        saved = frame.frameInfo();
        assert(saved.frameIndex==1 && saved.deltaTime==0.02f && saved.displaySize.x==640);
        assert(saved.framebufferScale.x==2 && saved.time>0);
        assert(frame.mouseDown(ImGuiMouseButton_Left) && frame.mousePressed(ImGuiMouseButton_Left));
        assert(frame.keyDown(ImGuiKey_Space) && frame.mousePosition().x==150);
        frame.background().line({0,0},{300,200},IM_COL32_WHITE);
        foreground.emplace(frame.foreground());
        foreground->text({10,10},"HUD",IM_COL32_WHITE);
        frame.window("First",{.bounds={{20,20},{320,260}},.draggable=false},[&] {
            const auto window = frame.currentWindow();
            local.emplace(frame.draw());
            assert(window.size.x==300 && window.position.x==20);
            local->filledRect({window.position,{40,40}},IM_COL32_WHITE);
            frame.button("Apply");
        });
        assert(rejects<std::logic_error>([&] { (void)local->native(); }));
        frame.window("Second",{.bounds={{330,20},{600,260}},.draggable=false},[&] {
            assert(rejects<std::logic_error>([&] { (void)local->native(); }));
        });
        ImGui::GetIO().DisplayFramebufferScale = {1.25f,1.25f};
        assert(frame.frameInfo().framebufferScale.x==1.25f && saved.framebufferScale.x==2);
        assert(rejects<std::logic_error>([&] { ui.renderFrame(prepare,[](auto&) {},submit); }));
    },submit);
    assert(prepared==1 && drawn==1 && submitted==1 && ImGui::GetCurrentContext()==host);
    assert(rejects<std::logic_error>([&] { (void)foreground->native(); }));

    assert(rejects<std::runtime_error>([&] {
        ui.renderFrame(prepare,[&](auto& frame) {
            frame.window("Throw",[] { throw std::runtime_error("UI"); });
        },submit);
    }));
    assert(!GetContext() && ImGui::GetCurrentContext()==host && submitted==1);
    assert(rejects<std::runtime_error>([&] {
        ui.renderFrame([] { throw std::runtime_error("prepare"); },[](auto&) { assert(false); },submit);
    }));
    assert(!GetContext() && ImGui::GetCurrentContext()==host && submitted==1);
    assert(rejects<std::runtime_error>([&] {
        ui.renderFrame(prepare,[](auto&) {},[](auto&) { throw std::runtime_error("submit"); });
    }));
    assert(!GetContext() && ImGui::GetCurrentContext()==host);
    assert(rejects<std::logic_error>([&] {
        ui.renderFrame(prepare,[](auto&) { ImGui::EndFrame(); },submit);
    }));
    assert(!GetContext() && ImGui::GetCurrentContext()==host && submitted==1);

    ImGui::SetCurrentContext(borrowed);
    ImGui::NewFrame();
    assert(rejects<std::logic_error>([&] { ui.renderFrame(prepare,[](auto&) {},submit); }));
    ui.frame([&] {
        assert(ui.frameInfo().frameIndex>saved.frameIndex);
        assert(rejects<std::logic_error>([&] { (void)foreground->native(); }));
    });
    ImGui::Render();
    assert(rejects<std::logic_error>([&] { (void)ui.frameInfo(); }));

    ui.shutdown();
    ui.initialize(borrowed);
    ui.renderFrame(prepare,[&](auto& frame) {
        assert(rejects<std::logic_error>([&] { (void)foreground->native(); }));
        frame.foreground().rect({{0,0},{50,50}},IM_COL32_WHITE);
    },submit);
    ui.shutdown();
    assert(ImGui::GetCurrentContext()==borrowed && submitted==2);
    ImGui::DestroyContext(borrowed);
    ImGui::DestroyContext(host);
}
