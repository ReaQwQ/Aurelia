#pragma once
// Optional Windows-only D3D11 foundation; not included by aurelia.hpp.
// No dependency on ImGui or internal API. Include windows/d3d11 headers here only.
#if !defined(_WIN32)
#error "Aurelia D3D11 effects are Windows-only"
#endif
#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <Effects/effect_plan.hpp>
#include <array>
#include <filesystem>
#include <string>

namespace aurelia::effects::d3d11 {

// CPU/HLSL layout: three 16-byte registers, matching BlurConstants in blur.hlsl.
struct alignas(16) BlurConstants {
    float texelAndAxis[4]{};
    float weights0123[4]{};
    float weights4[4]{};
};
static_assert(sizeof(BlurConstants) == 48);

enum class Axis { Horizontal, Vertical };
// CPU-to-HLSL contract. The caller uses this buffer with PSSetConstantBuffers(0).
[[nodiscard]] BlurConstants makeConstants(Extent textureSize, Axis axis, float sigma);

// Compilation does not require a GPU. Errors return as text instead of being
// discarded, so Shader QA can distinguish missing files from syntax errors.
[[nodiscard]] bool compileBlurShaders(const std::filesystem::path& source,
                                      std::string& errors);
// Resolve next to EXE; CMake copies the shader to each target's output directory.
[[nodiscard]] std::filesystem::path executableShaderPath();

// Optional single-viewport GPU blur executor. Serialize calls on the render
// thread, including release/resize. Retains a COM reference to the device;
// borrows the immediate context and input views only for the call. Output
// pointers are borrowed until a successful resize, device change, or release. Render the backdrop scene first,
// capture it BEFORE drawing the window, then composite output() using the
// ImGui window's correctly mapped UVs. Not a general interleaved UI blur queue.
class BlurResources {
public:
    BlurResources() = default;
    BlurResources(const BlurResources&) = delete;
    BlurResources& operator=(const BlurResources&) = delete;
    BlurResources(BlurResources&&) = delete;
    BlurResources& operator=(BlurResources&&) = delete;

    [[nodiscard]] bool initialize(ID3D11Device* device,
                                  const std::filesystem::path& shaderSource,
                                  std::string& error);
    // Reuse same-size textures rather than reallocating each frame.
    [[nodiscard]] bool resize(Extent scratchSize, std::string& error);
    void release() noexcept;
    [[nodiscard]] bool ready() const noexcept;
    [[nodiscard]] Extent size() const noexcept { return size_; }
    [[nodiscard]] ID3D11RenderTargetView* target(unsigned index) const noexcept;
    [[nodiscard]] ID3D11ShaderResourceView* source(unsigned index) const noexcept;
    [[nodiscard]] ID3D11VertexShader* vertexShader() const noexcept { return vertexShader_.Get(); }
    [[nodiscard]] ID3D11PixelShader* blurShader() const noexcept { return blurShader_.Get(); }
    [[nodiscard]] ID3D11PixelShader* copyShader() const noexcept { return copyShader_.Get(); }
    [[nodiscard]] ID3D11SamplerState* sampler() const noexcept { return sampler_.Get(); }
    [[nodiscard]] ID3D11Buffer* constants() const noexcept { return constants_.Get(); }
    // Updates the shader constant buffer only; does not mutate the caller's
    // render targets, shader bindings, viewport, or other D3D11 state.
    [[nodiscard]] bool updateConstants(ID3D11DeviceContext* context, Extent textureSize,
                                       Axis axis, float sigma, std::string& error);

    // Source must be a single-sampled RGBA8 Texture2D SRV of sourceSize.
    // Only fixed 9-tap sigma (0,4] is currently supported. Does not composite.
    [[nodiscard]] bool execute(ID3D11DeviceContext* context, ID3D11ShaderResourceView* source,
                               Extent sourceSize, float sigma, std::uint32_t downsample,
                               std::string& error);
    // GPU backdrop capture: the host must have already rendered its scene into
    // backBuffer (not yet the ImGui/Aurelia windows). Buffer must be RGBA8.
    [[nodiscard]] bool captureAndBlur(ID3D11DeviceContext* context, ID3D11Texture2D* backBuffer,
                                      Extent size, float sigma, std::uint32_t downsample,
                                      std::string& error);
    // Draw a pre-existing scene texture into the host target; demo use only.
    [[nodiscard]] bool drawScene(ID3D11DeviceContext* context, ID3D11ShaderResourceView* source,
                                 ID3D11RenderTargetView* target, Extent size,
                                 std::string& error);
    [[nodiscard]] ID3D11ShaderResourceView* output() const noexcept { return source(0); }
    [[nodiscard]] ID3D11Texture2D* outputTexture() const noexcept { return surfaces_[0].texture.Get(); }
private:
    bool recordBlur(ID3D11ShaderResourceView* input, Extent scratch, float sigma,
                    std::uint32_t downsample, std::string& error);
    bool prepareRecorder(ID3D11DeviceContext* immediate, std::string& error);
    Microsoft::WRL::ComPtr<ID3D11Device> device_;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> recorder_;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> vertexShader_;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> blurShader_;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> copyShader_;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> sampler_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> constants_;
    struct Surface {
        Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
        Microsoft::WRL::ComPtr<ID3D11RenderTargetView> rtv;
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> srv;
    };
    std::array<Surface, 2> surfaces_{};
    Extent size_{};
    Microsoft::WRL::ComPtr<ID3D11Texture2D> captureTexture_;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> captureSRV_;
    Extent captureSize_{};
};

} // namespace aurelia::effects::d3d11
