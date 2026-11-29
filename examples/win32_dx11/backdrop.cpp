#include "backdrop.hpp"
#include <cmath>
#include <vector>
#include <cstdint>

bool DemoBackdrop::resize(ID3D11Device* device, Aurelia::Renderer::Extent size,
                          std::string& error) {
    error.clear();
    if (!device || size.width == 0 || size.height == 0 ||
        size.width > D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION ||
        size.height > D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION) {
        error = "Aurelia Demo: invalid scene size/device";
        return false;
    }
    if (size.width == size_.width && size.height == size_.height && srv_.Get()) return true;
    std::vector<std::uint32_t> pixels(size_t(size.width) * size.height);
    for (std::uint32_t y = 0; y < size.height; ++y) {
        for (std::uint32_t x = 0; x < size.width; ++x) {
            const float fx = float(x) / float(size.width);
            const float fy = float(y) / float(size.height);
            const float mint = std::exp(-((fx-.18f)*(fx-.18f)+(fy-.18f)*(fy-.18f))*4.8f);
            const float sand = std::exp(-((fx-.78f)*(fx-.78f)+(fy-.83f)*(fy-.83f))*6.5f);
            const float dusk = std::exp(-((fx-.91f)*(fx-.91f)+(fy-.12f)*(fy-.12f))*8.0f);
            const auto r = static_cast<std::uint32_t>(187.0f-37.0f*mint+50.0f*sand-25.0f*dusk);
            const auto g = static_cast<std::uint32_t>(199.0f+7.0f*mint+15.0f*sand-17.0f*dusk);
            const auto b = static_cast<std::uint32_t>(191.0f-6.0f*mint-31.0f*sand+25.0f*dusk);
            pixels[size_t(y)*size.width+x] = r | (g<<8) | (b<<16) | 0xff000000u;
        }
    }
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = size.width;
    desc.Height = size.height;
    desc.MipLevels = desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_IMMUTABLE;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA initial{};
    initial.pSysMem = pixels.data();
    initial.SysMemPitch = size.width * 4u;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> view;
    HRESULT hr = device->CreateTexture2D(&desc, &initial, texture.GetAddressOf());
    if (SUCCEEDED(hr)) hr = device->CreateShaderResourceView(texture.Get(), nullptr, view.GetAddressOf());
    if (FAILED(hr)) { error = "Aurelia Demo: failed to upload scene texture"; return false; }
    texture_.Swap(texture);
    srv_.Swap(view);
    size_ = size;
    return true;
}
