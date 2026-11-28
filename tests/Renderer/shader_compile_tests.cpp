#include <Aurelia/Renderer/D3D11/effect_backend.hpp>
#include <iostream>
#include <cmath>
#include <stdexcept>
#include <string>

int main() {
    std::string diagnostic;
    if (!Aurelia::Renderer::D3D11::compileBlurShaders(
            Aurelia::Renderer::D3D11::executableShaderPath(), diagnostic)) {
        std::cerr << diagnostic << '\n';
        return 1;
    }
    if (Aurelia::Renderer::D3D11::compileBlurShaders(L"nonexistent_aurelia_shader.hlsl", diagnostic)
        || diagnostic.empty()) {
        std::cerr << "Missing shader must return diagnostic\n";
        return 1;
    }
    const auto h = Aurelia::Renderer::D3D11::makeConstants({100,50},
        Aurelia::Renderer::D3D11::Axis::Horizontal, 3.0f);
    const auto v = Aurelia::Renderer::D3D11::makeConstants({100,50},
        Aurelia::Renderer::D3D11::Axis::Vertical, 3.0f);
    if (std::abs(h.texelAndAxis[0]-0.01f)>0.00001f ||
        h.texelAndAxis[2]!=1 || h.texelAndAxis[3]!=0 ||
        v.texelAndAxis[2]!=0 || v.texelAndAxis[3]!=1 ||
        h.weights0123[0]<=0 || h.weights4[0]<=0) {
        std::cerr << "Invalid CPU/HLSL blur constants\n";
        return 1;
    }
    std::cout << "All 3 HLSL entry points compile with SM5; missing shader diagnosed\n";
}
