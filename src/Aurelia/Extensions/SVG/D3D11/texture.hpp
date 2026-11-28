#pragma once
#include <Aurelia/Extensions/SVG/Core/svg.hpp>
#include <d3d11.h>
#include <wrl/client.h>

namespace Aurelia::Extensions::SVG::D3D11 {
inline SvgTextureBackend textureBackend(ID3D11Device* device) {
    return {
        device,
        [](void* user, Aurelia::SvgBitmap bitmap) noexcept {
            auto* device = static_cast<ID3D11Device*>(user);
            D3D11_TEXTURE2D_DESC desc{};
            desc.Width = static_cast<UINT>(bitmap.width);
            desc.Height = static_cast<UINT>(bitmap.height);
            desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
            desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
            desc.Usage = D3D11_USAGE_IMMUTABLE;
            desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
            const D3D11_SUBRESOURCE_DATA pixels{bitmap.rgba.data(), static_cast<UINT>(bitmap.stride), 0};
            Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
            if (FAILED(device->CreateTexture2D(&desc, &pixels, texture.GetAddressOf())))
                return ImTextureID_Invalid;
            Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> view;
            if (FAILED(device->CreateShaderResourceView(texture.Get(), nullptr, view.GetAddressOf())))
                return ImTextureID_Invalid;
            return static_cast<ImTextureID>(reinterpret_cast<std::uintptr_t>(view.Detach()));
        },
        [](void*, ImTextureID id) noexcept {
            // D3D11 keeps submitted references alive through deferred destruction.
            reinterpret_cast<ID3D11ShaderResourceView*>(static_cast<std::uintptr_t>(id))->Release();
        }
    };
}
}
