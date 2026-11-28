#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Aurelia/Renderer/D3D11/effect_backend.hpp>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <string_view>
#include <thread>

using Microsoft::WRL::ComPtr;
using namespace Aurelia::Renderer::D3D11;

namespace {
int hardwareSoak() {
    using Clock = std::chrono::steady_clock;
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    if (FAILED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,0,nullptr,0,
                                D3D11_SDK_VERSION,device.GetAddressOf(),nullptr,context.GetAddressOf())))
        return 1;
    const D3D11_QUERY_DESC queryDesc{D3D11_QUERY_EVENT,0};
    ComPtr<ID3D11Query> completion;
    if (FAILED(device->CreateQuery(&queryDesc,completion.GetAddressOf()))) return 1;
    BlurResources blur;
    const auto path = executableShaderPath();
    const auto start = Clock::now();
    const auto deadline = start + std::chrono::seconds(30);
    std::size_t frames = 0, resizes = 0, initializations = 0;
    ComPtr<ID3D11Texture2D> scene;
    ComPtr<ID3D11RenderTargetView> target;
    D3D11_TEXTURE2D_DESC desc{};
    desc.ArraySize = desc.MipLevels = desc.SampleDesc.Count = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET;
    std::string error;
    constexpr std::size_t batch = 32;
    do {
        if (frames % 512 == 0) {
            context->ClearState();
            blur.release();
            if (!blur.initialize(device.Get(),path,error)) break;
            ++initializations;
        }
        if (frames % 128 == 0) {
            desc.Width = resizes % 2 ? 1920 : 1280;
            desc.Height = resizes % 2 ? 1080 : 720;
            target.Reset();
            scene.Reset();
            if (FAILED(device->CreateTexture2D(&desc,nullptr,scene.GetAddressOf())) ||
                FAILED(device->CreateRenderTargetView(scene.Get(),nullptr,target.GetAddressOf())))
                return 1;
            ++resizes;
        }
        ID3D11RenderTargetView* rt = target.Get();
        context->OMSetRenderTargets(1,&rt,nullptr);
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_LINELIST);
        for (std::size_t i=0; i<batch; ++i) {
            const float color[]{0.15f,0.3f,0.65f,1.0f};
            context->ClearRenderTargetView(target.Get(),color);
            if (!blur.captureAndBlur(context.Get(),scene.Get(),{desc.Width,desc.Height},3,2,error)) {
                std::fprintf(stderr,"%s\n",error.c_str());
                return 1;
            }
        }
        context->End(completion.Get());
        context->Flush();
        const auto queryDeadline = Clock::now() + std::chrono::seconds(5);
        HRESULT status;
        while ((status = context->GetData(completion.Get(),nullptr,0,D3D11_ASYNC_GETDATA_DONOTFLUSH)) == S_FALSE) {
            if (Clock::now() >= queryDeadline) return 1;
            std::this_thread::yield();
        }
        ComPtr<ID3D11RenderTargetView> restored;
        D3D11_PRIMITIVE_TOPOLOGY topology{};
        context->OMGetRenderTargets(1,restored.GetAddressOf(),nullptr);
        context->IAGetPrimitiveTopology(&topology);
        if (FAILED(status) || FAILED(device->GetDeviceRemovedReason()) || restored.Get()!=rt ||
            topology!=D3D11_PRIMITIVE_TOPOLOGY_LINELIST)
            return 1;
        frames += batch;
    } while (Clock::now() < deadline);
    std::printf("seconds=%.2f frames=%zu resizes=%zu initializations=%zu\n",
                std::chrono::duration<double>(Clock::now()-start).count(),frames,resizes,initializations);
    if (!error.empty()) std::fprintf(stderr,"%s\n",error.c_str());
    return Clock::now() >= deadline && error.empty() && initializations > 1 ? 0 : 1;
}
}

