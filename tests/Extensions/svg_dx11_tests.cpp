#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <aurelia.hpp>
#include <Aurelia/Extensions/SVG/D3D11/texture.hpp>
#include <cassert>

int main() {
    using Microsoft::WRL::ComPtr;
    const auto device = [] {
        ComPtr<ID3D11Device> result;
        assert(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0,
            nullptr, 0, D3D11_SDK_VERSION, result.GetAddressOf(), nullptr, nullptr)));
        return result;
    };
    auto first = device();
    Aurelia::AureliaContext ui;
    ui.initialize();
    ImGui::SetCurrentContext(ui.imguiContext());
    auto& io = ImGui::GetIO();
    io.DisplaySize = {100,100};
    io.IniFilename = nullptr;
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    const auto handle = ui.svg().load(R"(<svg viewBox="0 0 20 20"><circle cx="10" cy="10" r="8"/></svg>)");
    assert(handle);
    const auto check = [&](ID3D11Device* expected) {
        ui.svg().setTextureBackend(Aurelia::Extensions::SVG::D3D11::textureBackend(expected));
        ui.renderFrame([] {}, [&](Aurelia::AureliaContext& frame) {
            frame.foreground().svg(handle, {{10,10},{30,30}});
        }, [&](ImDrawData& data) {
            assert(data.TotalVtxCount == 4 && data.TotalIdxCount == 6);
            auto* view = reinterpret_cast<ID3D11ShaderResourceView*>(
                static_cast<std::uintptr_t>(data.CmdLists[0]->CmdBuffer[0].GetTexID()));
            ComPtr<ID3D11Device> found;
            view->GetDevice(found.GetAddressOf());
            assert(found.Get() == expected);
            D3D11_SHADER_RESOURCE_VIEW_DESC desc{};
            view->GetDesc(&desc);
            assert(desc.Format == DXGI_FORMAT_R8G8B8A8_UNORM);
        });
        ui.svg().finishFrame();
        assert(ui.svg().stats().textures == 1);
    };
    check(first.Get());
    ui.svg().setTextureBackend({});
    first.Reset();
    auto second = device();
    check(second.Get());
    assert(ui.svg().stats().rasterizations == 2 && ui.svg().stats().uploads == 2);
    ui.shutdown();
    assert(!handle);
}
