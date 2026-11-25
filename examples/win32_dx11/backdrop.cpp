#include "backdrop.hpp"
#include <cmath>
#include <vector>
#include <cstdint>

bool DemoBackdrop::resize(ID3D11Device* device, aurelia::effects::Extent size,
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
            const float soft = 0.5f + 0.5f * std::sin(fx * 19.0f + fy * 8.0f);
            const bool tile = ((x / 108u + y / 108u) % 2u) == 0;
            const float halo = std::exp(-((fx-.71f)*(fx-.71f) + (fy-.36f)*(fy-.36f))*17.0f);
            const std::uint32_t r = static_cast<std::uint32_t>(12.0f+29.0f*soft+45.0f*halo+(tile?12:0));
            const std::uint32_t g = static_cast<std::uint32_t>(22.0f+28.0f*fy+78.0f*halo+(tile?12:0));
            const std::uint32_t b = static_cast<std::uint32_t>(44.0f+48.0f*fx+104.0f*halo+(tile?16:0));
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
