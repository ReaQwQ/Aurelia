#pragma once
#include <Aurelia/Renderer/D3D11/effect_backend.hpp>
#include <string>

// An example-only, deterministic background scene. Host applications supply
// their own scene rendering instead; Aurelia's blur captures the backbuffer.
class DemoBackdrop {
public:
    static constexpr Aurelia::Renderer::Extent rasterSize{576,360};
    [[nodiscard]] bool resize(ID3D11Device* device, Aurelia::Renderer::Extent size,
                              std::string& error);
    [[nodiscard]] ID3D11ShaderResourceView* source() const noexcept { return srv_.Get(); }
    void reset() noexcept { texture_.Reset(); srv_.Reset(); size_ = {}; }
private:
    Microsoft::WRL::ComPtr<ID3D11Texture2D> texture_;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> srv_;
    Aurelia::Renderer::Extent size_{};
};
