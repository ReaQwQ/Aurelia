#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <Aurelia/Renderer/D3D11/effect_backend.hpp>
#include <array>
#include <cstring>
#include <cmath>
#include <vector>
#include <stdexcept>
#include <utility>

namespace Aurelia::Renderer::D3D11 {
namespace {
using Microsoft::WRL::ComPtr;

bool compile(const std::filesystem::path& source, const char* entry, const char* profile,
             ComPtr<ID3DBlob>& blob, std::string& errors) {
    ComPtr<ID3DBlob> diagnostics;
    const HRESULT status = D3DCompileFromFile(source.c_str(), nullptr,
        D3D_COMPILE_STANDARD_FILE_INCLUDE, entry, profile,
#ifdef _DEBUG
        D3DCOMPILE_DEBUG | D3DCOMPILE_SKIP_OPTIMIZATION,
#else
        D3DCOMPILE_OPTIMIZATION_LEVEL3,
#endif
        0, blob.GetAddressOf(), diagnostics.GetAddressOf());
    if (FAILED(status)) {
        errors = diagnostics.Get() ? std::string(static_cast<const char*>(diagnostics->GetBufferPointer()),
                                                diagnostics->GetBufferSize()) :
                               "D3DCompileFromFile failed (check shader path and shader model)";
        return false;
    }
    return true;
}
bool compileAll(const std::filesystem::path& path, std::array<ComPtr<ID3DBlob>, 3>& blobs,
                std::string& error) {
    error.clear();
    return compile(path, "FullscreenVS", "vs_5_0", blobs[0], error) &&
           compile(path, "CopyPS", "ps_5_0", blobs[1], error) &&
           compile(path, "BlurPS", "ps_5_0", blobs[2], error);
}
}

bool compileBlurShaders(const std::filesystem::path& path, std::string& errors) {
    std::array<ComPtr<ID3DBlob>, 3> blobs;
    return compileAll(path, blobs, errors);
}

std::filesystem::path executableShaderPath() {
    std::vector<wchar_t> chars(32768);
    const DWORD count = GetModuleFileNameW(nullptr, chars.data(), static_cast<DWORD>(chars.size()));
    if (!count || count >= chars.size()) return {};
    return std::filesystem::path(chars.data()).parent_path() / L"blur.hlsl";
}

BlurConstants makeConstants(Extent size, Axis axis, float sigma) {
    if (!size.width || !size.height) throw std::invalid_argument("Aurelia FX: invalid texture size");
    if (axis != Axis::Horizontal && axis != Axis::Vertical)
        throw std::invalid_argument("Aurelia FX: invalid blur axis");
    const auto weights = gaussianWeights(sigma);
    BlurConstants result{};
    result.texelAndAxis[0] = 1.0f / static_cast<float>(size.width);
    result.texelAndAxis[1] = 1.0f / static_cast<float>(size.height);
    result.texelAndAxis[2] = axis == Axis::Horizontal ? 1.0f : 0.0f;
    result.texelAndAxis[3] = axis == Axis::Vertical ? 1.0f : 0.0f;
    for (unsigned i=0; i<4; ++i) result.weights0123[i] = weights[i];
    result.weights4[0] = weights[4];
    return result;
}

bool BlurResources::updateConstants(ID3D11DeviceContext* context, Extent size,
                                   Axis axis, float sigma, std::string& error) {
    error.clear();
    if (!ready() || !context) { error = "Aurelia FX: resource/context not ready"; return false; }
    ComPtr<ID3D11Device> owner;
    context->GetDevice(owner.GetAddressOf());
    if (owner.Get() != device_.Get()) { error = "Aurelia FX: context device mismatch"; return false; }
    BlurConstants values{};
    try { values = makeConstants(size, axis, sigma); }
    catch (const std::invalid_argument& ex) { error = ex.what(); return false; }
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(context->Map(constants_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
        error = "Aurelia FX: failed to map blur constants";
        return false;
    }
    std::memcpy(mapped.pData, &values, sizeof(values));
    context->Unmap(constants_.Get(), 0);
    return true;
}

void BlurResources::release() noexcept {
    for (auto& surface : surfaces_) {
        surface.srv.Reset(); surface.rtv.Reset(); surface.texture.Reset();
    }
    size_ = {};
    captureTexture_.Reset(); captureSRV_.Reset(); captureSize_ = {};
    recorder_.Reset();
    constants_.Reset(); sampler_.Reset(); copyShader_.Reset();
    blurShader_.Reset(); vertexShader_.Reset(); device_.Reset();
}

bool BlurResources::initialize(ID3D11Device* device, const std::filesystem::path& path,
                               std::string& error) {
    error.clear();
    if (!device) { error = "Aurelia FX: null D3D11 device"; return false; }
    if (device->GetFeatureLevel() < D3D_FEATURE_LEVEL_11_0) {
        error = "Aurelia FX: Shader Model 5.0 requires D3D feature level 11_0";
        return false;
    }
    std::array<ComPtr<ID3DBlob>, 3> blobs;
    if (!compileAll(path, blobs, error)) return false;
    BlurResources temp;
    temp.device_ = device;
    HRESULT hr = device->CreateVertexShader(blobs[0]->GetBufferPointer(), blobs[0]->GetBufferSize(),
                                           nullptr, temp.vertexShader_.GetAddressOf());
    if (SUCCEEDED(hr)) hr = device->CreatePixelShader(blobs[1]->GetBufferPointer(), blobs[1]->GetBufferSize(),
                                                     nullptr, temp.copyShader_.GetAddressOf());
    if (SUCCEEDED(hr)) hr = device->CreatePixelShader(blobs[2]->GetBufferPointer(), blobs[2]->GetBufferSize(),
                                                     nullptr, temp.blurShader_.GetAddressOf());
    D3D11_SAMPLER_DESC sampler{};
    sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampler.MaxLOD = D3D11_FLOAT32_MAX;
    if (SUCCEEDED(hr)) hr = device->CreateSamplerState(&sampler, temp.sampler_.GetAddressOf());
    D3D11_BUFFER_DESC buffer{};
    buffer.ByteWidth = sizeof(BlurConstants);
    buffer.Usage = D3D11_USAGE_DYNAMIC;
    buffer.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    buffer.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    if (SUCCEEDED(hr)) hr = device->CreateBuffer(&buffer, nullptr, temp.constants_.GetAddressOf());
    if (FAILED(hr)) { error = "Aurelia FX: failed to create shader resources"; return false; }
    // Keep the current pipeline if shader recompilation fails.
    if (device_.Get() != device) {
        recorder_.Reset();
        for (auto& surface : surfaces_) surface = {};
        size_ = {};
        captureTexture_.Reset(); captureSRV_.Reset(); captureSize_ = {};
    }
    device_.Swap(temp.device_);
    vertexShader_.Swap(temp.vertexShader_);
    copyShader_.Swap(temp.copyShader_);
    blurShader_.Swap(temp.blurShader_);
    sampler_.Swap(temp.sampler_);
    constants_.Swap(temp.constants_);
    return true;
}

bool BlurResources::resize(Extent wanted, std::string& error) {
    error.clear();
    if (!ready()) { error = "Aurelia FX: initialize before resize"; return false; }
    if (!wanted.width || !wanted.height || wanted.width > D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION ||
        wanted.height > D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION) {
        error = "Aurelia FX: invalid scratch texture dimensions";
        return false;
    }
    if (wanted.width == size_.width && wanted.height == size_.height) return true;

    std::array<Surface, 2> replacement{};
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = wanted.width;
    desc.Height = wanted.height;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
    for (auto& item : replacement) {
        HRESULT hr = device_->CreateTexture2D(&desc, nullptr, item.texture.GetAddressOf());
        if (SUCCEEDED(hr)) hr = device_->CreateRenderTargetView(item.texture.Get(), nullptr, item.rtv.GetAddressOf());
        if (SUCCEEDED(hr)) hr = device_->CreateShaderResourceView(item.texture.Get(), nullptr, item.srv.GetAddressOf());
        if (FAILED(hr)) { error = "Aurelia FX: failed to allocate ping-pong target"; return false; }
    }
    surfaces_.swap(replacement);
    size_ = wanted;
    return true;
}

bool BlurResources::ready() const noexcept {
    return device_.Get() && vertexShader_.Get() && copyShader_.Get() &&
           blurShader_.Get() && sampler_.Get() && constants_.Get();
}
ID3D11RenderTargetView* BlurResources::target(unsigned i) const noexcept {
    return i < surfaces_.size() ? surfaces_[i].rtv.Get() : nullptr;
}
ID3D11ShaderResourceView* BlurResources::source(unsigned i) const noexcept {
    return i < surfaces_.size() ? surfaces_[i].srv.Get() : nullptr;
}

namespace {
// Record against an isolated pipeline. Restoring only the slots explicitly
// set by the passes would miss bindings implicitly cleared by D3D11 hazards.
class EffectCommands {
public:
    explicit EffectCommands(ComPtr<ID3D11DeviceContext>& recorder) : recorder_(recorder) {}
    ~EffectCommands() {
        if (finished_) return;
        ComPtr<ID3D11CommandList> discarded;
        if (FAILED(recorder_->FinishCommandList(FALSE, discarded.GetAddressOf())))
            recorder_.Reset();
    }

    bool submit(ID3D11DeviceContext* immediate, std::string& error) {
        finished_ = true;
        ComPtr<ID3D11CommandList> commands;
        if (FAILED(recorder_->FinishCommandList(FALSE, commands.GetAddressOf()))) {
            recorder_.Reset();
            error = "Aurelia FX: failed to finish effect commands";
            return false;
        }
        immediate->ExecuteCommandList(commands.Get(), TRUE);
        return true;
    }

    EffectCommands(const EffectCommands&) = delete;
    EffectCommands& operator=(const EffectCommands&) = delete;

private:
    ComPtr<ID3D11DeviceContext>& recorder_;
    bool finished_ = false;
};

bool inspectSource(ID3D11Device* device, ID3D11ShaderResourceView* srv,
                   Extent extent, std::string& error) {
    if (!srv || !extent.width || !extent.height) {
        error = "Aurelia FX: missing input texture / dimensions";
        return false;
    }
    D3D11_SHADER_RESOURCE_VIEW_DESC view{};
    srv->GetDesc(&view);
    ComPtr<ID3D11Resource> resource;
    srv->GetResource(resource.GetAddressOf());
    ComPtr<ID3D11Texture2D> texture;
    if (!resource.Get() || FAILED(resource.As(&texture))) {
        error = "Aurelia FX: expected Texture2D SRV";
        return false;
    }
    D3D11_TEXTURE2D_DESC desc{};
    texture->GetDesc(&desc);
    ComPtr<ID3D11Device> owner;
    texture->GetDevice(owner.GetAddressOf());
    if (owner.Get() != device || view.ViewDimension != D3D11_SRV_DIMENSION_TEXTURE2D ||
        view.Format != DXGI_FORMAT_R8G8B8A8_UNORM || view.Texture2D.MostDetailedMip != 0 ||
        desc.Format != DXGI_FORMAT_R8G8B8A8_UNORM ||
        desc.Width != extent.width || desc.Height != extent.height ||
        desc.SampleDesc.Count != 1 || desc.ArraySize != 1) {
        error = "Aurelia FX: source must be same-device RGBA8 non-MSAA Texture2D";
        return false;
    }
    return true;
}
bool blurSize(Extent size, float sigma, std::uint32_t downsample, Extent& scratch,
              std::string& error) {
    if (!std::isfinite(sigma) || sigma <= 0.0f || sigma > 4.0f) {
        error = "Aurelia FX: fixed 9-tap sigma must be in (0,4]";
        return false;
    }
    if (downsample != 1 && downsample != 2 && downsample != 4) {
        error = "Aurelia FX: downsample must be 1, 2, or 4";
        return false;
    }
    // The source extent matches a validated D3D11 texture descriptor.
    scratch = {(size.width + downsample - 1) / downsample,
               (size.height + downsample - 1) / downsample};
    return true;
}
void setupFullscreen(ID3D11DeviceContext* ctx, ID3D11VertexShader* vertex,
                     ID3D11SamplerState* sampler, ID3D11Buffer* constants,
                     Extent size) {
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ctx->VSSetShader(vertex, nullptr, 0);
    ctx->PSSetSamplers(0, 1, &sampler);
    ctx->PSSetConstantBuffers(0, 1, &constants);
    const D3D11_VIEWPORT viewport{0.0f,0.0f,static_cast<float>(size.width),
        static_cast<float>(size.height),0.0f,1.0f};
    ctx->RSSetViewports(1, &viewport);
}
void drawPass(ID3D11DeviceContext* ctx, ID3D11ShaderResourceView* input,
              ID3D11RenderTargetView* output, ID3D11PixelShader* shader) {
    ID3D11ShaderResourceView* empty = nullptr;
    ctx->OMSetRenderTargets(1, &output, nullptr);
    ctx->PSSetShader(shader, nullptr, 0);
    ctx->PSSetShaderResources(0, 1, &input);
    ctx->Draw(3, 0);
    ctx->PSSetShaderResources(0, 1, &empty); // No SRV/RTV overlap next pass.
}
} // namespace

bool BlurResources::prepareRecorder(ID3D11DeviceContext* immediate, std::string& error) {
    if (immediate->GetType() != D3D11_DEVICE_CONTEXT_IMMEDIATE) {
        error = "Aurelia FX: submission requires an immediate context";
        return false;
    }
    if (!recorder_ && FAILED(device_->CreateDeferredContext(0, recorder_.GetAddressOf()))) {
        error = "Aurelia FX: failed to create an effect recording context";
        return false;
    }
    return true;
}

bool BlurResources::execute(ID3D11DeviceContext* context, ID3D11ShaderResourceView* input,
                            Extent extent, float sigma, std::uint32_t downsample,
                            std::string& error) {
    error.clear();
    if (!ready() || !context) { error = "Aurelia FX: resources/context unavailable"; return false; }
    ComPtr<ID3D11Device> owner;
    context->GetDevice(owner.GetAddressOf());
    if (owner.Get() != device_.Get() || !inspectSource(device_.Get(), input, extent, error))
        { if (error.empty()) error = "Aurelia FX: device mismatch"; return false; }
    ComPtr<ID3D11Resource> inputResource;
    input->GetResource(inputResource.GetAddressOf());
    if (inputResource.Get() == surfaces_[0].texture.Get() ||
        inputResource.Get() == surfaces_[1].texture.Get()) {
        error = "Aurelia FX: input cannot alias ping-pong output";
        return false;
    }
    Extent scratch{};
    if (!blurSize(extent,sigma,downsample,scratch,error) ||
        !prepareRecorder(context,error) || !resize(scratch,error)) return false;
    EffectCommands commands(recorder_);
    if (!recordBlur(input,scratch,sigma,downsample,error)) return false;
    return commands.submit(context,error);
}

bool BlurResources::recordBlur(ID3D11ShaderResourceView* input, Extent scratch,
                               float sigma, std::uint32_t downsample, std::string& error) {
    auto* recorder = recorder_.Get();
    setupFullscreen(recorder,vertexShader_.Get(),sampler_.Get(),constants_.Get(),scratch);
    if (downsample != 1) {
        drawPass(recorder,input,target(0),copyShader_.Get());
        input = source(0);
    }
    if (!updateConstants(recorder,scratch,Axis::Horizontal,sigma,error)) return false;
    drawPass(recorder,input,target(1),blurShader_.Get());
    if (!updateConstants(recorder,scratch,Axis::Vertical,sigma,error)) return false;
    drawPass(recorder,source(1),target(0),blurShader_.Get());
    return true;
}

bool BlurResources::drawScene(ID3D11DeviceContext* context, ID3D11ShaderResourceView* source,
                              ID3D11RenderTargetView* target, Extent size,
                              std::string& error) {
    return drawSceneScaled(context,source,target,size,size,error);
}

bool BlurResources::drawSceneScaled(ID3D11DeviceContext* context, ID3D11ShaderResourceView* source,
                                    ID3D11RenderTargetView* target, Extent sourceSize, Extent size,
                                    std::string& error) {
    error.clear();
    if (!ready() || !context || !target || !inspectSource(device_.Get(), source, sourceSize, error)) {
        if (error.empty()) error = "Aurelia FX: scene pass not ready";
        return false;
    }
    ComPtr<ID3D11Device> owner;
    context->GetDevice(owner.GetAddressOf());
    if (owner.Get() != device_.Get()) { error = "Aurelia FX: context device mismatch"; return false; }
    ComPtr<ID3D11Resource> targetResource, sourceResource;
    target->GetResource(targetResource.GetAddressOf());
    source->GetResource(sourceResource.GetAddressOf());
    ComPtr<ID3D11Texture2D> targetTexture;
    if (!targetResource.Get() || FAILED(targetResource.As(&targetTexture)) ||
        targetResource.Get() == sourceResource.Get()) {
        error = "Aurelia FX: scene target must be a distinct Texture2D";
        return false;
    }
    ComPtr<ID3D11Device> targetDevice;
    targetTexture->GetDevice(targetDevice.GetAddressOf());
    D3D11_RENDER_TARGET_VIEW_DESC view{};
    target->GetDesc(&view);
    D3D11_TEXTURE2D_DESC targetDesc{};
    targetTexture->GetDesc(&targetDesc);
    if (targetDevice.Get() != device_.Get() || view.ViewDimension != D3D11_RTV_DIMENSION_TEXTURE2D ||
        view.Texture2D.MipSlice != 0 || view.Format != DXGI_FORMAT_R8G8B8A8_UNORM ||
        targetDesc.Width != size.width || targetDesc.Height != size.height ||
        targetDesc.Format != DXGI_FORMAT_R8G8B8A8_UNORM || targetDesc.SampleDesc.Count != 1) {
        error = "Aurelia FX: scene target size or format mismatch";
        return false;
    }
    if (!prepareRecorder(context, error)) return false;
    EffectCommands commands(recorder_);
    setupFullscreen(recorder_.Get(), vertexShader_.Get(), sampler_.Get(), constants_.Get(), size);
    drawPass(recorder_.Get(), source, target, copyShader_.Get());
    return commands.submit(context, error);
}

bool BlurResources::captureAndBlur(ID3D11DeviceContext* context, ID3D11Texture2D* backBuffer,
                                   Extent size, float sigma, std::uint32_t downsample,
                                   std::string& error) {
    error.clear();
    if (!ready() || !context || !backBuffer || !size.width || !size.height) {
        error = "Aurelia FX: capture requires initialized resources and a backbuffer";
        return false;
    }
    ComPtr<ID3D11Device> owner;
    backBuffer->GetDevice(owner.GetAddressOf());
    ComPtr<ID3D11Device> contextDevice;
    context->GetDevice(contextDevice.GetAddressOf());
    D3D11_TEXTURE2D_DESC sourceDesc{};
    backBuffer->GetDesc(&sourceDesc);
    if (owner.Get() != device_.Get() || contextDevice.Get() != device_.Get() ||
        sourceDesc.Format != DXGI_FORMAT_R8G8B8A8_UNORM ||
        sourceDesc.Width != size.width || sourceDesc.Height != size.height ||
        sourceDesc.SampleDesc.Count != 1 || sourceDesc.ArraySize != 1) {
        error = "Aurelia FX: capture must match single-sample RGBA8 backbuffer";
        return false;
    }
    Extent scratch{};
    if (!blurSize(size,sigma,downsample,scratch,error) ||
        !prepareRecorder(context,error)) return false;
    if (size.width != captureSize_.width || size.height != captureSize_.height) {
        D3D11_TEXTURE2D_DESC captureDesc = sourceDesc;
        captureDesc.MipLevels = 1;
        captureDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        captureDesc.Usage = D3D11_USAGE_DEFAULT;
        captureDesc.CPUAccessFlags = 0;
        captureDesc.MiscFlags = 0;
        ComPtr<ID3D11Texture2D> texture;
        ComPtr<ID3D11ShaderResourceView> view;
        HRESULT hr = device_->CreateTexture2D(&captureDesc, nullptr, texture.GetAddressOf());
        if (SUCCEEDED(hr)) hr = device_->CreateShaderResourceView(texture.Get(), nullptr, view.GetAddressOf());
        if (FAILED(hr)) { error = "Aurelia FX: backdrop capture allocation failed"; return false; }
        captureTexture_.Swap(texture);
        captureSRV_.Swap(view);
        captureSize_ = size;
    }
    // Hold the source across resize, even if the caller used outputTexture().
    ComPtr<ID3D11Texture2D> captureSource = backBuffer;
    if (!resize(scratch,error)) return false;
    EffectCommands commands(recorder_);
    recorder_->CopySubresourceRegion(captureTexture_.Get(),0,0,0,0,captureSource.Get(),0,nullptr);
    if (!recordBlur(captureSRV_.Get(),scratch,sigma,downsample,error)) return false;
    return commands.submit(context,error);
}

} // namespace Aurelia::Renderer::D3D11