int main(int argc, char** argv) {
    if (argc == 2 && std::string_view(argv[1]) == "--hardware-soak") return hardwareSoak();
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    assert(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0,
        nullptr, 0, D3D11_SDK_VERSION, device.GetAddressOf(), nullptr, context.GetAddressOf())));

    BlurResources blur;
    std::string error;
    const auto path = executableShaderPath();
    assert(!blur.initialize(nullptr, path, error));
    assert(!blur.ready());
    assert(blur.initialize(device.Get(), path, error));
    assert(!blur.initialize(device.Get(), path.parent_path() / L"missing.hlsl", error));
    assert(blur.ready());
    assert(blur.resize({16,16}, error));

    auto* retainedOutput = blur.outputTexture();
    assert(blur.resize({16,16}, error));
    assert(blur.outputTexture() == retainedOutput);

    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = desc.Height = 16;
    desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
    ComPtr<ID3D11Texture2D> scene;
    ComPtr<ID3D11RenderTargetView> sceneTarget;
    ComPtr<ID3D11ShaderResourceView> sceneSource;
    assert(SUCCEEDED(device->CreateTexture2D(&desc, nullptr, scene.GetAddressOf())));
    assert(SUCCEEDED(device->CreateRenderTargetView(scene.Get(), nullptr, sceneTarget.GetAddressOf())));
    assert(SUCCEEDED(device->CreateShaderResourceView(scene.Get(), nullptr, sceneSource.GetAddressOf())));
    const float red[] = {1,0,0,1};
    context->ClearRenderTargetView(sceneTarget.Get(), red);
    context->OMSetRenderTargets(1, sceneTarget.GetAddressOf(), nullptr);
    auto* effectOutput = blur.output();
    context->PSSetShaderResources(7, 1, &effectOutput);
    context->CSSetShaderResources(3, 1, &effectOutput);
    const D3D11_VIEWPORT hostViewport{2, 3, 10, 11, 0, 1};
    context->RSSetViewports(1, &hostViewport);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_LINELIST);
    context->VSSetShader(blur.vertexShader(), nullptr, 0);
    context->PSSetShader(blur.copyShader(), nullptr, 0);

    assert(blur.execute(context.Get(), sceneSource.Get(), {16,16}, 2.0f, 1, error));
    assert(blur.captureAndBlur(context.Get(), scene.Get(), {16,16}, 2.0f, 1, error));
    ComPtr<ID3D11RenderTargetView> restoredTarget;
    ComPtr<ID3D11ShaderResourceView> restoredPS, restoredCS;
    ComPtr<ID3D11VertexShader> restoredVS;
    ComPtr<ID3D11PixelShader> restoredShader;
    context->OMGetRenderTargets(1, restoredTarget.GetAddressOf(), nullptr);
    context->PSGetShaderResources(7, 1, restoredPS.GetAddressOf());
    context->CSGetShaderResources(3, 1, restoredCS.GetAddressOf());
    context->VSGetShader(restoredVS.GetAddressOf(), nullptr, nullptr);
    context->PSGetShader(restoredShader.GetAddressOf(), nullptr, nullptr);
    D3D11_VIEWPORT restoredViewport{};
    UINT count = 1;
    context->RSGetViewports(&count, &restoredViewport);
    D3D11_PRIMITIVE_TOPOLOGY topology{};
    context->IAGetPrimitiveTopology(&topology);
    assert(restoredTarget.Get() == sceneTarget.Get());
    assert(restoredPS.Get() == effectOutput && restoredCS.Get() == effectOutput);
    assert(restoredVS.Get() == blur.vertexShader() && restoredShader.Get() == blur.copyShader());
    assert(count == 1 && restoredViewport.TopLeftY == 3 && restoredViewport.Width == 10);
    assert(topology == D3D11_PRIMITIVE_TOPOLOGY_LINELIST);

    desc.BindFlags = 0;
    desc.Usage = D3D11_USAGE_STAGING;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> staging;
    assert(SUCCEEDED(device->CreateTexture2D(&desc, nullptr, staging.GetAddressOf())));
    context->CopyResource(staging.Get(), blur.outputTexture());
    D3D11_MAPPED_SUBRESOURCE mapped{};
    assert(SUCCEEDED(context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped)));
    auto* pixel = static_cast<const unsigned char*>(mapped.pData) + 8 * mapped.RowPitch + 8 * 4;
    assert(pixel[0] >= 250 && pixel[1] == 0 && pixel[2] == 0 && pixel[3] >= 250);
    context->Unmap(staging.Get(), 0);

    // A same-size texture with a different mip count still replaces mip 0.
    D3D11_TEXTURE2D_DESC mipDesc{};
    scene->GetDesc(&mipDesc);
    mipDesc.MipLevels = 2;
    ComPtr<ID3D11Texture2D> mipped;
    ComPtr<ID3D11RenderTargetView> mipTarget;
    assert(SUCCEEDED(device->CreateTexture2D(&mipDesc,nullptr,mipped.GetAddressOf())));
    assert(SUCCEEDED(device->CreateRenderTargetView(mipped.Get(),nullptr,mipTarget.GetAddressOf())));
    const float green[] = {0,1,0,1};
    context->ClearRenderTargetView(mipTarget.Get(),green);
    assert(blur.captureAndBlur(context.Get(),mipped.Get(),{16,16},2.0f,1,error));
    context->CopyResource(staging.Get(),blur.outputTexture());
    assert(SUCCEEDED(context->Map(staging.Get(),0,D3D11_MAP_READ,0,&mapped)));
    pixel = static_cast<const unsigned char*>(mapped.pData) + 8 * mapped.RowPitch + 8 * 4;
    assert(pixel[0] == 0 && pixel[1] >= 250 && pixel[2] == 0);
    context->Unmap(staging.Get(),0);

    assert(!blur.execute(context.Get(), blur.output(), {16,16}, 2.0f, 1, error));
    context->ClearState();
    blur.release();
    blur.release();
    assert(!blur.ready() && !blur.output());
    assert(blur.initialize(device.Get(), path, error));
    assert(blur.execute(context.Get(), sceneSource.Get(), {16,16}, 2.0f, 2, error));
    assert(blur.size().width == 8);

    ComPtr<ID3D11Device> replacement;
    assert(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0,
        nullptr, 0, D3D11_SDK_VERSION, replacement.GetAddressOf(), nullptr, nullptr)));
    assert(blur.initialize(replacement.Get(), path, error));
    assert(!blur.output() && blur.size().width == 0);
    assert(!blur.execute(context.Get(), sceneSource.Get(), {16,16}, 2.0f, 1, error));
    assert(blur.resize({16,16}, error));
    ComPtr<ID3D11Device> outputDevice;
    blur.outputTexture()->GetDevice(outputDevice.GetAddressOf());
    assert(outputDevice.Get() == replacement.Get());
}
